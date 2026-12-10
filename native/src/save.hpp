#pragma once

#include <filesystem>
#include <string>

namespace shuttle {

void importPythonSave(const std::filesystem::path& source, const std::filesystem::path& destination);
// Records a win for the level the player actually finished. The save keys are
// "world:zeroBasedIndex", so the one-based level index from the content entry
// is converted here and nowhere else.
void recordBattleWin(const std::filesystem::path& path, const std::string& world, int oneBasedLevelIndex);
void recordFirstBattleWin(const std::filesystem::path& path);

}
