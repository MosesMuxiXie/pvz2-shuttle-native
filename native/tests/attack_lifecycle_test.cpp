#include "battle.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using shuttle::Battle;
using nlohmann::json;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

void volley(shuttle::Catalog catalog, int mode) {
    auto level = catalog.levels.at("frontyard_1");
    level.extra = json::object();
    level.sun = 10000;
    level.deck = {"gatling"};
    level.waves = {{0, false, {{"basic", 2, {}}}, 0}};
    catalog.zombies["basic"]["hp"] = 10000;
    catalog.zombies["basic"]["speed"] = 0;
    catalog.plants["gatling"]["cooldown"] = 0;
    const int sourceColumn = mode == 3 ? 8 : 0;
    if (mode == 3) {
        catalog.plants["gatling"]["hp"] = 1;
        catalog.zombies["basic"]["speed"] = 6;
        catalog.zombies["basic"]["eat_dps"] = 10000;
    }
    std::vector<int> ticks;
    Battle battle(catalog, level, 7, [&](const json& event) {
        if (event.at("event") == "projectile_spawned") ticks.push_back(event.at("tick"));
    });
    require(battle.toggleCard(0) && battle.start(), "Cannot start volley test");
    require(battle.plant(0, 2, sourceColumn), "Cannot plant source");
    battle.step(); battle.step();
    require(ticks.size() == 1 && !battle.shots().empty(), "First shot missing");
    if (mode == 1 || mode == 2) {
        require(battle.shovel(2, 0), "Cannot remove source");
        if (mode == 2) require(battle.plant(0, 2, 0), "Cannot replant at the same position");
    }
    while (battle.tick() < 22 && battle.phase() == Battle::Phase::playing) battle.step();
    require(battle.tick() >= 20, "Scenario ended before the queued volley was exercised");
    if (mode == 1) {
        require(ticks.size() == 1, "Removed source still emits its queued projectiles");
        require(!battle.shots().empty(), "Removing the source erased its in-flight shot");
    } else if (mode == 2) {
        require(ticks.size() == 5, "Replacement inherited the removed source's volley");
    } else if (mode == 3) {
        require(battle.plants().empty(), "The zombie never killed the source");
        require(ticks.size() == 1, "Dead source still emits its queued projectiles");
    } else {
        require(ticks == std::vector<int>({2,8,14,20}), "Uninterrupted volley timing changed");
    }
}

void rowAttack(shuttle::Catalog catalog, int attackRow) {
    auto level = catalog.levels.at("beach_19");
    level.extra = {{"boss", "test"}};
    level.sun = 10000;
    level.deck = {"jalapeno"};
    level.waves = {{0, false, {{"basic", 3, {}}}, 0}};
    auto& boss = catalog.bosses.at(level.id);
    boss.spawnRow = 3;
    boss.reservedColumns = 2;
    for (auto& stage : boss.stages) {
        stage.hitPoints = 10000;
        stage.idleMin = stage.idleMax = 1000;
        stage.summons.clear();
    }
    catalog.zombies["basic"]["hp"] = 10000;
    catalog.zombies["basic"]["speed"] = 0;
    Battle battle(catalog, level, 7);
    require(battle.toggleCard(0) && battle.start(), "Cannot start row test");
    require(battle.plant(0, attackRow, 0), "Cannot plant row attack");
    for (int i = 0; i < 120; ++i) battle.step();
    if (attackRow == 0) {
        require(battle.boss().hp == 10000, "Row0 attack damaged row3 boss");
        require(battle.zombies().at(0).hp == 10000, "Row0 attack damaged row3 zombie");
    } else {
        require(battle.boss().hp < 10000, "Same-row attack missed boss");
        require(battle.zombies().at(0).hp < 10000, "Same-row attack missed zombie");
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "Expected content and scenario");
        const auto catalog = shuttle::loadCatalog(std::filesystem::path(argv[1]));
        const auto mode = std::filesystem::path(argv[2]).string();
        if (mode == "volley") { volley(catalog, 0); volley(catalog, 1); volley(catalog, 2); volley(catalog, 3); }
        else { rowAttack(catalog, 0); rowAttack(catalog, 3); }
        std::cout << mode << " passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
