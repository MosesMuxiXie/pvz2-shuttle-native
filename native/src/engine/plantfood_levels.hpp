#pragma once

#include "../catalog.hpp"
#include "plantfood.hpp"
#include <algorithm>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace pvz::engine {

struct LevelPlantFood {
    bool suppressPurchase = false;
    std::vector<std::pair<int, int>> waves;
};

inline const LevelPlantFood* plantFoodLevelFor(const std::string& id) {
    static const auto lookup = [] {
        std::map<std::string, LevelPlantFood> result;
        std::ifstream input(generatedDir() / "plantfood_levels.json", std::ios::binary);
        if (!input) return result;
        const auto document = Json::parse(input);
        if (document.value("format", 0) != 1) throw std::runtime_error("unsupported plant food level table");
        for (const auto& [id, row] : document.at("levels").items()) {
            LevelPlantFood setup;
            setup.suppressPurchase = row.value("suppressPurchase", false);
            for (const auto& wave : row.at("waves")) {
                if (!wave.is_array() || wave.size() != 2 || !wave[0].is_number_integer() || !wave[1].is_number_integer())
                    continue;
                const int index = wave[0].get<int>();
                const int quantity = std::clamp(wave[1].get<int>(), 0, 8);
                if (index > 0 && quantity > 0) setup.waves.emplace_back(index, quantity);
            }
            std::sort(setup.waves.begin(), setup.waves.end());
            result.emplace(id, std::move(setup));
        }
        return result;
    }();
    const auto it = lookup.find(id);
    return it == lookup.end() ? nullptr : &it->second;
}

} // namespace pvz::engine
