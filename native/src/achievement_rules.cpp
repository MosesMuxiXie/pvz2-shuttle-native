#include "achievement_rules.hpp"

#include "offline_trials.hpp"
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
    return "缺少可核对的事件或目标（" + description + "）";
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
    const auto counter = [](int current, int target, const char* rule) {
        return LocalRule{true, current >= target, current, target, rule, {}};
    };
    const auto& best = progress.bestBattle;
    if (id == "DRAGON_AGE") return counter(best.snapdragons, 10, "单局实际种植的火龙草数量");
    if (id == "EIGHTIES_BACK_FROM_THE_FUTURE_3") return counter(best.thymeWarps, 3, "单局实际种植的逆时草数量");
    if (id == "HIGH_FIVE") return counter(best.fedTallNuts, 5, "单局种植并喂食的不同高坚果数量");
    if (id == "SHELL_ON_WHEELS") return counter(best.wallNutOnCart ? 1 : 0, 1, "在矿车上种植坚果");
    if (id == "SPUDOW") return counter(best.potatoMineDefeat ? 1 : 0, 1, "土豆地雷的爆炸实际击败敌人");
    if (id == "LOCAL_SUN_HARVEST") return counter(best.sunPickups, 10, "单局实际拾取的阳光份数");
    if (id == "LOCAL_FIELD_MEDIC") return counter(best.distinctFedPlants, 3, "单局获得叶绿素的不同植物数量");
    if (id == "LOCAL_MOWER_READY")
        return counter(best.victoryWithMowersReady ? 1 : 0, 1, "至少用伤害击败一名敌人，保留全部小推车并取胜");
    if (id == "LOCAL_BARRAGE") return counter(best.winningDamageKills, 20, "获胜的单局中用伤害击败的敌人数量");
    if (id == "SASQUASH") {
        if (best.defeatedYeti) return counter(1, 1, "击败宝藏雪人");
        LocalRule unavailable;
        unavailable.unknown = "已能记录击败事件，当前战役缺少可进入的雪人遭遇";
        return unavailable;
    }
    if (id == "EIGHTIES_VOLUME_GOES_TO_SIXTEEN") {
        if (best.defeatedMetalGargantuar) return counter(1, 1, "击败重金属巨人");
        LocalRule unavailable;
        unavailable.unknown = "已能记录击败事件，当前战役缺少重金属巨人遭遇";
        return unavailable;
    }
    if (id == "LOCAL_FIRST_SUPPLY") {
        const bool collected = std::any_of(progress.daily.begin(), progress.daily.end(),
            [](const auto& day) { return day.second.supplyCollected; });
        return counter(collected ? 1 : 0, 1, "在商店领取一次本地补给");
    }
    if (id == "LOCAL_PACKET_COLLECTION") {
        return counter(lifetimeSeedPackets(progress), 40, "累计获得的种子包数量");
    }
    if (id == "LOCAL_TRIALS_ALL" || id == "LOCAL_TRIAL_FIRST") {
        std::set<std::string> won;
        for (const auto& [day, record] : progress.daily) {
            for (const auto& trial : kOfflineTrials)
                if (record.trialWins.contains(trial.id)) won.insert(trial.id);
        }
        const auto count = static_cast<int>(won.size());
        return counter(count, id == "LOCAL_TRIAL_FIRST" ? 1 : static_cast<int>(kOfflineTrials.size()),
                       "通关的不同离线挑战种类");
    }
    if (id == "LOCAL_GARDEN_FIRST") return counter(progress.gardenHarvests, 1, "在花园收获一次");
    if (id == "LOCAL_FIRST_EPISODE") {
        const int target = static_cast<int>(kEpisodeStages.size());
        int bestStage = 0;
        for (const auto& [day, record] : progress.daily) {
            if (record.trialWins.empty()) continue;
            bestStage = std::max(bestStage, offlineEpisodeWins(progress, offlineSchedule(day), day));
            if (bestStage >= target) break;
        }
        return counter(bestStage, target, "同一周内按顺序通过三局章节挑战");
    }
    if (id == "LOCAL_CHECK_IN_STREAK") {
        std::chrono::sys_days previous;
        int streak = 0;
        int longest = 0;
        for (const auto& [day, record] : progress.daily) {
            if (!record.claims.contains(kOfflineCheckIn) || !validCalendarDay(day)) continue;
            const auto current = offlineCivilDay(day);
            streak = streak && current - previous == std::chrono::days{1} ? streak + 1 : 1;
            longest = std::max(longest, streak);
            previous = current;
        }
        return counter(longest, 3, "存档中最长的连续签到天数");
    }
    if (id == "LOCAL_DAILY_THREE_DAYS") {
        int days = 0;
        for (const auto& [day, record] : progress.daily) {
            if (std::any_of(record.claims.begin(), record.claims.end(), [](const std::string& claim) {
                    return claim != kOfflineWeeklySpotlight && claim != kOfflineEpisode &&
                           claim != kOfflineCheckIn;
                })) ++days;
        }
        return counter(days, 3, "成功领取每日奖励的不同日期数");
    }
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

    // The remaining objectives need event evidence the save doesn't collect.
    verdict.known = false;
    verdict.unknown = quoteDescription(description);
    if (id == "OUT_OF_DARKNESS") verdict.unknown = "本地战役没有可确认对应的复兴时代关卡";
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


}  // namespace pvz::meta
