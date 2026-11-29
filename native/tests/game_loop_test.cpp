// T116 (P0): the loop as a program, not as five flags.
//
// The reported bug was not "a screen is missing" — every screen in this repository runs — it was
// that nothing joined them: the shipped binary exited on a double click, and `--menu` treated
// "world map" and "继续游戏" as reasons to leave the menu for good. So the assertions here are about
// the seam, not the combat:
//
//   * one headless battle lands in the save, with the stars the star table gave it;
//   * a loss is a result too (recorded, zero stars), while closing the window writes nothing;
//   * "继续" can always name a level: the save's last level, else the deepest cleared one, else
//     nothing at all;
//   * a save that cannot be read is a save that gets replaced by an empty one instead of a crash;
//   * the walk visits menu -> map -> list -> battle in one process, which is the whole P0.
//
// No SDL: `game_loop.cpp` keeps its headless half free of the window, so this runs in the audit
// configuration next to the other headless tests and the gate does not need a GPU to check the loop.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "catalog.hpp"
#include "flow.hpp"
#include "game_loop.hpp"
#include "progress.hpp"

namespace fs = std::filesystem;
using namespace pvz;

namespace {

void check(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

std::string readText(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  check(static_cast<bool>(in), "cannot open " + path.string());
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void writeText(const fs::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  check(static_cast<bool>(out), "cannot write " + path.string());
  out << text;
}

fs::path freshDir(const fs::path& root, const char8_t* name) {
  const auto dir = root / fs::path(name);
  std::error_code error;
  fs::remove_all(dir, error);
  fs::create_directories(dir, error);
  return dir;
}

/// A save that already holds finished levels, written by the production writer so the reader has to
/// accept exactly what the game writes.
Progress saveWith(const Catalog& catalog, const std::string& world, std::size_t finished, int stars) {
  Progress progress;
  const auto levels = levelsOfWorld(catalog, world);
  check(levels.size() >= finished,
        "the world must hold at least " + std::to_string(finished) + " levels");
  for (std::size_t i = 0; i < finished; ++i) {
    LevelRecord record;
    record.cleared = true;
    record.stars = stars;
    record.attempts = 1;
    record.bestTick = 1500;
    record.goals.assign(static_cast<std::size_t>(stars), true);
    progress.levels[levels[i]] = record;
  }
  return progress;
}

bool contains(const std::vector<std::string>& values, const std::string& wanted) {
  for (const std::string& value : values) {
    if (value == wanted) return true;
  }
  return false;
}

std::string join(const std::vector<std::string>& values) {
  std::string text;
  for (const std::string& value : values) {
    if (!text.empty()) text += ",";
    text += value;
  }
  return text;
}

/// The auto-played battle is the gate's clock: the same level, seed and seconds must settle the same
/// way every run, or a diff of its stdout would mean nothing.
void testAutoPlayIsDeterministic(const Catalog& catalog) {
  std::string firstStatus;
  std::string secondStatus;
  const BattleOutcome first = autoPlayLevel(catalog, "frontyard_1", 240.0, 7, &firstStatus);
  const BattleOutcome second = autoPlayLevel(catalog, "frontyard_1", 240.0, 7, &secondStatus);
  check(first.won == second.won, "the same level and seed must settle the same way");
  check(first.tick == second.tick, "the same level and seed must end on the same tick, got " +
                                        std::to_string(first.tick) + " and " +
                                        std::to_string(second.tick));
  check(firstStatus == secondStatus, "the same level and seed must report the same status, got " +
                                         firstStatus + " and " + secondStatus);
  check(firstStatus == "won" || firstStatus == "lost",
        "240 s of the demo opening must finish frontyard_1, got status " + firstStatus);
}

/// The P0's first half: a battle finished without a window must land in the save, stars included.
void testHeadlessBattleLandsInTheSave(const fs::path& content, const fs::path& dir) {
  const fs::path save = dir / "headless.json";
  GameLoopOptions options;
  options.headless = true;
  options.frames = 2;
  options.level = "frontyard_1";
  options.autoPlaySeconds = 240.0;
  options.verbose = false;
  const GameLoopResult result = playGame(content, save, {}, options);
  check(result.attempts.size() == 1, "one requested battle must report exactly one attempt, got " +
                                         std::to_string(result.attempts.size()));
  const GameAttempt& attempt = result.attempts.front();
  check(attempt.status == "won" || attempt.status == "lost",
        "the headless battle must finish, got " + attempt.status);
  check(attempt.saved, "a finished battle must be written to the save");
  check(fs::is_regular_file(save), "the save file must exist after a finished battle");

  const Progress stored = loadProgress(save);
  const LevelRecord* record = stored.find("frontyard_1");
  check(record != nullptr, "the save must hold the level that was played");
  check(record->cleared == attempt.outcome.won,
        "the save's clear flag must match the battle result");
  check(record->stars == attempt.stars,
        "the save's stars must be the ones the settlement reported, " +
            std::to_string(record->stars) + " and " + std::to_string(attempt.stars));
  check(stored.lastLevel == "frontyard_1", "the save must remember the level to continue from, got " +
                                               stored.lastLevel);
}

/// A loss is a result, not a missing entry: recorded, zero stars, and the save still names it.
void testLossIsRecordedToo(const fs::path& dir) {
  const fs::path save = dir / "loss.json";
  Progress progress;
  StarTable starTable;
  BattleOutcome lost;
  lost.won = false;
  lost.tick = 1800;
  lost.zombiesKilled = 3;
  const int stars = settleAttempt(save, progress, starTable, "frontyard_1", lost, 2000);
  check(stars == 0, "a loss must grant no stars, got " + std::to_string(stars));
  check(fs::is_regular_file(save), "a loss must still write the save");
  const Progress stored = loadProgress(save);
  const LevelRecord* record = stored.find("frontyard_1");
  check(record != nullptr, "a lost level must appear in the save");
  check(!record->cleared, "a lost level must not be marked cleared");
  check(record->attempts == 1, "a lost level must count one attempt, got " +
                                   std::to_string(record->attempts));
  check(stored.lastLevel == "frontyard_1", "a loss still names the level to continue from");
}

/// Closing the window mid-battle is not a result: the save must come out byte-identical.
void testAbandonedRunWritesNothing(const Catalog& catalog, const fs::path& content,
                                   const fs::path& dir) {
  const fs::path save = dir / "abandon.json";
  saveProgress(save, saveWith(catalog, starterWorld(catalog), 2, 3), 1000);
  const std::string before = readText(save);

  GameLoopOptions options;
  options.headless = true;
  options.frames = 2;
  options.level = "frontyard_1";
  options.abandonBattle = true;
  options.verbose = false;
  const GameLoopResult result = playGame(content, save, {}, options);
  check(result.quit, "an abandoned battle must be reported as a quit");
  check(result.attempts.size() == 1, "the abandoned battle must still be reported once");
  check(!result.attempts.front().saved, "an abandoned battle must not be saved");
  check(result.attempts.front().status == "playing",
        "an abandoned battle is not a result, got " + result.attempts.front().status);
  const std::string after = readText(save);
  check(before == after, "closing the window mid-battle must leave the save byte-identical");
}

/// Playing the same level twice must not inflate the save: the second win refreshes, it does not
/// count as a new level.
void testSecondWinDoesNotDoubleCount(const fs::path& content, const fs::path& dir) {
  const fs::path save = dir / "twice.json";
  GameLoopOptions options;
  options.headless = true;
  options.frames = 2;
  options.level = "frontyard_1";
  options.autoPlaySeconds = 240.0;
  options.verbose = false;
  const GameLoopResult first = playGame(content, save, {}, options);
  check(!first.attempts.empty(), "the first run must report an attempt");
  const Progress afterFirst = loadProgress(save);
  const int clearedFirst = afterFirst.clearedLevels();
  const int starsFirst = afterFirst.totalStars();

  const GameLoopResult second = playGame(content, save, {}, options);
  check(!second.attempts.empty(), "the second run must report an attempt");
  const Progress afterSecond = loadProgress(save);
  check(afterSecond.clearedLevels() == clearedFirst,
        "a second win on the same level must not raise the cleared count, " +
            std::to_string(clearedFirst) + " -> " + std::to_string(afterSecond.clearedLevels()));
  check(afterSecond.totalStars() == starsFirst,
        "a second win on the same level must not raise the star count, " +
            std::to_string(starsFirst) + " -> " + std::to_string(afterSecond.totalStars()));
  check(afterSecond.levels.size() == afterFirst.levels.size(),
        "a second win on the same level must not add a level to the save");
}

/// "继续游戏" must always be able to name a level, and must say so when it cannot.
void testContinueNamingThreeStates(const Catalog& catalog) {
  // 1. The save names a level the catalog ships.
  Progress named;
  named.lastLevel = "beach_23";
  check(continueLevelId(catalog, named) == "beach_23",
        "a save naming a shipped level must continue that level, got " +
            continueLevelId(catalog, named));

  // 2. An older save has no last level: the deepest cleared level is the answer.
  Progress legacy = saveWith(catalog, starterWorld(catalog), 3, 2);
  legacy.lastLevel.clear();
  const auto levels = levelsOfWorld(catalog, starterWorld(catalog));
  check(continueLevelId(catalog, legacy) == levels[2],
        "a save without a last level must continue the deepest cleared level, got " +
            continueLevelId(catalog, legacy));

  // 3. A save naming a level this content does not ship, with nothing cleared: no answer, and the
  //    menu has to fall back to the map instead of opening a level the game cannot load.
  Progress empty;
  empty.lastLevel = "not_a_level";
  check(continueLevelId(catalog, empty).empty(),
        "a save with nothing to continue must answer with no level, got " +
            continueLevelId(catalog, empty));
}

/// A save that cannot be read is replaced by an empty one: a corrupt file must not stop the game.
/// The three shapes are told apart, because the receipt is the only thing the player sees.
void testCorruptSaveFallsBackToTheMap(const fs::path& content, const fs::path& dir) {
  const fs::path emptySave = dir / "empty.json";
  writeText(emptySave, "");
  const fs::path brokenSave = dir / "broken.json";
  writeText(brokenSave, "{\"levels\": oops");
  const fs::path newerSave = dir / "newer.json";
  writeText(newerSave, "{\"version\": 99, \"coins\": 5}");

  for (const fs::path& save : {emptySave, brokenSave, newerSave}) {
    GameLoopOptions options;
    options.headless = true;
    options.frames = 1;
    options.verbose = false;
    const GameLoopResult result = playGame(content, save, {}, options);
    check(result.progressUnreadable,
          "an unreadable save must be reported instead of silently ignored: " + save.filename().string());
    check(!result.screens.empty() && result.screens.front() == "menu",
          "an unreadable save must still open the menu, got " + join(result.screens));
    check(!result.progressNote.empty(), "an unreadable save must say why it was ignored");
  }
}

/// The walk itself: one process, four screens, menu first.
void testHeadlessWalkVisitsEveryScreen(const Catalog& catalog, const fs::path& content,
                                       const fs::path& dir) {
  const fs::path save = dir / "walk.json";
  GameLoopOptions options;
  options.headless = true;
  options.frames = 4;
  options.verbose = false;
  const GameLoopResult result = playGame(content, save, {}, options);
  check(result.screens.size() == 4, "four screens were requested, got " + join(result.screens));
  check(result.levels == static_cast<int>(catalog.levels.size()),
        "the receipt's level count must be the content's level count, " +
            std::to_string(result.levels) + " and " + std::to_string(catalog.levels.size()));
  check(result.screens[0] == "menu", "the walk must start at the menu, got " + join(result.screens));
  check(result.screens[1] == "worldmap", "the second screen must be the world map, got " +
                                             join(result.screens));
  check(result.screens[2] == "levelselect",
        "the third screen must be the level list, got " + join(result.screens));
  check(result.screens[3] == "battle", "the fourth screen must be the battle, got " +
                                           join(result.screens));
  check(!result.attempts.empty(), "the walk must reach a battle");
  check(result.attempts.front().level == levelsOfWorld(catalog, starterWorld(catalog)).front(),
        "an empty save must battle the starter world's first level, got " +
            result.attempts.front().level);
}

/// A named level skips the map: "continue" goes straight into the battle it names.
void testNamedLevelSkipsTheMap(const fs::path& content, const fs::path& dir) {
  const fs::path save = dir / "named.json";
  GameLoopOptions options;
  options.headless = true;
  options.frames = 4;
  options.level = "frontyard_1";
  options.abandonBattle = true;
  options.verbose = false;
  const GameLoopResult result = playGame(content, save, {}, options);
  check(!contains(result.screens, "worldmap"),
        "a named level must not detour through the map, got " + join(result.screens));
  check(contains(result.screens, "battle"), "a named level must reach the battle, got " +
                                                join(result.screens));
}

/// A launched binary has to find its own content; a directory that is not content has to be refused.
void testContentRootIsLocatable(const fs::path& content, const fs::path& dir) {
  const fs::path found = locateContentRoot(content);
  check(fs::exists(found / "stars.json"), "the located content root must hold stars.json, got " +
                                              found.string());
  check(fs::is_directory(found / "levels"), "the located content root must hold levels/, got " +
                                                found.string());

  const fs::path nowhere = dir / "nowhere";
  std::error_code error;
  fs::create_directories(nowhere, error);
  bool refused = false;
  try {
    (void)locateContentRoot(nowhere);
  } catch (const std::exception&) {
    refused = true;
  }
  check(refused, "a directory without stars.json and levels/ must be refused, not accepted");
}

}  // namespace

int main(int argc, char** argv) {
  try {
    check(argc >= 3, "usage: game_loop_test <content> <temp>");
    const fs::path content(argv[1]);
    const fs::path temp(argv[2]);
    const Catalog catalog = loadCatalog(content);
    const fs::path dir = freshDir(temp, u8"game_loop");

    testAutoPlayIsDeterministic(catalog);
    testHeadlessBattleLandsInTheSave(content, dir);
    testLossIsRecordedToo(dir);
    testAbandonedRunWritesNothing(catalog, content, dir);
    testSecondWinDoesNotDoubleCount(content, dir);
    testContinueNamingThreeStates(catalog);
    testCorruptSaveFallsBackToTheMap(content, dir);
    testHeadlessWalkVisitsEveryScreen(catalog, content, dir);
    testNamedLevelSkipsTheMap(content, dir);
    testContentRootIsLocatable(content, dir);

    std::cout << "game loop tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "game loop test failed: " << error.what() << "\n";
    return 1;
  }
}
