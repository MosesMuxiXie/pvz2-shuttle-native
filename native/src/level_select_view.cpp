#include "level_select_view.hpp"

#include "audio/audio_runtime.hpp"
#include "engine/plantfood.hpp"  // engine::generatedDir(): where minigames/level_mechanics live
#include "level_badges.hpp"
#include "rewards.hpp"
#include "loc.hpp"  // the compiled LawnStrings table: the real level names live there
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"
#include "level_route.hpp"
#include "world_illustrations.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>

namespace pvz {
namespace {

constexpr SDL_FRect kBack{1146, 19, 98, 36};

SDL_Color rgb(int r, int g, int b, int a = 255) {
    return SDL_Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                     static_cast<Uint8>(a)};
}

struct Palette {
    SDL_Color page = rgb(15, 32, 35);
    SDL_Color ink = rgb(249, 239, 213);
    SDL_Color muted = rgb(188, 205, 191);
    // A7: the badge chips need a third tone between `muted` and the panel floor, otherwise the
    // "·" separators are as loud as the chips they separate.
    SDL_Color dim = rgb(92, 104, 110);
    SDL_Color accent = rgb(233, 186, 109);
};

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a), "set draw color");
    sdl::require(SDL_RenderFillRect(renderer, &rect), "fill rectangle");
}

// A chip is `label` or `label×N` (rail) and the truncation marker is `+N`. The trailing digits are
// the count, not part of the label, so `铁轨×2` has to map back to the `铁轨` dictionary row before the
// chip can be asked whether its mechanic is wired. `×` is two bytes wide in UTF-8, hence the
// explicit tail comparison instead of a plain character test.
std::string chipLabel(const std::string& chip) {
    std::size_t end = chip.size();
    while (end > 0 && std::isdigit(static_cast<unsigned char>(chip[end - 1]))) --end;
    if (end == chip.size() || end == 0) return chip;
    const std::string head = chip.substr(0, end);
    if (head.size() >= 2 && head.compare(head.size() - 2, 2, "\xC3\x97") == 0)
        return head.substr(0, head.size() - 2);
    const char mark = head.back();
    if (mark == 'x' || mark == '*' || mark == '+') return head.substr(0, head.size() - 1);
    return chip;
}

bool stageBadgeWired(const std::string& level, const std::string& kind) {
    static const Json coverage = [] {
        std::ifstream file(engine::generatedDir() / "level_playability.json");
        if (!file) return Json::object();
        Json audit = Json::parse(file, nullptr, false);
        const auto levels = audit.find("levels");
        return levels != audit.end() && levels->is_object() ? std::move(*levels) : Json::object();
    }();
    const auto stage = coverage.find(level);
    if (stage != coverage.end() && stage->is_object()) {
        const auto mechanics = stage->find("minigames");
        if (mechanics != stage->end() && mechanics->is_array()) {
            for (const auto& mechanic : *mechanics) {
                if (mechanic.is_object() && mechanic.value("kind", "") == kind)
                    return mechanic.value("engineImplemented", false) && mechanic.value("playable", false);
            }
        }
    }
    return badgeWired(kind);
}

// Draws the chips left to right, breaking on a chip boundary (a chip is never cut in half) and
// colouring each chip by its own `wired` flag: a mechanic the simulation does not run yet gets the
// muted colour plus a `（未接入）` suffix, so "the level has a vasebreaker board" and "you can play it
// here" are two visibly different statements. Returns the y below the last line.
void drawChips(TextRenderer& text, float x, float y, float right, const std::string& level,
               const std::vector<std::string>& chips, const Palette& palette) {
    constexpr int kSize = 18;
    const float dotWidth = text.width("·", kSize);
    float cursor = x;
    bool firstOnLine = true;
    for (const std::string& chip : chips) {
        const auto label = chipLabel(chip);
        const bool wired = !label.empty() && stageBadgeWired(level, badgeKindOfLabel(label));
        const std::string shown = wired || label.empty() ? chip : chip + "（未接入）";
        const float width = text.width(shown, kSize);
        const float advance = firstOnLine ? 0.0f : dotWidth + 8.0f;
        if (!firstOnLine && cursor + advance + width > right) {
            cursor = x;
            y += 26;
            firstOnLine = true;
        }
        if (!firstOnLine) {
            text.draw(cursor, y, kSize, palette.dim, "·");
            cursor += advance;
        }
        text.draw(cursor, y, kSize, wired ? palette.accent : palette.muted, shown);
        cursor += width;
        firstOnLine = false;
    }
}

using reimagined::Material;

constexpr SDL_FRect kCanvas{0, 0, 1280, 720};
constexpr SDL_FRect kTrail{311, 75, 949, 454};
constexpr SDL_FRect kLaunch{966, 566, 247, 50};
constexpr SDL_FRect kPrevious{966, 628, 118, 33};
constexpr SDL_FRect kNext{1096, 628, 117, 33};

struct TrailTheme {
    const char* backdrop;
    int tile;
    SDL_Color sky;
    SDL_Color stone;
};

const TrailTheme& themeFor(std::string_view world) {
    static constexpr std::array themes{
        TrailTheme{"reimagined-home.png", 0, {34, 74, 54, 35}, {126, 151, 92, 255}},
        TrailTheme{"reimagined-map.png", 1, {110, 71, 37, 75}, {220, 159, 80, 255}},
        TrailTheme{"reimagined-shore.png", 2, {14, 88, 109, 68}, {97, 173, 160, 255}},
        TrailTheme{"reimagined-map.png", 3, {111, 55, 35, 75}, {197, 111, 73, 255}},
        TrailTheme{"reimagined-map.png", 4, {18, 64, 100, 102}, {124, 198, 205, 255}},
        TrailTheme{"reimagined-map.png", 5, {41, 33, 72, 96}, {165, 145, 187, 255}},
        TrailTheme{"reimagined-map.png", 6, {31, 71, 119, 99}, {169, 207, 221, 255}},
        TrailTheme{"reimagined-map.png", 7, {42, 98, 118, 62}, {202, 185, 139, 255}},
        TrailTheme{"reimagined-map.png", 8, {108, 48, 60, 69}, {218, 158, 134, 255}},
    };
    constexpr std::array homes{0, 1, 2, 3, 4, 5, 2, 0, 6, 8, 0, 4, 8,
                                7, 0, 8, 5, 5, 4, 8, 3, 8, 8, 1, 7, 5, 0};
    return themes[static_cast<std::size_t>(homes[WorldIllustrations::indexOf(world)])];
}

bool hit(const SDL_FRect& rect, SDL_FPoint point) {
    return SDL_PointInRectFloat(&point, &rect);
}

SDL_FRect nodeBox(SDL_FPoint node) {
    return {node.x - 33.f, node.y - 26.f, 66.f, 56.f};
}

void trailButton(reimagined::Skin& skin, TextRenderer& text, const SDL_FRect& rect, std::string_view label,
                 Material material, SDL_FPoint pointer, int size) {
    skin.button(rect, material, material != Material::locked && hit(rect, pointer));
    reimagined::centered(text, rect.x + rect.w * .5f, rect.y + (rect.h - size) * .5f - 2.f,
                         size, reimagined::cream, std::string(label));
}

void disc(SDL_Renderer* renderer, SDL_FPoint center, float radius, float height,
          SDL_Color rim, SDL_Color light) {
    constexpr int sides = 24;
    std::array<SDL_Vertex, sides + 1> vertices{};
    std::array<int, sides * 3> triangles{};
    vertices[0] = {{center.x - radius * .19f, center.y - height * .22f},
                   reimagined::renderColor(light), {}};
    for (int i = 0; i < sides; ++i) {
        const float radians = static_cast<float>(i) * 6.2831853f / sides;
        vertices[i + 1] = {{center.x + std::cos(radians) * radius, center.y + std::sin(radians) * height},
                           reimagined::renderColor(rim), {}};
        triangles[i * 3 + 1] = i + 1;
        triangles[i * 3 + 2] = (i + 1) % sides + 1;
    }
    sdl::require(SDL_RenderGeometry(renderer, nullptr, vertices.data(), sides + 1, triangles.data(), sides * 3),
                 "draw trail marker");
}

void bridge(SDL_Renderer* renderer, SDL_FPoint from, SDL_FPoint to, SDL_Color stone, bool cleared) {
    std::array<SDL_FPoint, 13> path{};
    for (std::size_t i = 0; i < path.size(); ++i) {
        const float p = static_cast<float>(i) / (path.size() - 1);
        path[i] = {std::lerp(from.x, to.x, p), std::lerp(from.y, to.y, sdl::sceneEase(p))};
    }
    for (int row = 11; row >= -7; --row) {
        const SDL_Color tint = row > 6 ? SDL_Color{21, 26, 29, 230} :
            reimagined::shade(stone, row == -7 ? 52.f : cleared ? -1.f : -47.f);
        auto course = path;
        for (auto& point : course) point.y += static_cast<float>(row);
        sdl::require(SDL_SetRenderDrawColor(renderer, tint.r, tint.g, tint.b, tint.a) &&
                     SDL_RenderLines(renderer, course.data(), static_cast<int>(course.size())), "draw trail bridge");
    }
}

void drawPlatform(SDL_Renderer* renderer, SDL_Texture* atlas, int cell, SDL_FPoint point, bool reflected) {
    if (!atlas) return;
    float width = 0.f, height = 0.f;
    sdl::require(SDL_GetTextureSize(atlas, &width, &height), "measure trail atlas");
    const SDL_FRect source{width * (cell % 3) / 3.f + 1.f, height * (cell / 3) / 3.f + 1.f,
                           width / 3.f - 2.f, height / 3.f - 2.f};
    const SDL_FRect dest{point.x - 75.f, point.y - 57.f, 150.f, 138.f};
    sdl::require(SDL_RenderTextureRotated(renderer, atlas, &source, &dest, 0., nullptr,
                 reflected ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE), "draw trail platform");
}

void drawWaypoint(SDL_Renderer* renderer, TextRenderer& text, SDL_FPoint point, int number,
                  const LevelSelectRow& row, bool special, bool selected, bool hover, float pulse) {
    if (selected || hover)
        reimagined::glow(renderer, point.x, point.y, 65.f, 50.f,
                        {240, 190, 103, static_cast<Uint8>(selected ? 154.f + 39.f * pulse : 104.f)});
    disc(renderer, {point.x + 2.f, point.y + 7.f}, 36.f, 28.f, {31, 27, 27, 255}, {71, 44, 34, 255});
    const auto border = selected ? SDL_Color{239, 185, 90, 255} : SDL_Color{138, 113, 78, 255};
    disc(renderer, point, 36.f, 28.f, border, reimagined::cream);
    const auto rim = row.cleared ? SDL_Color{37, 86, 57, 255} :
        special ? SDL_Color{70, 50, 93, 255} : SDL_Color{34, 66, 70, 255};
    disc(renderer, point, 31.f, 23.f, rim, reimagined::shade(rim, selected ? 57.f : 35.f));
    reimagined::centered(text, point.x, point.y - 15.f, 25, reimagined::cream, std::to_string(number));
    if (row.cleared || row.dropsSeedPackets) {
        const std::string tag = row.stars > 0 ? std::string(static_cast<std::size_t>(row.stars), '*') :
            row.dropsSeedPackets ? "种子" : "已过";
        reimagined::centered(text, point.x, point.y + 27.f, 16, reimagined::brass, tag);
    }
}

// `[EGYPT_LEVEL_NAME]` → `EGYPT_LEVEL_NAME`; the sheet's own spelling is what the table is keyed by.
std::string stripBrackets(std::string key) {
    while (!key.empty() && (key.front() == '[' || key.front() == ' ')) key.erase(key.begin());
    while (!key.empty() && (key.back() == ']' || key.back() == ' ')) key.pop_back();
    return key;
}

// The title the player reads.
//
// `content/levels/*.json` carries the shipped `title` ("SHUTTLE - AE - Day 1"), which is an import
// artefact: `SHUTTLE` is this rebuild's name and the string comes from the lawn-string template
// `EGYPT_LEVEL_NAME` = "SHUTTLE - AE - Day {LEVEL_NUMBER}". So the resolved string is used only when
// it says something else; otherwise the screen names the level the way the world does:
// `<world> 第 N 关`, with N from `extra.level_number` (falling back to the catalog index).
std::string levelTitle(const loc::Strings& strings, const LevelDefinition& level,
                       const std::string& worldName) {
    std::string key;
    if (level.extra.is_object()) {
        const auto found = level.extra.find("name_key");
        if (found != level.extra.end() && found->is_string())
            key = stripBrackets(found->get<std::string>());
    }
    const std::string resolved = key.empty() ? "" : loc::resolve(strings, key, "");
    const bool expand = resolved.find(" Expand - ") != std::string::npos;
    const bool extra = resolved.find(" Extra - ") != std::string::npos;
    const bool frontyardChapter = level.world == "frontyard" && resolved.starts_with("Your House");
    if (!expand && !extra && !frontyardChapter && !resolved.empty() && resolved != key &&
        resolved.find("SHUTTLE") == std::string::npos && resolved.find("{LEVEL_NUMBER}") == std::string::npos)
        return resolved;
    // `index` is the world's play order and repeats across a world's chapters (frontyard has
    // several); `extra.level_number` is the sheet's own counter and repeats the same way. The id's
    // tail is the only number that is unique inside a world (`frontyard_11` is chapter 11), so it
    // wins, and the sheet values are only fallbacks.
    int number = 0;
    const std::size_t underscore = level.id.rfind('_');
    if (underscore != std::string::npos) {
        const std::string tail = level.id.substr(underscore + 1);
        if (!tail.empty() && std::all_of(tail.begin(), tail.end(), [](unsigned char c) {
                return std::isdigit(c) != 0;
            }))
            number = std::stoi(tail);
    }
    if (number <= 0 && level.extra.is_object()) {
        const auto found = level.extra.find("level_number");
        if (found != level.extra.end() && found->is_number())
            number = static_cast<int>(found->get<double>());
    }
    if (number <= 0) number = level.index > 0 ? level.index : 1;
    if (expand || extra) {
        const char* time = resolved.find("Night ") == std::string::npos ? "白昼" : "夜晚";
        return std::string(expand ? "拓展" : "额外") + "第 " + std::to_string(number) + " 关 · " + time;
    }
    return (worldName.empty() ? level.world : worldName) + " 第 " + std::to_string(number) + " 关";
}

// Three star slots: filled for the stars the save holds, hollow for the rest. Drawn instead of
// written because `★` at card size reads as punctuation, and the empty slots are what make "1 of 3"
// visible without arithmetic.
void drawStars(TextRenderer& text, float right, float y, int stars) {
    for (int i = 0; i < 3; ++i) {
        const bool filled = i < stars;
        text.draw(right - static_cast<float>(3 - i) * 20.0f, y, 15,
                  filled ? SDL_Color{236, 196, 92, 255} : SDL_Color{96, 106, 112, 255},
                  filled ? "★" : "☆");
    }
}

// Cuts `utf8` down to `maxWidth` and marks the cut with an ellipsis: a card title that runs under
// the next card is worse than a shortened one.
std::string ellipsize(TextRenderer& text, const std::string& utf8, int pixelSize, float maxWidth) {
    if (text.width(utf8, pixelSize) <= maxWidth) return utf8;
    const auto codepoints = decodeUtf8(utf8);
    std::string out;
    for (const std::uint32_t codepoint : codepoints) {
        std::string candidate = out;
        if (codepoint < 0x80) {
            candidate.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            candidate.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            candidate.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint < 0x10000) {
            candidate.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            candidate.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            candidate.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            candidate.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            candidate.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            candidate.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            candidate.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
        if (text.width(candidate + "…", pixelSize) > maxWidth) break;
        out = candidate;
    }
    return out.empty() ? utf8 : out + "…";
}

// The list is built once, from the catalog and the save, so the picture and the JSON row set are
// the same data. Sorted by the level's own `index` (the order the world plays it in), then by id so
// two levels that share an index cannot swap places between runs.
std::vector<LevelSelectRow> buildRows(const Catalog& catalog, const Progress& progress,
                                      const std::string& world) {
    std::vector<LevelSelectRow> rows;
    const auto file = engine::generatedDir() / RewardTable::kFileName;
    const RewardTable* rewards = std::filesystem::is_regular_file(file) ? &RewardTable::shared() : nullptr;
    for (const auto& entry : catalog.levels) {
        if (entry.second.world != world) continue;
        LevelSelectRow row;
        row.id = entry.first;
        row.index = entry.second.index;
        row.title = entry.second.title;
        if (rewards && entry.second.extra.is_object()) {
            const auto package = entry.second.extra.find("package");
            if (package != entry.second.extra.end() && package->is_string())
                row.dropsSeedPackets = !rewards->seedRowsForPackage(package->get_ref<const std::string&>()).empty();
        }
        if (const LevelRecord* record = progress.find(entry.first)) {
            row.stars = record->stars;
            row.cleared = record->cleared;
        }
        rows.push_back(std::move(row));
    }
    std::sort(rows.begin(), rows.end(), [](const LevelSelectRow& a, const LevelSelectRow& b) {
        if (a.index != b.index) return a.index < b.index;
        return a.id < b.id;
    });
    return rows;
}

}  // namespace

LevelSelectResult runLevelSelect(const Catalog& catalog, const Progress& progress,
                                 const LevelSelectOptions& options) {
    const auto fontFile = options.assetRoot / "ui/font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile))
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");

    LevelSelectResult result;
    result.world = options.worldId;
    result.keys = progress.keys;
    result.stars = progress.totalStars();
    result.rows = buildRows(catalog, progress, options.worldId);
    result.levels = static_cast<int>(result.rows.size());
    result.cleared = static_cast<int>(std::count_if(result.rows.begin(), result.rows.end(),
        [](const LevelSelectRow& row) { return row.cleared; }));
    const auto badges = loadBadges(engine::generatedDir());
    const auto strings = loc::load(engine::generatedDir());
    const auto world = catalog.worlds.find(options.worldId);
    const std::string name = world == catalog.worlds.end() || world->second.name.empty()
        ? options.worldId : world->second.name;
    struct LevelLabel {
        std::string title;
        std::vector<std::string> chips;
        bool night = false;
    };
    std::vector<LevelLabel> labels;
    labels.reserve(result.rows.size());
    for (const auto& row : result.rows) {
        const auto& definition = catalog.levels.at(row.id);
        labels.push_back({levelTitle(strings, definition, name), badgesFor(badges, row.id),
                          definition.extra.value("night", false)});
    }

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Levels");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    reimagined::Skin skin(renderer);
    const Palette palette;
    const auto content = catalog.levels.empty() ? std::filesystem::path{} :
        catalog.levels.begin()->second.file.parent_path().parent_path();
    const auto visuals = content / "visuals";
    const auto& theme = themeFor(options.worldId);
    const auto backdrop = reimagined::optionalArt(renderer, visuals / theme.backdrop);
    const auto platforms = reimagined::optionalArt(renderer, visuals / "level-route-platforms.png");
    if (platforms)
        sdl::require(SDL_SetTextureBlendMode(platforms.get(), SDL_BLENDMODE_BLEND), "blend trail platforms");
    WorldIllustrations illustrations(renderer, visuals / "world-carousel");
    attachAudio(options.assetRoot, headless);
    playAudioMusicForWorld("map");

    LevelRoute route(result.levels);
    bool running = true;
    bool entered = headless && result.levels > 0;
    bool pressed = false;
    int pressedNode = -1;
    int frames = 0;
    auto lastFrame = SDL_GetTicks();
    const auto openedAt = lastFrame;
    const auto findNode = [&](SDL_FPoint point) {
        if (!hit(kTrail, point)) return -1;
        for (int index = 0; index < result.levels; ++index) {
            if (hit(nodeBox(route.node(index)), point)) return index;
        }
        return -1;
    };
    const auto launch = [&] {
        if (result.levels == 0) return;
        entered = true;
        running = false;
        playAudioClick();
    };

    while (running) {
        const int before = route.selected();
        SDL_Event event;
        while (running && SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                entered = false;
                running = false;
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                pressed = false;
                route.cancelDrag();
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                const int selected = route.selected();
                switch (event.key.key) {
                    case SDLK_ESCAPE: entered = false; result.backToMap = true; running = false; break;
                    case SDLK_UP: case SDLK_LEFT: route.select(selected - 1); break;
                    case SDLK_DOWN: case SDLK_RIGHT: route.select(selected + 1); break;
                    case SDLK_PAGEDOWN: route.select(selected + LevelRoute::levelsPerPage); break;
                    case SDLK_PAGEUP: route.select(selected - LevelRoute::levelsPerPage); break;
                    case SDLK_HOME: route.select(0); break;
                    case SDLK_END: route.select(result.levels - 1); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER:
                        if (!event.key.repeat) launch();
                        break;
                    default: break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL && !pressed) {
                const float scroll = event.wheel.x != 0.f ? event.wheel.x : -event.wheel.y;
                if (scroll != 0.f) route.select(route.selected() + (scroll > 0.f ? 1 : -1));
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
                       SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                const SDL_FPoint point{event.button.x, event.button.y};
                if (hit(kBack, point)) {
                    entered = false;
                    result.backToMap = true;
                    running = false;
                } else if (hit(kLaunch, point)) launch();
                else if (hit(kPrevious, point)) route.select(route.selected() - LevelRoute::levelsPerPage);
                else if (hit(kNext, point)) route.select(route.selected() + LevelRoute::levelsPerPage);
                else if (hit(kTrail, point) && result.levels > 0) {
                    pressed = true;
                    pressedNode = findNode(point);
                    route.beginDrag(point.x);
                }
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && pressed &&
                       SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                route.dragTo(event.motion.x);
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT && pressed) {
                if (SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                    const SDL_FPoint point{event.button.x, event.button.y};
                    if (!route.endDrag(point.x) && pressedNode >= 0 && pressedNode == findNode(point)) {
                        route.select(pressedNode);
                        if (event.button.clicks >= 2) launch();
                    }
                } else route.cancelDrag();
                pressed = false;
            }
        }
        if (!running) break;
        if (route.selected() != before) playAudioClick();
        pumpAudio();

        const Uint64 now = SDL_GetTicks();
        route.step(static_cast<float>(now - lastFrame), headless);
        lastFrame = now;
        const float pulse = headless ? 0.f : std::sin(static_cast<float>((now - openedAt) % 6000) * .00418879f);
        const auto pointer = reimagined::pointer(renderer, headless);
        const int selected = route.focused();
        const int hovered = findNode(pointer);
        sdl::beginFrame(renderer);
        fill(renderer, kCanvas, palette.page);
        reimagined::cover(renderer, backdrop.get(), kCanvas);
        reimagined::wash(renderer, kCanvas, theme.sky, theme.sky, {8, 23, 25, 155}, {10, 24, 25, 164});
        reimagined::wash(renderer, {0, 425, 1280, 295}, {10, 24, 24, 0}, {10, 24, 24, 0},
                         {10, 24, 24, 233}, {10, 24, 24, 233});
        const SDL_Rect clip{311, 75, 949, 454};
        sdl::require(SDL_SetRenderClipRect(renderer, &clip), "clip level trail");
        for (int index = 1; index < result.levels; ++index) {
            const auto from = route.node(index - 1);
            const auto to = route.node(index);
            if (to.x < kTrail.x || from.x > kTrail.x + kTrail.w) continue;
            bridge(renderer, from, to, theme.stone, result.rows[static_cast<std::size_t>(index - 1)].cleared);
        }
        for (int index = 0; index < result.levels; ++index) {
            const auto point = route.node(index);
            if (point.x + 75.f < kTrail.x || point.x - 75.f > kTrail.x + kTrail.w) continue;
            reimagined::glow(renderer, point.x, point.y + 33.f, 74.f, 34.f, {8, 16, 19, 156});
            drawPlatform(renderer, platforms.get(), theme.tile, point, index % 2 != 0);
            const auto ordinal = static_cast<std::size_t>(index);
            drawWaypoint(renderer, text, point, index + 1, result.rows[ordinal],
                         !labels[ordinal].chips.empty(), index == selected, hovered == index, pulse);
        }
        sdl::require(SDL_SetRenderClipRect(renderer, nullptr), "restore level trail viewport");

        skin.band({18, 8, 1244, 57});
        reimagined::title(text, 40, 11, 30, "关卡路线");
        const std::string balance = "星星 " + std::to_string(result.stars) + "   钥匙 " + std::to_string(result.keys);
        reimagined::label(text, 1120.f - text.width(balance, 20), 23, 20, palette.accent, balance);
        trailButton(skin, text, kBack, "世界地图", Material::bronze, pointer, 17);

        reimagined::glow(renderer, 172, 319, 179, 202, {15, 35, 36, 167});
        (void)illustrations.draw(options.worldId, {23, 155, 300, 309}, 255);
        const auto worldTitle = ellipsize(text, name, 33, 285);
        reimagined::title(text, 173.f - text.width(worldTitle, 33) * .5f, 455, 33, worldTitle);
        const auto worldProgress = std::to_string(result.cleared) + " / " + std::to_string(result.levels) + " 关已通关";
        reimagined::centered(text, 173, 500, 18, palette.ink, worldProgress);

        skin.frame({23, 545, 1234, 131}, Material::dark, 8);
        const auto index = static_cast<std::size_t>(selected);
        if (result.levels > 0) {
            const auto& row = result.rows[index];
            const auto& label = labels[index];
            reimagined::title(text, 48, 557, 28, ellipsize(text, label.title, 28, 644));
            const auto stage = std::to_string(selected + 1) + " / " + std::to_string(result.levels) +
                "   ·   " + (row.cleared ? "已通关" : "未通关");
            std::string hint = stage;
            if (label.night) hint += "   ·   夜间无天降阳光";
            if (row.dropsSeedPackets) hint += "   ·   种子包奖励";
            reimagined::label(text, 50, 594, 16, palette.muted, hint);
            if (row.stars > 0) drawStars(text, 916, 570, row.stars);
            if (!label.chips.empty()) drawChips(text, 50, 620, 930, row.id, label.chips, palette);
        } else {
            reimagined::title(text, 48, 568, 26, "这个世界暂无关卡");
        }
        trailButton(skin, text, kLaunch, "开始关卡", result.levels ? Material::leaf : Material::locked, pointer, 22);
        trailButton(skin, text, kPrevious, "前一段", selected > 0 ? Material::bronze : Material::locked, pointer, 16);
        trailButton(skin, text, kNext, "后一段", selected + 1 < result.levels ? Material::bronze : Material::locked, pointer, 16);
        reimagined::label(text, 39, 690, 15, palette.muted, "拖动 / 滚轮浏览   ·   方向键逐关选择   ·   双击 / Enter 开始   ·   Esc 返回");

        if (result.levels > 0) {
            const auto bounds = nodeBox(route.node(selected));
            result.selectedRect = {bounds.x, bounds.y, bounds.w, bounds.h};
        }
        if (!options.snapshot.empty()) saveScreenSnapshot(renderer, options.snapshot);
        sdl::present(renderer, "present level route");
        if (++frames >= options.frames && headless) break;
        if (!headless) SDL_Delay(16);
    }

    result.selected = route.selected();
    if (result.levels > 0) {
        const auto index = static_cast<std::size_t>(result.selected);
        if (entered) result.selectedLevel = result.rows[index].id;
        result.badges = labels[index].chips;
        result.badgeLine = badgeLine(result.badges);
    }
    return result;
}

Json levelSelectJson(const LevelSelectResult& result) {
    Json out;
    out["world"] = result.world;
    out["levels"] = result.levels;
    out["cleared"] = result.cleared;
    out["selected"] = result.selectedLevel;
    // B6b: every chip answers "is this mechanic wired?" so a UI (and a test) can tell 砸罐子 (the
    // simulation runs it) from 三消 (the original data has it, this build does not). The chip order is
    // `LevelSelectResult.badges`, which is already rank-sorted; this writer never reorders.
    out["badges"] = Json::array();
    for (const std::string& chip : result.badges) {
        Json item = Json::object();
        item["label"] = chip;
        const std::string kind = badgeKindOfLabel(chipLabel(chip));
        if (!kind.empty()) item["kind"] = kind;
        item["wired"] = !kind.empty() && stageBadgeWired(result.selectedLevel, kind);
        // `+N` is the "there are more" marker, not a mechanic: it has no label of its own and nothing
        // to wire, so it is flagged instead of pretending to be a badge.
        if (chipLabel(chip).empty() && !chip.empty()) item["marker"] = true;
        out["badges"].push_back(std::move(item));
    }
    return out;
}

}  // namespace pvz
