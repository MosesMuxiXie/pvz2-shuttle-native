#include "news.hpp"
#include "env_path.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>

#ifdef PVZ_ENABLE_DESKTOP
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"
#endif

namespace pvz::news {
namespace {

namespace fs = std::filesystem;

// Local UTF-8 helper: `news.cpp` must stay linkable without pvz_catalog, because the audit
// build compiles it straight into `news_test` with no other library.
std::string pathUtf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

[[noreturn]] void fail(const fs::path& file, const std::string& detail) {
    throw std::runtime_error("news: " + pathUtf8(file) + ": " + detail);
}

std::string readText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) fail(file, "cannot open announcements.json");
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string stringOr(const Json& object, const char* key, std::string fallback = {}) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return fallback;
    return it->get<std::string>();
}

bool isFile(const fs::path& path) {
    std::error_code error;
    return fs::is_regular_file(path, error) && !error;
}

bool isDirectory(const fs::path& path) {
    std::error_code error;
    return fs::is_directory(path, error) && !error;
}

/// `<dir>/announcements.json` when it is a file, `<dir>` itself when it already names the file.
fs::path tableIn(const fs::path& directory) {
    if (isFile(directory)) return directory;
    const fs::path direct = directory / "announcements.json";
    return isFile(direct) ? direct : fs::path();
}

fs::path fromEnv(const char* name) {
    // Wide reader (`env_path.hpp`, `_wgetenv` on Windows): a narrow `getenv()` would hand back
    // ANSI bytes and turn a tree under `D:\OneDrive\文档\...` into `std::system_error`.
    return ::pvz::envPath(name);
}

/// Walk up from `start` looking for `<p>/assets/ui/font_zh.ttc` and
/// `<p>/PvZ2SHUTTLE/assets/ui/font_zh.ttc` - the asset layouts a checkout and an install produce.
fs::path walkUp(fs::path start) {
    if (start.empty()) return fs::path();
    for (int level = 0; level < 6 && !start.empty(); ++level) {
        for (const fs::path& candidate :
             {start / "native" / "generated" / "announcements.json",
              start / "generated" / "announcements.json"}) {
            if (isFile(candidate)) return candidate;
        }
        if (start == start.parent_path()) break;
        start = start.parent_path();
    }
    return fs::path();
}

NewsModel unavailable(std::string reason, fs::path file = {}) {
    NewsModel model;
    model.available = false;
    model.reason = std::move(reason);
    model.file = std::move(file);
    return model;
}

}  // namespace

NewsModel NewsModel::loadFile(const fs::path& file) {
    if (!isFile(file)) fail(file, "announcements.json is not a file");
    const std::string text = readText(file);
    Json root;
    try {
        root = Json::parse(text);
    } catch (const std::exception& error) {
        fail(file, std::string("invalid JSON (") + error.what() + ")");
    }
    if (!root.is_object()) fail(file, "the root is not a JSON object");
    const auto entries = root.find("entries");
    if (entries == root.end()) fail(file, "no `entries` array");
    if (!entries->is_array()) fail(file, "`entries` is not an array");

    NewsModel model;
    model.file = file;
    model.available = true;
    model.source = stringOr(root, "source");
    model.generated = stringOr(root, "generated");
    if (const auto build = root.find("build"); build != root.end() && build->is_object()) {
        model.version = stringOr(*build, "version");
        model.data = stringOr(*build, "data");
    }

    for (const Json& item : *entries) {
        if (!item.is_object()) fail(file, "`entries` holds something that is not an object");
        NewsEntry entry;
        entry.id = stringOr(item, "id");
        if (entry.id.empty()) fail(file, "an entry has an empty `id`");
        entry.title = stringOr(item, "title");
        if (entry.title.empty()) fail(file, "entry `" + entry.id + "` has an empty `title`");
        entry.kind = stringOr(item, "kind", "changelog");
        entry.version = stringOr(item, "version");
        entry.date = stringOr(item, "date");
        if (const auto notes = item.find("notes"); notes != item.end() && !notes->is_null()) {
            if (!notes->is_array()) fail(file, "entry `" + entry.id + "` has a non-array `notes`");
            for (const Json& note : *notes) {
                if (!note.is_string()) {
                    fail(file, "entry `" + entry.id + "` has a non-string note");
                }
                const std::string line = note.get<std::string>();
                if (!line.empty()) entry.notes.push_back(line);
            }
        }
        model.notes += entry.notes.size();
        // The build entry carries the version line; a table that also has a top-level `build`
        // object should not disagree with it, but the entry wins (it is what the screen draws).
        if (entry.isBuild()) {
            if (model.version.empty()) model.version = entry.version;
            if (model.data.empty()) {
                for (const std::string& note : entry.notes) {
                    constexpr const char* kPrefix = "PvZ2 数据版本 ";
                    if (note.rfind(kPrefix, 0) == 0) model.data = note.substr(std::string(kPrefix).size());
                }
            }
        }
        model.entries.push_back(std::move(entry));
    }
    if (model.entries.empty()) fail(file, "`entries` is empty");
    return model;
}

fs::path locateAnnouncements(const fs::path& contentRoot) {
    if (const fs::path env = fromEnv("PVZ_GENERATED_DIR"); !env.empty()) {
        if (const fs::path hit = tableIn(env); !hit.empty()) return hit;
    }
    if (contentRoot.empty()) return fs::path();
    // Anchored at `contentRoot` and bounded to two ancestors on purpose: the working directory is
    // *not* searched, so a caller that points at an empty scratch tree gets `available:false`
    // instead of whatever announcements happen to sit above the process. The three layouts a
    // checkout and a packaged install produce are all covered by these five candidates.
    if (const fs::path hit = tableIn(contentRoot); !hit.empty()) return hit;
    fs::path anchor = contentRoot;
    for (int level = 0; level < 3 && !anchor.empty(); ++level) {
        for (const fs::path& candidate :
             {anchor / "native" / "generated", anchor / "generated"}) {
            if (const fs::path hit = tableIn(candidate); !hit.empty()) return hit;
        }
        if (anchor == anchor.parent_path()) break;
        anchor = anchor.parent_path();
    }
    return fs::path();
}

NewsModel loadNews(const fs::path& generatedDir) {
    // Strict by design: `loadNews()` reads the directory it is handed (or the file itself) and
    // nothing else. The widening search - `PVZ_GENERATED_DIR`, the content root, the tree above it,
    // then the working directory - lives in `locateAnnouncements()` and is what the screen entry
    // point calls, so "the table I named is not here" stays an honest `available:false` instead of
    // silently picking up some other build's announcements.
    const fs::path file = tableIn(generatedDir);
    if (file.empty()) {
        return unavailable(
            "announcements.json was not found in " + pathUtf8(generatedDir) +
            ". Run `python tools/contentc/news.py` to build it, or pass the directory that holds it.");
    }
    try {
        return NewsModel::loadFile(file);
    } catch (const std::exception& error) {
        // Never throws: a broken table is an answer ("unavailable"), not a crash.
        return unavailable(error.what(), file);
    }
}

Json newsJson(const NewsModel& model) {
    Json out;
    out["screen"] = "news";
    if (!model.available) {
        out["entries"] = 0;
        out["available"] = false;
        out["reason"] = model.reason.empty() ? "announcements.json is not available"
                                             : model.reason;
        return out;
    }
    out["entries"] = static_cast<int>(model.entries.size());
    out["available"] = true;
    if (!model.generated.empty()) out["generated"] = model.generated;
    if (!model.source.empty()) out["source"] = model.source;
    Json items = Json::array();
    for (const NewsEntry& entry : model.entries) {
        Json item;
        item["id"] = entry.id;
        item["kind"] = entry.kind;
        item["version"] = entry.version;
        item["title"] = entry.title;
        item["date"] = entry.date;
        item["notes"] = entry.notes;
        items.push_back(std::move(item));
    }
    out["items"] = std::move(items);
    out["build"] = Json{{"version", model.version}, {"data", model.data}};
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
    SDL_Color card = rgb(34, 47, 56);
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

/// The asset tree that holds `ui/font_zh.ttc`, resolved without the catalog library.
fs::path locateAssetRoot(const fs::path& contentRoot) {
    if (const fs::path env = fromEnv("PVZ_ASSET_ROOT"); !env.empty()) {
        if (isFile(env / "ui" / "font_zh.ttc")) return env;
    }
    if (!contentRoot.empty()) {
        for (const fs::path& candidate :
             {contentRoot, contentRoot.parent_path() / "assets",
              contentRoot.parent_path() / "PvZ2SHUTTLE" / "assets",
              contentRoot.parent_path().parent_path() / "PvZ2SHUTTLE" / "assets"}) {
            if (isFile(candidate / "ui" / "font_zh.ttc")) return candidate;
        }
        if (isFile(contentRoot / "assets" / "ui" / "font_zh.ttc")) return contentRoot / "assets";
    }
    std::error_code error;
    fs::path start = fs::current_path(error);
    if (error) return fs::path();
    for (int level = 0; level < 6 && !start.empty(); ++level) {
        for (const fs::path& candidate :
             {start / "assets", start / "PvZ2SHUTTLE" / "assets"}) {
            if (isFile(candidate / "ui" / "font_zh.ttc")) return candidate;
        }
        if (start == start.parent_path()) break;
        start = start.parent_path();
    }
    return fs::path();
}

float cardHeight(const NewsEntry& entry) {
    const std::size_t lines = std::max<std::size_t>(1, entry.notes.size());
    return NewsLayout::kHeaderHeight + static_cast<float>(lines) * NewsLayout::kNoteHeight +
           NewsLayout::kCardGap;
}

/// Fits `value` into `limit` pixels, ending a clipped line with `…`. Whole UTF-8 sequences are
/// dropped, never half a character, and the result is re-measured on every step so the ellipsis
/// itself is inside the budget.
std::string clipToWidth(TextRenderer& text, const std::string& value, int pixelSize, float limit) {
    if (text.width(value, pixelSize) <= limit) return value;
    std::string out = value;
    while (!out.empty()) {
        std::size_t cut = out.size();
        while (cut > 0 && (static_cast<unsigned char>(out[cut - 1]) & 0xC0) == 0x80) --cut;
        if (cut > 0) --cut;
        out.resize(cut);
        if (text.width(out + "…", pixelSize) <= limit) break;
    }
    return out + "…";
}

}  // namespace

std::string fitNote(TextRenderer& text, const std::string& note, float limit) {
    return clipToWidth(text, note, NewsLayout::kNotePixelSize, limit);
}

Json renderNewsHeadless(const NewsModel& model, const NewsOptions& options) {
    const fs::path fontFile = options.assetRoot / "ui/font_zh.ttc";
    if (!isFile(fontFile)) {
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");
    }

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - News");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    reimagined::Skin skin(renderer);
    using reimagined::Material;
    constexpr SDL_FRect back{1122, 20, 118, 38};

    int frame = 0;
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                running = false;
            } else if (!headless && event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT &&
                       SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                const SDL_FPoint mouse{event.button.x, event.button.y};
                if (SDL_PointInRectFloat(&mouse, &back)) running = false;
            }
        }

        sdl::beginFrame(renderer);
        skin.face({-15, -15, NewsLayout::kWidth + 30, NewsLayout::kHeight + 30}, Material::dark);
        skin.band({18, 8, NewsLayout::kWidth - 36, 60});
        reimagined::title(text, 40, 13, 30, "公告");
        const std::string badge = "本地编译 · 无联网查询";
        text.draw((headless ? 1240.0f : 1108.0f) - text.width(badge, 18), 24, 18, palette.accent, badge);
        if (!headless) {
            skin.face(back, Material::bronze);
            reimagined::centered(text, back.x + back.w / 2, back.y + 6, 18, reimagined::cream, "返回");
        }

        if (!model.available) {
            text.draw(40, 132, 26, palette.warn, "本地公告表不可用");
            text.draw(40, 184, 20, palette.muted, model.reason);
            text.draw(40, 232, 18, palette.muted,
                      "运行 python tools/contentc/news.py 生成 native/generated/announcements.json");
        } else {
            const std::string buildLine =
                "当前构建：PVZ2SHUTTLE " + model.version + " · 数据 " + model.data;
            text.draw(40, 88, 20, palette.ink, buildLine);
            const std::string stamp = model.generated.empty() ? std::string()
                                                             : "表 " + model.generated;
            text.draw(1240.0f - text.width(stamp, 16), 92, 16, palette.muted, stamp);

            float y = NewsLayout::kCardTop;
            int drawn = 0;
            for (const NewsEntry& entry : model.entries) {
                const float height = cardHeight(entry);
                if (y + height > 660.0f) break;  // the footer line stays readable
                const SDL_FRect card{NewsLayout::kCardLeft, y, NewsLayout::kCardWidth, height};
                skin.tile(card, entry.isBuild() ? Material::bronze : Material::dark, 3);
                std::string heading = entry.title;
                if (!entry.version.empty() && !entry.isBuild()) {
                    heading = entry.version + " — " + entry.title;
                }
                // The heading yields to the date on the right, and every note is clipped to the
                // card's inner width: an unclipped sentence used to run off the card and past the
                // screen edge (see `fitNote`).
                const float dateRight =
                    NewsLayout::kCardLeft + NewsLayout::kCardWidth - NewsLayout::kCardPadRight;
                const float dateX = entry.date.empty()
                                        ? dateRight + 12.0f
                                        : dateRight - text.width(entry.date, 16);
                const float headingLimit =
                    dateX - 12.0f - (card.x + 16.0f);  // 12 px of air before the date
                text.draw(card.x + 16, y + 10, 22, entry.isBuild() ? palette.accent : palette.ink,
                          clipToWidth(text, heading, 22, headingLimit));
                if (!entry.date.empty()) {
                    text.draw(dateX, y + 16, 16, palette.muted, entry.date);
                }
                float lineY = y + NewsLayout::kHeaderHeight;
                for (const std::string& note : entry.notes) {
                    text.draw(card.x + NewsLayout::kNoteInset, lineY, NewsLayout::kNotePixelSize,
                              palette.muted, fitNote(text, note));
                    lineY += NewsLayout::kNoteHeight;
                }
                y += height;
                ++drawn;
            }
            const std::size_t hidden = model.entries.size() - static_cast<std::size_t>(drawn);
            std::string footer = "共 " + std::to_string(model.entries.size()) + " 条 · 来源 " +
                                 (model.source.empty() ? std::string("announcements.json")
                                                       : model.source);
            if (hidden > 0) footer += " · 还有 " + std::to_string(hidden) + " 条未显示";
            footer += " · Esc 退出";
            text.draw(40, 676, 18, palette.muted, footer);
        }

        if (!options.snapshot.empty()) saveSnapshot(renderer, options.snapshot);
        sdl::present(renderer, "present news");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }
    return newsJson(model);
}

Json renderNewsHeadless(const fs::path& contentRoot, int frames, const fs::path& snapshot) {
    // The screen entry point is the *wide* one: a packaged tree, a build tree and the repository
    // root all have to boot, so the table is looked up through `locateAnnouncements()` rather than
    // read strictly out of `contentRoot` (`loadNews()` stays exact for tests and callers that know
    // the path). A miss is still an answer: `available:false` with the reason, never an exception.
    fs::path file = tableIn(contentRoot);
    if (file.empty()) file = locateAnnouncements(contentRoot);
    const NewsModel model = file.empty() ? loadNews(contentRoot) : loadNews(file);
    Json out = newsJson(model);
    if (!model.available) return out;  // nothing to draw; the JSON already says why

    const fs::path assets = locateAssetRoot(contentRoot);
    if (assets.empty()) {
        out["rendered"] = false;
        out["reason"] =
            "assets/ui/font_zh.ttc was not found; set PVZ_ASSET_ROOT or run from the repository";
        return out;
    }
    try {
        NewsOptions options;
        options.assetRoot = assets;
        options.frames = frames > 0 ? frames : 1;
        options.snapshot = snapshot;
        renderNewsHeadless(model, options);
        out["rendered"] = true;
    } catch (const std::exception& error) {
        // Never throws, same rule as the table: the caller gets an answer, not a crash.
        out["rendered"] = false;
        out["reason"] = error.what();
    }
    return out;
}
#endif

}  // namespace pvz::news
