#pragma once

#include <filesystem>
#include <string>

namespace shuttle {

// The no-argument desktop route opens the sample this build designs itself. Explicit
// commands keep their own meanings: --play-first still opens the curated imported battle.
inline constexpr const char* kDesktopEntry = "original_yard_1";

void runFirstBattle(const std::filesystem::path& content, const std::filesystem::path& save, bool smoke,
                    const std::string& levelId = "frontyard_1");
// Renders one frame with a plant of every implemented behaviour already planted,
// so a missing palette entry fails here instead of in a player's game.
void runPlantRenderSmoke(const std::filesystem::path& content);
void runRewardCardSmoke(const std::filesystem::path& content);
std::filesystem::path defaultSavePath();
std::filesystem::path bundledContentPath();

}
