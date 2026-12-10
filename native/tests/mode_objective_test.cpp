#include "battle.hpp"
#include "catalog.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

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

int countEvents(const std::vector<json>& events, const std::string& name) {
    int count = 0;
    for (const auto& event : events) {
        if (event.at("event") == name) {
            ++count;
        }
    }
    return count;
}

void runBossObjective(Catalog catalog) {
    auto level = customLevel(catalog.levels.at("beach_19"));
    // The probe is about the win condition, not about surviving the summons:
    // an idle Zomboss with an empty wave list must never end the level.
    for (auto& stage : catalog.bosses.at("beach_19").stages) {
        stage.summons.clear();
    }
    // An empty wave list is the probe from the audit: the lawn clears at once
    // while the Zomboss is still standing.
    level.waves = {shuttle::WaveDefinition{0.0, false, {}, 0}};
    std::vector<json> events;
    Battle battle(catalog, level, 3, [&](const json& event) { events.push_back(event); });
    for (int card = 0; card < static_cast<int>(battle.cards().size()); ++card) {
        battle.toggleCard(card);
    }
    require(battle.start(), "Boss level refused to start");
    require(battle.hasBoss() && battle.boss().active, "Boss level has no standing Zomboss");
    for (int tick = 0; tick < 900 && battle.phase() == Phase::playing; ++tick) {
        battle.step();
    }
    require(battle.phase() == Phase::playing,
            "Boss level was won while the Zomboss still stood");
    require(battle.boss().hp > 0, "Zomboss lost health without being shot");
    std::cout << "boss_objective=boss.hp=" << battle.boss().hp << '\n';
}

void runVaseObjective(const Catalog& catalog) {
    auto level = customLevel(catalog.levels.at("beach_69"));
    level.sun = 0;
    level.deck = {"sunflower"};
    // Two vases, one hidden plant each, so the board can be cleared on demand.
    level.extra["vases"] = json::array({
        {{"row", 0}, {"col", 0}, {"plant", "sunflower"}},
        {{"row", 1}, {"col", 1}, {"plant", "wallnut"}},
    });
    std::vector<json> events;
    Battle battle(catalog, level, 5, [&](const json& event) { events.push_back(event); });
    require(battle.vases().size() == 2, "Vase layout was not loaded");
    require(battle.start(), "Vasebreaker level refused to start without a selection");
    for (int tick = 0; tick < 600; ++tick) {
        battle.step();
    }
    require(battle.phase() == Phase::playing,
            "Vasebreaker level was won with every vase still closed");
    require(countEvents(events, "wave_scheduled") == 0,
            "Vasebreaker level still ran its placeholder wave list");

    require(battle.breakVase(0, 0), "First vase did not break");
    require(battle.phase() == Phase::playing, "One closed vase already ended the level");
    require(battle.breakVase(1, 1), "Second vase did not break");
    battle.step();
    require(battle.phase() == Phase::won, "Clearing the vases did not win the level");
    std::cout << "vase_objective=vases=" << battle.vases().size() << '\n';
}

void runVaseReward(const Catalog& catalog) {
    auto level = customLevel(catalog.levels.at("beach_69"));
    level.sun = 0;
    // The deck deliberately lacks the plant the vase hides.
    level.deck = {"sunflower"};
    level.extra["vases"] = json::array({
        {{"row", 2}, {"col", 3}, {"plant", "bonkchoy"}},
    });
    std::vector<json> events;
    Battle battle(catalog, level, 7, [&](const json& event) { events.push_back(event); });
    const auto startingCards = battle.cards().size();
    require(battle.start(), "Vasebreaker level refused to start");
    require(!battle.plant(0, 2, 3), "Planting onto a closed vase was allowed");
    require(battle.breakVase(2, 3), "Reward vase did not break");
    require(battle.cards().size() == startingCards + 1, "Reward plant did not gain a card");
    require(countEvents(events, "card_added") == 1, "Reward card was not announced");
    const auto slot = static_cast<int>(battle.cards().size()) - 1;
    require(battle.cards()[slot].id == "bonkchoy", "Reward card is not the hidden plant");
    require(battle.sun() == 0, "Breaking a vase charged sun");
    require(battle.plant(slot, 2, 3), "Free seed from a vase could not be planted");
    require(battle.sun() == 0, "Planting a free seed charged sun");
    require(battle.phase() == Phase::playing, "Planted reward ended the level early");
    std::cout << "vase_reward=slot=" << slot << '\n';
}

}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: mode_objective_test <content>");
        const auto catalog = shuttle::loadCatalog(argv[1]);
        runBossObjective(catalog);
        runVaseObjective(catalog);
        runVaseReward(catalog);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
