#pragma once

#include <filesystem>
#include <vector>

namespace shuttle {

// A Windows install keeps `content/` beside the executable, and the shortcut that
// a player double-clicks passes no arguments and no working directory, so the
// location has to come from the executable instead of the process directory.
//
// PVZ_CONTENT_ROOT overrides the search for tests and for portable copies that
// keep the data elsewhere; it is checked first so a fixture tree never has to be
// copied next to a binary.
[[nodiscard]] std::vector<std::filesystem::path> contentCandidates(
    const std::filesystem::path& executable);

// First candidate that looks like a content root (plants.json and a levels
// directory). Throws with every place it looked when none does, because a silent
// fallback would run the game against half a tree.
[[nodiscard]] std::filesystem::path findContentRoot(const std::filesystem::path& executable);

}  // namespace shuttle
