#pragma once

#include "standalone_arcade.hpp"

#include <filesystem>
#include <string>

namespace pvz {

struct ArcadeViewResult {
    ArcadeStatus status = ArcadeStatus::playing;
    std::uint64_t ticks = 0;
    bool quit = false;
};

ArcadeViewResult runStandaloneArcadeView(const std::filesystem::path& assetRoot, ArcadeMode mode,
                                        std::uint32_t seed, int levelIndex,
                                        const std::filesystem::path& preview = {},
                                        ArcadeModifiers modifiers = {},
                                        const std::string& musicWorld = {},
                                        const std::filesystem::path& contentRoot = {});

} // namespace pvz
