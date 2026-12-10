// Progress model tests: star tables from the content pack, star evaluation
// against a finished battle, and the save file round trip.
//
// Skeleton of every other native test: `check()` throws on the first failure so
// the CTest log names the exact assertion instead of a bare exit code.
#include <algorithm>
#include <filesystem>
#include <memory>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <thread>
#endif

#include "battle_setup.hpp"
#include "catalog.hpp"
#include "engine/replay.hpp"
#include "engine/world.hpp"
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

fs::path freshDir(const fs::path& root, const char8_t* name) {
  const auto dir = root / fs::path(name);
  std::error_code error;
  fs::remove_all(dir, error);
  fs::create_directories(dir, error);
  return dir;
}

/// Five peashooters defeat the wave zombie and the fish spawn on beach_23.
/// `World` is neither copyable nor movable, so the helper hands out ownership.
std::unique_ptr<engine::World> wonBeach23(const Catalog& catalog, const fs::path& scripts) {
  const auto found = catalog.levels.find("beach_23");
  check(found != catalog.levels.end(), "beach_23 must exist");
  auto world = std::make_unique<engine::World>(catalog, found->second, 1, playerBattleOptions(Progress{}));
  const auto script = engine::loadScript(scripts / "beach_23_win.json");
  engine::runScript(*world, script, 120.0);
  check(world->status() == "won", "the reference script must win beach_23, got " + world->status());
  return world;
}

void testStarTable(const fs::path& content) {
  const auto table = loadStarTable(content / "stars.json");
  check(table.levels.size() == 1809, "star table must cover 1809 levels");
  check(table.goals == 5427, "star table must hold 5427 goals, got " + std::to_string(table.goals));
  check(table.unknownKinds == 0, "no goal kind may be unknown");
  check(table.byKind.at("beat") == 1808, "beat goals must be 1808");
  check(table.byKind.at("mowers") == 1747, "lane mower goals must be 1747");
  check(table.byKind.at("kill") == 1667, "lane kill goals must be 1667");
  check(table.byKind.at("sun_used") == 31, "sun_used goals must be 31");
  check(table.byKind.at("sun_produced") == 59, "sun_produced goals must be 59");
  check(table.byKind.at("plants_lost") == 36, "plants_lost goals must be 36");
  check(table.byKind.at("time") == 5, "time goals must be 5");
  check(table.byKind.at("mode_reserve") == 73, "independent boards must have 73 reserve goals");
  check(table.byKind.at("mode_frost") == 1, "the cold board must have one frost goal");

  const auto* beach = table.find("beach_23");
  check(beach != nullptr && beach->size() == 3, "beach_23 must ship three goals");
  check((*beach)[0].kind == StarKind::beat, "first beach_23 goal must be beat");
  check((*beach)[1].kind == StarKind::mowers && (*beach)[1].value == 5.0,
        "the shipped mower goal asks for five survivors");
  check((*beach)[2].kind == StarKind::kill && (*beach)[2].count == 2 && (*beach)[2].value == 2.0,
        "third beach_23 goal must count both the wave zombie and the fish spawn");
  check((*beach)[2].text == "击杀 2 只僵尸", "the goal text must name the same number as the rule");
}

void testStarEvaluation(const Catalog& catalog, const fs::path& content, const fs::path& scripts) {
  const auto table = loadStarTable(content / "stars.json");
  const auto* goals = table.find("beach_23");
  check(goals != nullptr, "beach_23 goals must exist");
  const auto world = wonBeach23(catalog, scripts);

  const auto outcome = evaluateStars(*goals, *world);
  check(outcome.passed.size() == 3, "every goal must be evaluated");
  check(outcome.passed[0], "beat must pass after a win");
  check(outcome.passed[1],
        "no mower was used, so the mower goal must pass (mowersLeft " +
            std::to_string(world->mowersLeft()) + " of " + std::to_string(world->rows()) +
            ", mowerKills " + std::to_string(world->mowerKills()) + ")");
  check(outcome.passed[2], "the script defeats both zombies, so the kill goal must pass");
  check(outcome.stars == 3, "a clean win on beach_23 must award three stars");

  // A goal the engine cannot measure is reported as failed, never as passed.
  std::vector<StarGoal> unmeasured;
  StarGoal sunGoal;
  sunGoal.kind = StarKind::sun_used;
  sunGoal.typeText = "sun_used";
  sunGoal.value = 50.0;
  unmeasured.push_back(sunGoal);
  check(!starKindIsMeasured(StarKind::sun_used), "sun_used must be marked unmeasured");
  check(!evaluateStars(unmeasured, *world).passed[0], "an unmeasured goal must not pass");

  auto fewerKills = outcomeOf(*world);
  --fewerKills.zombiesKilled;
  const auto shortOfGoal = evaluateStars(*goals, fewerKills);
  check(shortOfGoal.stars == 2 && !shortOfGoal.passed[2],
        "victory with one kill must leave the two-kill goal unearned");
}

void testProgressRoundTrip(const fs::path& temp) {
  const auto dir = freshDir(temp, u8"progress 测试");
  const auto path = dir / fs::path(u8"存档") / "progress.json";
  Progress progress;
  progress.keys = 3;
  progress.coins = 1250;
  LevelRecord record;
  record.cleared = true;
  record.stars = 2;
  record.attempts = 4;
  record.bestTick = 1538;
  record.goals = {true, true, false};
  progress.levels["beach_23"] = record;
  progress.lastLevel = "beach_23";

  saveProgress(path, progress, 1700000000);
  check(fs::exists(path), "save must create the file and its directories");
  check(!fs::exists(path.string() + ".tmp0"), "the staging file must be gone after a save");

  const auto loaded = loadProgress(path);
  check(loaded.keys == 3 && loaded.coins == 1250, "scalars must survive the round trip");
  check(loaded.updated == 1700000000, "save must stamp the clock passed in");
  const auto* back = loaded.find("beach_23");
  check(back != nullptr, "the level record must survive the round trip");
  check(*back == record, "the level record must come back unchanged");
  check(loaded.totalStars() == 2 && loaded.clearedLevels() == 1, "aggregates must match");
  check(loaded.lastLevel == "beach_23", "the continue pointer must survive the round trip");

  // A save written by an older client has no seeds key. lastLevel must still parse:
  // saveProgress always writes seeds, so only a hand-written (or legacy) file catches this.
  const auto legacy = dir / "legacy.json";
  {
    std::ofstream out(legacy, std::ios::binary);
    out << R"({"version":1,"updated":1,"keys":0,"coins":0,"lastLevel":"beach_7","levels":{}})";
  }
  check(loadProgress(legacy).lastLevel == "beach_7",
        "a save without a seeds key must still carry lastLevel");

  // A missing file is a fresh start, not an error.
  const auto missing = loadProgress(dir / "nowhere.json");
  check(missing.levels.empty() && missing.keys == 0, "a missing save must load as a fresh start");

  // Corrupted JSON must surface as an error instead of being replaced.
  const auto broken = dir / "broken.json";
  std::ofstream(broken) << "{ not json";
  bool threw = false;
  std::string message;
  try {
    (void)loadProgress(broken);
  } catch (const std::exception& error) {
    threw = true;
    message = error.what();
  }
  check(threw, "a corrupted save must not load silently");
  check(message.find("progress") != std::string::npos && message.find("not json") != std::string::npos,
        "the error must say what failed: " + message);
}

void testRecordAttempt(const Catalog& catalog, const fs::path& content, const fs::path& scripts) {
  const auto table = loadStarTable(content / "stars.json");
  const auto* goals = table.find("beach_23");
  check(goals != nullptr, "beach_23 goals must exist");
  const auto world = wonBeach23(catalog, scripts);

  Progress progress;
  progress = recordAttempt(progress, "beach_23", *goals, *world);
  auto* record = progress.levels.find("beach_23") != progress.levels.end()
                     ? &progress.levels.at("beach_23")
                     : nullptr;
  check(record != nullptr, "an attempt must create the level record");
  check(record->cleared && record->stars == 3 && record->attempts == 1, "first clean win must earn three stars");
  check(record->bestTick == world->tick(), "best tick must record the win tick");
}

void testLaneKillGoals(const fs::path& content) {
  const auto table = loadStarTable(content / "stars.json");
  const auto checkTarget = [&table](const std::string& id, int target) {
    const auto* goals = table.find(id);
    check(goals != nullptr, id + " must have a star row");
    const auto kill = std::find_if(goals->begin(), goals->end(), [](const StarGoal& goal) {
      return goal.kind == StarKind::kill;
    });
    check(kill != goals->end() && kill->count == target, id + " must ask for " + std::to_string(target) + " kills");
  };
  checkTarget("frontyard_14", 6);  // Six regular wave zombies.
  checkTarget("modern_34", 8);    // The portals reroute these eight zombies.
  checkTarget("beach_2", 10);     // Five regular wave zombies plus eight tide arrivals support ten kills.
  checkTarget("carnival_66", 10); // The zombies arrive in vases here.
}

/// S6.0: the world-map adapter. `outcomeOf` reads public getters only, `recordBattle` folds
/// the outcome into a save, and `progressReport` is the JSON the CLI prints.
void testBattleOutcomeAdapter(const Catalog& catalog, const fs::path& content,
                              const fs::path& scripts, const fs::path& temp) {
  const auto table = loadStarTable(content / "stars.json");
  const auto world = wonBeach23(catalog, scripts);

  const auto outcome = outcomeOf(*world);
  check(outcome.won, "a won world must report won=true");
  check(outcome.tick == world->tick(), "the outcome must carry the world tick");
  check(outcome.sun == world->sun(), "the outcome must carry the sun bank");
  check(outcome.sunSpent == static_cast<int>(world->sunSpent()), "sunSpent must come from the world");
  check(outcome.mowersLeft == world->mowersLeft(), "mowersLeft must come from the world");
  check(outcome.zombiesKilled == world->killedZombies(), "zombiesKilled must come from the world");
  check(outcome.plantsLost == world->plantsLost(), "plantsLost must come from the world");
  // Every charge is counted, not just the last one: five peashooters at 75 sun each.
  check(outcome.sunSpent == 375, "five peashooters must have cost 375 sun, got " +
                                     std::to_string(outcome.sunSpent));
  check(outcome.sun == 175, "beach_23 starts at 550 sun and spends 375, got " + std::to_string(outcome.sun));
  // The board now matches production (six rows), so the script keeps six charges.
  check(outcome.mowersLeft == world->rows(), "beach_23 must hold one mower per row, got " +
                                                std::to_string(outcome.mowersLeft));
  check(outcome.plantsLost == 0, "the reference script must not lose a plant");
  // One wave zombie plus the arrival from the fish spawner.
  check(outcome.zombiesKilled == 2, "the level spawns two zombies, got " +
                                       std::to_string(outcome.zombiesKilled));

  // The save lives under a non-ASCII directory, the shape a Chinese install would use.
  const auto dir = freshDir(temp, u8"S6 进度");
  const auto path = dir / fs::path(u8"存档") / "progress.json";
  Progress legacy;
  auto& earlier = legacy.levels["beach_23"];
  earlier.cleared = true;
  earlier.stars = 2;
  earlier.attempts = 1;
  earlier.bestTick = outcome.tick - 1;
  earlier.goals = {true, true, false};
  saveProgress(path, legacy, 1700000000);
  auto progress = loadProgress(path);
  check(progressReport(progress, table).at("totalStars") == 2,
        "loading the older save must retain its two earned stars");

  recordBattle(progress, "beach_23", outcome, table);

  const auto* record = progress.find("beach_23");
  check(record != nullptr, "recordBattle must retain the older level record");
  check(record->cleared, "a win must mark the level cleared");
  check(record->stars == 3, "the reference replay earns three stars, got " + std::to_string(record->stars));
  check(record->attempts == 2, "the replay must add one attempt to the older record");
  check(record->bestTick == earlier.bestTick, "the replay must keep the faster historical win");
  check(record->goals.size() == 3, "the record must keep one flag per goal");
  check(record->goals[0] && record->goals[1], "beat and mowers must pass");
  check(record->goals[2], "the two-kill goal must pass");

  const auto report = progressReport(progress, table);
  check(report.at("totalStars") == 3, "the report must total three stars");
  check(report.at("cleared") == 1, "the report must clear one level");
  const auto& row = report.at("levels").at("beach_23");
  check(row.at("target") == 3, "beach_23 ships three goals");
  check(row.at("stars") == 3, "the level row must say three stars");

  // Write and read back through the real save path, including its parent directories.
  saveProgress(path, progress, 1700000000);
  const auto loaded = loadProgress(path);
  const auto* back = loaded.find("beach_23");
  check(back != nullptr, "the save must load back from the non-ASCII path");
  check(*back == *record, "the record must survive the round trip");
  check(progressReport(loaded, table) == report, "the report must be stable across a reload");
}

/// The same level played again. A loss is an attempt — but it must not cost stars, must not
/// un-clear the level and must not become the "best" run; only a win can move `bestTick`,
/// and then only downwards.
void testRecordBattleKeepsTheBestRun(const Catalog& catalog, const fs::path& content,
                                     const fs::path& scripts) {
  const auto table = loadStarTable(content / "stars.json");
  const auto world = wonBeach23(catalog, scripts);
  const auto win = outcomeOf(*world);

  Progress progress;
  recordBattle(progress, "beach_23", win, table);
  const auto* first = progress.find("beach_23");
  check(first != nullptr && first->stars == 3 && first->attempts == 1, "the first win must set the record");

  BattleOutcome loss;
  loss.won = false;
  loss.tick = win.tick - 500;  // deliberately "faster": a loss is still not a best run
  loss.sun = 0;
  loss.sunSpent = 100;
  loss.mowersLeft = 4;
  loss.zombiesKilled = 0;
  loss.plantsLost = 1;
  recordBattle(progress, "beach_23", loss, table);

  const auto* afterLoss = progress.find("beach_23");
  check(afterLoss != nullptr, "the record must survive a loss");
  check(afterLoss->cleared, "a loss must not un-clear the level");
  check(afterLoss->stars == 3, "a loss must not cost stars, got " + std::to_string(afterLoss->stars));
  check(afterLoss->attempts == 2, "a loss is still an attempt, got " + std::to_string(afterLoss->attempts));
  check(afterLoss->bestTick == win.tick, "a loss must never become the best tick, got " +
                                             std::to_string(afterLoss->bestTick));

  BattleOutcome faster = win;
  faster.tick = win.tick - 300;
  recordBattle(progress, "beach_23", faster, table);
  const auto* afterFast = progress.find("beach_23");
  check(afterFast != nullptr, "the record must exist after the faster win");
  check(afterFast->bestTick == faster.tick, "a faster win must lower bestTick to " +
                                                std::to_string(faster.tick));
  check(afterFast->attempts == 3, "attempts must count every play, got " +
                                      std::to_string(afterFast->attempts));
  check(afterFast->stars == 3, "a faster win must not change the stars");

  // A level the star table does not know still records the attempt instead of vanishing.
  BattleOutcome unknown;
  unknown.won = true;
  unknown.tick = 42;
  recordBattle(progress, "not_a_level", unknown, table);
  const auto* odd = progress.find("not_a_level");
  check(odd != nullptr && odd->attempts == 1, "an unknown level must still record its attempt");
  check(odd->stars == 0 && odd->goals.empty(), "an unknown level has no goals to pass");
  const auto report = progressReport(progress, table);
  check(report.at("levels").at("not_a_level").at("target") == 0, "an unknown level has target 0");
}

void testOpeningWorldKey(const fs::path& content, const fs::path& temp) {
  const auto stars = loadStarTable(content / "stars.json");
  Progress progress;
  BattleOutcome outcome;
  outcome.tick = 300;
  recordBattle(progress, "frontyard_1", outcome, stars);
  check(progress.keys == 0, "losing the opening battle cannot unlock Egypt");
  outcome.won = true;
  recordBattle(progress, "frontyard_1", outcome, stars);
  check(progress.keys == 1, "winning the opening battle must fund entry to Egypt");
  recordBattle(progress, "frontyard_1", outcome, stars);
  check(progress.keys == 1, "replaying the opening battle must not award another entry key");
  const auto path = freshDir(temp, u8"opening-key") / "progress.json";
  saveProgress(path, progress, 1700000000);
  check(loadProgress(path).keys == 1, "the entry key must survive a reload");

  const auto prior = R"({"version":1,"keys":0,"levels":{"frontyard_1":{"cleared":true}}})";
  check(parseProgress(Json::parse(prior), "opening key legacy save").keys == 1,
        "players who already cleared the opening battle must receive the same entry key");
  auto wealthy = Json::parse(prior);
  wealthy["keys"] = 3;
  check(parseProgress(wealthy, "opening key existing balance").keys == 3,
        "a legacy balance must keep all previously earned keys");
}

/// A damaged save must survive a failed load byte for byte: `loadProgress` throws instead of
/// quietly starting a new game, and it never rewrites the file it could not parse.
void testDamagedSaveIsLeftAlone(const fs::path& temp) {
  const auto dir = freshDir(temp, u8"损坏 存档");
  const auto path = dir / fs::path(u8"进度") / "progress.json";
  Progress progress;
  progress.keys = 2;
  progress.levels["beach_23"].stars = 2;
  progress.levels["beach_23"].cleared = true;
  saveProgress(path, progress, 1700000001);
  check(loadProgress(path).find("beach_23") != nullptr, "the intact save must load first");

  // JSON-looking but truncated: parses far enough to be plausible, then fails.
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    check(static_cast<bool>(out), "cannot rewrite the save for the damage test");
    out << R"({"version":1,"levels":{"beach_23":{"stars":)";
  }
  const auto before = readText(path);
  bool threw = false;
  std::string message;
  try {
    (void)loadProgress(path);
  } catch (const std::exception& error) {
    threw = true;
    message = error.what();
  }
  check(threw, "a truncated save must not load silently");
  check(message.find("progress") != std::string::npos, "the error must name the save: " + message);
  check(readText(path) == before, "a failed load must leave the damaged file untouched");
}

#ifdef _WIN32
void testSaveWaitsForReader(const fs::path& temp) {
  const auto path = freshDir(temp, u8"progress-reader") / "progress.json";
  Progress progress;
  progress.coins = 10;
  saveProgress(path, progress, 1700000000);
  const auto handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  check(handle != INVALID_HANDLE_VALUE, "the test reader must open the existing save");
  std::jthread reader([handle] {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CloseHandle(handle);
  });
  progress.coins += 20;
  saveProgress(path, progress, 1700000001);
  check(loadProgress(path).coins == 30, "the save must update after the reader releases it");
}
#endif

void testGardenCareRoundTrip(const fs::path& temp) {
  const std::string day = "2026-12-01";
  constexpr std::int64_t plantedAt = 1000;
  Progress progress;
  progress.coins = 35;
  progress.unlockedPlants = {"peashooter"};
  check(plantGardenPot(progress, 0, "peashooter", plantedAt, day), "plant the first garden pot");
  check(plantGardenPot(progress, 1, "peashooter", plantedAt, day), "plant a second pot");
  check(tendGardenPot(progress, 0, GardenCare::water, plantedAt, day), "water a growing pot");
  check(!tendGardenPot(progress, 0, GardenCare::water, plantedAt, day), "water is limited per pot");
  check(tendGardenPot(progress, 0, GardenCare::fertilizer, plantedAt, day) && progress.coins == 20,
        "fertilizer deducts its price");
  check(tendGardenPot(progress, 0, GardenCare::bee, plantedAt, day), "bee pollinates a growing pot");
  check(!tendGardenPot(progress, 1, GardenCare::bee, plantedAt, day), "bee can only tend one pot per day");
  check(!harvestGardenPot(progress, 0, 1899), "a pot is unavailable before it ripens");
  const auto file = temp / "garden-care.json";
  saveProgress(file, progress, 1500);
  auto loaded = loadProgress(file);
  const auto& pot = loaded.garden.at(0);
  check(pot.watered && pot.fertilized && pot.pollinated && pot.readyAt == 1900,
        "care reduces growth time and survives a save");
  check(harvestGardenPot(loaded, 0, 1900) && loaded.coins == 70 &&
            loaded.gardenBoosts.at("peashooter") == 1 && !loaded.garden.contains(0),
        "harvest deposits both rewards and empties its pot");
  check(!harvestGardenPot(loaded, 0, 1900), "a harvested pot cannot pay twice");
  saveProgress(file, loaded, 1900);
  check(loadProgress(file).gardenBoosts.at("peashooter") == 1, "battle boosts survive a save");
}

}  // namespace


int wmain(int argc, wchar_t** argv) {
  try {
    check(argc >= 4, "usage: progress_test <content> <temp> <scripts>");
    const fs::path content(argv[1]);
    const fs::path temp(argv[2]);
    const fs::path scripts(argv[3]);
    // Production opens every battle through `--run-level`, which fills in
    // native/generated/board_sizes.json so the 6-row beach/modern boards exist.
    // Without it the reference scripts run on a default 5x9 lawn, and a spawner
    // zombie that production has a row for ends up somewhere the script never
    // defends. Ask the same table here, or the fixture measures a board the game
    // never plays.
    CatalogOptions options;
    const fs::path generated = pvz::engine::generatedDir();
    if (!generated.empty() && fs::is_regular_file(generated / "board_sizes.json")) {
        options.boardSizes = generated / "board_sizes.json";
    }
    const auto catalog = loadCatalog(content, options);

    testStarTable(content);
    testStarEvaluation(catalog, content, scripts);
    testProgressRoundTrip(temp);
    testRecordAttempt(catalog, content, scripts);
    testLaneKillGoals(content);
    // S6.0: World -> BattleOutcome -> save -> report, plus the damaged-save guarantee.
    testBattleOutcomeAdapter(catalog, content, scripts, temp);
    testRecordBattleKeepsTheBestRun(catalog, content, scripts);
    testOpeningWorldKey(content, temp);
    testDamagedSaveIsLeftAlone(temp);
    testGardenCareRoundTrip(temp);
#ifdef _WIN32
    testSaveWaitsForReader(temp);
#endif

    std::cout << "progress tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "progress test failed: " << error.what() << "\n";
    return 1;
  }
}
