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
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "catalog.hpp"
#include "bloom_circuit.hpp"
#include "flow.hpp"
#include "game_loop.hpp"
#include "playtest.hpp"
#include "progress.hpp"
#include "engine/world.hpp"
#include "offline_trials.hpp"
#include "battle_setup.hpp"
#include "standalone_arcade.hpp"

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
  check(result.usesRulesPack, "campaign play must load the same rules pack shipped with the game");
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

  options.frames = 1;
  options.level = "unshipped_test_level";
  bool rejected = false;
  try {
    (void)playGame(content, save, {}, options);
  } catch (const std::runtime_error& error) {
    rejected = std::string(error.what()).find(options.level) != std::string::npos;
  }
  check(rejected, "a requested level must resolve even when the caller only budgets one screen");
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

void testBattleLoadout(const Catalog& catalog) {
    LevelDefinition level = catalog.levels.at("frontyard_2");
    level.seedBank = 2;
    auto picks = battleLoadout(catalog, level, {"peashooter", "peashooter", "sunflower"},
                               {"wallnut", "unknown_owned_id"});
    check(picks.selected == std::vector<std::string>{"peashooter", "sunflower"}, "preselect the starting deck");
    check(picks.offered.size() == 3, "exclude unknown offers and duplicates");
    picks.toggle("wallnut");
    check(picks.selected.size() == 2 && picks.selected[1] == "sunflower", "reject a pick when full");
    picks.toggle("sunflower");
    picks.toggle("wallnut");
    level.deck = picks.selected;
    engine::World world(catalog, level);
    const auto initial = world.sun();
    check(world.plant("peashooter", 2, 1).empty() && initial - world.sun() == 75,
          "the engine charges 75 for the selected card");
    check(world.plant("sunflower", 2, 0) == "not-in-deck", "deselected card is unavailable in the engine");
}

void testPlantUpgrades(const Catalog& catalog) {
    Progress profile;
    profile.seedPackets = {{"peashooter", 30}, {"wallnut", 50}, {"missing_plant", 50}};
    profile.coins = 300;
    const auto quote = plantUpgrade(catalog, profile, "peashooter");
    check(quote.ready && quote.level == 1 && quote.cap == 3 && quote.packets == 10 &&
              quote.coins == 100, "an owned starter has a payable upgrade");
    check(!upgradePlant(catalog, profile, "wallnut"), "packets alone do not grant ownership");
    profile.unlockedPlants.push_back("missing_plant");
    check(!upgradePlant(catalog, profile, "missing_plant"), "unknown plant ids cannot take payment");
    check(upgradePlant(catalog, profile, "peashooter"), "purchase the second level");
    check(profile.seedPackets.at("peashooter") == 20 && profile.coins == 200,
          "purchase deducts the quoted packets and coins exactly once");
    profile = parseProgress(progressToJson(profile), "growth profile");
    const auto& level = catalog.levels.at("frontyard_1");
    engine::World world(catalog, level, 1, playerBattleOptions(profile));
    check(world.plantLevel("peashooter") == 2 && world.levelDamage("peashooter", 25) == 35,
          "saved upgrade changes the damage used by the regular battle");
    const auto startingSun = world.sun();
    check(world.plant("peashooter", 0, 1).empty() && world.sun() == startingSun - 75,
          "the regular world charges the authored price");
    check(world.spawnZombieAt("basic", 0, world.centerOf(8)), "create a target for the upgraded plant");
    const auto firedDamage = [](const engine::World& battle) {
        for (const auto& event : battle.events()) {
            if (event.at("type") == "shot_fired") return event.at("details").at("damage").get<double>();
        }
        return 0.0;
    };
    world.advance(2.0);
    check(firedDamage(world) == 35,
          "the regular registry firing path uses upgraded damage");
    Progress baselineProfile;
    Progress discounted;
    discounted.plantLevels["sunflower"] = 2;
    const auto baseline = autoPlayLevel(catalog, level.id, 0.0, 1, nullptr, &baselineProfile);
    const auto upgraded = autoPlayLevel(catalog, level.id, 0.0, 1, nullptr, &discounted);
    check(baseline.sunSpent - upgraded.sunSpent == 10,
          "the save-backed game loop uses the sunflower discount");
    --profile.coins;
    check(!upgradePlant(catalog, profile, "peashooter") && profile.coins == 199 &&
              profile.seedPackets.at("peashooter") == 20 && profile.plantLevels.at("peashooter") == 2,
          "insufficient coins leave the level and balances intact");
    ++profile.coins;
    check(upgradePlant(catalog, profile, "peashooter") &&
              !profile.seedPackets.contains("peashooter"), "the third level consumes the remaining packets");
    check(lifetimeSeedPackets(profile) == 130, "legacy packet holdings still count after upgrade spending");
    check(!upgradePlant(catalog, profile, "peashooter") && profile.plantLevels.at("peashooter") == 3,
          "the table caps repeat purchases");
    engine::World maxed(catalog, level, 1, playerBattleOptions(profile));
    check(maxed.plantSunCost("peashooter") == 75 && maxed.plantPacketCooldown("peashooter") == 5 &&
              maxed.plant("peashooter", 0, 1).empty() && maxed.plantAt(0, 1)->maxHp == 500,
          "the archived price and cooldown persist through rank 3, alongside 500 health");
    check(maxed.spawnZombieAt("basic", 0, maxed.centerOf(8)), "create a target at rank 3");
    maxed.advance(2.0);
    check(firedDamage(maxed) == 40,
          "the regular registry fires 40 damage at the highest rank");
}

void testPlantFoodPickups(const Catalog& catalog) {
    auto level = catalog.levels.at("frontyard_1");
    level.id = "frontyard_food_fallback_fixture";
    level.waves = {{600.0, false, {{"basic", 2, {}}}}};
    Progress profile;
    profile.plantfoodSlots = 1;
    engine::World world(catalog, level, 1, playerBattleOptions(profile));
    check(world.plantFoodCapacity() == 4 && world.plantFoodCharges() == 0,
          "plant food inventory respects bought storage");
    check(world.plant("peashooter", 2, 2).empty(), "plant a target for the food");
    const auto target = world.plantAt(2, 2)->id;
    check(!world.usePlantFood(target), "empty inventory cannot feed a plant");
    for (int defeat = 0; defeat < 6; ++defeat) {
        check(world.spawnZombieAt("basic", 2, world.centerOf(6)), "spawn a pickup source");
        world.damageZombie(world.zombies().back().id, 100000.0, true);
    }
    check(world.plantFoodPickups().size() == 1 && world.plantFoodCharges() == 0,
          "credited defeats leave a pickup on the board");
    const auto token = world.plantFoodPickups().front().id;
    check(world.collectPlantFood(token) && !world.collectPlantFood(token) &&
              world.plantFoodCharges() == 1, "a pickup fills the meter exactly once");
    check(!world.usePlantFood(0) && world.plantFoodCharges() == 1,
          "an invalid target does not spend food");
    check(world.usePlantFood(target) && world.plantFoodStates().size() == 1 &&
              world.plantFoodCharges() == 0, "a valid target receives the actual buff");
}

void testBattleItemTargets(const Catalog& catalog) {
    auto level = catalog.levels.at("frontyard_1");
    level.waves = {{600.0, false, {{"basic", 2, {}}}}};
    engine::World world(catalog, level);
    check(world.spawnZombieAt("basic", 2, world.centerOf(4)), "spawn an item target");
    const auto target = world.zombies().back().id;
    const auto start = world.zombieById(target)->x;
    check(!world.canUseBattleItem("gust_charge", 0), "missing targets cannot use items");
    check(world.useBattleItem("ice_charge", target), "ice charges accept living targets");
    world.advance(1.0);
    check(world.zombieById(target)->x == start, "ice arrests the target's movement");
    check(world.useBattleItem("gust_charge", target) && world.zombieById(target)->x == start + 2.0,
          "gust moves the target two cells");
    check(world.useBattleItem("shock_charge", target) && world.killedZombies() == 1,
          "shock applies its damage through the engine");
    check(!world.canUseBattleItem("ice_charge", target), "dead targets cannot consume another charge");
}

void testPaidFusion(const Catalog& catalog) {
    auto level = catalog.levels.at("frontyard_1");
    level.deck = {"peashooter", "iceburg"};
    level.sun = catalog.plants.at("peashooter").cost + catalog.plants.at("iceburg").cost;
    engine::World world(catalog, level);
    check(world.plant("peashooter", 2, 2).empty() && world.plant("iceburg", 2, 3).empty(),
          "place a compatible pair");
    const auto first = world.plantAt(2, 2)->id, second = world.plantAt(2, 3)->id;
    check(!world.tryFuse(first, second, true) && world.plantAt(2, 2)->id == first &&
              world.plantAt(2, 3)->id == second && world.sun() == 0,
          "insufficient sun preserves both fusion ingredients");
    level.sun += catalog.plants.at("fused_snowpea").cost;
    engine::World funded(catalog, level);
    check(funded.plant("peashooter", 2, 2).empty() && funded.plant("iceburg", 2, 3).empty() &&
              funded.tryFuse(funded.plantAt(2, 2)->id, funded.plantAt(2, 3)->id, true) &&
              funded.plantAt(2, 2)->type == "fused_snowpea" && funded.plantAt(2, 3) == nullptr && funded.sun() == 0,
          "funded fusion creates the result at the first cell and spends its price");
}

void testGardenBoostFirstPlant(const Catalog& catalog) {
    auto level = catalog.levels.at("frontyard_1");
    level.sun = 800;
    level.waves = {{600.0, false, {{"basic", 2, {}}}}};
    Progress profile;
    profile.gardenBoosts["peashooter"] = 2;
    profile = parseProgress(progressToJson(profile), "harvested boost profile");
    check(playerBattleOptions(profile).gardenBoosts.empty(), "simulated auto-play leaves garden boosts available");
    engine::World world(catalog, level, 1, playerBattleOptions(profile, true));
    check(world.gardenBoostReady("peashooter") && world.gardenBoostsUsed().empty(), "garden buff is ready");
    check(!world.plant("peashooter", -1, 0).empty() && world.gardenBoostReady("peashooter"),
          "an invalid placement leaves the garden buff ready");
    check(world.plant("peashooter", 2, 1).empty() && world.plantAt(2, 1)->plantFoodTicks > 0 &&
              world.gardenBoostsUsed().contains("peashooter") && !world.gardenBoostReady("peashooter"),
          "the first valid placement receives a free automatic feed");
    check(world.spawnZombieAt("basic", 2, world.centerOf(8)), "create a target for the fed plant");
    world.advance(1.0);
    check(!world.shots().empty() && world.shots().front().damage == 50,
          "the fed plant shoots sooner and deals double damage in the normal registry path");
    world.advance(5.0);
    check(world.plant("peashooter", 2, 2).empty() && world.plantAt(2, 2)->plantFoodTicks == 0,
          "a later plant of the same type cannot spend the boost again");
}

void testCombatMilestones(const Catalog& catalog) {
    Catalog fixture = catalog;
    for (const auto* id : {"treasureyeti", "eighties_gargantuar"}) {
        auto actor = catalog.zombies.at("basic");
        actor.id = id;
        fixture.zombies.insert_or_assign(id, std::move(actor));
    }
    auto level = catalog.levels.at("frontyard_1");
    level.waves = {{600.0, false, {{"basic", 2, {}}}}};
    engine::World world(fixture, level, 1);
    check(!outcomeOf(world).milestones.potatoMineDefeat, "no mine defeat before the attack");
    check(world.plant("potatomine", 2, 2).empty(), "place the actual mine");
    world.advance(40.0);
    check(world.spawnZombieAt("basic", 2, world.centerOf(2)), "spawn a target on the armed mine");
    world.step();
    check(outcomeOf(world).milestones.potatoMineDefeat, "the mine's own action logs its damage kill");

    check(world.spawnZombie("treasureyeti", 1), "spawn a yeti");
    world.removeZombie(world.zombies().back().id);
    check(!outcomeOf(world).milestones.defeatedYeti, "despawning is not a defeat");
    check(world.spawnZombie("treasureyeti", 1), "spawn a second yeti");
    world.damageZombie(world.zombies().back().id, 100000.0, true);
    check(world.spawnZombie("eighties_gargantuar", 1), "spawn a metal gargantuar");
    world.damageZombie(world.zombies().back().id, 100000.0, true);

    Progress progress;
    recordBattle(progress, level.id, outcomeOf(world), {});
    progress = parseProgress(progressToJson(progress), "combat milestones");
    check(progress.bestBattle.potatoMineDefeat && progress.bestBattle.defeatedYeti &&
              progress.bestBattle.defeatedMetalGargantuar,
          "the three combat facts survive a save round trip");
}

void testOfflineTrials(const Catalog& catalog, const fs::path& content) {
    const std::string day = "2026-11-30";
    Progress progress;
    const auto schedule = offlineSchedule(day);
    std::vector<const OfflineTrial*> playlist;
    for (const auto& trial : kOfflineTrials) playlist.push_back(&trial);
    playlist.insert(playlist.end(), schedule.stages.begin(), schedule.stages.end());
    for (const auto* entry : playlist) {
        const auto& trial = *entry;
        const auto level = makeOfflineTrial(trial, day, content);
        engine::World world(catalog, level, 1);
        if (level.id == "trial_light") {
            check(!world.plant("sunflower", 0, 0).empty(), "collection mode has no cards");
            engine::World idle(catalog, level, 1);
            idle.advance(36);
            check(idle.status() == "lost" && idle.collectedSuns() == 0, "missed timer loses the mini-game");
            for (int tick = 0; tick < 2400 && world.status() == "playing"; ++tick) {
                while (!world.suns().empty()) world.collect(world.suns().front().id);
                world.step();
            }
            check(world.status() == "won" && world.collectedSuns() == 7 && world.zombies().empty(),
                  "collecting seven objects before the timer wins the mini-game");
            check(recordOfflineTrialWin(progress, trial.id, day, outcomeOf(world)), "mini-game win settles");
            continue;
        }
        const bool reserve = trial.mode == OfflineRule::reserve;
        const bool switchback = trial.mode == OfflineRule::switchback;
        check(world.rows() == 3 && world.cols() == (switchback ? 7 : 8), "trial board geometry");
        const int savingsLimit = trial.episode ? 150 : 175;
        check(world.sunCap() == (trial.mode == OfflineRule::savings ? savingsLimit : 0), "trial reserve limit");
        check(!recordOfflineTrialWin(progress, trial.id, day, outcomeOf(world)),
              "an active trial cannot settle");
        std::set<int> plantedRows;
        for (int tick = 0; tick < 11000 && world.status() == "playing"; ++tick) {
            while (!world.suns().empty()) world.collect(world.suns().front().id);
            if (!reserve) (void)world.plant("sunflower", 1, 0);
            for (const int row : {0, 2, 1}) {
                if (world.plant("peashooter", row, 1).empty()) plantedRows.insert(row);
            }
            if (trial.episode && plantedRows.size() == 3) {
                const auto row = level.waves.back().zombies.front().row;
                if (row) (void)world.plant("peashooter", *row, 2);
            }
            world.step();
        }
        check(plantedRows.size() >= 2, level.id + " can deploy shooters on different lanes (deployed in " +
              std::to_string(plantedRows.size()) + " rows, sun=" + std::to_string(world.sun()) +
              ", outcome=" + world.status() + ", kills=" + std::to_string(world.killedZombies()) + ")");
        check(world.status() == "won" && world.killedZombies() >= 4,
              level.id + " can be won with the supplied deck (outcome=" + world.status() +
              ", kills=" + std::to_string(world.killedZombies()) + ")");
        if (reserve) {
            for (const auto& event : world.events())
                check(event.at("type") != "sun_spawned", "fixed-budget trial does not drop sky sun");
        }
        const auto outcome = outcomeOf(world);
        check(recordOfflineTrialWin(progress, trial.id, day, outcome), "win unlocks the trial reward");
        check(!recordOfflineTrialWin(progress, trial.id, day, outcome), "replaying keeps the same daily win");
    }
    check(offlineEpisodeWins(progress, schedule, day) == 3,
          "the three episode stages advance through actual settled engine victories");
}

void testBloomCircuitBoard(const Catalog& catalog) {
  const int frost = bloomFrostGoal("mausoleum_1");
  check(frost == 50 && bloomFrostGoal("frontyard_1") == 0, "only the authored cold objective reaches the puzzle route");
  BloomCircuit riftBoard(7, catalog.levels.at("mausoleum_1").index, frost);
  while (const auto move = riftBoard.hint()) {
    check(riftBoard.play(*move).has_value(), "the cold puzzle still accepts a regular hint");
  }
  check(riftBoard.status() == BloomStatus::won && riftBoard.frostBonusEarned(),
        "the cold puzzle offers a playable route to both energy and its optional frost goal");

  BloomCircuit regularClear(standaloneLevelSeed(6, "mausoleum_1"), catalog.levels.at("mausoleum_1").index, frost);
  check(!regularClear.finish(), "a puzzle cannot finish with an empty energy meter");
  while (regularClear.status() == BloomStatus::playing && !regularClear.canFinish()) {
    const auto move = regularClear.hint();
    check(move && regularClear.play(*move), "the player can still make legal swaps toward energy");
  }
  check(regularClear.frostedCells() < frost && regularClear.finish() &&
        regularClear.status() == BloomStatus::won && !regularClear.frostBonusEarned(),
        "the player can claim a regular win before earning the optional frost bonus");

  BloomCircuit steepBoard(12, catalog.levels.at("modern_13").index);
  while (const auto move = steepBoard.hint()) {
    check(steepBoard.play(*move).has_value(), "the high-target puzzle hint names a legal swap");
  }
  check(steepBoard.status() == BloomStatus::won, "a high-target puzzle allows enough swaps for its seed");

  BloomCircuit resetBoard(15, catalog.levels.at("modern_13").index);
  bool refreshed = false;
  while (const auto move = resetBoard.hint()) {
    const auto turn = resetBoard.play(*move);
    check(turn.has_value(), "a hint remains a legal swap after each resolution");
    if (turn->refreshed) {
      const auto next = resetBoard.hint();
      check(next && resetBoard.play(*next), "a dead board refreshes and permits the next legal swap");
      refreshed = true;
      break;
    }
  }
  check(refreshed, "the fixed seed exercises a dead board");

  const auto modern = standaloneLevelSeed(7, "modern_8");
  const auto renai = standaloneLevelSeed(7, "renai_8");
  check(BloomCircuit(modern, 8).board() != BloomCircuit(renai, 8).board(),
        "two routed puzzles sharing an index have distinct boards");

  const auto lunarSeed = standaloneLevelSeed(322, "lunarrainbowmarket_117");
  BloomCircuit lunar(lunarSeed, catalog.levels.at("lunarrainbowmarket_117").index);
  const BloomMove lunarSolution[]{{8, 9}, {14, 15}, {14, 15}, {16, 22}, {16, 17}, {10, 11}};
  for (const auto move : lunarSolution) check(lunar.play(move).has_value(), "the Lunar puzzle accepts a legal winning sequence");
  check(lunar.status() == BloomStatus::won, "the Lunar puzzle is winnable with a planned sequence");

  const auto lossSeed = standaloneLevelSeed(0, "modern_8");
  BloomCircuit lowEnergy(lossSeed, catalog.levels.at("modern_8").index);
  const auto original = lowEnergy.board();
  const BloomMove inefficientSwaps[]{
      {3, 4}, {26, 27}, {2, 3}, {7, 8}, {13, 14}, {16, 22}, {3, 4},
      {9, 15}, {3, 4}, {12, 18}, {6, 7}, {14, 20}, {8, 14}, {2, 8},
  };
  for (const auto move : inefficientSwaps)
    check(lowEnergy.play(move).has_value(), "an inefficient legal swap still consumes a move");
  check(lowEnergy.status() == BloomStatus::lost && !lowEnergy.hint(),
        "using the full swap budget without meeting energy loses the puzzle");
  const BloomCircuit retry(lossSeed, catalog.levels.at("modern_8").index);
  check(retry.board() == original && retry.points() == 0 && retry.status() == BloomStatus::playing,
        "retry gives the same seed a fresh board and an empty energy meter");

  int tagged = 0;
  for (const auto& [id, level] : catalog.levels) {
    if (!isBloomCircuitLevel(id)) continue;
    ++tagged;
    const auto seed = standaloneLevelSeed(7, id);
    BloomCircuit first(seed, level.index, bloomFrostGoal(id));
    BloomCircuit second(seed, level.index, bloomFrostGoal(id));
    const auto opening = first.board();
    const auto openingMoves = first.movesLeft();
    check(!first.play({5, 6}) && first.board() == opening && first.movesLeft() == openingMoves,
          "a swap may not wrap into the next row or spend a move");
    while (first.status() == BloomStatus::playing) {
      const auto move = first.hint();
      check(move && move == second.hint(), "a seeded board must give the same playable hint");
      const auto before = first.movesLeft();
      const auto turn = first.play(*move);
      check(turn && second.play(*move) && turn->cleared >= 3 && first.movesLeft() == before - 1,
            "a legal match must clear tiles and spend one move");
      check(first.board() == second.board() && first.points() == second.points() &&
            first.frostedCells() == second.frostedCells(),
            "a seeded match and refill must reproduce the whole board");
    }
    check(first.status() == BloomStatus::won, id + " can clear with its own Bloom Circuit parameters");
  }
  check(tagged == 11, "all 11 tagged campaign stages must route to the puzzle");
  check(!isBloomCircuitLevel("frontyard_1"), "an ordinary battle must keep its lane route");
}

bool clearMosaicFromReveals(ArcadeRound& game) {
    std::map<int, int> memory;
    while (game.status() == ArcadeStatus::playing) {
        const auto board = game.snapshot();
        const auto knownMate = [&](int slot, int glyph) {
            for (const auto& [other, rememberedGlyph] : memory) {
                if (other != slot && rememberedGlyph == glyph) return other;
            }
            return -1;
        };
        const auto hiddenChoice = [&] {
            for (int i = 0; i < board.rows * board.columns; ++i) {
                if (board.cells[i].face == ArcadeFace::hidden && !memory.contains(i)) return i;
            }
            return -1;
        };
        int first = -1;
        int second = -1;
        for (const auto& [slot, glyph] : memory) {
            second = knownMate(slot, glyph);
            if (second >= 0) {
                first = slot;
                break;
            }
        }
        if (first < 0) first = hiddenChoice();
        check(game.choose(first), "a player can reveal the next Mosaic tile");
        memory[first] = game.snapshot().cells[first].glyph;
        if (second < 0) second = knownMate(first, memory.at(first));
        if (second < 0) second = hiddenChoice();
        check(game.choose(second), "a player can try a known mate or discover another tile");
        const auto reveal = game.snapshot();
        if (reveal.cells[second].face == ArcadeFace::secured) {
            memory.erase(first);
            memory.erase(second);
        } else {
            memory[second] = reveal.cells[second].glyph;
            while (game.status() == ArcadeStatus::playing && game.snapshot().busy) game.step();
        }
    }
    return game.status() == ArcadeStatus::won;
}

void testCampaignPuzzleSettles(const fs::path& content, const fs::path& dir) {
  const auto save = dir / "bloom-circuit.json";
  GameLoopOptions options;
  options.level = "modern_13";
  options.headless = true;
  options.frames = 2;
  options.seed = 7;
  options.seconds = 30.0;
  options.verbose = false;
  const GameLoopResult result = playGame(content, save, {}, options);
  check(result.attempts.size() == 1 && result.attempts.front().outcome.won,
        "the campaign puzzle must finish through the match-grid solver");
  check(result.attempts.front().outcome.zombiesKilled == 0, "puzzle matches must not count as lane kills");
  const auto progress = loadProgress(save);
  const auto* level = progress.find(options.level);
  check(level != nullptr && level->cleared && level->attempts == 1 && level->stars >= 1,
        "a puzzle win must record one clear and the campaign completion star");
  const auto before = readText(save);
  options.abandonBattle = true;
  const GameLoopResult abandoned = playGame(content, save, {}, options);
  check(abandoned.attempts.size() == 1 && abandoned.attempts.front().quit && readText(save) == before,
        "leaving the puzzle must preserve the save");
}

void testStandaloneArcades(const Catalog& catalog, const fs::path& content, const fs::path& temp) {
    const std::map<std::string, ArcadeModifiers> expectedOverlaps{
        {"beach_15", {.conveyor = true, .tide = true}}, {"beach_21", {.conveyor = true, .tide = true}},
        {"carnival_79", {.rail = true, .protect = true}}, {"fairy_32", {.rail = true}},
        {"fairy_39", {.rail = true, .protect = true}}, {"heian_3", {.conveyor = true}},
        {"iceage_69", {.rail = true, .conveyor = true, .protect = true}},
        {"lostcity_59", {.rail = true, .protect = true}}, {"muji_19", {.conveyor = true}},
        {"pirate_10", {.conveyor = true, .protect = true}}, {"plantagenet_48", {.rail = true, .protect = true}},
        {"sky_54", {.rail = true, .deathExplosion = true}},
    };
    std::map<std::string, ArcadeModifiers> actualOverlaps;

    std::map<ArcadeMode, int> counts;
    for (const auto& [id, level] : catalog.levels) {
        const auto route = standaloneArcadeRoute(id);
        if (!route) continue;
        ++counts[route->mode];
        if (route->modifiers != ArcadeModifiers{}) actualOverlaps.emplace(id, route->modifiers);
        const auto brief = autoPlayLevel(catalog, id, 0.1, 7);
        check(!brief.won, id + " cannot clear without playing the arcade board");
        std::string status;
        const auto first = autoPlayLevel(catalog, id, 45.0, 7, &status);
        const auto second = autoPlayLevel(catalog, id, 45.0, 7);
        check(status == "won" && first.tick == second.tick && first.won && second.won,
              id + " is playable and reproducible with its own arcade board");
        check(first.sun == 0 && first.mowersLeft == 0 && first.zombiesKilled == 0,
              "standalone board scoring does not synthesize lane objectives");
        if (route->modifiers != ArcadeModifiers{}) {
            for (std::uint32_t seed = 0; seed < 16; ++seed)
                check(autoPlayLevel(catalog, id, 45.0, seed).won, id + " can be cleared with seed " + std::to_string(seed));
        }
        if (route->mode == ArcadeMode::mosaic) {
            ArcadeRound board(route->mode, standaloneLevelSeed(7, id), level.index);
            check(clearMosaicFromReveals(board), id + " can be completed from player-visible reveals");
        }
    }
    check(counts == std::map<ArcadeMode, int>{{ArcadeMode::pulse, 1}, {ArcadeMode::mosaic, 2},
                                            {ArcadeMode::bank, 15}, {ArcadeMode::signal, 8}},
          "four distinct modes cover their exact catalog tags");
    check(actualOverlaps == expectedOverlaps, "all twelve independent arcade routes keep their exact secondary rules");

    ArcadeRound largeMosaic(ArcadeMode::mosaic, 51, catalog.levels.at("egypt_16").index);
    check(clearMosaicFromReveals(largeMosaic),
          "a 16-tile Mosaic can be cleared using only revealed tiles and perfect memory");

    const auto railRoute = standaloneArcadeRoute("iceage_69");
    check(railRoute.has_value(), "the three-rule ice arcade has a route");
    ArcadeRound railConveyor(railRoute->mode, 7, 69, railRoute->modifiers);
    const auto track = railConveyor.snapshot();
    const int row = track.railRow;
    const int direction = track.conveyorDirection;
    check(std::count(track.inputs.begin(), track.inputs.end(), true) == 1 && track.protection == 2 &&
          !railConveyor.choose(row * track.columns + (direction + 1) % track.choiceColumns) &&
          !railConveyor.choose(((row + 1) % track.rows) * track.columns + direction),
          "belt and cart constrain the same shot while the protected plant is active");
    for (int tick = 0; tick < 64; ++tick) railConveyor.step();
    check(railConveyor.snapshot().railRow != row && railConveyor.snapshot().conveyorDirection != direction,
          "the idle conveyor advances and the cart moves along the track");

    ArcadeRound tide(ArcadeMode::bank, 7, 15, {.tide = true});
    ArcadeRound still(ArcadeMode::bank, 7, 15);
    check(tide.choose(1) && still.choose(1), "launch the same straight shot into wet and dry boards");
    for (int tick = 0; tick < 48; ++tick) { tide.step(); still.step(); }
    check(tide.snapshot().projectileRow == 1 && still.snapshot().projectileRow == 0,
          "the tidal strip physically deflects a projectile");

    ArcadeRound guard(ArcadeMode::bank, 7, 10, {.protect = true});
    const auto guardOpening = guard.snapshot();
    const auto guardSlot = guardOpening.columns + 1;
    int layers = 0;
    for (const auto& cell : guardOpening.cells)
        if (cell.face == ArcadeFace::pin || cell.face == ArcadeFace::armored) layers += cell.glyph;
    check(layers == guardOpening.target, "the visible pin layers account for the whole protected-board target");
    for (int impact = 0; impact < 2; ++impact) {
        check(guard.choose(guardSlot), "launch down the guarded lane");
        for (int tick = 0; tick < 120; ++tick) guard.step();
        check(guard.snapshot().protection == 1 - impact, "a collision takes an actual point from the protected plant");
    }
    check(guard.status() == ArcadeStatus::lost, "losing the protected plant ends the arcade attempt");
    ArcadeRound guardRetry(ArcadeMode::bank, 7, 10, {.protect = true});
    const auto guardRestart = guardRetry.snapshot();
    check(guardRetry.status() == ArcadeStatus::playing && guardRestart.score == 0 &&
          guardRestart.protection == guardOpening.protection && guardRestart.remaining == guardOpening.remaining &&
          guardRestart.target == guardOpening.target && guardRetry.tick() == 0,
          "retry restores the same board's opening resources after a failed guard attempt");

    ArcadeRound blast(ArcadeMode::signal, 7, 54, {.deathExplosion = true});
    const auto initialShot = blast.assistedMove();
    check(initialShot && blast.choose(*initialShot), "launch at the volatile signal target");
    while (blast.snapshot().busy) blast.step();
    const auto blastView = blast.snapshot();
    const auto secondTarget = std::find_if(blastView.cells.begin(), blastView.cells.end(),
        [](const ArcadeCell& cell) { return cell.face == ArcadeFace::target; });
    const auto secondSlot = static_cast<int>(secondTarget - blastView.cells.begin());
    check(secondTarget != blastView.cells.end() && blastView.score == 1 && blastView.blastTicks > 0 &&
          blastView.blastCells[secondSlot] && !blast.assistedMove(),
          "a destroyed target leaves a live blast that covers the next target");
    check(blast.choose(secondSlot - blastView.wind), "a player may launch an unsafe shell");
    while (blast.snapshot().busy) blast.step();
    check(blast.snapshot().score == 1 && blast.snapshot().remaining == blastView.remaining - 1,
          "a prematurely launched, correctly aimed shell dissipates in the blast zone");

    ArcadeRound pulse(ArcadeMode::pulse, 7, 20);
    for (int i = 0; i < 600 && pulse.status() == ArcadeStatus::playing; ++i) pulse.step();
    check(pulse.status() == ArcadeStatus::lost, "missed signals lose the timed booth");

    ArcadeRound mosaic(ArcadeMode::mosaic, 7, 16);
    check(mosaic.choose(0), "reveal a concealed mosaic");
    const auto mate = mosaic.assistedMove();
    check(mate.has_value() && *mate != 0, "a revealed tile has an available mate");
    const int wrong = *mate == 1 ? 2 : 1;
    check(mosaic.choose(wrong) && mosaic.snapshot().busy && mosaic.snapshot().score == 0,
          "a mismatch costs a move and briefly reveals both tiles");
    for (int i = 0; i < 90; ++i) mosaic.step();
    check(mosaic.snapshot().cells[0].face == ArcadeFace::hidden, "a revealed mismatch turns back over");
    const int attempts = mosaic.snapshot().remaining;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        check(mosaic.choose(0) && mosaic.choose(wrong), "play another known mismatch");
        for (int i = 0; i < 90; ++i) mosaic.step();
    }
    check(mosaic.status() == ArcadeStatus::lost, "using all pair attempts without matching loses");

    ArcadeRound bank(ArcadeMode::bank, 7, 5);
    const auto launch = bank.assistedMove();
    check(launch && bank.choose(*launch) && bank.snapshot().busy && bank.snapshot().score == 0,
          "launch starts a roll and does not award targets before collision");
    for (int i = 0; i < 120; ++i) bank.step();
    check(bank.snapshot().score > 0 && !bank.snapshot().busy, "the moving ball actually sweeps targets");
    const int rolls = bank.snapshot().remaining;
    for (int roll = 0; roll < rolls; ++roll) {
        check(bank.choose(*launch), "repeat a roll in the same lane");
        for (int i = 0; i < 120; ++i) bank.step();
    }
    check(bank.status() == ArcadeStatus::lost, "empty rolls consume the budget with other lanes unfinished");

    ArcadeRound signal(ArcadeMode::signal, 7, 24);
    const auto solution = signal.assistedMove();
    check(solution.has_value(), "the first wind and range combination can be reached");
    const auto opening = signal.snapshot();
    const int wrongLane = (*solution + opening.columns) % (opening.rows * opening.columns);
    check(signal.choose(wrongLane), "fire a deliberately misaligned shell");
    for (int i = 0; i < 120; ++i) signal.step();
    check(signal.snapshot().score == 0 && signal.snapshot().remaining == opening.remaining - 1,
          "a missed impact expends one shell without claiming a hit");
    for (int shell = 1; shell < opening.remaining; ++shell) {
        check(signal.choose(wrongLane), "repeatedly fire off target");
        for (int i = 0; i < 120; ++i) signal.step();
    }
    check(signal.status() == ArcadeStatus::lost, "exhausted shells leave the range challenge lost");

    const auto save = temp / "arcade-save.json";
    GameLoopOptions options;
    options.headless = true;
    options.frames = 2;
    options.level = "iceage_69";
    options.seconds = 45.0;
    options.verbose = false;
    options.abandonBattle = true;
    const auto abandoned = playGame(content, save, {}, options);
    check(abandoned.quit && !fs::exists(save), "abandoning a routed arcade leaves the save untouched");
    options.abandonBattle = false;
    const auto cleared = playGame(content, save, {}, options);
    const auto progress = loadProgress(save);
    check(cleared.attempts.size() == 1 && cleared.attempts.front().saved &&
              progress.find(options.level) && progress.find(options.level)->cleared &&
              progress.find(options.level)->stars == 3 && cleared.attempts.front().outcome.mode.has_value(),
          "the real game loop awards the completion and remaining-ball stars");
}

void testIndependentModeStars(const Catalog& catalog, const fs::path& content) {
    const auto table = loadStarTable(content / "stars.json");
    std::size_t routes = 0;
    for (const auto& [id, level] : catalog.levels) {
        if (!standaloneArcadeRoute(id) && !isBloomCircuitLevel(id)) continue;
        ++routes;
        const auto* goals = table.find(id);
        check(goals && goals->size() == 3 && goals->front().typeText == "beat" &&
                  (*goals)[1].typeText == "mode_reserve" &&
                  (*goals)[2].typeText == (bloomFrostGoal(id) > 0 ? "mode_frost" : "mode_reserve"),
              id + " must use stars that can be earned on its own board");
        bool earnedAll = false;
        for (unsigned seed = 1; seed <= 16 && !earnedAll; ++seed) {
            auto result = autoPlayLevel(catalog, id, 90.0, seed);
            earnedAll = evaluateStars(*goals, result).stars == 3;
            result.won = false;
            check(evaluateStars(*goals, result).stars == 0, id + " must finish successfully to earn mode stars");
        }
        check(earnedAll, id + " must have a replay that earns all of its stars");
    }
    check(routes == 37, "all 37 independent campaign boards must be checked");
}

std::vector<Json> playtestReplies(const Catalog& catalog, const std::string& level, const std::string& requests) {
    std::istringstream input(requests);
    std::ostringstream output;
    runPlaytest(catalog, level, {}, input, output);
    std::istringstream lines(output.str());
    std::vector<Json> replies;
    for (std::string line; std::getline(lines, line);) replies.push_back(Json::parse(line));
    return replies;
}

void testPlaytestCommands(const Catalog& catalog) {
    const auto lawn = playtestReplies(catalog, "frontyard_1", R"(
{"op":"start"}
{"op":"plant","type":"sunflower","row":2,"col":0}
{"op":"step","ticks":121}
{"op":"step","ticks":12}
{"op":"observe"}
{"op":"quit"}
)");
    check(lawn.size() == 7 && lawn.front().at("protocol") == 1, "one reply per command plus greeting");
    check(!lawn[1].at("ok").get<bool>() && lawn[2].at("ok").get<bool>(), "bad lines leave the session usable");
    const auto& plant = lawn[3].at("state");
    check(lawn[3].at("ok").get<bool>() && plant.at("sunSpent") == 50 &&
              plant.at("tick") == 0 && plant.at("plants").size() == 1, "plant must change the live board immediately");
    check(!lawn[4].at("ok").get<bool>() && lawn[4].at("state") == plant, "oversized step must change nothing");
    check(lawn[5].at("state").at("tick") == 12 && lawn[5].at("state") == lawn[6].at("state"),
          "only step advances the clock");

    const auto mosaic = playtestReplies(catalog, "egypt_16", R"({"op":"start"}
{"op":"choose","slot":0}
)");
    const auto& covered = mosaic.front().at("state").at("cells").at(0);
    check(covered.at("face") == "hidden" && !covered.contains("glyph"), "a covered tile cannot leak its face");
    const auto& flipped = mosaic.back().at("state").at("cells").at(0);
    check(flipped.at("face") == "revealed" && flipped.contains("glyph"), "a flipped tile reveals its face");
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
    testBattleLoadout(catalog);
    testPlantUpgrades(catalog);
    testPlantFoodPickups(catalog);
    testBattleItemTargets(catalog);
    testPaidFusion(catalog);
    testGardenBoostFirstPlant(catalog);
    testCombatMilestones(catalog);
    testOfflineTrials(catalog, content);
    testIndependentModeStars(catalog, content);
    testBloomCircuitBoard(catalog);
    testStandaloneArcades(catalog, content, dir);
    testCampaignPuzzleSettles(content, dir);
    testHeadlessBattleLandsInTheSave(content, dir);
    testLossIsRecordedToo(dir);
    testAbandonedRunWritesNothing(catalog, content, dir);
    testSecondWinDoesNotDoubleCount(content, dir);
    testContinueNamingThreeStates(catalog);
    testCorruptSaveFallsBackToTheMap(content, dir);
    testHeadlessWalkVisitsEveryScreen(catalog, content, dir);
    testNamedLevelSkipsTheMap(content, dir);
    testContentRootIsLocatable(content, dir);
    testPlaytestCommands(catalog);

    std::cout << "game loop tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "game loop test failed: " << error.what() << "\n";
    return 1;
  }
}
