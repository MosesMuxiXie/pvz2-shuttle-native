// Regression tests for World outcome/statistics accounting.
//
// These cover three defects that the first data-driven kernel shipped with:
//   1. the victory branch was never exercised by any test or smoke scenario;
//   2. `noteUnwiredPlant/Zombie` were called every tick, so the counters counted
//      frames instead of families;
//   3. `removeZombie` (a despawn) incremented the kill counter.
#include "catalog.hpp"
#include "engine/world.hpp"

#include <cstdio>
#include <stdexcept>
#include <string>

namespace {

void check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

pvz::LevelDefinition singleZombieLevel() {
    pvz::LevelDefinition level;
    level.id = "outcome_probe";
    level.world = "frontyard";
    level.title = "outcome probe";
    level.sun = 500;
    level.rows = 5;
    level.cols = 9;
    level.flags = 1;
    pvz::WaveDefinition wave;
    wave.delay = 2.0;
    wave.flag = false;
    pvz::ZombieSpawn spawn;
    spawn.type = "basic";
    spawn.row = 2;
    wave.zombies.push_back(spawn);
    level.waves.push_back(wave);
    return level;
}

void testVictoryBranch(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    pvz::engine::World world(catalog, level, 3u);
    world.advance(2.2);
    check(world.zombies().size() == 1, "the probe wave must have spawned exactly one zombie");
    const auto& zombie = world.zombies().front();
    world.explode(zombie.row, zombie.x, 2.0, 1e9, 0.0);
    for (int i = 0; i < 120 && !world.finished(); ++i) world.advance(pvz::engine::tuning::kStepSeconds);
    check(world.status() == "won", "killing the last scheduled zombie must win, got " + world.status());
    check(world.killedZombies() == 1, "the killed counter must count the exploded zombie");
    check(world.removedZombies() == 0, "a kill must not be reported as a removal");
}

void testUnwiredCountsFamiliesNotFrames(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    pvz::engine::World world(catalog, level, 1u);
    for (int i = 0; i < 50; ++i) {
        world.noteUnwiredPlant("bogus_family");
        world.noteUnwiredZombie("bogus_family");
    }
    check(world.unwiredPlants() == 1, "one unwired family must be counted once, got " +
                                          std::to_string(world.unwiredPlants()));
    check(world.unwiredZombies() == 1, "one unwired zombie family must be counted once, got " +
                                           std::to_string(world.unwiredZombies()));
    world.noteUnwiredPlant("other_family");
    check(world.unwiredPlants() == 2, "a second family must still be counted");
    check(world.unwiredPlantNames().size() == 2, "both names must be remembered");
}

void testRemovalIsNotAKill(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    pvz::engine::World world(catalog, level, 1u);
    check(world.spawnZombie("basic", 1), "spawnZombie must accept a known type");
    const auto id = world.zombies().front().id;
    world.removeZombie(id);
    check(world.killedZombies() == 0, "removeZombie must not increment the kill counter");
    check(world.removedZombies() == 1, "removeZombie must increment the removed counter");
    check(world.spawnedZombies() == 1, "the spawn counter must stay untouched");
}

void testUnknownZombieTypeIsRejected(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    pvz::engine::World world(catalog, level, 1u);
    check(!world.spawnZombie("no_such_zombie", 0), "an unknown zombie type must be refused");
    check(world.spawnedZombies() == 0, "a refused spawn must not move the counter");
}

pvz::engine::WorldOptions challengeOptions() {
    pvz::engine::WorldOptions options;
    options.mechanics = false;
    options.laneVariants = true;
    return options;
}

void testCourierDeliversOnlyOnce(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    level.id = "frontyard_143";
    level.waves.front().delay = 120;
    pvz::engine::World world(catalog, level, 3, challengeOptions());
    check(world.railCarts().size() == 1, "the rail relay must provide a cart even without a baked track");
    const auto cart = world.railCarts().front();
    check(world.plantOnCart("wallnut", cart.row, cart.col).empty(), "a live plant can ride the relay cart");
    world.advance(45);
    int delivered = 0;
    for (const auto& event : world.events())
        if (event.at("type") == "courier_delivery") ++delivered;
    check(delivered == 1, "the planted cart must deliver exactly one supply shipment");
}

void testCourierRecoversAfterAnEmptyTrip(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    level.id = "frontyard_143";
    level.waves.clear();
    pvz::engine::World world(catalog, level, 3, challengeOptions());
    const auto firstId = world.railCarts().front().id;
    world.advance(19);
    check(world.challengeProgress().current == 0 && !world.finished(),
          "an empty cart must not count as delivery or end the level");
    check(world.railCarts().size() == 1, "the missed trip must keep exactly one courier cart available");
    const auto next = world.railCarts().front();
    check(next.id != firstId && !next.derailed && next.col < level.cols - 1,
          "an empty cart at the end of the route must be replaced by an active trip");
    check(world.plantOnCart("wallnut", next.row, next.col).empty(), "players must be able to recover by loading that trip");
    world.advance(18);
    check(world.challengeProgress().current == 1 && world.status() == "won",
          "a replacement cart carrying a plant reaches the target and wins a cleared field");
}

void testDuelWinsOnCombatScore(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    level.id = "egypt_9";
    auto later = level.waves.front();
    later.delay = 300;
    level.waves.push_back(later);
    pvz::engine::World world(catalog, level, 4, challengeOptions());
    world.advance(2.2);
    const auto first = world.zombies().front().id;
    world.damageZombie(first, 100000, true);
    world.step();
    check(world.status() == "won" && world.spawnedZombies() == 1,
          "the duel must end at its score target while later campaign waves are still pending");
}

void testBonusDefenseLosesOnCrossing(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    level.id = "pirate_16";
    level.waves.front().delay = 120;
    pvz::engine::World world(catalog, level, 3, challengeOptions());
    check(world.spawnZombieAt("basic", 0, 2.1), "the line fixture needs a live attacker");
    const auto id = world.zombies().front().id;
    world.step();
    world.zombieById(id)->x = 1.8;
    world.step();
    check(world.status() == "lost" && world.leakedZombies() == 0,
          "crossing the guard line must lose before reaching a mower or the house");
}

void testDuelCountdownStartsAfterPreparation(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    level.id = "egypt_8";
    level.waves.front().delay = 300;
    pvz::engine::World world(catalog, level, 5, challengeOptions());
    world.advance(120);
    check(world.waitingForLastStand() && !world.finished(), "setup cannot spend the duel time budget");
    check(world.startLastStand(), "the prepared duel must start");
    world.advance(179);
    check(!world.finished(), "duel time is measured from the start signal");
    world.advance(2);
    check(world.status() == "lost", "an empty score loses at the duel deadline");
}

void testMarkedCellsHaveTheirOwnWinCondition(const pvz::Catalog& catalog) {
    for (const bool nursery : {false, true}) {
        auto level = singleZombieLevel();
        level.id = nursery ? "pirate_5" : "future_67";
        level.waves.clear();
        pvz::engine::World world(catalog, level, 3, challengeOptions());
        world.step();
        check(world.status() == "playing", "a clear field is insufficient while the plots are empty");
        check(world.challengeCells().size() == 3, "three local plots must be marked");
        const std::vector<std::string> plants{"sunflower", "peashooter", "wallnut"};
        for (std::size_t i = 0; i < plants.size(); ++i) {
            const auto [row, col] = world.challengeCells()[i];
            check(world.plant(plants[i], row, col).empty(), "a marked plot must accept a seed");
        }
        world.step();
        if (nursery) {
            check(world.status() == "playing", "new plantings still need time to take root");
            world.advance(8.0);
        }
        check(world.status() == "won", "all three guarded or rooted plots must complete the level");
    }
}

void testTinyEnemiesAlterMovementAndHealth(const pvz::Catalog& catalog) {
    auto level = singleZombieLevel();
    level.id = "frontyard_162";
    pvz::engine::World standard(catalog, level, 3);
    pvz::engine::World scaled(catalog, level, 3, challengeOptions());
    check(standard.spawnZombie("basic", 1) && scaled.spawnZombie("basic", 1),
          "both arenas accept the same baseline enemy");
    check(scaled.zombies().front().hp < standard.zombies().front().hp,
          "smaller enemies have lower actual health");
    standard.step();
    scaled.step();
    check(scaled.zombies().front().x < standard.zombies().front().x,
          "smaller enemies advance faster");
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: world_outcome_test <content> <pack>\n");
        return 2;
    }
    try {
        pvz::CatalogOptions options;
        options.contentPack = std::filesystem::path(argv[2]);
        const auto catalog = pvz::loadCatalog(std::filesystem::path(argv[1]), options);
        testVictoryBranch(catalog);
        testUnwiredCountsFamiliesNotFrames(catalog);
        testRemovalIsNotAKill(catalog);
        testUnknownZombieTypeIsRejected(catalog);
        testCourierDeliversOnlyOnce(catalog);
        testCourierRecoversAfterAnEmptyTrip(catalog);
        testDuelWinsOnCombatScore(catalog);
        testBonusDefenseLosesOnCrossing(catalog);
        testDuelCountdownStartsAfterPreparation(catalog);
        testMarkedCellsHaveTheirOwnWinCondition(catalog);
        testTinyEnemiesAlterMovementAndHealth(catalog);
        std::printf("world outcome tests passed\n");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "world outcome test failed: %s\n", error.what());
        return 1;
    }
}
