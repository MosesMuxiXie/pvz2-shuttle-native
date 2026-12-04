#pragma once

#include "catalog.hpp"
#include "progress.hpp"

#include <array>
#include <chrono>
#include <cstdio>
#include <string_view>

namespace pvz {

enum class OfflineRule { reserve, switchback, savings, light };

struct OfflineTrial {
    const char* id;
    const char* title;
    const char* rule;
    int coins;
    OfflineRule mode;
    bool episode = false;
};

inline constexpr std::array kOfflineTrials{
    OfflineTrial{"trial_reserve", "余粮防线", "固定预算，阳光不会从天上落下", 400, OfflineRule::reserve},
    OfflineTrial{"trial_switchback", "折返小径", "三条窄道，来袭路线交替", 450, OfflineRule::switchback},
    OfflineTrial{"trial_savings", "积蓄上限", "阳光储备上限 175，需要持续补给", 500, OfflineRule::savings},
    OfflineTrial{"trial_light", "拾光计时", "35 秒内拾取 7 份阳光", 350, OfflineRule::light},
};

inline constexpr std::array kEpisodeStages{
    OfflineTrial{"trial_episode_reserve", "断粮岗哨", "用 500 阳光守住四波攻势", 0, OfflineRule::reserve, true},
    OfflineTrial{"trial_episode_switchback", "窄径巡守", "在三条窄道打退第五波铁桶敌军", 0, OfflineRule::switchback, true},
    OfflineTrial{"trial_episode_savings", "余晖仓库", "在 150 阳光上限内守过五波", 0, OfflineRule::savings, true},
};

inline constexpr char kOfflineCheckIn[] = "LOCAL_CHECK_IN";
inline constexpr char kOfflineEpisode[] = "LOCAL_WEEKLY_EPISODE";
inline constexpr char kOfflineWeeklySpotlight[] = "LOCAL_WEEKLY_SPOTLIGHT";

// Call only after validating the civil date. Use a Monday epoch so the weekly rotation
// has the same seven-day periods on both sides of 1970.
inline std::chrono::sys_days offlineCivilDay(const std::string& day) {
    using namespace std::chrono;
    return sys_days{year(std::stoi(day.substr(0, 4))) / month(std::stoi(day.substr(5, 2))) /
                    std::chrono::day(std::stoi(day.substr(8, 2)))};
}

template <std::size_t Size>
inline std::size_t rotationIndex(int period, const std::array<OfflineTrial, Size>&) {
    const int count = static_cast<int>(Size);
    return static_cast<std::size_t>((period % count + count) % count);
}

struct OfflineSchedule {
    std::string weekStart;
    const char* episodeTheme = "";
    const OfflineTrial* featured = nullptr;
    const OfflineTrial* weekly = nullptr;
    std::array<const OfflineTrial*, kEpisodeStages.size()> stages{};
};

inline OfflineSchedule offlineSchedule(const std::string& day) {
    if (!validCalendarDay(day)) return {};
    using namespace std::chrono;
    const auto today = offlineCivilDay(day);
    const auto monday = today - days(weekday(today).iso_encoding() - 1);
    const year_month_day weekStart(monday);
    char key[16]{};
    std::snprintf(key, sizeof(key), "%04d-%02u-%02u", int(weekStart.year()),
                  unsigned(weekStart.month()), unsigned(weekStart.day()));
    const auto week = static_cast<int>((monday - sys_days{1970y / January / 5}).count() / 7);
    OfflineSchedule schedule;
    schedule.weekStart = key;
    schedule.featured = &kOfflineTrials[rotationIndex(static_cast<int>(today.time_since_epoch().count()),
                                                      kOfflineTrials)];
    schedule.weekly = &kOfflineTrials[rotationIndex(week, kOfflineTrials)];
    constexpr std::array episodeThemes{"断粮巡防", "岔路巡防", "储备巡防"};
    schedule.episodeTheme = episodeThemes[rotationIndex(week, kEpisodeStages)];
    for (std::size_t stage = 0; stage < schedule.stages.size(); ++stage)
        schedule.stages[stage] = &kEpisodeStages[rotationIndex(week + static_cast<int>(stage),
                                                            kEpisodeStages)];
    return schedule;
}

inline const OfflineTrial* findOfflineTrial(std::string_view id) {
    for (const auto& trial : kOfflineTrials) {
        if (trial.id == id) return &trial;
    }
    for (const auto& trial : kEpisodeStages) {
        if (trial.id == id) return &trial;
    }
    return nullptr;
}

inline int offlineEpisodeWins(const Progress& progress, const OfflineSchedule& schedule,
                              const std::string& day) {
    if (schedule.weekStart.empty()) return 0;
    int wins = 0;
    for (const auto* stage : schedule.stages) {
        bool won = false;
        for (auto it = progress.daily.lower_bound(schedule.weekStart);
             it != progress.daily.end() && it->first <= day; ++it) {
            if (it->second.trialWins.contains(stage->id)) {
                won = true;
                break;
            }
        }
        if (!won) break;
        ++wins;
    }
    return wins;
}

inline bool recordOfflineTrialWin(Progress& progress, std::string_view id, const std::string& day,
                                  const BattleOutcome& outcome) {
    const auto* trial = findOfflineTrial(id);
    if (!outcome.won || !validCalendarDay(day) || !trial) return false;
    if (trial->episode) {
        const auto schedule = offlineSchedule(day);
        const auto stage = static_cast<std::size_t>(offlineEpisodeWins(progress, schedule, day));
        if (stage == schedule.stages.size() || schedule.stages[stage] != trial) return false;
    }
    return progress.daily[day].trialWins.emplace(id).second;
}

inline LevelDefinition makeOfflineTrial(const OfflineTrial& trial, const std::string& day,
                                        const std::filesystem::path& contentRoot) {
    LevelDefinition level;
    level.id = trial.id;
    level.title = trial.title;
    level.world = "frontyard";  // Use the ordinary land board and its music.
    level.file = contentRoot / "levels" / (level.id + ".json");
    level.rows = 3;
    level.cols = 8;
    level.seedBank = 3;
    level.deck = {"sunflower", "peashooter", "wallnut"};
    level.sun = 125;
    if (trial.mode == OfflineRule::light) {
        level.deck.clear();
        level.sun = 0;
        level.extra["offlineSunGoal"] = 7;
        level.extra["offlineTimeLimit"] = 35;
        return level;
    }
    const bool reserve = trial.mode == OfflineRule::reserve;
    const bool switchback = trial.mode == OfflineRule::switchback;
    if (reserve) {
        level.sun = 500;
        level.deck = {"peashooter", "wallnut"};
        level.extra["offlineSkySun"] = false;
    } else if (switchback) {
        level.cols = 7;
        level.sun = 200;
    } else {
        level.sun = trial.episode ? 150 : 175;
        level.extra["offlineSunCap"] = level.sun;
    }
    const int lane = validCalendarDay(day) ? (day[8] - '0') * 10 + (day[9] - '0') : 0;
    const int offset = lane % level.rows;
    level.waves = {
        {22, false, {{"basic", offset, {}}}},
        {14, false, {{"basic", (offset + 2) % level.rows, {}}}},
        {12, false, {{"basic", (offset + 1) % level.rows, {}},
                     {"conehead", offset, {}}}},
    };
    if (!reserve) {
        level.waves.push_back({16, false, {{"conehead", (offset + 2) % level.rows, {}},
                                          {"basic", (offset + 1) % level.rows, {}}}});
    }
    if (!reserve && !switchback) {
        level.waves[0].delay = 35;
        level.waves[1].delay = 22;
        level.waves[2].delay = 18;
        level.waves[3].delay = 18;
    }
    if (trial.episode) {
        level.waves.push_back({switchback ? 22.0 : 27.0, false,
                               {{switchback ? "buckethead" : "conehead", (offset + 2) % level.rows, {}},
                                {"basic", (offset + 1) % level.rows, {}}}});
    }
    return level;
}

}  // namespace pvz
