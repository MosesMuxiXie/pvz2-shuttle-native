// R01: a reward card must be pickable through the same decision the UI uses.
// These cases fail if selection only honours cards the player preselected.
#include "battle.hpp"
#include "catalog.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using shuttle::Battle;
using shuttle::Catalog;
using shuttle::LevelDefinition;

void require(bool ok, const std::string& what) {
    if (!ok) {
        throw std::runtime_error(what);
    }
}

LevelDefinition vaseBoard(const LevelDefinition& base) {
    auto level = base;
    level.vasebreaker = true;
    level.deck = {"sunflower"};
    level.sun = 0;
    level.waves.clear();
    level.extra.erase("wave_timing");
    level.extra["vases"] = nlohmann::json::array({{{"row", 1}, {"col", 2}, {"plant", "bonkchoy"}}});
    return level;
}

void runRewardSelection(const Catalog& catalog, const LevelDefinition& base) {
    Battle battle(catalog, vaseBoard(base), 5);
    require(!battle.canSelectCard(-1), "A negative card index answered selectable");
    require(!battle.canSelectCard(0), "An unearned card answered selectable");
    require(battle.start(), "The vasebreaker board refused to start");
    require(battle.breakVase(1, 2), "Could not open the seed jar");

    const int slot = static_cast<int>(battle.cards().size()) - 1;
    require(slot >= 0 && battle.cards()[slot].id == "bonkchoy", "The jar did not hand out its plant");
    require(!battle.cards()[slot].selected, "A reward card must not start selected");
    require(!battle.canSelectCard(slot + 1), "A card past the deck answered selectable");
    require(battle.canSelectCard(slot), "A reward card refused selection");

    // Picking up must not spend the reward.
    require(!battle.plant(slot, -1, 0), "The reward card planted outside the board");
    require(battle.canSelectCard(slot), "A refused planting spent the reward");
    require(battle.sun() == 0, "A refused planting charged sun");

    require(battle.plant(slot, 3, 4), "The reward card could not be planted on a free square");
    require(battle.plants().size() == 1, "The reward plant did not appear");
    require(battle.vases().size() == 1 && battle.vases().front().broken, "The jar should stay open");
    require(battle.sun() == 0, "The free planting charged sun");
    require(!battle.cards()[slot].selected, "Planting flipped the card's selected flag");
    require(!battle.canSelectCard(slot), "A spent reward still answered selectable");
    require(!battle.plant(slot, 0, 0), "A spent reward could be planted a second time");
}

void runSelectedCard(const Catalog& catalog, const LevelDefinition& base) {
    auto level = base;
    level.sun = 1000;
    level.waves.clear();
    level.extra.erase("wave_timing");
    Battle battle(catalog, level, 9);
    require(!battle.canSelectCard(0), "An unselected card answered selectable");
    require(battle.toggleCard(0), "Could not select the first card");
    require(battle.canSelectCard(0), "A selected card refused selection");
    require(battle.start(), "The board refused to start");
    require(battle.canSelectCard(0), "The selected card stopped being selectable");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: battle_input_test <content>\n";
        return 2;
    }
    try {
        const auto catalog = shuttle::loadCatalog(std::filesystem::path(argv[1]));
        const auto& base = catalog.levels.at("frontyard_1");
        runRewardSelection(catalog, base);
        runSelectedCard(catalog, base);
        std::cout << "reward_card=selectable selected_card=selectable\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
