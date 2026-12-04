#pragma once

// Evaluate achievements against world records, settled battle milestones, and the daily ledger.
// Rows lacking a verifiable condition use the localized description in their status.

#include "progress.hpp"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pvz::meta {

/// The local verdict for one achievement row.
struct LocalRule {
    /// A rule exists and the save can answer it.
    bool known = false;
    /// `current >= target`; always false when `target == 0` (no target to reach).
    bool done = false;
    int current = 0;
    /// 0 when the target is not knowable locally (no shipped level count for that world). The
    /// screen prints `current（目标未知）` in that case instead of a made-up number.
    int target = 0;
    /// What is counted and where the rule comes from; empty when `known == false`.
    std::string rule;
    /// Why the save cannot answer it; empty when `known == true`.
    std::string unknown;
};

/// Level count per world id, read from the generated level tables that ship in this tree:
/// `level_mechanics.json` first (its `levels` object covers all 1809 shipped levels),
/// `minigames.json` as the fallback. The id shape is `<world>_<number>`, so the world is the key
/// with the trailing `_<digits>` removed. An empty map means neither table was readable, which
/// makes the world-complete targets unknown instead of guessed.
std::map<std::string, int> worldLevelCounts(const std::filesystem::path& generatedDir);

/// The verdict for one row. `description` is the row's localised `descKey` text (pass an empty
/// string when the localisation table is missing); it is only used in the `unknown` reason.
LocalRule ruleFor(const std::string& id, const std::string& description,
                  const Progress& progress, const std::map<std::string, int>& worldLevels);

/// One counter `Progress` can answer, with the sentence that says where the number comes from.
struct LocalCounter {
    std::string name;
    int current = 0;
    std::string rule;
};

/// The five counters this task asks the local side to cover: cleared levels, total stars, coins,
/// keys, unlocked plants. Always five entries, always in that order.
std::vector<LocalCounter> localCounters(const Progress& progress,
                                       const std::map<std::string, int>& worldLevels);

}  // namespace pvz::meta
