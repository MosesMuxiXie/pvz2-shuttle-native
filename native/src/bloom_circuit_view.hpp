#pragma once

#include "bloom_circuit.hpp"
#include <filesystem>
#include <string>

namespace pvz {

struct BloomCircuitViewResult {
    BloomStatus status = BloomStatus::playing;
    std::uint64_t ticks = 0;
    bool quit = false;
    int points = 0;
    int target = 0;
    int movesLeft = 0;
    int frostedCells = 0;
    int frostGoal = 0;
    bool frostBonusEarned = false;
};

BloomCircuitViewResult runBloomCircuitView(const std::filesystem::path& assetRoot, std::uint32_t seed,
                                           int levelIndex, const std::filesystem::path& preview = {},
                                           int frostGoal = 0, const std::filesystem::path& contentRoot = {},
                                           const std::string& world = "chinesegarden");

} // namespace pvz
