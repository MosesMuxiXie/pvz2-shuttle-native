#include "achievement_rules.hpp"

#include "achievements_view.hpp"  // starsInWorld / clearedInWorld: the two counting rules
#include "catalog.hpp"            // pathUtf8

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace pvz::meta {
namespace {

namespace fs = std::filesystem;

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool endsWith(const std::string& value, const std::string& suffix) {
    return value.size() > suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

/// `frontyard_12` -> `frontyard`, `beach_1` -> `beach`. Only a trailing `_<digits>` is removed:
/// a world id that itself ends in digits (`rift1a_7` -> `rift1a`) keeps its stem intact because
/// the digits after the last underscore are the level number.
std::string worldOf(const std::string& levelId) {
    const std::size_t underscore = levelId.rfind('_');
    if (underscore == std::string::npos || underscore + 1 >= levelId.size()) return levelId;
    for (std::size_t i = underscore + 1; i < levelId.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(levelId[i]))) return levelId;
    }
    return levelId.substr(0, underscore);
}

std::map<std::string, int> countsFrom(const fs::path& file) {
    std::map<std::string, int> counts;
    if (!fs::is_regular_file(file)) return counts;
    std::ifstream in(file, std::ios::binary);
    if (!in) return counts;
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    Json document;
    try {
        document = Json::parse(text);
    } catch (const std::exception&) {
        return counts;  // a broken table makes the target unknown; it must not fail the screen
    }
    if (!document.is_object()) return counts;
    const auto levels = document.find("levels");
    if (levels == document.end() || !levels->is_object()) return counts;
    for (auto it = levels->begin(); it != levels->end(); ++it) {
        ++counts[lower(worldOf(it.key()))];
    }
    return counts;
}

/// id -> world, for the rows whose own description names a world. Every entry cites the
/// description it was read from (they are in `lawn_strings.json`, i.e. shipped local data):
///   OFF_THE_GREEN        "完成教学关卡"          -> frontyard (the tutorial levels are frontyard_*)
///   FUTURE_COMPLETE      "完成未来世界"          -> future
///   WAVE_GOODBYE         "完成巨浪海滩"          -> beach
///   ICEAGE_MELTDOWN      "完成极寒冰窟全部关卡"  -> iceage
///   EIGHTIES_DROP_THE_MIC "完成炫光魔音游，B 面"  -> eighties
/// Deliberately absent: OUT_OF_DARKNESS ("完成复兴时代"). No world id in `content/worlds.json`
/// is unambiguously that name (the candidates are `steam` and `renai`), so the row stays
/// `unknown` with that sentence as its reason rather than being mapped by guess.
const std::pair<const char*, const char*>* worldCompleteTable() {
    static const std::pair<const char*, const char*> kTable[] = {
        {"OFF_THE_GREEN", "frontyard"},
        {"FUTURE_COMPLETE", "future"},
        {"WAVE_GOODBYE", "beach"},
        {"ICEAGE_MELTDOWN", "iceage"},
        {"EIGHTIES_DROP_THE_MIC", "eighties"},
    };
    return kTable;
}

constexpr std::size_t kWorldCompleteCount = 5;

std::string quoteDescription(const std::string& description) {
    if (description.empty()) {
        return "本地没有这一行的说明，metagame.json 也没有条件字段";
    }
    return "条件是关卡内动作（" + description + "），存档只记通关、星数与货币";
}

}  // namespace

std::map<std::string, int> worldLevelCounts(const fs::path& generatedDir) {
    if (generatedDir.empty()) return {};
    // level_mechanics.json lists every shipped level (1809); minigames.json lists the 813 that
    // carry a minigame. Mechanics first so a world that only appears there still gets a count.
    std::map<std::string, int> counts = countsFrom(generatedDir / "level_mechanics.json");
    if (!counts.empty()) return counts;
    return countsFrom(generatedDir / "minigames.json");
}

LocalRule ruleFor(const std::string& id, const std::string& description, const Progress& progress,
                  const std::map<std::string, int>& worldLevels) {
    LocalRule verdict;

    auto shipped = [&worldLevels](const std::string& world) {
        const auto it = worldLevels.find(world);
        return it == worldLevels.end() ? 0 : it->second;
    };

    // Family 1: `<WORLD>_STARS` - the save's star total for that world.
    if (endsWith(id, "_STARS")) {
        const std::string world = lower(id.substr(0, id.size() - std::string("_STARS").size()));
        const int stars = starsInWorld(progress, world);
        const int levels = shipped(world);
        verdict.known = true;
        verdict.current = stars;
        verdict.target = levels > 0 ? levels * 3 : 0;
        verdict.done = verdict.target > 0 && verdict.current >= verdict.target;
        verdict.rule = "@" + world + "_*.stars 求和（满星 = 本地关卡数 " + std::to_string(levels) +
                       " × 3）";
        return verdict;
    }

    // Family 2: the five rows whose description says "完成 <世界>".
    const auto* table = worldCompleteTable();
    for (std::size_t i = 0; i < kWorldCompleteCount; ++i) {
        if (id != table[i].first) continue;
        const std::string world = table[i].second;
        const int cleared = clearedInWorld(progress, world);
        const int levels = shipped(world);
        verdict.known = true;
        verdict.current = cleared;
        verdict.target = levels;
        verdict.done = verdict.target > 0 && verdict.current >= verdict.target;
        verdict.rule = "@" + world + "_* 已通关数 / 本地关卡数 " + std::to_string(levels);
        return verdict;
    }

    // Family 3: nothing else. The row's condition is an in-level stunt, and the save records no
    // per-level event - say which condition made it unanswerable instead of deferring to a
    // remote authority.
    verdict.known = false;
    verdict.unknown = quoteDescription(description);
    return verdict;
}

std::vector<LocalCounter> localCounters(const Progress& progress,
                                       const std::map<std::string, int>& worldLevels) {
    (void)worldLevels;
    std::vector<LocalCounter> counters;
    counters.push_back({"clearedLevels", progress.clearedLevels(), "Progress::clearedLevels()"});
    counters.push_back({"totalStars", progress.totalStars(), "Progress::totalStars()"});
    counters.push_back({"coins", progress.coins, "Progress::coins"});
    counters.push_back({"keys", progress.keys, "Progress::keys"});
    counters.push_back({"unlockedPlants", static_cast<int>(progress.unlockedPlants.size()),
                        "Progress::unlockedPlants.size()"});
    return counters;
}

std::string localToday() {
    if (const char* forced = std::getenv("PVZ_LOCAL_DATE")) {
        const std::string value(forced);
        if (!value.empty()) return value;
    }
    const std::time_t now = std::time(nullptr);
    if (now <= 0) return {};
    std::tm local{};
#if defined(_WIN32)
    if (localtime_s(&local, &now) != 0) return {};
#else
    if (localtime_r(&now, &local) == nullptr) return {};
#endif
    char buffer[16] = {};
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local) == 0) return {};
    return std::string(buffer);
}

}  // namespace pvz::meta
