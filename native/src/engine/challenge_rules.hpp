#pragma once

#include <cstdint>

namespace pvz::engine {

enum class ChallengeMode { none, courier, duel, guard, outsize, constellation, nursery };

struct ChallengeProgress {
    ChallengeMode mode = ChallengeMode::none;
    int current = 0;
    int target = 0;
    std::uint64_t remainingTicks = 0;
};

} // namespace pvz::engine
