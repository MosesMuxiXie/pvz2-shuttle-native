#include "worldmap_view.hpp"

#include "audio/audio_runtime.hpp"
#include "engine/plantfood.hpp"  // engine::generatedDir(): where metagame.json lives
#include "progress.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"
#include "world_carousel.hpp"
#include "world_illustrations.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace pvz {
namespace {

using map::WorldInfo;
using map::WorldState;
using map::WorldStatus;
using reimagined::Material;

constexpr SDL_FRect kCanvas{0, 0, 1280, 720};
constexpr SDL_FRect kDisplayArea{16, 91, 1248, 373};
constexpr SDL_FRect kBack{1146, 19, 98, 36};
constexpr SDL_FRect kEnter{520, 575, 240, 48};
constexpr SDL_FRect kLeft{31, 398, 47, 53};
constexpr SDL_FRect kRight{1202, 398, 47, 53};
constexpr SDL_Color muted{189, 207, 192, 255};
constexpr SDL_Color amber{241, 189, 113, 255};

std::string worldName(const WorldInfo& world) {
    return world.nameZh.empty() ? world.id : world.nameZh;
}

std::string gateLabel(const WorldStatus& status) {
    if (status.requiredKeys > 0) return "需要 " + std::to_string(status.requiredKeys) + " 把钥匙";
    if (status.requiredStars > 0) return "需要 " + std::to_string(status.requiredStars) + " 颗星";
    return "尚未开放";
}

std::string clipText(TextRenderer& text, const std::string& value, int size, float width) {
    if (text.width(value, size) <= width) return value;
    std::string prefix = value;
    do {
        auto start = prefix.size() - 1;
        while (start > 0 && (static_cast<unsigned char>(prefix[start]) & 0xc0) == 0x80) --start;
        prefix.resize(start);
    } while (!prefix.empty() && text.width(prefix + "…", size) > width);
    return prefix + "…";
}

bool contains(const SDL_FRect& rect, SDL_FPoint point) {
    return SDL_PointInRectFloat(&point, &rect);
}

void button(reimagined::Skin& skin, TextRenderer& text, const SDL_FRect& rect, const std::string& name,
            Material material, SDL_FPoint pointer, int size = 20) {
    skin.button(rect, material, material != Material::locked && contains(rect, pointer));
    reimagined::centered(text, rect.x + rect.w * .5f, rect.y + (rect.h - size) * .5f - 2,
                         size, reimagined::cream, name);
}

void arrow(SDL_Renderer* renderer, reimagined::Skin& skin, const SDL_FRect& rect, bool next,
           bool available, SDL_FPoint pointer) {
    skin.button(rect, available ? Material::bronze : Material::locked, available && contains(rect, pointer));
    const float x = rect.x + rect.w * .5f, y = rect.y + rect.h * .5f;
    const float facing = next ? 1.f : -1.f;
    const SDL_FPoint line[]{{x - 6 * facing, y - 11}, {x + 6 * facing, y}, {x - 6 * facing, y + 11}};
    const auto ink = available ? reimagined::cream : muted;
    sdl::require(SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, ink.a) &&
                 SDL_RenderLines(renderer, line, 3), "draw world navigation arrow");
}

SDL_FRect worldTab(int index, int total) {
    constexpr float spacing = 27.f, width = 25.f;
    return {640.f + (index - (total - 1) * .5f) * spacing - width * .5f, 654.f, width, 30.f};
}

struct WorldSlot {
    int index;
    SDL_FRect bounds;
    float distance;
};

std::vector<WorldSlot> visibleWorlds(const WorldCarousel& selector, int count, float seconds) {
    std::vector<WorldSlot> result;
    result.reserve(6);
    for (int i = 0; i < count; ++i) {
        const auto bounds = selector.portrait(i, seconds);
        if (bounds.x + bounds.w <= 0.f || bounds.x >= kCanvas.w) continue;
        result.push_back({i, bounds, std::abs(i - selector.position())});
    }
    std::stable_sort(result.begin(), result.end(), [](const WorldSlot& a, const WorldSlot& b) {
        return a.distance > b.distance;
    });
    return result;
}

void saveSnapshot(SDL_Renderer* renderer, const std::filesystem::path& path) {
    if (path.extension() == ".png" || path.extension() == ".PNG") {
        sdl::Surface pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
        sdl::require(bool(pixels), "read frame");
        sdl::require(IMG_SavePNG(pixels.get(), pathUtf8(path).c_str()),
                     pathUtf8(path) + ": save snapshot");
        return;
    }
    sdl::snapshot(renderer, path);
}

}  // namespace

MetagameCounts loadMetagameCounts(const std::filesystem::path& generatedDir) {
    MetagameCounts counts;
    if (generatedDir.empty()) {
        counts.note = "generated directory not found (set PVZ_GENERATED_DIR or run from the repository root)";
        return counts;
    }
    const auto file = generatedDir / "metagame.json";
    std::ifstream in(file);
    if (!in) {
        counts.note = pathUtf8(file) + ": cannot open";
        return counts;
    }
    Json doc;
    try {
        in >> doc;
    } catch (const std::exception& error) {
        counts.note = pathUtf8(file) + ": " + error.what();
        return counts;
    }
    if (!doc.is_object()) {
        counts.note = pathUtf8(file) + ": top level is not an object";
        return counts;
    }
    // Each number is read through `find`, so a table that lost one block still contributes the
    // other: the line then says what is known instead of disappearing as a whole.
    const auto numberAt = [](const Json& root, const char* block, const char* key) -> int {
        const auto outer = root.find(block);
        if (outer == root.end() || !outer->is_object()) return 0;
        const auto inner = outer->find("counts");
        if (inner == outer->end() || !inner->is_object()) return 0;
        const auto value = inner->find(key);
        if (value == inner->end() || !value->is_number()) return 0;
        return static_cast<int>(value->get<double>());
    };
    counts.plants = numberAt(doc, "almanac", "plants");
    counts.zombies = numberAt(doc, "almanac", "zombies");
    counts.drops = numberAt(doc, "garden", "collectables");
    counts.loaded = counts.plants > 0 || counts.zombies > 0 || counts.drops > 0;
    if (!counts.loaded) counts.note = pathUtf8(file) + ": no almanac or garden counts";
    return counts;
}

WorldMapScreenResult runWorldMapScreen(const Catalog& catalog, const map::WorldMap& map,
                                       const WorldMapScreenOptions& options) {
    const auto fontFile = options.assetRoot / "ui/font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile))
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");

    Progress progress;
    if (!options.progressFile.empty()) progress = loadProgress(options.progressFile);
    WorldMapScreenResult result;
    result.worlds = static_cast<int>(map.worlds().size());
    result.stars = progress.totalStars();
    result.keys = progress.keys;
    result.metagame = loadMetagameCounts(engine::generatedDir());
    if (map.worlds().empty()) return result;
    result.routeLinks = result.worlds - 1;

    std::vector<WorldStatus> states;
    states.reserve(map.worlds().size());
    for (const WorldInfo& world : map.worlds()) {
        const int cleared = map::clearedLevelsFor(progress, world.id);
        states.push_back(map.status(world.id, result.stars, result.keys, cleared));
        if (states.back().state == WorldState::available) ++result.unlocked;
        if (states.back().state == WorldState::completed) ++result.completed;
    }
    result.clearedWorlds = result.completed;

    std::map<std::string, std::string> firstLevels;
    for (const auto& [id, level] : catalog.levels) {
        auto [it, inserted] = firstLevels.try_emplace(level.world, id);
        if (!inserted && id < it->second) it->second = id;
    }
    const auto start = std::find_if(map.worlds().begin(), map.worlds().end(),
        [&](const WorldInfo& world) { return world.id == options.initialWorld; });
    WorldCarousel selector(result.worlds, start == map.worlds().end() ? 0 :
                           static_cast<int>(start - map.worlds().begin()));
    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - World map");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    reimagined::Skin skin(renderer);
    const auto content = catalog.levels.empty() ? std::filesystem::path{} :
        catalog.levels.begin()->second.file.parent_path().parent_path();
    const auto vista = reimagined::optionalArt(renderer, content / "visuals/reimagined-map.png");
    WorldIllustrations illustrations(renderer, content / "visuals/world-carousel");
    attachAudio(options.assetRoot, headless);
    playAudioMenuMusic();

    auto slots = visibleWorlds(selector, result.worlds, 0.f);
    const auto hitWorld = [&](SDL_FPoint point) {
        const auto hit = std::find_if(slots.rbegin(), slots.rend(), [&](const WorldSlot& slot) {
            return contains(slot.bounds, point);
        });
        return hit == slots.rend() ? -1 : hit->index;
    };
    Uint64 lastFrame = SDL_GetTicks();
    const Uint64 started = lastFrame;
    std::optional<Uint64> opening;
    const auto enter = [&] {
        const auto index = static_cast<std::size_t>(selector.selected());
        if (opening || states[index].state == WorldState::locked) return;
        const auto& world = map.worlds()[index];
        const auto level = firstLevels.find(world.id);
        if (level == firstLevels.end()) return;
        result.enteredWorld = world.id;
        result.enteredLevel = level->second;
        opening = SDL_GetTicks();
        playAudioClick();
    };

    bool running = true;
    int frames = 0;
    bool mouseDown = false;
    int pressedWorld = -1;
    while (running) {
        const int before = selector.selected();
        SDL_Event event;
        while (running && SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                result.enteredWorld.clear();
                result.enteredLevel.clear();
                running = false;
            } else if (opening) {
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                    result.enteredWorld.clear();
                    result.enteredLevel.clear();
                    opening.reset();
                }
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                selector.cancelDrag();
                mouseDown = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
                    case SDLK_ESCAPE: running = false; break;
                    case SDLK_LEFT: case SDLK_UP: selector.move(-1); break;
                    case SDLK_RIGHT: case SDLK_DOWN: selector.move(1); break;
                    case SDLK_HOME: selector.select(0); break;
                    case SDLK_END: selector.select(result.worlds - 1); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER:
                        if (!event.key.repeat) enter();
                        break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL && !mouseDown) {
                const float scroll = event.wheel.x != 0.f ? event.wheel.x : -event.wheel.y;
                if (scroll != 0.f) selector.move(scroll > 0.f ? 1 : -1);
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
                       SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                const SDL_FPoint point{event.button.x, event.button.y};
                if (contains(kBack, point)) running = false;
                else if (contains(kEnter, point)) enter();
                else if (contains(kLeft, point)) selector.move(-1);
                else if (contains(kRight, point)) selector.move(1);
                else if (contains(kDisplayArea, point)) {
                    mouseDown = true;
                    pressedWorld = hitWorld(point);
                    selector.beginDrag(point.x);
                } else {
                    for (int i = 0; i < result.worlds; ++i) {
                        if (!contains(worldTab(i, result.worlds), point)) continue;
                        selector.select(i);
                        break;
                    }
                }
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && mouseDown &&
                       SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                selector.dragTo(event.motion.x);
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT && mouseDown) {
                if (SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                    const SDL_FPoint point{event.button.x, event.button.y};
                    if (!selector.endDrag(point.x) && pressedWorld >= 0 && hitWorld(point) == pressedWorld) {
                        if (selector.selected() == pressedWorld) enter();
                        else selector.select(pressedWorld);
                    }
                } else {
                    selector.cancelDrag();
                }
                mouseDown = false;
            }
        }
        if (!running) break;
        if (before != selector.selected()) playAudioClick();
        pumpAudio();
        const Uint64 now = SDL_GetTicks();
        selector.step(static_cast<float>(now - lastFrame), headless);
        lastFrame = now;
        slots = visibleWorlds(selector, result.worlds, headless ? 0.f : static_cast<float>((now - started) % 60000) / 1000.f);
        const auto pointer = reimagined::pointer(renderer, headless);
        sdl::beginFrame(renderer);
        constexpr SDL_Color deep{14, 35, 38, 255};
        reimagined::wash(renderer, kCanvas, deep, deep, deep, deep);
        reimagined::cover(renderer, vista.get(), kCanvas);
        reimagined::wash(renderer, kCanvas, {9, 25, 30, 146}, {12, 28, 30, 120},
                         {11, 29, 30, 148}, {14, 23, 24, 163});
        reimagined::wash(renderer, {0, 402, 1280, 318}, {9, 22, 24, 0}, {9, 22, 24, 0},
                         {9, 22, 24, 239}, {9, 22, 24, 239});
        skin.band({18, 8, 1244, 57});
        reimagined::title(text, 40, 11, 30, "世界地图");
        const std::string balance = "星星 " + std::to_string(result.stars) + "   钥匙 " + std::to_string(result.keys);
        reimagined::label(text, kBack.x - 26 - text.width(balance, 20), 23, 20, amber, balance);
        button(skin, text, kBack, "返回", Material::bronze, pointer, 18);

        const int selected = selector.focused();
        const auto& world = map.worlds()[static_cast<std::size_t>(selected)];
        const auto& state = states[static_cast<std::size_t>(selected)];
        const auto center = selector.portrait(selected);
        reimagined::glow(renderer, center.x + center.w * .5f, 269, 250, 209, {107, 160, 132, 123});
        for (const auto& slot : slots) {
            const auto& item = map.worlds()[static_cast<std::size_t>(slot.index)];
            const bool focus = slot.index == selected;
            const auto& rect = slot.bounds;
            const float x = rect.x + rect.w * .5f;
            const float base = rect.y + rect.h * .86f;
            reimagined::glow(renderer, x, base + 10, rect.w * .34f, rect.h * .10f, {8, 22, 21, 197});
            const auto opacity = static_cast<Uint8>(std::max(92.f, 255.f - 53.f * slot.distance));
            if (!illustrations.draw(item.id, rect, opacity)) {
                const SDL_FRect emblem{x - rect.w * .16f, rect.y + rect.h * .33f, rect.w * .32f, rect.h * .34f};
                skin.tile(emblem, focus ? Material::bronze : Material::dark, 8);
                const int size = focus ? 26 : 15;
                reimagined::centered(text, x, emblem.y + (emblem.h - size) * .5f, size, reimagined::cream,
                                     clipText(text, worldName(item), size, emblem.w - 16));
            }
            if (!focus && slot.distance < 1.85f) {
                const int size = slot.distance < 1.4f ? 18 : 15;
                reimagined::centered(text, x, rect.y + rect.h, size, muted,
                                     clipText(text, worldName(item), size, std::min(rect.w, 170.f)));
            }
        }
        arrow(renderer, skin, kLeft, false, selected > 0, pointer);
        arrow(renderer, skin, kRight, true, selected + 1 < result.worlds, pointer);

        const std::string title = clipText(text, worldName(world), 39, 600.f);
        reimagined::title(text, 640.f - text.width(title, 39) * .5f, 460, 39, title);
        reimagined::centered(text, 640, 506, 18, muted, clipText(text, world.desc, 18, 680.f));
        const auto progressLabel = std::to_string(state.clearedLevels) + " / " + std::to_string(world.levels) +
            " 关   ·   难度 " + std::to_string(world.difficulty);
        reimagined::centered(text, 640, 540, 19, reimagined::cream, progressLabel);
        const bool canEnter = state.state != WorldState::locked && firstLevels.contains(world.id);
        button(skin, text, kEnter, canEnter ? "进入世界" :
            state.state == WorldState::locked ? gateLabel(state) : "暂无关卡",
            canEnter ? Material::leaf : Material::locked, pointer, 22);

        for (int i = 0; i < result.worlds; ++i) {
            const auto tab = worldTab(i, result.worlds);
            const bool active = i == selected;
            const float size = active ? 15.f : contains(tab, pointer) ? 12.f : 8.f;
            skin.face({tab.x + (tab.w - size) * .5f, tab.y + (tab.h - size) * .5f, size, size},
                      active ? Material::bronze : Material::silver, .42f);
        }
        reimagined::label(text, 38, 690, 16, muted, "拖动 / 滚轮切换   ·   Enter 进入   ·   Esc 返回");
        const auto position = std::to_string(selected + 1) + " / " + std::to_string(result.worlds);
        reimagined::label(text, 1242 - text.width(position, 16), 690, 16, amber, position);

        if (opening) {
            const float fraction = sdl::sceneEase(static_cast<float>(now - *opening) / 145.f);
            reimagined::glow(renderer, 640, 285, 265 + 34 * fraction, 225,
                             {245, 188, 98, static_cast<Uint8>(100.f * fraction)});
            if (headless || fraction >= 1.f) running = false;
        }
        if (!options.snapshot.empty()) saveSnapshot(renderer, options.snapshot);
        sdl::present(renderer, "present world carousel");
        if (++frames >= options.frames && headless) break;
        if (!headless) SDL_Delay(16);
    }

    result.selected = selector.selected();
    result.selectedWorld = map.worlds()[static_cast<std::size_t>(result.selected)].id;
    return result;
}

Json worldMapScreenJson(const WorldMapScreenResult& result) {
    Json out;
    out["worlds"] = result.worlds;
    out["presentation"] = "carousel";
    out["unlocked"] = result.unlocked;
    out["completed"] = result.completed;
    out["stars"] = result.stars;
    out["keys"] = result.keys;
    out["selected"] = result.selectedWorld;
    out["entered"] = result.enteredWorld;
    out["level"] = result.enteredLevel;
    out["clearedWorlds"] = result.clearedWorlds;
    out["route"] = Json{{"nodes", result.worlds}, {"links", result.routeLinks}};
    out["almanac"] = Json{{"plants", result.metagame.plants}, {"zombies", result.metagame.zombies}};
    out["garden"] = Json{{"drops", result.metagame.drops}};
    return out;
}

}  // namespace pvz
