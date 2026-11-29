#pragma once

// S8-local: the local achievement rules.
//
// `native/generated/metagame.json` ships 53 achievement rows, every one carrying
// `serverOnly: true` and no threshold, counter or condition field anywhere. The rows are not
// therefore unverifiable: two local sources together are enough to settle most of them.
//
//   1. `Progress` (the save) records what the client can prove: cleared levels, stars per level,
//      coins, keys and unlocked plants.
//   2. `lawn_strings.json` (shipped in the OBB, local) carries each row's `descKey` in Chinese,
//      and that sentence *is* the condition: "完成狂野西部", "完成极寒冰窟全部关卡", ...
//
// So the screen stops saying "the server settles this" and asks what the save says. The rule
// families, one per source line:
//
//   * `<WORLD>_STARS` (`COWBOY_STARS`, `EGYPT_STARS`, `PIRATE_STARS`): sum of
//     `Progress::levels[].stars` over `<world>_*` ids; the target is 3 x the number of levels the
//     generated tree ships for that world (`level_mechanics.json` / `minigames.json`, both local).
//   * world-complete ids whose own description names a world - `OFF_THE_GREEN` (frontyard /
//     tutorial), `FUTURE_COMPLETE` (future), `WAVE_GOODBYE` (beach), `ICEAGE_MELTDOWN` (iceage),
//     `EIGHTIES_DROP_THE_MIC` (eighties): cleared `<world>_*` count against the shipped level
//     count. The mapping id -> world comes from the description, never from the id's spelling.
//   * counters the save can answer - cleared levels, total stars, coins, keys, unlocked plants -
//     published as `LocalCounter`. No shipped achievement id asks for one of them (checked
//     against all 53 ids and all 53 descriptions), so no counter is attached to a row: doing that
//     would invent a condition, which is exactly what the old `serverOnly` sentence refused to do.
//   * every other row (an in-level stunt: "用一株土豆地雷炸死一只僵尸") is `unknown`, with the
//     reason quoting the description that made it unverifiable.
//
// `unknown` is a verdict, not a deferral: it means "this save cannot answer it", which is a
// different statement from "a server has the answer".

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

/// Today's local date as `YYYY-MM-DD`, for the daily screen's calendar gate. `PVZ_LOCAL_DATE`
/// overrides it (tests and reproducible screenshots); an unreadable clock returns an empty
/// string, which the daily screen reports as "本地日历未知" instead of inventing a day.
std::string localToday();

}  // namespace pvz::meta
