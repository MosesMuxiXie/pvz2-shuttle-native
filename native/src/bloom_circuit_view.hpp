#pragma once

#include "bloom_circuit.hpp"
#include <filesystem>

namespace pvz {

struct BloomCircuitViewResult {
    BloomStatus status = BloomStatus::playing;
    std::uint64_t ticks = 0;
    bool quit = false;
};

BloomCircuitViewResult runBloomCircuitView(const std::filesystem::path& assetRoot, std::uint32_t seed,
                                           int levelIndex, const std::filesystem::path& preview = {},
                                           int frostGoal = 0);

} // namespace pvz
