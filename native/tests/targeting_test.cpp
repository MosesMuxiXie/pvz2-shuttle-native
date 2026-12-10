#include "battle.hpp"
#include "contact.hpp"
#include "catalog.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using nlohmann::json;
using shuttle::Battle;
using shuttle::Catalog;
using shuttle::LevelDefinition;
using Phase = Battle::Phase;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

LevelDefinition customLevel(const LevelDefinition& base) {
    auto level = base;
    level.sun = 10000;
    level.extra.erase("wave_timing");
    return level;
}

int countSource(const std::vector<json>& events, const std::string& name, const std::string& source) {
    int count = 0;
    for (const auto& event : events) {
        if (event.at("event") == name && event.value("source", std::string{}) == source) {
            ++count;
        }
    }
    return count;
}

// Every entity the player can target - wave zombie, vase zombie, Zomboss - must
// own one id, and every damage event must name the entity that took the hit.
void runIdentity(const Catalog& catalog) {
    auto level = customLevel(catalog.levels.at("beach_19"));
    level.waves = {
        shuttle::WaveDefinition{1.0, false, {{"basic", 1, {}}, {"conehead", 2, {}}}, 0},
        shuttle::WaveDefinition{4.0, false, {{"buckethead", 3, {}}}, 0},
    };
    level.deck = {"sunflower"};
    std::vector<json> events;
    Battle battle(catalog, level, 11, [&](const json& event) { events.push_back(event); });
    battle.toggleCard(0);
    require(battle.start(), "Boss level refused to start");
    for (int tick = 0; tick < 600 && battle.phase() == Phase::playing; ++tick) {
        battle.step();
    }
    require(battle.hasBoss() && battle.boss().id > 0, "Zomboss has no identity");

    std::set<int> ids{battle.boss().id};
    for (const auto& zombie : battle.zombies()) {
        require(zombie.id > 0, "A zombie spawned without an identity");
        require(ids.insert(zombie.id).second, "Two entities share one identity");
    }

    int damaged = 0;
    for (const auto& event : events) {
        if (event.at("event") != "zombie_damaged" && event.at("event") != "boss_damaged") {
            continue;
        }
        ++damaged;
        require(event.contains("kind"), "Damage event does not name its target kind");
        require(event.at("id").get<int>() > 0, "Damage event carries no target identity");
        if (event.at("kind") == "boss") {
            require(event.at("id").get<int>() == battle.boss().id, "Damage event named the wrong boss");
        } else {
            require(event.contains("type"), "Zombie damage event does not name the zombie type");
        }
    }
    // The lawn mower eventually hits the summoned zombies, so the stream has to
    // contain real damage events that each name what they hit.
    require(damaged > 0, "No damage event was emitted by the summoned zombies");

    // Vase reveals use the same allocator: two releases must not collide.
    auto vaseLevel = customLevel(catalog.levels.at("beach_69"));
    vaseLevel.sun = 0;
    vaseLevel.deck = {"sunflower"};
    vaseLevel.extra["vases"] = json::array({
        {{"row", 0}, {"col", 0}, {"zombie", "basic"}},
        {{"row", 1}, {"col", 1}, {"zombie", "conehead"}},
    });
    Battle vases(catalog, vaseLevel, 13);
    require(vases.start(), "Vasebreaker level refused to start");
    require(vases.breakVase(0, 0) && vases.breakVase(1, 1), "Vases did not break");
    require(vases.zombies().size() == 2, "Vases released the wrong number of zombies");
    require(vases.zombies()[0].id != vases.zombies()[1].id, "Released zombies share one identity");
    std::cout << "identity=boss+wave+vase\n";
}

// The Zomboss is the only target on its level, so every behaviour that can deal
// damage has to reach it instead of shooting past into an empty lane.
void runBossReach(Catalog catalog) {
    auto level = customLevel(catalog.levels.at("beach_19"));
    level.waves = {shuttle::WaveDefinition{120.0, false, {}, 0}};
    level.deck = {"cabbagepult", "bloomerang", "cherry_bomb", "fumeshroom"};
    // Clearing the summons keeps the boss standing while each damage path fires;
    // otherwise the leaked zombies end the level before the bomb is affordable.
    for (auto& stage : catalog.bosses.at("beach_19").stages) {
        stage.summons.clear();
    }
    std::vector<json> events;
    Battle battle(catalog, level, 17, [&](const json& event) { events.push_back(event); });
    for (int card = 0; card < static_cast<int>(battle.cards().size()); ++card) {
        battle.toggleCard(card);
    }
    require(battle.start(), "Boss level refused to start");
    const int row = battle.boss().row;
    require(battle.plant(0, row, 1), "Lobber could not be planted");
    require(battle.plant(1, row, 2), "Boomerang could not be planted");
    require(battle.plant(3, row, 4), "Fumer could not be planted");
    for (int tick = 0; tick < 900 && battle.phase() == Phase::playing; ++tick) {
        battle.step();
    }
    require(battle.phase() == Phase::playing, "Boss level ended before the bomb was planted");
    // The Zomboss reserves the right-hand columns, so the bomb lands left of them.
    // It also stands one row away: the blast must use the same shape for both kinds.
    const int bombRow = row > 0 ? row - 1 : row + 1;
    require(battle.plant(2, bombRow, 5), "Bomb could not be planted beside the boss row");
    const int firstReserved = Battle::columns - catalog.bosses.at("beach_19").reservedColumns;
    require(!battle.plant(2, bombRow, firstReserved), "A reserved column accepted a plant");
    for (int tick = 0; tick < 120 && battle.phase() == Phase::playing; ++tick) {
        battle.step();
    }

    const auto lob = countSource(events, "boss_damaged", "lob");
    const auto boomerang = countSource(events, "boss_damaged", "boomerang");
    const auto fume = countSource(events, "boss_damaged", "fume");
    const auto instant = countSource(events, "boss_damaged", "instant");
    require(lob > 0, "Lobbed cabbage never reached the Zomboss");
    require(boomerang > 0, "Boomerang never cut the Zomboss");
    require(fume > 0, "Fume cloud never reached the Zomboss");
    require(instant > 0, "Bomb blast never reached the Zomboss");
    std::cout << "boss_reach=lob:" << lob << " boomerang:" << boomerang << " fume:" << fume
              << " instant:" << instant << '\n';
}

void runDeterminism(const Catalog& catalog) {
    auto level = customLevel(catalog.levels.at("beach_19"));
    level.waves = {shuttle::WaveDefinition{2.0, false, {{"basic", 0, {}}}, 0}};
    level.deck = {"peashooter", "cabbagepult"};
    const auto play = [&] {
        std::vector<json> events;
        Battle battle(catalog, level, 23, [&](const json& event) { events.push_back(event); });
        battle.toggleCard(0);
        battle.toggleCard(1);
        battle.start();
        battle.plant(0, 2, 0);
        battle.plant(1, 2, 1);
        for (int tick = 0; tick < 600 && battle.phase() == Phase::playing; ++tick) {
            battle.step();
        }
        return json(events).dump();
    };
    const auto first = play();
    const auto second = play();
    require(first == second, "The same seed produced two different event streams");
    std::cout << "determinism=identical\n";
}

}

// A boss action announces its drop first and the zombies land after the spawn
// delay recorded in the RTON table.
void runBossTiming(Catalog catalog) {
    auto level = customLevel(catalog.levels.at("beach_19"));
    level.waves = {shuttle::WaveDefinition{600.0, false, {}, 0}};
    level.deck = {"sunflower"};
    auto& boss = catalog.bosses.at("beach_19");
    boss.stages.resize(3);
    for (std::size_t index = 0; index < boss.stages.size(); ++index) {
        boss.stages[index].hitPoints = 100.0 + 50.0 * static_cast<double>(index);
        boss.stages[index].idleMin = 0.2;
        boss.stages[index].idleMax = 0.2;
        boss.stages[index].stunTime = 0.0;
        boss.stages[index].summons.clear();
    }
    shuttle::BossSummon summon;
    summon.kind = shuttle::BossSummon::Kind::drop;
    summon.weight = 1.0;
    summon.columnStart = 7;
    summon.columnEnd = 8;
    summon.minCount = 1;
    summon.maxCount = 1;
    summon.zombies = {"basic"};
    summon.zombieWeights = {1.0};
    summon.spawnDelay = 1.5;
    summon.fallTime = 0.4;
    boss.stages[0].summons.push_back(summon);

    std::vector<json> events;
    Battle battle(catalog, level, 31, [&](const json& event) { events.push_back(event); });
    battle.toggleCard(0);
    require(battle.start(), "Boss level refused to start");
    for (int tick = 0; tick < 40; ++tick) {
        battle.step();
    }
    std::size_t announced = 0;
    for (const auto& event : events) {
        if (event.at("event") == "boss_summoned") {
            ++announced;
        }
    }
    require(announced >= 1, "The boss never announced a drop");
    require(battle.zombies().empty(), "A dropped zombie landed before its spawn delay");
    for (int tick = 0; tick < 120; ++tick) {
        battle.step();
    }
    require(!battle.zombies().empty(), "The dropped zombie never landed");
    std::cout << "boss_timing=announced:" << announced << " landed:" << battle.zombies().size() << "\n";
}

// A shooter standing behind the Zomboss must not damage it while firing at a
// zombie in front of the shooter.
void runBossBehind(shuttle::Catalog catalog) {
    auto level = catalog.levels.at("beach_19");
    for (auto& stage : catalog.bosses.at(level.id).stages) {
        stage.summons.clear();
    }
    catalog.zombies.at("basic")["hp"] = 5000;
    catalog.zombies.at("basic")["speed"] = 0;
    level.sun = 10000;
    // Move the Zomboss to the middle of the lawn and drop its reserved columns,
    // so a shooter can legally stand in front of it (the audit fixture's shape).
    auto& definition = catalog.bosses.at(level.id);
    definition.spawnColumn = 4;
    definition.reservedColumns = 0;
    const int lane = definition.spawnRow;
    level.waves = {shuttle::WaveDefinition{0.0, false,
                                           {shuttle::ZombieSpawn{std::string{"basic"}, lane, {}}}, 0}};
    shuttle::Battle battle(catalog, level, 29, [](const nlohmann::json&) {});
    for (int card = 0; card < 3; ++card) {
        (void)battle.toggleCard(card);
    }
    battle.start();
    const double before = battle.boss().hp;
    require(battle.plant(1, lane, 7), "Could not plant to the right of the Zomboss");
    for (int tick = 0; tick < 90; ++tick) {
        battle.step();
    }
    require(battle.boss().hp == before,
            "Peas fired from behind the Zomboss still damaged it by " +
                std::to_string(static_cast<int>(before - battle.boss().hp)));
    std::cout << "boss_behind=none\n";
}


// The ordering rule itself: same tick, both candidates on the segment, the nearer one
// wins whatever class it belongs to. Ties stay deterministic.
void runContactOrder() {
    using shuttle::detail::Contact;
    using shuttle::detail::firstContact;
    require(!firstContact({}).has_value(), "An empty candidate set produced a hit");
    const std::vector<Contact> zombieFirst{{7, true, 4.0}, {9, false, 3.9}};
    require(firstContact(zombieFirst)->id == 9, "A Zomboss outranked a nearer zombie");
    const std::vector<Contact> bossFirst{{7, true, 3.0}, {9, false, 4.2}};
    require(firstContact(bossFirst)->id == 7, "A farther zombie outranked a nearer Zomboss");
    const std::vector<Contact> tieSameClass{{8, false, 4.0}, {5, false, 4.0}};
    require(firstContact(tieSameClass)->id == 5, "A distance tie did not fall back to the lower id");
    const std::vector<Contact> tieMixed{{8, true, 4.0}, {5, false, 4.0}};
    require(firstContact(tieMixed)->id == 5, "A mixed-class tie did not prefer the zombie");
}


void runContactWindow() {
    using shuttle::detail::segmentEntry;
    // Segment [3.9, 4.0167]. A Zomboss edge at 3.95 is entered part way through; a
    // zombie centred at 4.2 is entered later still; a body ending at 3.8 is behind
    // the muzzle and never touched.
    const auto bossEntry = segmentEntry(3.9, 4.0167, 4.45 - 0.5, 4.45 + 0.5);
    require(bossEntry && *bossEntry > 0.0 && *bossEntry < 1.0, "A body ahead was not entered");
    const auto behind = segmentEntry(3.9, 4.0167, 3.1, 3.8);
    require(!behind, "A body behind the muzzle was reported as a contact");
    // A muzzle already inside the body touches it at 0, which the old near-edge
    // filter excluded: that is exactly the zombie a projectile flew through.
    const auto inside = segmentEntry(3.9, 4.0167, 3.6, 4.4);
    require(inside && *inside == 0.0, "A muzzle inside the body did not enter at 0");
    const auto reversed = segmentEntry(4.0167, 3.9, 3.6, 4.4);
    require(reversed && *reversed == 0.0, "The reversed segment lost the overlap");
    // The review's numbers: shot 3.9 -> 4.0167, a zombie centred at 3.9 (muzzle
    // already inside its span) and a Zomboss centred at 4.5. The zombie is entered
    // at 0 and must win; the Zomboss is entered part way through.
    const auto zombieAt = segmentEntry(3.9, 4.0167, 3.9 - 0.5, 3.9 + 0.5);
    const auto bossAt = segmentEntry(3.9, 4.0167, 4.5 - 0.5, 4.5 + 0.5);
    require(zombieAt && *zombieAt == 0.0, "A zombie the muzzle overlaps was not entered at 0");
    require(bossAt && *bossAt > 0.0, "The Zomboss behind it was not entered later");
    const std::array<shuttle::detail::Contact, 2> both{{{1, false, 3.9 + 0.0 * (4.0167 - 3.9)},
                                                        {9, true, 3.9 + *bossAt * (4.0167 - 3.9)}}};
    const auto ordered = shuttle::detail::firstContact(both);
    require(ordered && ordered->id == 1, "Ordering no longer prefers the earlier entry");
}


void runMuzzleOverlap(shuttle::Catalog catalog, const shuttle::LevelDefinition& base) {
    // Stage a projectile that starts inside a body: the shooter sits at column 8 and
    // the zombie walks onto it, so the muzzle is inside the zombie's span while peas
    // still fire. A near-edge-only test skips every one of those peas.
    auto probe = customLevel(base);
    probe.deck = {"peashooter"};
    probe.waves = {shuttle::WaveDefinition{0.0, false, {{"basic", 2, {}}}, 0}};
    probe.sun = 10000;
    auto& basic = catalog.zombies.at("basic");
    basic["hp"] = 5000;
    basic["speed"] = 0.5;
    std::vector<nlohmann::json> events;
    shuttle::Battle battle(catalog, probe, 37,
                           [&events](const nlohmann::json& event) { events.push_back(event); });
    require(battle.toggleCard(0), "Could not select the peashooter");
    battle.start();
    require(battle.plant(0, 2, 8), "Could not plant at the muzzle column");
    for (int i = 0; i < 900; ++i) {
        battle.step();
    }
    int hits = 0;
    for (const auto& event : events) {
        if (event.value("event", std::string{}) == "zombie_damaged" &&
            event.value("source", std::string{}) == "pea") {
            ++hits;
        }
    }
    require(hits > 0, "Peas fired from inside a zombie never damaged it");
}

void runBossBodyOrder() {
    // The regression that motivated edge measurement: a 3.9 -> 4.0167 step against
    // a Zomboss whose edge is 4.0 and a zombie centred at 4.1. The zombie body
    // starts at 3.6, so it is hit first.
    const std::vector<shuttle::detail::Contact> contacts = {{1, false, 4.1 - 0.5}, {9, true, 4.5 - 0.5}};
    const auto hit = shuttle::detail::firstContact(contacts);
    require(hit.has_value() && !hit->boss && hit->id == 1,
            "A shot reached the Zomboss before the zombie body in front of it");
}

void runFrontShield(shuttle::Catalog catalog) {
    shuttle::LevelDefinition level = catalog.levels.at("beach_19");
    level.sun = 10000;
    level.waves = {shuttle::WaveDefinition{0.0, false, {}, 0}};
    level.extra.erase("wave_timing");
    auto& definition = catalog.bosses.at(level.id);
    definition.spawnRow = 2;
    definition.spawnColumn = 4;
    definition.reservedColumns = 0;
    shuttle::BossSummon summon;
    summon.kind = shuttle::BossSummon::Kind::drop;
    summon.weight = 1.0;
    summon.columnStart = 3;
    summon.columnEnd = 3;
    summon.minCount = 1;
    summon.maxCount = 1;
    summon.zombies = {"basic"};
    summon.zombieWeights = {1.0};
    summon.spawnDelay = 0.0;
    for (auto& stage : definition.stages) {
        stage.hitPoints = 100000;
        stage.idleMin = 0.0;
        stage.idleMax = 0.0;
        stage.summons = {summon};
    }
    catalog.zombies.at("basic")["hp"] = 99980;
    catalog.zombies.at("basic")["speed"] = 0;
    std::vector<nlohmann::json> events;
    shuttle::Battle battle(catalog, level, 43, [&](const nlohmann::json& event) { events.push_back(event); });
    for (int card = 0; card < 2; ++card) (void)battle.toggleCard(card);
    require(battle.start(), "The shield fixture did not start");
    require(battle.plant(1, 2, 0), "Could not plant the peashooter");
    for (int tick = 0; tick < 900; ++tick) battle.step();
    require(battle.boss().hp == 100000.0, "The Zomboss lost hit points behind a zombie");
    const bool zombieHit = std::ranges::any_of(events, [](const nlohmann::json& event) {
        return event.value("event", "") == "zombie_damaged" && event.value("source", "") == "pea";
    });
    require(zombieHit, "The front zombie never took a pea");
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: targeting_test <content>");
        const auto catalog = shuttle::loadCatalog(argv[1]);
        runIdentity(catalog);
        runBossReach(catalog);
        runDeterminism(catalog);
        runBossTiming(catalog);
        runContactOrder();
            runContactWindow();
        runMuzzleOverlap(catalog, catalog.levels.at("frontyard_1"));
        runBossBodyOrder();
    runFrontShield(catalog);
        runBossBehind(catalog);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
