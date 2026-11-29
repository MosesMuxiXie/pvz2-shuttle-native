#include "daily_view.hpp"

#include "achievement_rules.hpp"  // localToday(): the local calendar day
#include "catalog.hpp"           // pathUtf8
#include "engine/plantfood.hpp"  // engine::generatedDir()
#include "loc.hpp"               // loc::load/resolve: the LawnStrings table

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#ifdef PVZ_ENABLE_DESKTOP
#include "sdl_support.hpp"
#include "text.hpp"
#endif

namespace pvz::meta {
namespace {

namespace fs = std::filesystem;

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

bool currencyPayable(const std::string& type) { return type == "coins"; }

std::string rewardText(const Json& entry, bool* payable, const fs::path& file) {
    *payable = true;
    const auto it = entry.find("rewards");
    if (it == entry.end() || it->is_null()) {
        *payable = false;
        return "-";
    }
    if (!it->is_array()) fail(file, "`rewards` is not an array");
    if (it->empty()) {
        *payable = false;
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
        if (!currencyPayable(type)) *payable = false;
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

        bool payable = false;
        row.reward = rewardText(entry, &payable, file);
        row.payable = payable;

        // The only scheduling field the sheet has. `Repeatable`/`Slot`/`Priority` exist but say
        // nothing about whether the row is live today, so they are reported, not used as a gate.
        const auto params = entry.find("params");
        bool disabled = false;
        if (params != entry.end() && params->is_object()) {
            const auto flag = params->find("Disabled");
            if (flag != params->end() && flag->is_boolean()) disabled = flag->get<bool>();
        }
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

void applyLocalCalendar(DailyModel& model, const std::string& date) {
    model.date = date;
    model.open = 0;
    for (DailyRow& row : model.rows) {
        if (row.disabled) {
            row.open = false;
            row.reason = "包内标记 Disabled=true";
        } else if (date.empty()) {
            row.open = false;
            row.reason = "本地日历未知：读不到系统日期，也没有 --date";
        } else {
            row.open = true;
            row.reason.clear();
        }
        if (row.open) ++model.open;
    }
}

Json dailyLocalJson(const DailyModel& model) {
    Json out;
    out["date"] = model.date;
    out["open"] = model.open;
    int claimable = 0;
    Json rows = Json::array();
    for (const DailyRow& row : model.rows) {
        const bool claim = row.open && row.payable;
        if (claim) ++claimable;
        Json item;
        item["id"] = row.id;
        item["open"] = row.open;
        item["payable"] = row.payable;
        item["claimable"] = claim;
        if (!row.reason.empty()) item["reason"] = row.reason;
        rows.push_back(std::move(item));
    }
    out["claimable"] = claimable;
    out["note"] = model.date.empty()
                      ? std::string("本地日历未知：没有可读的日期，全部按未开放处理")
                      : ("本地日历 " + model.date +
                         "：Disabled=false 的行今天开放，金币奖励可直接记入存档");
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

    // S8-local: the calendar verdict is per-run, so the screen works on its own copy. The date is
    // the runtime's (`--date`, then today's local date); with neither, every row closes and says
    // so instead of pretending to be live.
    DailyModel view = model;
    applyLocalCalendar(view, options.date.empty() ? localToday() : options.date);
    int claimable = 0;
    for (const DailyRow& row : view.rows) {
        if (row.open && row.payable) ++claimable;
    }

    PageRange range = PageRange::of(static_cast<int>(view.rows.size()), options.page,
                                    options.perPage);
    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Daily challenges");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;

    int selected = range.first;
    bool running = true;
    int frame = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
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

        fill(renderer, SDL_FRect{0, 0, DailyLayout::kWidth, DailyLayout::kHeight}, palette.page);
        fill(renderer, SDL_FRect{0, 0, DailyLayout::kWidth, 64}, palette.panel);
        text.draw(40, 16, 30, palette.ink, "每日挑战");
        // S8-local: the header names the calendar day the verdicts were made for, so a closed row
        // can never be mistaken for a remote decision the client cannot see.
        const std::string calendar = view.date.empty() ? std::string("本地日历未知")
                                                       : ("本地日历 " + view.date);
        text.draw(196, 26, 18, palette.muted,
                  "共 " + std::to_string(view.rows.size()) + " 项 · " + calendar + " · 今日开放 " +
                      std::to_string(view.open) + " · 本地可领 " + std::to_string(claimable) +
                      " · 页签 " + std::to_string(view.tabs));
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
            SDL_Color background = row.open ? palette.row : palette.closed;
            if (isSelected) background = palette.rowSelected;
            fill(renderer, rect, background);
            if (isSelected) border(renderer, rect, palette.accent);

            // Every column is clipped to its own band: the quest class names and a couple of the
            // reward strings are wider than their column, and overflowing text reads as one value.
            text.draw(rect.x + 16, y + 8, 20, row.open ? palette.ink : palette.muted,
                      clipColumn(text, row.title, 20, 596.0f));
            text.draw(660, y + 10, 16, palette.muted,
                      clipColumn(text, row.targetType, 16, 244.0f));
            text.draw(920, y + 10, 16, row.payable ? palette.accent : palette.warn,
                      clipColumn(text, row.reward, 16, 184.0f));
            // "本地可领" only when the row is open *and* every reward row is a currency the save
            // can take; a closed row says closed and nothing else.
            const std::string status = row.open ? (row.payable ? "开放·可领" : "开放") : "关闭";
            text.draw(1120, y + 10, 18, row.open ? palette.accent : palette.warn, status);
        }

        text.draw(40, 676, 18, palette.muted,
                  "第 " + std::to_string(range.page + 1) + "/" + std::to_string(range.pages) +
                      " 页 · PgUp/PgDn 翻页 · ↑↓ 选择 · Esc 退出");
        // The sheet carries no date, so the screen states the local rule it applied instead of
        // inventing a countdown: Disabled is the sheet's own gate, the calendar day is the runtime's.
        const std::string note =
            view.date.empty()
                ? std::string("本地日历未知：没有可读日期，全部按未开放处理")
                : ("本地日历 " + view.date +
                   "：Disabled=false 的行今天开放，金币奖励可记入存档");
        text.draw(1240.0f - text.width(note, 16), 676, 16, view.date.empty() ? palette.warn
                                                                            : palette.accent,
                  note);

        if (!options.snapshot.empty()) saveSnapshot(renderer, options.snapshot);
        sdl::require(SDL_RenderPresent(renderer), "present daily");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }
    Json out = dailyJson(view, range, options.perPage);
    out["local"] = dailyLocalJson(view);
    return out;
}
#endif

}  // namespace pvz::meta
