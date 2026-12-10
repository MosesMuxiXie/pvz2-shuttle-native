#include "battle.hpp"
#include "replay.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using shuttle::Battle;
using nlohmann::json;

void require(bool condition, const char* message) {
    if (!condition) { throw std::runtime_error(message); }
}

void advance(Battle& battle, int ticks) {
    for (int i = 0; i < ticks; ++i) { battle.step(); }
}

void runSkills(shuttle::Catalog catalog, shuttle::LevelDefinition level) {
    catalog.zombies.at("basic")["hp"] = 1;
    catalog.zombies.at("basic")["speed"] = 0.5;
    catalog.zombies.at("conehead")["hp"] = 100000;
    catalog.zombies.at("conehead")["speed"] = 0;
    catalog.zombies.at("buckethead")["hp"] = 100000;
    catalog.zombies.at("buckethead")["speed"] = 4;
    catalog.plants.at("peashooter")["interval"] = 0.05;
    level.sun = 10000;
    level.waves = {{0, false, {{"basic", 1, {}}, {"basic", 1, {}}, {"basic", 1, {}},
                             {"basic", 1, {}}, {"basic", 1, {}}, {"basic", 1, {}}}, 6},
                   {18, false, {{"conehead", 1, {}}, {"buckethead", 2, {}}}, 0},
                   {300, false, {{"basic", 4, {}}}, 0}};
    level.extra.erase("wave_timing");
    std::vector<json> events;
    Battle battle(catalog, level, 1, [&](const json& event) { events.push_back(event); });
    require(!battle.usePlantfood(0, 0), "Plant food was used in the chooser");
    for (int card = 0; card < 4; ++card) { require(battle.toggleCard(card), "Could not select starter card"); }
    require(battle.start(), "Could not start plant-food fixture");
    require(battle.plant(0, 0, 0) && battle.plant(1, 1, 8), "Could not plant fixture seeds");
    require(!battle.usePlantfood(0, 0), "Plant food was used with an empty inventory");
    for (int i = 0; i < 360; ++i) {
        battle.step();
        while (!battle.plantfoodDrops().empty()) {
            const auto drop = battle.plantfoodDrops().front();
            require(battle.collectPlantfood(drop.row, drop.col), "Fixture food could not be picked up");
        }
    }
    require(battle.plantfood() == 6, "Could not obtain six source-backed drops");
    require(!battle.usePlantfood(-1, 0) && !battle.usePlantfood(3, 3) && battle.plantfood() == 6,
            "Invalid target consumed plant food");

    const auto sunflowerEvents = events.size();
    const int sunflowerStart = battle.tick();
    require(battle.usePlantfood(0, 0) && battle.plantfood() == 5, "Sunflower did not consume one food");
    require(!battle.usePlantfood(0, 0) && battle.plantfood() == 5, "Active sunflower accepted another food");
    advance(battle, 34);
    require(std::ranges::none_of(events, [](const auto& event) {
                return event.at("event") == "sun_dropped" && event.at("source") == "plantfood";
            }), "Sunflower produced sun before its first use_special frame");
    advance(battle, 566);
    int burstSunCount = 0, burstSunAmount = 0;
    for (std::size_t i = sunflowerEvents; i < events.size(); ++i) {
        const auto& event = events[i];
        if (event.at("event") == "sun_dropped" && event.at("source") == "plantfood") {
            ++burstSunCount;
            burstSunAmount += event.at("amount").get<int>();
            const int offsets[] = {35, 43, 51};
            require(burstSunCount <= 3 && event.at("tick").get<int>() == sunflowerStart + offsets[burstSunCount - 1],
                    "Sunflower drops did not follow the three PAM use_special frames");
        }
    }
    require(burstSunCount == 3 && burstSunAmount == 150, "Sunflower counter permits only three 50-sun items");

    const auto shotsBegin = events.size();
    const int startedAt = battle.tick();
    require(battle.usePlantfood(1, 8), "Peashooter food was rejected");
    require(!battle.usePlantfood(1, 8) && battle.plantfood() == 4, "An active burst consumed food twice");
    advance(battle, 120);
    std::vector<int> shotTimes;
    for (std::size_t i = shotsBegin; i < events.size(); ++i) {
        const auto& event = events[i];
        if (event.at("event") == "plantfood_projectile") {
            require(event.at("damage") == 20, "Plant-food pea damage differs from PeaDefault");
            shotTimes.push_back(event.at("tick"));
        }
    }
    require(shotTimes.size() == 60 && shotTimes.front() >= startedAt && shotTimes.back() <= startedAt + 120,
            "Peashooter must fire sixty projectiles within two seconds");
    require(std::ranges::is_sorted(shotTimes), "Plant-food burst order is not stable");
    advance(battle, 30);
    require(std::ranges::any_of(battle.shots(), [](const auto& shot) { return !shot.plantfood; }),
            "Normal peashooting did not resume after the burst");

    require(battle.plant(2, 2, 2), "Could not plant the wallnut");
    const auto nut = [&]() -> const Battle::Plant& {
        const auto found = std::ranges::find_if(battle.plants(), [](const auto& plant) { return plant.row == 2 && plant.col == 2; });
        require(found != battle.plants().end(), "Fixture wallnut disappeared");
        return *found;
    };
    for (int i = 0; i < 600 && nut().hp == 4000; ++i) { battle.step(); }
    require(nut().hp < 4000, "Fixture zombie did not damage the wallnut body");
    require(battle.usePlantfood(2, 2) && battle.plantfood() == 3, "Wallnut did not consume food");
    require(nut().hp == 4000 && nut().armor == 8000, "Wallnut must restore its body and gain 8000 shield");
    require(!battle.usePlantfood(2, 2) && battle.plantfood() == 3, "A full shield accepted a redundant food");
    advance(battle, 6);
    require(nut().hp == 4000 && nut().armor < 8000, "Shield must absorb damage before the body");
    require(battle.usePlantfood(2, 2) && battle.plantfood() == 2 && nut().armor == 8000,
            "A damaged shield must refresh to 8000 without stacking");

    require(battle.plant(3, 4, 1), "Could not plant the mine");
    const auto sun = battle.sun();
    const auto recharge = battle.cards()[3].availableAt;
    const auto mineBegin = events.size();
    const int mineUsedAt = battle.tick();
    require(battle.usePlantfood(4, 1) && battle.plantfood() == 1, "Mine food was rejected");
    require(battle.sun() == sun && battle.cards()[3].availableAt == recharge,
            "Mine duplicates changed seed cost or cooldown");
    require(!battle.usePlantfood(4, 1) && battle.plantfood() == 1, "Active mine accepted another food");
    advance(battle, 42);
    require(battle.plants().size() == 4, "Mine duplicated before its use_action frame");
    advance(battle, 1);
    std::vector<int> cloneRows;
    std::vector<int> cloneColumns;
    for (std::size_t i = mineBegin; i < events.size(); ++i) {
        const auto& event = events[i];
        if (event.at("event") == "plantfood_duplicate") {
            cloneRows.push_back(event.at("row"));
            cloneColumns.push_back(event.at("col"));
            require(event.at("col") >= 6 && event.at("col") <= 8,
                    "Each clone must try the rightmost range before falling back");
            require(!event.at("armed").get<bool>(), "A mine clone must fly before landing");
            require(event.at("tick") == mineUsedAt + 43, "Mine duplication missed its PAM use_action frame");
        }
    }
    require(cloneRows.size() == 2 && cloneRows[0] != cloneRows[1], "Two clones must prefer distinct eligible rows");
    require(battle.plants().size() == 6, "Mine food did not keep the source and create two clones");
    require(!battle.usePlantfood(cloneRows[0], cloneColumns[0]),
            "A flying mine accepted plant food");
    advance(battle, 59);
    require(std::ranges::none_of(events, [](const auto& event) { return event.at("event") == "plantfood_duplicate_landed"; }),
            "Mine clone landed before one second");
    advance(battle, 1);
    require(std::ranges::count_if(events, [](const auto& event) { return event.at("event") == "plantfood_duplicate_landed"; }) == 2,
            "Mine clones did not land after one second");
    for (const auto& plant : battle.plants()) {
        if (plant.card == 3 && plant.col >= 6) {
            require(plant.actionAt == mineUsedAt + 125, "Clone must finish its 22-frame rising animation before arming");
        }
        if (plant.card == 3 && plant.row == 4 && plant.col == 1) {
            require(plant.foodEndsAt == 0 && plant.actionAt == mineUsedAt + 92,
                    "Source mine must arm only at the end of plantfood_off");
        }
    }
    require(battle.plants().size() == 6, "Mine plant food must not automatically detonate its source");
}

void runCrowdedMine(shuttle::Catalog catalog, shuttle::LevelDefinition level, int emptySlots) {
    catalog.zombies.at("basic")["hp"] = 1;
    catalog.zombies.at("basic")["speed"] = 0;
    catalog.plants.at("wallnut")["cooldown"] = 0;
    level.sun = 10000;
    level.waves = {{0, false, {{"basic", 1, {}}}, 1}, {300, false, {{"basic", 4, {}}}, 0}};
    level.extra.erase("wave_timing");
    std::vector<json> events;
    Battle battle(catalog, level, 2, [&](const json& event) { events.push_back(event); });
    for (int card = 0; card < 4; ++card) { battle.toggleCard(card); }
    battle.start();
    require(battle.plant(1, 1, 8), "Could not place fixture donor shooter");
    advance(battle, 60);
    require(battle.collectPlantfood(1, 8), "Could not collect crowded-board food");
    battle.shovel(1, 8);
    require(battle.plant(3, 4, 1), "Could not place crowded source mine");
    for (int row = 0; row < Battle::rows; ++row) {
        for (int col = 0; col < Battle::columns; ++col) {
            if ((row == 4 && col == 1) || (row == 0 && col < emptySlots)) { continue; }
            require(battle.plant(2, row, col), "Could not fill crowded-board fixture");
        }
    }
    const int usedAt = battle.tick();
    require(battle.usePlantfood(4, 1) && battle.plantfood() == 0, "Crowded mine activation failed");
    advance(battle, 43);
    require(battle.plants().size() == 45, "Mine duplicates overlapped a plant or left an eligible square empty");
    int copies = 0;
    for (const auto& event : events) {
        if (event.at("event") == "plantfood_duplicate") {
            ++copies;
            require(event.at("row") == 0 && event.at("col") < emptySlots && event.at("tick") == usedAt + 43,
                    "Crowded duplicates did not use remaining fallback squares");
        }
    }
    require(copies == emptySlots, "Mine must create only as many clones as eligible squares allow");
}
}

void runWarmup(shuttle::Catalog catalog, shuttle::LevelDefinition level) {
    // The PF_on warm-up is data-driven: a shooter with 30 frames of delay must
    // stay silent until then and still fire its whole magazine afterwards.
    catalog.plants.at("peashooter")["interval"] = 0.05;
    catalog.zombies.at("basic")["hp"] = 1;
    catalog.zombies.at("basic")["speed"] = 0.0;
    level.sun = 10000;
    // A trailing wave keeps the level playing while the drops are collected: a
    // cleared lawn settles the battle and freezes further collection.
    level.waves = {{{0, false, {{"basic", 2, {}}}, 6}, {600, false, {{"basic", 1, {}}}, 0}}};
    level.extra.erase("wave_timing");
    catalog.plants.at("peashooter")["plantfood_ability"]["delay_ticks"] = 30;
    std::vector<nlohmann::json> events;
    shuttle::Battle battle(catalog, level, 3, [&](const nlohmann::json& event) { events.push_back(event); });
    for (int card = 0; card < 4; ++card) {
        battle.toggleCard(card);
    }
    require(battle.start(), "Warm-up level refused to start");
    require(battle.plant(1, 2, 0), "Warm-up peashooter was not planted");
    for (int tick = 0; tick < 400 && battle.plantfood() == 0; ++tick) {
        battle.step();
        while (!battle.plantfoodDrops().empty()) {
            const auto drop = battle.plantfoodDrops().front();
            if (!battle.collectPlantfood(drop.row, drop.col)) {
                break;
            }
        }
    }
    require(battle.plantfood() > 0, "Warm-up fixture collected no plant food");
    require(battle.usePlantfood(2, 0), "Warm-up plant food was refused");
    const int startedAt = battle.tick();
    const auto quietBase = events.size();
    for (int tick = 0; tick < 30; ++tick) {
        battle.step();
    }
    for (std::size_t index = quietBase; index < events.size(); ++index) {
        if (events[index].value("event", std::string{}) == "plantfood_projectile") {
            throw std::runtime_error("Warm-up shooter fired before its PF_on frames");
        }
    }
    const auto before = events.size();
    for (int tick = 0; tick < 400; ++tick) {
        battle.step();
    }
    int fired = 0;
    for (std::size_t index = before; index < events.size(); ++index) {
        if (events[index].value("event", std::string{}) == "plantfood_projectile") {
            ++fired;
        }
    }
    require(fired == 60, "Warm-up burst did not fire its full magazine");
    require(battle.tick() >= startedAt + 30, "Warm-up ended before its delay passed");
}


// The shipped sidecar is the authority for release behaviour: the burst must
// start exactly delay_ticks after the food is applied and still emit one
// projectile per configured count.
void runShippedBurst(shuttle::Catalog catalog, shuttle::LevelDefinition level) {
    try {
        const auto& plantDefinition = catalog.plants.at("peashooter");
        const auto ability = plantDefinition.at("plantfood_ability");
        const int delay = ability.value("delay_ticks", 0);
        const int count = ability.value("projectiles", 0);
        require(count > 0, "Shipped peashooter plant food has no projectile count");
        catalog.plants.at("peashooter")["interval"] = 0.05;
        auto& basic = catalog.zombies.at("basic");
        basic["hp"] = 1;
        basic["speed"] = 0.3;
        level.sun = 10000;
        level.waves = {shuttle::WaveDefinition{0.0, false, {shuttle::ZombieSpawn{std::string{"basic"}, 2, {}}}, 1},
                       shuttle::WaveDefinition{600.0, false, {shuttle::ZombieSpawn{std::string{"basic"}, 1, {}}}, 0}};
        level.extra.erase("wave_timing");
        std::vector<nlohmann::json> events;
        shuttle::Battle battle(catalog, level, 9, [&](const nlohmann::json& event) { events.push_back(event); });
        for (int i = 0; i < 4; ++i) battle.toggleCard(i);
        require(battle.start(), "Shipped burst level refused to start");
        require(battle.plant(1, 2, 0), "Could not plant the shipped peashooter");
        for (int i = 0; i < 420; ++i) {
            battle.step();
            while (!battle.plantfoodDrops().empty()) {
                const auto drop = battle.plantfoodDrops().front();
                battle.collectPlantfood(drop.row, drop.col);
            }
        }
        require(battle.plantfood() > 0, "Shipped burst run collected no plant food");
        const int startedAt = battle.tick();
        require(battle.usePlantfood(2, 0), "Shipped burst refused the plant food");
        for (int i = 0; i < delay + 150; ++i) battle.step();
        int shots = 0;
        int first = -1;
        for (const auto& event : events) {
            if (event.value("event", std::string{}) != "plantfood_projectile") continue;
            ++shots;
            if (first < 0) first = event.value("tick", 0);
        }
        const std::string fired = "Shipped burst fired " + std::to_string(shots) + " of " + std::to_string(count);
        require(shots == count, fired.c_str());
        // The burst is quantised by the shipped count over its configured window:
        // with 60 peas in 120 frames the first pea leaves one frame after the
        // delay ends. Assert the window instead of a single frame so a change in
        // the shipped numbers cannot silently pass.
        const std::string timing = "Shipped burst started at frame " + std::to_string(first) + " after delay " + std::to_string(delay);
        require(first >= startedAt + delay + 1 && first <= startedAt + delay + 2, timing.c_str());
    } catch (const std::exception&) {
        throw;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else

int main(int argc, char** argv) {
#endif
    try {
        require(argc == 2, "Expected content directory");
        const std::filesystem::path content(argv[1]);
        const auto catalog = shuttle::loadCatalog(content);
        const auto level = shuttle::loadLevelDefinition(content / "native" / "frontyard_1.json", catalog);
        runSkills(catalog, level);
        runWarmup(catalog, level);
        runShippedBurst(catalog, level);

        for (int emptySlots = 0; emptySlots <= 2; ++emptySlots) { runCrowdedMine(catalog, level, emptySlots); }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
