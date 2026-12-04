#pragma once

#include "achievements_view.hpp"  // PageRange, humanizeGameKey
#include "progress.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace pvz::meta {

struct DailyRow {
    std::string id;
    std::string titleKey;
    std::string title;
    /// The sheet's target class (`BeatXAdventureLevelsQuestData`, ...); never empty.
    std::string targetType;
    /// `"2000 金币"`, `"10 宝石 + 1 金币"`, or `-` when the entry carries no reward.
    std::string reward;
    /// True when every reward amount can be credited to the local wallet.
    bool payable = false;
    int coins = 0;
    int gems = 0;
    int target = 0;
    std::string launchTrial;
    /// The sheet's own gate, kept so `applyLocalCalendar` can re-decide without re-reading JSON.
    bool disabled = false;
    bool open = true;
    /// Why the row is closed; empty when open.
    std::string reason;
};

struct DailyModel {
    std::vector<DailyRow> rows;
    int open = 0;
    /// S8-local: the local calendar day the verdicts were made for (`YYYY-MM-DD`), empty when no
    /// clock was readable.
    std::string date;
    std::string weekStart;
    /// `quests.tabs` length (2 in this data): reported so the screen cannot pretend the epic
    /// tab does not exist.
    int tabs = 0;
    std::filesystem::path source;

    /// Parses `metagame.json`. Throws `daily: <path>: <reason>` on a missing file, a non-object
    /// root, a non-array `quests.daily`, or an entry without `id`/`nameKey`/`targetType`.
    static DailyModel load(const std::filesystem::path& file);
    static DailyModel loadShipped();
};

struct DailyLayout {
    static constexpr float kWidth = 1280.0f;
    static constexpr float kHeight = 720.0f;
    static constexpr int kPerPage = 12;
    static constexpr float kRowLeft = 40.0f;
    static constexpr float kRowTop = 116.0f;
    static constexpr float kRowWidth = 1200.0f;
    static constexpr float kRowHeight = 42.0f;
};

/// Adds the original offline trials before applying the local calendar.
void addOfflineTrials(DailyModel& model);
void applyLocalCalendar(DailyModel& model, const std::string& date);

struct DailyStatus {
    int current = 0;
    bool tracked = false;
    bool claimed = false;
    bool claimable = false;
    std::string launchTrial;
};
DailyStatus dailyStatus(const DailyModel& model, const DailyRow& row, const Progress& progress);
bool claimDailyReward(const DailyModel& model, const std::string& id, Progress& progress);
Json dailyLocalJson(const DailyModel& model, const Progress& progress = {});

Json dailyJson(const DailyModel& model, const PageRange& range, int perPage);

#ifdef PVZ_ENABLE_DESKTOP
struct DailyOptions {
    /// Holds `ui/font_zh.ttc`.
    std::filesystem::path assetRoot;
    /// Optional frame capture; `.png` writes PNG, anything else BMP.
    std::filesystem::path snapshot;
    std::filesystem::path progressFile;
    Progress* session = nullptr;
    bool allowTrials = false;
    std::string selectedId;
    /// S8-local: the local calendar day the rows are judged against (`YYYY-MM-DD`). Empty means
    /// "use today", which is what `--daily` does; a test or a screenshot pins it here.
    std::string date;
    /// >0 renders this many frames headlessly and returns; 0 runs the interactive window.
    int frames = 0;
    int page = 0;
    int perPage = DailyLayout::kPerPage;
};

/// Draws the screen and returns `dailyJson`, so the picture and the wire format cannot disagree.
Json renderDailyHeadless(const DailyModel& model, const DailyOptions& options);
#endif

}  // namespace pvz::meta
