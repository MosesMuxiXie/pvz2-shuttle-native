#include "menu_view.hpp"

#include "achievements_view.hpp"
#include "almanac_view.hpp"
#include "audio/audio_runtime.hpp"
#include "daily_view.hpp"
#include "engine/plantfood.hpp"  // engine::generatedDir() for the metagame table
#include "garden_view.hpp"
#include "news.hpp"
#include "sdl_support.hpp"
#include "settings_view.hpp"
#include "shop_view.hpp"
#include "text.hpp"

#include <algorithm>
#include <chrono>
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
    SDL_Color page = rgb(16, 24, 30);
    SDL_Color panel = rgb(26, 37, 45);
    SDL_Color item = rgb(34, 47, 56);
    SDL_Color itemSelected = rgb(52, 82, 66);
    SDL_Color itemDisabled = rgb(28, 32, 37);
    SDL_Color ink = rgb(238, 238, 226);
    SDL_Color muted = rgb(150, 164, 168);
    SDL_Color accent = rgb(150, 216, 96);
    SDL_Color warn = rgb(226, 168, 96);
};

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

void border(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a), "set draw color");
    sdl::require(SDL_RenderRect(renderer, &rect), "draw rectangle");
}

bool artExists(const std::filesystem::path& file) {
    std::error_code error;
    return std::filesystem::is_regular_file(file, error);
}

// Paints `texture` into `dst`; a missing texture draws nothing, which is how every artwork below
// degrades to the flat palette instead of failing the screen.
void drawArt(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect& dst) {
    if (texture == nullptr) return;
    sdl::require(SDL_RenderTexture(renderer, texture, nullptr, &dst), "draw artwork");
}

// Centre-cropped cover: the whole frame is filled and whatever hangs over is clipped. `bias` 0
// hangs the crop on the top edge, 1 on the bottom — the world thumbnails want the lower half.
void drawCover(SDL_Renderer* renderer, SDL_Texture* texture, float bias) {
    if (texture == nullptr) return;
    float w = 0.0f, h = 0.0f;
    sdl::require(SDL_GetTextureSize(texture, &w, &h), "measure artwork");
    if (w <= 0.0f || h <= 0.0f) return;
    const float scale = std::max(kWidth / w, kHeight / h);
    const float dw = w * scale, dh = h * scale;
    drawArt(renderer, texture, SDL_FRect{(kWidth - dw) / 2.0f, (kHeight - dh) * bias, dw, dh});
}

// Nine-slice: the four corners keep their pixels and the edges and centre stretch, so one 128x128
// panel becomes any rectangle without smearing its border.
void drawNineSlice(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect& dst,
                   float slice) {
    if (texture == nullptr) {
        fill(renderer, dst, rgb(24, 36, 42, 230));
        return;
    }
    float w = 0.0f, h = 0.0f;
    sdl::require(SDL_GetTextureSize(texture, &w, &h), "measure panel artwork");
    const float s = std::min({slice, w / 3.0f, h / 3.0f});
    const float dx[4] = {dst.x, dst.x + s, dst.x + dst.w - s, dst.x + dst.w};
    const float dy[4] = {dst.y, dst.y + s, dst.y + dst.h - s, dst.y + dst.h};
    const float sx[4] = {0.0f, s, w - s, w};
    const float sy[4] = {0.0f, s, h - s, h};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            const SDL_FRect src{sx[col], sy[row], sx[col + 1] - sx[col], sy[row + 1] - sy[row]};
            const SDL_FRect patch{dx[col], dy[row], dx[col + 1] - dx[col], dy[row + 1] - dy[row]};
            if (patch.w <= 0.0f || patch.h <= 0.0f) continue;
            sdl::require(SDL_RenderTexture(renderer, texture, &src, &patch), "draw panel patch");
        }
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
    (void)catalog;  // the menu is about the save, not the content: nothing here reads a level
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

    // Nine entries, fixed order: the two that walk into the game first, then the browsable tables,
    // then the shop and the settings, then the way out. `items` is a vector rather than an array
    // because the count is a UI decision that changed twice (three -> eight -> nine); every loop
    // below already keys off `items.size()`.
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
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Main menu");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    // Artwork is optional: the repository ships it, but a bare checkout (or a fixture tree) must
    // still draw a usable menu, so every load below is guarded and an empty handle means "skip it".
    const std::filesystem::path artRoot = options.assetRoot;
    sdl::Texture backdrop{nullptr, SDL_DestroyTexture};
    if (artExists(artRoot / "ui" / "bg_home.jpg")) backdrop = sdl::texture(renderer, artRoot / "ui" / "bg_home.jpg");
    sdl::Texture panel{nullptr, SDL_DestroyTexture};
    if (artExists(artRoot / "ui" / "panel.png")) panel = sdl::texture(renderer, artRoot / "ui" / "panel.png");
    sdl::Texture seed{nullptr, SDL_DestroyTexture};
    if (artExists(artRoot / "ui" / "seedpacket.png"))
        seed = sdl::texture(renderer, artRoot / "ui" / "seedpacket.png");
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

    constexpr float kItemX = 400.0f;
    constexpr float kItemW = 480.0f;
    // Ten rows: 132 + 9*52 + 44 = 644, clear of the footer at 648. The three-row layout used
    // 88 px boxes at 112 px steps; the boxes shrank three times as the meta screens, the shop
    // and the local announcements landed.
    constexpr float kItemH = 44.0f;
    constexpr float kItemY = 132.0f;
    constexpr float kItemStep = 52.0f;

    bool running = true;
    int frame = 0;
    while (running) {
        const int selectionBefore = selected;
        bool clicked = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                choice = MenuChoice::quit;
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
                    case SDLK_ESCAPE:
                        choice = MenuChoice::quit;
                        running = false;
                        break;
                    case SDLK_DOWN:
                        selected = step(items, selected, +1);
                        break;
                    case SDLK_UP:
                        selected = step(items, selected, -1);
                        break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER:
                        if (items[static_cast<std::size_t>(selected)].enabled) {
                            choice = items[static_cast<std::size_t>(selected)].choice;
                            running = false;
                        }
                        break;
                    default:
                        break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                for (std::size_t i = 0; i < items.size(); ++i) {
                    const SDL_FRect rect{kItemX, kItemY + static_cast<float>(i) * kItemStep, kItemW,
                                         kItemH};
                    if (event.button.x >= rect.x && event.button.x <= rect.x + rect.w &&
                        event.button.y >= rect.y && event.button.y <= rect.y + rect.h &&
                        items[i].enabled) {
                        selected = static_cast<int>(i);
                        clicked = true;
                    }
                }
            }
        }

        // A held key must not machine-gun the mixer: one click per interaction, then top up.
        if (clicked || selected != selectionBefore) playAudioClick();
        pumpAudio();

        // The cursor's choice is the state, so a headless run reports what Enter would have done.
        choice = items[static_cast<std::size_t>(selected)].choice;

        // Backdrop first, then a scrim: the home art is a photograph and a bare white caption on it
        // is unreadable. Both are optional, so a checkout without artwork still gets a plain panel.
        sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend mode");
        if (backdrop) {
            drawCover(renderer, backdrop.get(), 0.0f);
            fill(renderer, SDL_FRect{0, 0, kWidth, kHeight}, rgb(8, 14, 18, 168));
        } else {
            fill(renderer, SDL_FRect{0, 0, kWidth, kHeight}, palette.page);
        }

        fill(renderer, SDL_FRect{0, 0, kWidth, 76}, rgb(12, 20, 24, 232));
        fill(renderer, SDL_FRect{0, 76, kWidth, 2}, palette.accent);
        text.draw(40, 16, 32, palette.ink, "植物大战僵尸 2 · SHUTTLE 复刻");
        text.draw(40, 50, 16, palette.muted, "S4 主菜单 · 回车确认 · Esc 退出");

        const std::string stats = "★ " + std::to_string(result.stars) + "　钥匙 " +
                                  std::to_string(result.keys) + "　已通关 " +
                                  std::to_string(result.cleared) + " 关";
        text.draw(kWidth - 40 - text.width(stats, 22), 26, 22, palette.accent, stats);

        // One panel behind all ten rows: the rows themselves are cards inside it, which is what
        // gives the column an edge instead of a row of floating slabs.
        drawNineSlice(renderer, panel.get(),
                      SDL_FRect{kItemX - 40.0f, kItemY - 28.0f, kItemW + 80.0f,
                                static_cast<float>(items.size()) * kItemStep + 40.0f},
                      28.0f);

        for (std::size_t i = 0; i < items.size(); ++i) {
            const SDL_FRect rect{kItemX, kItemY + static_cast<float>(i) * kItemStep, kItemW, kItemH};
            const bool isSelected = static_cast<int>(i) == selected;
            SDL_Color background = items[i].enabled ? palette.item : palette.itemDisabled;
            if (isSelected) {
                // Brighter than `itemSelected` alone: with the 6-pixel bar gone from the row's
                // interior, the row itself has to carry the "this one" weight.
                background = items[i].enabled ? rgb(66, 104, 80) : palette.item;
            }
            fill(renderer, SDL_FRect{rect.x, rect.y, rect.w, rect.h}, rgb(background.r, background.g,
                                                                         background.b, 236));
            if (isSelected) {
                border(renderer, rect, palette.accent);
                // The cursor is a 6-pixel bar flush with the row's own left edge, plus a lighter
                // row: the old 6x6 dot floated inside the row and read as a broken icon. The bar
                // lives inside the row, so no row loses horizontal space and the labels cannot
                // shift as the cursor moves.
                fill(renderer, SDL_FRect{rect.x, rect.y, 6.0f, rect.h}, palette.accent);
                // The seed packet marks the cursor: the same artwork the battle seed bank uses, so
                // "this is the row Enter acts on" reads without a legend.
                drawArt(renderer, seed.get(),
                        SDL_FRect{rect.x - 52.0f, rect.y + 4.0f, 40.0f, 36.0f});
            }

            const SDL_Color inkColor = items[i].enabled ? palette.ink : palette.muted;
            // One baseline for every row: the label sits on the same x/y whatever the row state, so
            // the ten lines read as a column rather than a staircase.
            text.draw(rect.x + 32, rect.y + 16, 26, inkColor, items[i].label);
            if (!items[i].enabled) {
                // Says *why* it cannot be picked: a greyed-out "continue" with no reason reads as
                // a bug rather than as "you have not played yet". Right-aligned so it never collides
                // with the label, whatever the label's width.
                const std::string reason = "没有可继续的存档";
                text.draw(rect.x + rect.w - 18 - text.width(reason, 16), rect.y + 20, 16, palette.warn,
                          reason);
            }
        }

        fill(renderer, SDL_FRect{0, 660, kWidth, 60}, rgb(10, 17, 21, 210));
        text.draw(40, 672, 18, palette.muted, "↑↓ 选择 · 回车确认 · Esc 退出");
        if (!options.progressFile.empty()) {
            text.draw(40, 696, 16, palette.muted, "存档：" + pathUtf8(options.progressFile));
        }

        result.selected = selected;
        result.selectedRect = ScreenRect{kItemX, kItemY + static_cast<float>(selected) * kItemStep,
                                         kItemW, kItemH};
        result.choice = choice;

        if (!options.snapshot.empty()) saveScreenSnapshot(renderer, options.snapshot);
        sdl::require(SDL_RenderPresent(renderer), "present main menu");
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
            renderAlmanacHeadless(contentRoot, "plant", 0, 0, {}, progressPath, assetRoot);
            return true;
        case MenuChoice::garden:
            renderGardenHeadless(contentRoot, 0, {}, assetRoot);
            return true;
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
            (void)meta::renderDailyHeadless(model, screen);
            return true;
        }
        case MenuChoice::shop: {
            // The shop can write the save; re-read it afterwards so the next menu frame shows the
            // new balance instead of the stale one.
            ShopScreenOptions screen;
            screen.contentRoot = contentRoot;
            screen.progressFile = progressPath;
            screen.assetRoot = assetRoot;
            const Json receipt = runShop(screen);
            if (!progressPath.empty() && receipt.contains("lastResult") &&
                !receipt["lastResult"].is_null()) {
                progress = loadProgress(progressPath);
            }
            return true;
        }
        case MenuChoice::news: {
            const std::filesystem::path table = news::locateAnnouncements(contentRoot);
            news::renderNewsHeadless(table.empty() ? contentRoot : table, 0, {});
            return true;
        }
        case MenuChoice::settings: {
            // Settings is the one meta screen that writes the save: the mixer is already live, so the
            // values the player hears are the ones that get stored.
            SettingsOptions screen;
            screen.assetRoot = assetRoot;
            screen.state.audio = progress.audio;
            const SettingsResult adjusted = runSettingsScreen(screen);
            progress.audio = adjusted.state.audio;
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
