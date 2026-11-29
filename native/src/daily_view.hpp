#pragma once

// The daily challenges screen (B4/B6b/S8-local): the 11 `quests.daily` rows from
// `native/generated/metagame.json`, shown with the schedule fields that file actually carries.
//
// What the sheet says, and what it does not (checked, see the B4 report):
//   * 11 entries, all `category/slot = DailyActivities`, all `Repeatable: true`;
//   * the only scheduling field is `params.Disabled` (false on all 11 today). There is no date,
//     no start/end time, no rotation index in the sheet.
//
// S8-local: "open" is therefore a *local* verdict, not a remote one - `Disabled == false` **and**
// a known local calendar date (runtime given via `DailyOptions::date`, otherwise today's local
// date). With no readable clock the rows report "本地日历未知" instead of pretending to be live.
// `payable` keeps its B4 meaning: every reward row is `coins`, the one currency `Progress` can
// take; gems and mints have no local source or sink and are shown as text only.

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
    /// True only when every reward currency can be paid into `Progress` today (coins).
    bool payable = false;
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

/// S8-local: re-decides `open` from the sheet's `Disabled` flag **and** the local calendar.
/// `date` empty means "no clock", which closes every row with a reason saying so; a known date
/// leaves `Disabled == false` rows open. Idempotent, and it never touches `payable`.
void applyLocalCalendar(DailyModel& model, const std::string& date);

/// `{"date":"2026-11-29","open":11,"claimable":5,
///   "note":"本地日历 2026-11-29：Disabled=false 的行今天开放，金币奖励本地可领",
///   "rows":[{"id":..,"open":true,"payable":true,"claimable":true,"reason":..}, ...]}`
/// `claimable` is `open && payable`: the row can be both played and paid today, locally.
Json dailyLocalJson(const DailyModel& model);

/// `{"screen":"daily","total":11,"open":11,"tabs":2,"perPage":12,"page":0,"pages":1,
///   "visible":[{"id":..,"title":..,"target":..,"reward":..,"open":true,"payable":false}, ...]}`
/// The B4 shape, kept byte-compatible; the S8-local verdicts travel in the `local` block that
/// `renderDailyHeadless` merges into its return value.
Json dailyJson(const DailyModel& model, const PageRange& range, int perPage);

#ifdef PVZ_ENABLE_DESKTOP
struct DailyOptions {
    /// Holds `ui/font_zh.ttc`.
    std::filesystem::path assetRoot;
    /// Optional frame capture; `.png` writes PNG, anything else BMP.
    std::filesystem::path snapshot;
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
