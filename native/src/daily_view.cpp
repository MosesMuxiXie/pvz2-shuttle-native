#include "daily_view.hpp"

#include "offline_trials.hpp"
#include "catalog.hpp"           // pathUtf8
#include "engine/plantfood.hpp"  // engine::generatedDir()
#include "loc.hpp"               // loc::load/resolve: the LawnStrings table

#include <algorithm>
#include <charconv>
#include <ctime>
#include <limits>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#ifdef PVZ_ENABLE_DESKTOP
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"
#endif

namespace pvz::meta {
namespace {

namespace fs = std::filesystem;
constexpr const char* kWeeklySpotlight = kOfflineWeeklySpotlight;
constexpr const char* kFeaturedTrial = "LOCAL_FEATURED_TRIAL";
constexpr const char* kCompleteDaily = "COMPLETE_ALL_DAILY_QUESTS_DQ";
constexpr const char* kGift = "STORE_BUY_SKU_FREE_GIFT_DQ";

bool coreDailyGoal(const DailyRow& row) {
    return row.targetType == "BeatXAdventureLevelsQuestData" ||
           row.targetType == "PlantSeedInZenGardenQuestData" ||
           row.targetType == "SeedPacketsCollectedQuestData" ||
           row.id == kGift || row.id == kFeaturedTrial;
}

const char* unavailableReason(const DailyRow& row) {
    if (row.targetType == "PlayLevelOfTheDayQuestData") return "此活动需要原版关卡日程，可玩「今日精选」";
    if (row.targetType == "UsedRentAPlantQuestData") return "此任务需要租赁植物";
    if (row.targetType == "AdsViewedQuestData") return "此任务需要广告服务";
    if (row.targetType == "WinPOTWLTELevelQuestData") return "此任务需要原版每周植物活动，可玩「本周主题挑战」";
    if (row.targetType == "WinSingleJoustMatchQuestData") return "此任务需要联机竞技结算，可玩「本周章节」";
    return "本地缺少此任务的条件";
}

[[noreturn]] void fail(const fs::path& file, const std::string& detail) {
    throw std::runtime_error("daily: " + pathUtf8(file) + ": " + detail);
}

Json parseOrFail(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) fail(file, "cannot open metagame.json");
    // Braces, not parentheses: with parentheses this line parses as a function declaration and
    // `Json::parse` then gets a function reference (C2665, "no overloaded function could convert").
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    try {
        return Json::parse(text);
    } catch (const std::exception& error) {
        fail(file, std::string("invalid JSON (") + error.what() + ")");
    }
}

const Json& member(const Json& object, const char* key, const fs::path& file) {
    const auto it = object.find(key);
    if (it == object.end()) fail(file, std::string("no `") + key + "`");
    return *it;
}

std::string textOf(const Json& object, const char* key, const fs::path& file) {
    const Json& value = member(object, key, file);
    if (!value.is_string()) fail(file, std::string("`") + key + "` is not a string");
    return value.get<std::string>();
}

// Reward currencies the OBB uses, in the words the rest of the client already uses
// (`--shop` prints "coins"/"gems"; the 薄荷币 name is the one the mints rows use in the shop JSON).
std::string currencyLabel(const std::string& type) {
    if (type == "coins") return "金币";
    if (type == "gems") return "宝石";
    if (type == "mints") return "薄荷币";
    return type;
}

std::string rewardText(const Json& entry, DailyRow& row, const fs::path& file) {
    row.payable = true;
    const auto it = entry.find("rewards");
    if (it == entry.end() || it->is_null()) {
        row.payable = false;
        return "-";
    }
    if (!it->is_array()) fail(file, "`rewards` is not an array");
    if (it->empty()) {
        row.payable = false;
        return "-";
    }
    std::string out;
    bool any = false;
    for (const Json& reward : *it) {
        if (!reward.is_object()) fail(file, "a reward is not an object");
        const std::string type = textOf(reward, "type", file);
        const Json& amount = member(reward, "amount", file);
        const std::string amountText =
            amount.is_string() ? amount.get<std::string>() : amount.dump();
        if (any) out += " + ";
        out += amountText + " " + currencyLabel(type);
        any = true;
        int amountValue = 0;
        const auto [end, error] = std::from_chars(amountText.data(), amountText.data() + amountText.size(),
                                                 amountValue);
        int* balance = type == "coins" ? &row.coins : type == "gems" ? &row.gems : nullptr;
        if (error != std::errc{} || end != amountText.data() + amountText.size() || amountValue <= 0 ||
            balance == nullptr || amountValue > std::numeric_limits<int>::max() - *balance) {
            row.payable = false;
        } else {
            *balance += amountValue;
        }
    }
    return out;
}

}  // namespace

DailyModel DailyModel::load(const fs::path& file) {
    const Json root = parseOrFail(file);
    if (!root.is_object()) fail(file, "the root is not an object");
    const Json& quests = member(root, "quests", file);
    if (!quests.is_object()) fail(file, "`quests` is not an object");
    const Json& daily = member(quests, "daily", file);
    if (!daily.is_array()) fail(file, "`quests.daily` is not an array");
    if (daily.empty()) fail(file, "`quests.daily` is empty");

    // B6b: real titles from the LawnStrings table beside this one; `humanizeGameKey` remains the
    // fallback so a build without the table keeps its dashed placeholder titles.
    const loc::Strings strings = loc::load(file.parent_path().parent_path().string());

    DailyModel model;
    model.source = file;
    const auto tabs = quests.find("tabs");
    if (tabs != quests.end() && tabs->is_array()) model.tabs = static_cast<int>(tabs->size());
    model.rows.reserve(daily.size());

    for (const Json& entry : daily) {
        if (!entry.is_object()) fail(file, "an entry is not an object");
        DailyRow row;
        row.id = textOf(entry, "id", file);
        row.titleKey = textOf(entry, "nameKey", file);
        row.targetType = textOf(entry, "targetType", file);
        if (row.id.empty()) fail(file, "an entry has an empty id");
        row.title = loc::resolve(strings, row.titleKey, std::string());
        if (row.title.empty()) row.title = humanizeGameKey(row.titleKey);
        if (row.title.empty()) row.title = row.id;

        row.reward = rewardText(entry, row, file);

        // The only scheduling field the sheet has. `Repeatable`/`Slot`/`Priority` exist but say
        // nothing about whether the row is live today, so they are reported, not used as a gate.
        const auto params = entry.find("params");
        bool disabled = false;
        if (params != entry.end() && params->is_object()) {
            const auto target = params->find("ActionsToPerform");
            if ((row.targetType == "BeatXAdventureLevelsQuestData" ||
                 row.targetType == "PlantSeedInZenGardenQuestData" ||
                 row.targetType == "SeedPacketsCollectedQuestData") && target != params->end() &&
                target->is_number_integer() && target->get<double>() >= 1 && target->get<double>() <= 1000000) {
                row.target = target->get<int>();
            }
            const auto flag = params->find("Disabled");
            if (flag != params->end() && flag->is_boolean()) disabled = flag->get<bool>();
        }
        if (row.id == kGift) row.target = 1;
        row.open = !disabled;
        row.disabled = disabled;
        if (disabled) row.reason = "包内标记 Disabled=true";
        if (row.open) ++model.open;
        model.rows.push_back(std::move(row));
    }
    return model;
}

DailyModel DailyModel::loadShipped() {
    const fs::path directory = engine::generatedDir();
    if (directory.empty()) {
        throw std::runtime_error(
            "daily: metagame.json was not found; set PVZ_GENERATED_DIR or run from the repository "
            "root");
    }
    return load(directory / "metagame.json");
}

void addOfflineTrials(DailyModel& model) {
    for (auto i = kOfflineTrials.rbegin(); i != kOfflineTrials.rend(); ++i) {
        DailyRow row;
        row.id = i->id;
        row.title = i->title;
        row.targetType = i->rule;
        row.reward = std::to_string(i->coins) + " 金币";
        row.payable = true;
        row.coins = i->coins;
        row.target = 1;
        row.launchTrial = i->id;
        model.rows.insert(model.rows.begin(), std::move(row));
    }
    const auto add = [&](const char* id, const char* title, const char* goal, int target, int coins) {
        DailyRow row;
        row.id = id;
        row.title = title;
        row.targetType = goal;
        row.target = target;
        row.coins = coins;
        row.reward = std::to_string(coins) + " 金币";
        row.payable = true;
        model.rows.insert(model.rows.begin(), std::move(row));
    };
    add(kWeeklySpotlight, "本周主题挑战", "三个日期各胜一局", 3, 750);
    add(kOfflineEpisode, "本周章节", "依次通过三关", static_cast<int>(kEpisodeStages.size()), 1400);
    add(kFeaturedTrial, "今日精选", "通关今日精选的挑战", 1, 300);
    add(kOfflineCheckIn, "每日签到", "领取今天的补给", 1, 150);
}

void applyLocalCalendar(DailyModel& model, const std::string& date) {
    model.date = validCalendarDay(date) ? date : std::string{};
    const auto schedule = offlineSchedule(model.date);
    model.weekStart = schedule.weekStart;
    model.open = 0;
    int coreGoals = 0;
    DailyRow* complete = nullptr;
    for (DailyRow& row : model.rows) {
        if (row.id == kWeeklySpotlight) {
            row.launchTrial = schedule.weekly ? schedule.weekly->id : "";
            row.targetType = schedule.weekly ? std::string(schedule.weekly->title) + " · 3 天各胜一局"
                                             : "三个日期各胜一局";
        }
        if (row.id == kFeaturedTrial) {
            row.launchTrial = schedule.featured ? schedule.featured->id : "";
            row.targetType = schedule.featured ? schedule.featured->title : "通关今日精选的挑战";
        }
        if (row.id == kOfflineEpisode)
            row.title = schedule.weekStart.empty() ? "本周章节"
                                                   : std::string("本周章节 · ") + schedule.episodeTheme;
        if (row.id == kCompleteDaily) complete = &row;
        if (row.disabled) {
            row.open = false;
            row.reason = "包内标记 Disabled=true";
        } else if (model.date.empty()) {
            row.open = false;
            row.reason = "本地日历未知：读不到系统日期，也没有 --date";
        } else {
            row.open = true;
            row.reason.clear();
        }
        if (row.open) ++model.open;
        if (row.open && row.payable && row.target > 0 && coreDailyGoal(row)) ++coreGoals;
    }
    if (complete) complete->target = coreGoals;
}

DailyStatus dailyStatus(const DailyModel& model, const DailyRow& row, const Progress& progress) {
    DailyStatus status;
    status.tracked = row.target > 0;
    status.launchTrial = row.launchTrial;
    const bool weekly = row.id == kWeeklySpotlight;
    const bool episode = row.id == kOfflineEpisode;
    const auto record = progress.daily.find(weekly || episode ? model.weekStart : model.date);
    if (weekly && !model.weekStart.empty()) {
        for (auto day = progress.daily.lower_bound(model.weekStart);
             day != progress.daily.end() && day->first <= model.date; ++day) {
            if (day->second.trialWins.contains(row.launchTrial)) ++status.current;
        }
    }
    if (episode && row.open) {
        const auto schedule = offlineSchedule(model.date);
        const auto stage = static_cast<std::size_t>(offlineEpisodeWins(progress, schedule, model.date));
        status.current = static_cast<int>(stage);
        if (stage < schedule.stages.size() && schedule.stages[stage])
            status.launchTrial = schedule.stages[stage]->id;
    }
    if (record != progress.daily.end()) {
        if (row.targetType == "BeatXAdventureLevelsQuestData") status.current = record->second.adventureWins;
        if (row.targetType == "PlantSeedInZenGardenQuestData") status.current = record->second.gardenPlanted ? 1 : 0;
        if (row.targetType == "SeedPacketsCollectedQuestData") status.current = record->second.seedPacketsEarned;
        if (row.id == kGift) status.current = record->second.supplyCollected ? 1 : 0;
        if (findOfflineTrial(row.id)) status.current = record->second.trialWins.contains(row.id) ? 1 : 0;
        if (row.id == kFeaturedTrial)
            status.current = record->second.trialWins.contains(row.launchTrial) ? 1 : 0;
        if (row.id == kCompleteDaily) {
            for (const auto& quest : model.rows) {
                if (quest.open && quest.payable && quest.target > 0 && coreDailyGoal(quest) &&
                    record->second.claims.contains(quest.id))
                    ++status.current;
            }
        }
        status.claimed = record->second.claims.contains(row.id);
        if (row.id == kOfflineCheckIn) status.current = status.claimed ? 1 : 0;
    }
    status.claimable = row.open && row.payable && status.tracked && !status.claimed &&
                       (status.current >= row.target || row.id == kOfflineCheckIn);
    return status;
}

bool claimDailyReward(const DailyModel& model, const std::string& id, Progress& progress) {
    const auto row = std::find_if(model.rows.begin(), model.rows.end(),
                                  [&](const DailyRow& item) { return item.id == id; });
    if (row == model.rows.end() || !validCalendarDay(model.date) ||
        !dailyStatus(model, *row, progress).claimable ||
        progress.coins > std::numeric_limits<int>::max() - row->coins ||
        progress.gems > std::numeric_limits<int>::max() - row->gems) return false;
    const auto& ledgerDate = id == kWeeklySpotlight || id == kOfflineEpisode ? model.weekStart : model.date;
    progress.daily[ledgerDate].claims.insert(id);
    progress.coins += row->coins;
    progress.gems += row->gems;
    return true;
}

Json dailyLocalJson(const DailyModel& model, const Progress& progress) {
    Json out;
    out["date"] = model.date;
    out["open"] = model.open;
    int claimable = 0;
    int tracked = 0;
    Json rows = Json::array();
    for (const DailyRow& row : model.rows) {
        const DailyStatus state = dailyStatus(model, row, progress);
        if (state.claimable) ++claimable;
        if (state.tracked) ++tracked;
        Json item{{"id", row.id}, {"open", row.open}, {"payable", row.payable},
                  {"claimable", state.claimable}, {"claimed", state.claimed},
                  {"tracked", state.tracked}, {"current", state.current}, {"target", row.target}};
        if (row.open && !state.launchTrial.empty()) item["launchTrial"] = state.launchTrial;
        if (!model.weekStart.empty() && (row.id == kWeeklySpotlight || row.id == kOfflineEpisode))
            item["periodStart"] = model.weekStart;
        if (!row.reason.empty()) item["reason"] = row.reason;
        else if (!state.tracked) item["reason"] = unavailableReason(row);
        rows.push_back(std::move(item));
    }
    out["claimable"] = claimable;
    out["tracked"] = tracked;
    out["note"] = model.date.empty() ? "本地日历未知" :
                  "本地日历 " + model.date + " · 已完成的任务可领取一次奖励";
    out["rows"] = std::move(rows);
    return out;
}

Json dailyJson(const DailyModel& model, const PageRange& range, int perPage) {
    Json out;
    out["screen"] = "daily";
    out["total"] = static_cast<int>(model.rows.size());
    out["open"] = model.open;
    out["tabs"] = model.tabs;
    out["perPage"] = perPage;
    out["page"] = range.page;
    out["pages"] = range.pages;
    Json visible = Json::array();
    for (int i = 0; i < range.count; ++i) {
        const DailyRow& row = model.rows[static_cast<std::size_t>(range.first + i)];
        Json item;
        item["id"] = row.id;
        item["title"] = row.title;
        item["target"] = row.targetType;
        item["reward"] = row.reward;
        item["open"] = row.open;
        item["payable"] = row.payable;
        visible.push_back(std::move(item));
    }
    out["visible"] = std::move(visible);
    return out;
}

#ifdef PVZ_ENABLE_DESKTOP
namespace {

SDL_Color rgb(int r, int g, int b, int a = 255) {
    return SDL_Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                     static_cast<Uint8>(a)};
}

struct Palette {
    SDL_Color page = rgb(18, 26, 32);
    SDL_Color panel = rgb(28, 39, 47);
    SDL_Color row = rgb(34, 47, 56);
    SDL_Color rowSelected = rgb(52, 82, 66);
    SDL_Color closed = rgb(30, 33, 38);
    SDL_Color ink = rgb(238, 238, 226);
    SDL_Color muted = rgb(150, 164, 168);
    SDL_Color accent = rgb(150, 216, 96);
    SDL_Color warn = rgb(226, 168, 96);
};

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a),
                 "set draw color");
    sdl::require(SDL_RenderFillRect(renderer, &rect), "fill rectangle");
}

void border(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a),
                 "set draw color");
    sdl::require(SDL_RenderRect(renderer, &rect), "draw rectangle");
}

/// Trims `value` until it fits `maxWidth`, appending an ellipsis. The target column carries quest
/// class names like `SeedPacketsCollectedQuestData`, which are wider than their column, and a
/// name that runs into the reward column reads as one string.
std::string clipColumn(TextRenderer& text, const std::string& value, int pixelSize,
                       float maxWidth) {
    if (text.width(value, pixelSize) <= maxWidth) return value;
    std::string out = value;
    while (!out.empty() && text.width(out + "…", pixelSize) > maxWidth) {
        std::size_t cut = out.size();
        // Step back over a whole UTF-8 sequence so the ellipsis never lands mid-character.
        while (cut > 0 && (static_cast<unsigned char>(out[cut - 1]) & 0xC0) == 0x80) --cut;
        if (cut > 0) --cut;
        out.resize(cut);
    }
    return out + "…";
}

void saveSnapshot(SDL_Renderer* renderer, const fs::path& path) {
    sdl::Surface pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
    sdl::require(bool(pixels), "read frame");
    if (path.extension() == ".png" || path.extension() == ".PNG") {
        sdl::require(IMG_SavePNG(pixels.get(), pathUtf8(path).c_str()),
                     pathUtf8(path) + ": save snapshot");
    } else {
        sdl::require(SDL_SaveBMP(pixels.get(), pathUtf8(path).c_str()),
                     pathUtf8(path) + ": save snapshot");
    }
}

}  // namespace

Json renderDailyHeadless(const DailyModel& model, const DailyOptions& options) {
    const fs::path fontFile = options.assetRoot / "ui/font_zh.ttc";
    if (!fs::is_regular_file(fontFile)) {
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");
    }

    DailyModel view = model;
    addOfflineTrials(view);
    applyLocalCalendar(view, options.date.empty() ? localToday() : options.date);
    Progress progress = options.session ? *options.session : loadProgress(options.progressFile);
    std::string requestedTrial;
    std::string requestedRow;
    bool requestedShop = false;
    std::string feedback;

    PageRange range = PageRange::of(static_cast<int>(view.rows.size()), options.page,
                                    options.perPage);
    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Daily challenges");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    reimagined::Skin skin(renderer);
    using reimagined::Material;

    int selected = range.first;
    const auto preferred = std::find_if(view.rows.begin(), view.rows.end(), [&](const DailyRow& row) {
        return row.id == options.selectedId;
    });
    if (preferred != view.rows.end()) {
        selected = static_cast<int>(std::distance(view.rows.begin(), preferred));
        range = PageRange::of(static_cast<int>(view.rows.size()),
                              selected / std::max(1, options.perPage), options.perPage);
    }
    bool running = true;
    int frame = 0;
    const auto activate = [&] {
        if (selected < 0 || selected >= static_cast<int>(view.rows.size())) return;
        const auto& row = view.rows[static_cast<std::size_t>(selected)];
        if (!row.open) return;
        try {
            Progress updated = options.progressFile.empty() ? progress : loadProgress(options.progressFile);
            const auto status = dailyStatus(view, row, updated);
            if (status.claimable) {
                if (!claimDailyReward(view, row.id, updated)) {
                    feedback = "奖励超过钱包上限";
                    return;
                }
                if (!options.progressFile.empty())
                    saveProgress(options.progressFile, updated, std::time(nullptr));
                progress = std::move(updated);
                if (options.session) *options.session = progress;
                feedback = "已领取 " + row.reward;
            } else if (options.allowTrials && row.id == kGift && status.current == 0) {
                requestedRow = row.id;
                requestedShop = true;
                running = false;
            } else if (options.allowTrials && !status.launchTrial.empty()) {
                requestedRow = row.id;
                requestedTrial = status.launchTrial;
                running = false;
            }
        } catch (const std::exception&) {
            feedback = "存档写入失败，请检查存档后重试";
        }
    };
    while (running) {
        if (options.date.empty()) {
            const auto today = localToday();
            if (today != view.date) applyLocalCalendar(view, today);
        }
        SDL_Event event;
        while (!headless && running && SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                SDL_ConvertEventToRenderCoordinates(renderer, &event);
                const float y = event.button.y - DailyLayout::kRowTop;
                const float x = event.button.x - DailyLayout::kRowLeft;
                if (y >= 0 && x >= 0 && x < DailyLayout::kRowWidth) {
                    const int index = static_cast<int>(y / DailyLayout::kRowHeight);
                    if (index < range.count) {
                        selected = range.first + index;
                        if (event.button.clicks == 2) activate();
                    }
                }
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER:
                        if (!event.key.repeat) activate();
                        break;
                    case SDLK_ESCAPE:
                        running = false;
                        break;
                    case SDLK_PAGEDOWN:
                        if (range.page + 1 < range.pages) {
                            range = PageRange::of(static_cast<int>(view.rows.size()),
                                                  range.page + 1, options.perPage);
                            selected = range.first;
                        }
                        break;
                    case SDLK_PAGEUP:
                        if (range.page > 0) {
                            range = PageRange::of(static_cast<int>(view.rows.size()),
                                                  range.page - 1, options.perPage);
                            selected = range.first;
                        }
                        break;
                    case SDLK_DOWN:
                        if (selected + 1 < range.first + range.count) ++selected;
                        break;
                    case SDLK_UP:
                        if (selected > range.first) --selected;
                        break;
                    default:
                        break;
                }
            }
        }

        if (!running) break;
        int claimable = 0;
        int active = 0;
        for (const auto& row : view.rows) {
            const auto state = dailyStatus(view, row, progress);
            if (state.claimable) ++claimable;
            if (row.open && state.tracked) ++active;
        }
        sdl::beginFrame(renderer);
        skin.face({-15, -15, DailyLayout::kWidth + 30, DailyLayout::kHeight + 30}, Material::dark);
        skin.band({18, 8, DailyLayout::kWidth - 36, 60});
        reimagined::title(text, 40, 13, 30, "每日挑战");
        // S8-local: the header names the calendar day the verdicts were made for, so a closed row
        // can never be mistaken for a remote decision the client cannot see.
        const std::string calendar = view.date.empty() ? std::string("本地日历未知")
                                                       : ("本地日历 " + view.date);
        text.draw(196, 26, 18, palette.muted,
                  calendar + " · 可参与 " + std::to_string(active) + " 项 · 可领 " +
                      std::to_string(claimable) + " 项");
        text.draw(40, 88, 16, palette.muted, "名称");
        text.draw(660, 88, 16, palette.muted, "目标");
        text.draw(920, 88, 16, palette.muted, "奖励");
        text.draw(1120, 88, 16, palette.muted, "本地状态");

        for (int i = 0; i < range.count; ++i) {
            const int index = range.first + i;
            const DailyRow& row = view.rows[static_cast<std::size_t>(index)];
            const float y = DailyLayout::kRowTop + static_cast<float>(i) * DailyLayout::kRowHeight;
            const SDL_FRect rect{DailyLayout::kRowLeft, y, DailyLayout::kRowWidth,
                                 DailyLayout::kRowHeight - 4.0f};
            const bool isSelected = index == selected;
            const auto state = dailyStatus(view, row, progress);
            const bool available = row.open && state.tracked;
            skin.tile(rect, isSelected ? Material::bronze : available ? Material::dark : Material::locked, 2);

            // Every column is clipped to its own band: the quest class names and a couple of the
            // reward strings are wider than their column, and overflowing text reads as one value.
            text.draw(rect.x + 16, y + 8, 20, available ? palette.ink : palette.muted,
                      clipColumn(text, row.title, 20, 596.0f));
            std::string goal = row.targetType;
            if (row.targetType == "BeatXAdventureLevelsQuestData") goal = "赢得冒险关卡";
            else if (row.targetType == "PlantSeedInZenGardenQuestData") goal = "在花园里种一盆";
            else if (row.targetType == "SeedPacketsCollectedQuestData") goal = "获得种子包";
            else if (row.id == kGift) goal = "在商店领本地补给";
            else if (row.id == kCompleteDaily) goal = "领取全部本地日常奖励";
            else if (row.id == kOfflineEpisode) {
                if (const auto* stage = findOfflineTrial(state.launchTrial))
                    goal = "第 " + std::to_string(state.current + 1) + " 关 · " + stage->title;
            } else if (!state.tracked) goal = "原版活动";
            text.draw(660, y + 10, 16, palette.muted, clipColumn(text, goal, 16, 244.0f));
            text.draw(920, y + 10, 16, available && row.payable ? palette.accent : palette.muted,
                      clipColumn(text, row.reward, 16, 184.0f));
            std::string status = "不可用";
            if (!row.open) status = "关闭";
            else if (state.claimed) status = "已领取";
            else if (state.claimable) status = "可领取";
            else if (state.tracked)
                status = std::to_string(state.current) + "/" + std::to_string(row.target);
            text.draw(1120, y + 10, 18, state.tracked && row.open ? palette.accent : palette.warn,
                      status);
        }

        if (!feedback.empty()) text.draw(40, 638, 17, palette.accent, feedback);
        if (selected >= 0 && selected < static_cast<int>(view.rows.size())) {
            const auto& focus = view.rows[static_cast<std::size_t>(selected)];
            const auto state = dailyStatus(view, focus, progress);
            std::string hint;
            if (!focus.open) hint = focus.reason;
            else if (!state.tracked) hint = unavailableReason(focus);
            else if (const auto* trial = findOfflineTrial(state.launchTrial)) hint = trial->rule;
            else if (focus.targetType == "SeedPacketsCollectedQuestData") hint = "选关页标有「种子包」的关卡可掉落";
            else if (focus.id == kGift) hint = "在商店按 G 领取本日补给";
            else if (focus.id == kCompleteDaily) hint = "冒险、种植、种子包、商店补给和今日精选的奖励须先领完";
            if (!hint.empty()) text.draw(600, 638, 17, palette.muted,
                                         clipColumn(text, hint, 17, 636.0f));
        }
        text.draw(40, 676, 18, palette.muted,
                  "第 " + std::to_string(range.page + 1) + "/" + std::to_string(range.pages) +
                      " 页 · PgUp/PgDn 翻页 · ↑↓ 或点击选择 · Enter " +
                      (options.allowTrials ? "进入 / 领奖" : "领奖") + " · Esc 返回");

        if (!options.snapshot.empty()) saveSnapshot(renderer, options.snapshot);
        sdl::present(renderer, "present daily");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }
    Json out = dailyJson(view, range, options.perPage);
    out["local"] = dailyLocalJson(view, progress);
    if (requestedShop) out["shop"] = true;
    if (!requestedRow.empty()) out["returnToRow"] = requestedRow;
    if (!requestedTrial.empty()) {
        out["trial"] = requestedTrial;
        out["trialDate"] = view.date;
    }
    return out;
}
#endif

}  // namespace pvz::meta
