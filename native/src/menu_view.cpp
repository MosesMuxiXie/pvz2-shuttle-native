#include "menu_view.hpp"

#include "achievements_view.hpp"
#include "almanac_view.hpp"
#include "audio/audio_runtime.hpp"
#include "battle_view.hpp"
#include "currency_view.hpp"
#include "daily_view.hpp"
#include "offline_trials.hpp"
#include "engine/plantfood.hpp"  // engine::generatedDir() for the metagame table
#include "garden_view.hpp"
#include "news.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "settings_view.hpp"
#include "shop_view.hpp"
#include "text.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace pvz {
namespace {

constexpr float kWidth = 1280.0f;
constexpr float kHeight = 720.0f;

SDL_Color rgb(int r, int g, int b, int a = 255) {
    return SDL_Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                     static_cast<Uint8>(a)};
}

struct Palette {
    SDL_Color page = rgb(15, 33, 37);
    SDL_Color muted = rgb(208, 213, 193);
};

SDL_FRect menuItemRect(int index) {
    if (index < 2) return {58, 296 + index * 76.0f, 374, 62};
    if (index == 9) return {1122, 652, 120, 38};
    return {58 + (index - 2) * 168.0f, 568, 156, 64};
}

// One menu entry. `enabled` is decided once, from the save, so the picture and the JSON cannot
// disagree about whether "continue" was clickable.
struct Item {
    const char* label;
    MenuChoice choice;
    bool enabled;
};

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a), "set draw color");
    sdl::require(SDL_RenderFillRect(renderer, &rect), "fill rectangle");
}

void navigationSymbol(SDL_Renderer* renderer, int index, float x, float y) {
    const auto line = [&](std::initializer_list<SDL_FPoint> points) {
        std::array<SDL_FPoint, 12> scaled{}, shadow{};
        int count = 0;
        for (const auto& point : points) {
            scaled[count] = {x + point.x, y + point.y};
            shadow[count++] = {x + point.x, y + point.y + 1.5f};
        }
        sdl::require(SDL_SetRenderDrawColor(renderer, 36, 26, 18, 255), "shade menu icon");
        sdl::require(SDL_RenderLines(renderer, shadow.data(), count), "shade menu icon");
        sdl::require(SDL_SetRenderDrawColor(renderer, 255, 219, 147, 255), "light menu icon");
        sdl::require(SDL_RenderLines(renderer, scaled.data(), count), "draw menu icon");
    };
    switch (index) {
        case 2:
            line({{0, 3}, {7, 2}, {12, 5}, {17, 2}, {24, 3}, {24, 18}, {17, 17}, {12, 20},
                  {7, 17}, {0, 18}, {0, 3}});
            line({{12, 5}, {12, 20}});
            break;
        case 3:
            line({{4, 9}, {20, 9}, {17, 19}, {7, 19}, {4, 9}});
            line({{12, 9}, {12, 4}, {18, 0}, {18, 5}, {12, 7}, {6, 4}, {6, 0}, {12, 4}});
            break;
        case 4:
            line({{5, 1}, {19, 1}, {19, 8}, {15, 12}, {9, 12}, {5, 8}, {5, 1}});
            line({{5, 4}, {1, 4}, {1, 7}, {5, 10}});
            line({{19, 4}, {23, 4}, {23, 7}, {19, 10}});
            line({{12, 12}, {12, 18}, {6, 18}, {18, 18}});
            break;
        case 5:
            line({{2, 4}, {22, 4}, {22, 19}, {2, 19}, {2, 4}});
            line({{2, 8}, {22, 8}});
            line({{7, 1}, {7, 6}});
            line({{17, 1}, {17, 6}});
            line({{8, 14}, {11, 17}, {17, 12}});
            break;
        case 6:
            line({{3, 4}, {22, 4}});
            line({{3, 10}, {22, 10}});
            line({{3, 16}, {22, 16}});
            line({{9, 1}, {9, 7}});
            line({{16, 7}, {16, 13}});
            line({{11, 13}, {11, 19}});
            break;
        case 7:
            line({{1, 8}, {23, 8}, {19, 19}, {5, 19}, {1, 8}});
            line({{6, 8}, {12, 1}, {18, 8}});
            line({{9, 11}, {10, 16}});
            line({{15, 11}, {14, 16}});
            break;
        case 8:
            line({{3, 2}, {21, 2}, {21, 18}, {3, 18}, {3, 2}});
            line({{8, 7}, {17, 7}});
            line({{8, 11}, {17, 11}});
            line({{8, 15}, {14, 15}});
            break;
    }
}

// Moves the cursor over the enabled items only. A disabled entry is skipped rather than landed on:
// the alternative is a cursor that stops on something Enter cannot do.
int step(const std::vector<Item>& items, int from, int direction) {
    int index = from;
    for (int guard = 0; guard < static_cast<int>(items.size()); ++guard) {
        index = (index + direction + static_cast<int>(items.size())) %
                static_cast<int>(items.size());
        if (items[static_cast<std::size_t>(index)].enabled) return index;
    }
    return from;
}

}  // namespace

const char* menuChoiceName(MenuChoice choice) {
    switch (choice) {
        case MenuChoice::continueGame: return "continue";
        case MenuChoice::worldMap: return "worldmap";
        case MenuChoice::almanac: return "almanac";
        case MenuChoice::garden: return "garden";
        case MenuChoice::achievements: return "achievements";
        case MenuChoice::daily: return "daily";
        case MenuChoice::settings: return "settings";
    case MenuChoice::shop: return "shop";
    case MenuChoice::news: return "news";
        case MenuChoice::quit: return "quit";
    }
    return "quit";
}

void saveScreenSnapshot(SDL_Renderer* renderer, const std::filesystem::path& path) {
    if (path.extension() == ".png" || path.extension() == ".PNG") {
        sdl::Surface pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
        sdl::require(bool(pixels), "read frame");
        sdl::require(IMG_SavePNG(pixels.get(), pathUtf8(path).c_str()),
                     pathUtf8(path) + ": save snapshot");
        return;
    }
    sdl::snapshot(renderer, path);
}

MenuResult runMainMenu(const Catalog& catalog, const Progress& progress,
                       const MenuOptions& options) {
    const auto fontFile = options.assetRoot / "ui/font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile))
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");

    // "Continue" means there is an attempt to resume. Stars alone are not enough: a save that only
    // holds keys (a shop purchase) has nothing to continue either.
    const bool hasAttempt = !progress.levels.empty();

    MenuResult result;
    result.continued = hasAttempt;
    result.stars = progress.totalStars();
    result.keys = progress.keys;
    result.cleared = progress.clearedLevels();

    const std::vector<Item> items{
        {"继续游戏", MenuChoice::continueGame, hasAttempt},
        {"世界地图", MenuChoice::worldMap, true},
        {"图鉴", MenuChoice::almanac, true},
        {"花园", MenuChoice::garden, true},
        {"成就", MenuChoice::achievements, true},
        {"每日挑战", MenuChoice::daily, true},
        {"设置", MenuChoice::settings, true},
        {"商店", MenuChoice::shop, true},
        {"公告", MenuChoice::news, true},
        {"退出", MenuChoice::quit, true},
    };
    result.items = static_cast<int>(items.size());

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "SHUTTLE Reimagined");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    reimagined::Skin skin(renderer);
    auto content = options.contentRoot;
    if (content.empty() && !catalog.levels.empty())
        content = catalog.levels.begin()->second.file.parent_path().parent_path();
    const auto backdrop = reimagined::optionalArt(renderer, content / "visuals/reimagined-home.png");
    // The menu is what the game sounds like before anything happens: one looping theme and a click
    // per cursor move. `headless` keeps a screenshot run away from the sound card entirely.
    attachAudio(options.assetRoot, headless);
    playAudioMenuMusic();

    int selected = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].enabled) {
            selected = static_cast<int>(i);
            break;
        }
    }
    MenuChoice choice = items[static_cast<std::size_t>(selected)].choice;

    bool running = true;
    int frame = 0;
    int mouseDown = -1;
    std::vector<float> focus(items.size(), 0.f);
    Uint64 previousFrame = SDL_GetTicks();
    while (running) {
        const int selectionBefore = selected;
        bool clicked = false;
        bool quit = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                quit = true;
                running = false;
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                mouseDown = -1;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
                    case SDLK_ESCAPE:
                        quit = true;
                        running = false;
                        break;
                    case SDLK_RIGHT:
                    case SDLK_DOWN:
                        selected = step(items, selected, +1);
                        break;
                    case SDLK_LEFT:
                    case SDLK_UP:
                        selected = step(items, selected, -1);
                        break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER:
                        if (!event.key.repeat && items[static_cast<std::size_t>(selected)].enabled) {
                            choice = items[static_cast<std::size_t>(selected)].choice;
                            running = false;
                        }
                        break;
                    default:
                        break;
                }
            } else if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                       event.button.button == SDL_BUTTON_LEFT) {
                if (!SDL_ConvertEventToRenderCoordinates(renderer, &event)) continue;
                const SDL_FPoint point{event.button.x, event.button.y};
                int hit = -1;
                for (std::size_t i = 0; i < items.size(); ++i) {
                    const SDL_FRect bounds = menuItemRect(static_cast<int>(i));
                    if (items[i].enabled && SDL_PointInRectFloat(&point, &bounds)) {
                        hit = static_cast<int>(i);
                        break;
                    }
                }
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    mouseDown = hit;
                } else {
                    if (hit >= 0 && hit == mouseDown) {
                        selected = hit;
                        clicked = true;
                        running = false;
                    }
                    mouseDown = -1;
                }
            }
        }

        // A held key must not machine-gun the mixer: one click per interaction, then top up.
        if (clicked || selected != selectionBefore) playAudioClick();
        pumpAudio();

        choice = quit ? MenuChoice::quit : items[static_cast<std::size_t>(selected)].choice;

        const SDL_FPoint pointer = reimagined::pointer(renderer, headless);
        const Uint64 now = SDL_GetTicks();
        const float change = headless || frame == 0 ? 1.f
            : 1.f - std::exp(-static_cast<float>(now - previousFrame) / 67.f);
        previousFrame = now;
        sdl::beginFrame(renderer);
        sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend mode");
        fill(renderer, {0, 0, kWidth, kHeight}, palette.page);
        reimagined::cover(renderer, backdrop.get(), {0, 0, kWidth, kHeight});
        reimagined::wash(renderer, {0, 0, 780, kHeight}, rgb(8, 22, 25, 231), rgb(8, 22, 25, 0),
                        rgb(12, 25, 25, 232), rgb(12, 25, 25, 0));
        reimagined::wash(renderer, {0, 456, kWidth, 264}, rgb(12, 23, 21, 0), rgb(12, 23, 21, 0),
                        rgb(13, 23, 20, 222), rgb(13, 23, 20, 209));
        using reimagined::Material;
        skin.frame({24, 541, 1232, 165}, Material::recess, 9);
        reimagined::title(text, 53, 122, 84, "SHUTTLE");
        reimagined::wash(renderer, {59, 211, 312, 2}, rgb(228, 172, 91, 235), rgb(228, 172, 91, 0),
                        rgb(228, 172, 91, 235), rgb(228, 172, 91, 0));
        reimagined::label(text, 60, 219, 28, reimagined::brass, "REIMAGINED");

        const std::string stats = "星星 " + std::to_string(result.stars) + "   钥匙 " +
                                  std::to_string(result.keys) + "   已通关 " +
                                  std::to_string(result.cleared);
        using reimagined::Currency;
        reimagined::currencyRow(renderer, text, skin, 1241, 24,
                                {{Currency::coins, progress.coins}, {Currency::diamonds, progress.gems}});
        const float statsWidth = text.width(stats, 16);
        skin.face({1229 - statsWidth, 73, statsWidth + 12, 29}, Material::recess);
        reimagined::label(text, 1235 - statsWidth, 77, 16, reimagined::cream, stats);

        for (std::size_t i = 0; i < items.size(); ++i) {
            SDL_FRect bounds = menuItemRect(static_cast<int>(i));
            const bool current = static_cast<int>(i) == selected;
            const bool hover = items[i].enabled && SDL_PointInRectFloat(&pointer, &bounds);
            const bool down = hover && mouseDown == static_cast<int>(i);
            focus[i] = std::lerp(focus[i], current || hover ? 1.f : 0.f, change);
            if (focus[i] > .03f) {
                reimagined::glow(renderer, bounds.x + bounds.w * .5f, bounds.y + bounds.h * .5f,
                                 bounds.w * .70f, bounds.h * .92f,
                                 rgb(238, 174, 101, static_cast<int>(126 * focus[i])));
            }
            const Material material = !items[i].enabled ? Material::locked :
                i == 9 ? Material::bronze :
                current ? Material::leaf : i < 2 ? Material::violet : Material::dark;
            skin.button(bounds, material, hover, down);
            if (down) bounds.y += 2;
            const int size = i < 2 ? 27 : 20;
            const SDL_Color color = items[i].enabled ? reimagined::cream : palette.muted;
            if (i >= 2 && i < 9) {
                navigationSymbol(renderer, static_cast<int>(i), bounds.x + bounds.w * .5f - 12, bounds.y + 9);
                reimagined::centered(text, bounds.x + bounds.w * .5f, bounds.y + 30, size, color, items[i].label);
            } else if (i == 9) {
                reimagined::centered(text, bounds.x + bounds.w * .5f, bounds.y + 5, size, color, items[i].label);
            } else {
                reimagined::label(text, bounds.x + 20, bounds.y + 12, size, color, items[i].label);
            }
            if (i < 2 && items[i].enabled) {
                const float right = bounds.x + bounds.w - 27;
                const float middle = bounds.y + bounds.h * .5f;
                const SDL_FPoint arrow[]{{right - 10, middle - 8}, {right, middle}, {right - 10, middle + 8}};
                sdl::require(SDL_SetRenderDrawColor(renderer, 255, 226, 157, 255), "color menu arrow");
                sdl::require(SDL_RenderLines(renderer, arrow, 3), "draw menu arrow");
            } else if (!items[i].enabled) {
                const std::string reason = "暂无存档";
                text.draw(bounds.x + bounds.w - 20 - text.width(reason, 16), bounds.y + 20, 16,
                          palette.muted, reason);
            }
        }

        text.draw(58, 658, 16, palette.muted, "方向键选择    Enter 确认    Esc 退出");
        const auto bounds = menuItemRect(selected);
        result.selected = selected;
        result.selectedRect = ScreenRect{bounds.x, bounds.y, bounds.w, bounds.h};
        result.choice = choice;

        if (!options.snapshot.empty()) saveScreenSnapshot(renderer, options.snapshot);
        sdl::present(renderer, "present main menu");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }

    result.choice = choice;
    return result;
}

namespace {

/// Where `metagame.json` lives, resolved the same way every other generated lookup is: next to
/// `content/`, one level down in the checkout, then the shared resolver. File-static here rather than
/// shared with `main.cpp` because that copy is in an anonymous namespace of another translation unit;
/// the search order is the one `generatedTable()` there uses.
std::filesystem::path metagameTable(const std::filesystem::path& contentRoot) {
    const std::filesystem::path root = contentRoot.parent_path();
    std::error_code error;
    for (const auto& directory : {root / "generated", root / "native" / "generated"}) {
        if (std::filesystem::is_regular_file(directory / "metagame.json", error))
            return directory / "metagame.json";
    }
    const std::filesystem::path shared = engine::generatedDir();
    if (!shared.empty()) return shared / "metagame.json";
    return root / "native" / "generated" / "metagame.json";
}

}  // namespace

bool openMetaScreen(MenuChoice choice, const std::filesystem::path& contentRoot,
                    const std::filesystem::path& assetRoot,
                    const std::filesystem::path& progressPath, Progress& progress) {
    switch (choice) {
        case MenuChoice::almanac:
            renderAlmanacHeadless(contentRoot, "plant", 0, 0, {}, progressPath, assetRoot, &progress);
            return true;
        case MenuChoice::garden: {
            GardenOptions screen;
            screen.contentRoot = contentRoot;
            screen.assetRoot = assetRoot;
            screen.progressFile = progressPath;
            screen.session = &progress;
            (void)runGarden(loadGarden(contentRoot), 0, screen);
            return true;
        }
        case MenuChoice::achievements: {
            const std::filesystem::path table = metagameTable(contentRoot);
            std::error_code error;
            const meta::AchievementsModel model = std::filesystem::is_regular_file(table, error)
                                                      ? meta::AchievementsModel::load(table)
                                                      : meta::AchievementsModel::loadShipped();
            meta::AchievementsOptions screen;
            screen.assetRoot = assetRoot;
            screen.progressFile = progressPath;
            screen.metagame = table;
            screen.session = &progress;
            (void)meta::renderAchievementsHeadless(model, screen);
            return true;
        }
        case MenuChoice::daily: {
            const std::filesystem::path table = metagameTable(contentRoot);
            std::error_code error;
            const meta::DailyModel model = std::filesystem::is_regular_file(table, error)
                                               ? meta::DailyModel::load(table)
                                               : meta::DailyModel::loadShipped();
            meta::DailyOptions screen;
            screen.assetRoot = assetRoot;
            screen.progressFile = progressPath;
            screen.session = &progress;
            screen.allowTrials = true;
            while (true) {
                const Json action = meta::renderDailyHeadless(model, screen);
                screen.selectedId = action.value("returnToRow", std::string());
                if (action.value("shop", false)) {
                    (void)openMetaScreen(MenuChoice::shop, contentRoot, assetRoot, progressPath, progress);
                    continue;
                }
                if (!action.contains("trial")) break;
                const auto id = action.at("trial").get<std::string>();
                const auto day = action.at("trialDate").get<std::string>();
                const auto* trial = findOfflineTrial(id);
                if (trial == nullptr) break;
                Catalog catalog = loadCatalog(contentRoot);
                catalog.levels.emplace(id, makeOfflineTrial(*trial, day, contentRoot));
                BattleRunOptions battle;
                battle.assetRoot = assetRoot;
                battle.preferences = progress.battle;
                const auto result = runBattleLevel(catalog, id, battle);
                if (result.quit) continue;
                Progress updated = progress;
                if (recordOfflineTrialWin(updated, id, day, result.attempt)) {
                    if (!progressPath.empty()) saveProgress(progressPath, updated, std::time(nullptr));
                    progress = std::move(updated);
                }
            }
            return true;
        }
        case MenuChoice::shop: {
            // Shop transactions update the active profile and its save together.
            ShopScreenOptions screen;
            screen.contentRoot = contentRoot;
            screen.progressFile = progressPath;
            screen.assetRoot = assetRoot;
            screen.session = &progress;
            (void)runShop(screen);
            return true;
        }
        case MenuChoice::news: {
            const std::filesystem::path table = news::locateAnnouncements(contentRoot);
            news::NewsOptions screen;
            screen.assetRoot = assetRoot;
            screen.frames = 0;
            (void)news::renderNewsHeadless(news::loadNews(table.empty() ? contentRoot : table), screen);
            return true;
        }
        case MenuChoice::settings: {
            // Settings is the one meta screen that writes the save: the mixer is already live, so the
            // values the player hears are the ones that get stored.
            SettingsOptions screen;
            screen.assetRoot = assetRoot;
            screen.contentRoot = contentRoot;
            screen.state.audio = progress.audio;
            screen.battle = progress.battle;
            const SettingsResult adjusted = runSettingsScreen(screen);
            progress.audio = adjusted.state.audio;
            progress.battle = adjusted.battle;
            if (!progressPath.empty()) {
                const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                                     std::chrono::system_clock::now().time_since_epoch())
                                     .count();
                saveProgress(progressPath, progress, now);
            }
            return true;
        }
        case MenuChoice::continueGame:
        case MenuChoice::worldMap:
        case MenuChoice::quit:
            break;
    }
    return false;
}

}  // namespace pvz
