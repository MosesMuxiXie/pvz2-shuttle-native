#pragma once

#include "catalog.hpp"
#include "engine/world.hpp"
#include "progress.hpp"

#include <algorithm>

namespace pvz {

inline engine::WorldOptions playerBattleOptions(const Progress& progress, bool enableGardenBoosts = false) {
    engine::WorldOptions options;
    options.plantLevels = progress.plantLevels;
    options.elements = true;
    options.laneVariants = true;
    options.plantFoodCapacity = 3 + std::clamp(progress.plantfoodSlots, 0, 2);
    options.startingPlantFood = progress.plantfoodRefresh ? 1 : 0;
    if (enableGardenBoosts) {
        for (const auto& [plant, count] : progress.gardenBoosts)
            if (count > 0) options.gardenBoosts.insert(plant);
    }
    return options;
}

struct BattleLoadout {
    std::vector<std::string> offered;
    std::vector<std::string> selected;
    std::size_t capacity = 1;

    void toggle(const std::string& plant) {
        const auto existing = std::find(selected.begin(), selected.end(), plant);
        if (existing != selected.end()) {
            selected.erase(existing);
        } else if (selected.size() < capacity &&
                   std::find(offered.begin(), offered.end(), plant) != offered.end()) {
            selected.push_back(plant);
        }
    }
};

inline BattleLoadout battleLoadout(const Catalog& catalog, const LevelDefinition& level,
                                    const std::vector<std::string>& startingDeck,
                                    const std::vector<std::string>& ownership) {
    BattleLoadout loadout;
    loadout.capacity = static_cast<std::size_t>(std::clamp(level.seedBank, 1, 8));
    const auto offer = [&](const std::string& id) {
        if (catalog.plants.contains(id) &&
            std::find(loadout.offered.begin(), loadout.offered.end(), id) == loadout.offered.end())
            loadout.offered.push_back(id);
    };
    for (const auto& id : startingDeck) {
        offer(id);
        if (std::find(loadout.selected.begin(), loadout.selected.end(), id) == loadout.selected.end())
            loadout.toggle(id);
    }
    for (const auto& id : ownership) offer(id);
    return loadout;
}

} // namespace pvz
