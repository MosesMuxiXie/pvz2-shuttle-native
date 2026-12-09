#include "standalone_arcade_view.hpp"
#include "audio/audio_runtime.hpp"
#include "battle_art.hpp"

#include "projectile_art.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace pvz {
namespace {

struct Theme {
    const char* title;
    const char* objective;
    const char* score;
    const char* budget;
    SDL_Color page;
    SDL_Color panel;
    SDL_Color accent;
};

const Theme& themeFor(ArcadeMode mode) {
    static constexpr std::array themes{
        Theme{"巡灯急令", "击中红灯，避开蓝灯",
              "排除故障", "容错余量", {20, 29, 55, 255}, {31, 47, 72, 255}, {255, 157, 127, 255}},
        Theme{"釉片接力", "配对相同纹样",
              "配成纹样", "剩余尝试", {52, 26, 56, 255}, {65, 37, 72, 255}, {247, 181, 245, 255}},
        Theme{"折线弹廊", "滚球在金线处转向 · 双环需撞两次",
              "击破护层", "剩余滚球", {17, 43, 41, 255}, {27, 62, 56, 255}, {168, 237, 167, 255}},
        Theme{"风标测距", "预留横风偏移，命中风标",
              "点亮风标", "剩余信号弹", {49, 33, 25, 255}, {70, 52, 40, 255}, {254, 211, 135, 255}},
    };
    return themes[static_cast<std::size_t>(mode)];
}

constexpr SDL_Color cream{250, 241, 222, 255};
constexpr SDL_Color muted{205, 209, 208, 255};
constexpr std::array bankDirections{"上折", "直滚", "下折"};
constexpr SDL_FRect actionButton{929, 550, 288, 50};
constexpr SDL_FRect exitButton{929, 610, 288, 46};

void fill(SDL_Renderer* renderer, const SDL_FRect& bounds, SDL_Color tint) {
    SDL_SetRenderDrawColor(renderer, tint.r, tint.g, tint.b, tint.a);
    SDL_RenderFillRect(renderer, &bounds);
}

void edge(SDL_Renderer* renderer, const SDL_FRect& bounds, SDL_Color tint) {
    SDL_SetRenderDrawColor(renderer, tint.r, tint.g, tint.b, tint.a);
    SDL_RenderRect(renderer, &bounds);
}

void shape(SDL_Renderer* renderer, float x, float y, float radius, int sides, SDL_Color tint,
           float taper = 1.0f) {
    std::array<SDL_Vertex, 25> vertices{};
    std::array<int, 72> triangles{};
    const SDL_FColor color{tint.r / 255.0f, tint.g / 255.0f, tint.b / 255.0f, tint.a / 255.0f};
    vertices[0] = {{x, y}, color, {0, 0}};
    for (int point = 0; point < sides; ++point) {
        const float angle = -std::numbers::pi_v<float> * 0.5f +
                            static_cast<float>(point) * 2.0f * std::numbers::pi_v<float> /
                                static_cast<float>(sides);
        const float distance = point % 2 == 0 ? radius : radius * taper;
        vertices[point + 1] = {{x + std::cos(angle) * distance, y + std::sin(angle) * distance},
                               color, {0, 0}};
        triangles[point * 3] = 0;
        triangles[point * 3 + 1] = point + 1;
        triangles[point * 3 + 2] = (point + 1) % sides + 1;
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), sides + 1, triangles.data(), sides * 3);
}

void tideStrip(SDL_Renderer* renderer, const SDL_FRect& rect, float phase) {
    const float x = rect.x + 3;
    const float y = rect.y + rect.h - 27;
    const float width = rect.w - 6;
    fill(renderer, {x, y, width, 24}, {29, 107, 117, 255});
    fill(renderer, {x, y + 14, width, 10}, {23, 78, 93, 255});
    SDL_SetRenderDrawColor(renderer, 172, 225, 202, 255);
    constexpr int segments = 12;
    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(i) / segments;
        const float b = static_cast<float>(i + 1) / segments;
        SDL_RenderLine(renderer, x + width * a, y + 4 + std::sin(phase + a * 8) * 2.f,
            x + width * b, y + 4 + std::sin(phase + b * 8) * 2.f);
    }
}

void shellBarrier(SDL_Renderer* renderer, float x, float y, bool armored) {
    shape(renderer, x + 2, y + 7, 28, 10, {80, 55, 43, 255});
    shape(renderer, x, y, 28, 10, armored ? SDL_Color{81, 105, 91, 255} : SDL_Color{147, 98, 62, 255});
    shape(renderer, x - 1, y - 3, 23, 10, armored ? SDL_Color{135, 175, 148, 255} : SDL_Color{218, 151, 96, 255});
    shape(renderer, x - 4, y - 9, 13, 8, armored ? SDL_Color{204, 225, 174, 255} : SDL_Color{250, 200, 133, 255});
    if (armored) {
        shape(renderer, x, y + 3, 13, 6, {59, 104, 94, 255});
        shape(renderer, x, y, 9, 6, {209, 232, 177, 255});
    }
}

struct BoardGeometry {
    float x;
    float y;
    float width;
    float height;
    float gap;

    SDL_FRect cell(int row, int column) const {
        return {x + static_cast<float>(column) * width, y + static_cast<float>(row) * height,
                width - gap, height - gap};
    }
};

BoardGeometry geometry(ArcadeMode mode, const ArcadeSnapshot& board) {
    if (mode == ArcadeMode::pulse) return {202, 191, 160, 145, 12};
    if (mode == ArcadeMode::mosaic)
        return {189, board.rows == 4 ? 179.0f : 227.0f, 132, 114, 12};
    return {64, 229, board.columns == 8 ? 101.0f : 90.0f, 114, 7};
}

void cellMarks(SDL_Renderer* renderer, TextRenderer& text, const ArcadeCell& value,
               const SDL_FRect& rect, const Theme& theme, ArcadeMode mode, bool shoreline) {
    const float x = rect.x + rect.w * .5f;
    const float y = rect.y + rect.h * .5f;
    switch (value.face) {
        case ArcadeFace::threat:
            shape(renderer, x, y, 42, 12, {129, 42, 49, 255});
            shape(renderer, x, y, 31, 8, theme.accent, .35f);
            shape(renderer, x, y, 7, 12, cream);
            break;
        case ArcadeFace::beacon:
            shape(renderer, x, y, 32, 24, {46, 99, 124, 255});
            shape(renderer, x, y, 18, 6, {139, 223, 246, 255});
            break;
        case ArcadeFace::hidden:
            shape(renderer, x, y, 22, 4, {111, 67, 121, 255});
            shape(renderer, x, y, 10, 4, {170, 118, 177, 255});
            break;
        case ArcadeFace::revealed:
        case ArcadeFace::secured: {
            constexpr std::array pigments{
                SDL_Color{244, 166, 169, 255}, SDL_Color{143, 199, 244, 255},
                SDL_Color{235, 195, 115, 255}, SDL_Color{154, 211, 150, 255},
                SDL_Color{235, 142, 106, 255}, SDL_Color{190, 166, 239, 255},
                SDL_Color{133, 225, 211, 255}, SDL_Color{245, 187, 236, 255},
            };
            const auto tint = pigments[static_cast<std::size_t>(value.glyph)];
            shape(renderer, x, y - 7, 28, 3 + value.glyph, tint);
            text.drawCentered(x, y + 20, 16, cream, std::to_string(value.glyph + 1));
            break;
        }
        case ArcadeFace::choice: {
            text.drawCentered(x, y - 13, 17, cream, bankDirections[static_cast<std::size_t>(value.glyph)]);
            break;
        }
        case ArcadeFace::pin:
        case ArcadeFace::armored:
            if (shoreline) {
                shellBarrier(renderer, x, y - 4, value.face == ArcadeFace::armored);
            } else {
                shape(renderer, x, y, 30, 6, theme.accent);
                shape(renderer, x, y, 22, 6, theme.panel);
                if (value.face == ArcadeFace::armored) shape(renderer, x, y, 15, 6, theme.accent);
                shape(renderer, x, y, 7, 6, theme.page);
            }
            if (value.glyph > 2) text.drawCentered(x, y + 24, 16, cream, std::to_string(value.glyph));
            break;
        case ArcadeFace::target:
            shape(renderer, x, y, 34, 24, theme.accent);
            shape(renderer, x, y, 25, 24, theme.panel);
            shape(renderer, x, y, 17, 24, theme.accent);
            shape(renderer, x, y, 8, 24, theme.panel);
            break;
        case ArcadeFace::protectedPlant:
            shape(renderer, x, y + 4, 32, 6, {110, 189, 147, 255});
            shape(renderer, x, y + 4, 24, 6, {26, 73, 70, 255});
            shape(renderer, x - 8, y - 4, 12, 6, {181, 236, 156, 255});
            shape(renderer, x + 7, y - 6, 12, 5, {141, 214, 152, 255});
            text.drawCentered(x, y + 15, 14, cream, std::to_string(value.glyph) + " / 2");
            break;
        case ArcadeFace::empty:
            if (mode == ArcadeMode::pulse) {
                shape(renderer, x, y, 31, 24, theme.page);
                shape(renderer, x, y, 4, 8, theme.panel);
            }
            break;
    }
}

void draw(SDL_Renderer* renderer, TextRenderer& text, ArcadeMode mode, const ArcadeRound& game,
          const ArcadeSnapshot& board, const BoardGeometry& layout, int cursor, bool started,
          const ArcadeModifiers& modifiers, reimagined::Skin& skin, const BattleArtwork& art) {
    const auto& theme = themeFor(mode);
    using reimagined::Material;
    const bool shoreline = modifiers.tide && mode == ArcadeMode::bank;
    sdl::beginFrame(renderer);
    fill(renderer, {0, 0, 1280, 720}, theme.page);
    paintBattleTerrain(renderer, art, {0, 0, 1280, 720}, {126, 136, 139, 112});
    reimagined::glow(renderer, 830, 157, 770, 480, reimagined::mix(theme.accent, theme.page, .57f));
    skin.band({40, 27, 1199, 104});
    reimagined::title(text, 65, 41, 40, theme.title);
    text.draw(69, 91, 19, reimagined::cream, theme.objective);
    skin.frame({40, 154, 856, 520}, Material::dark, 8);
    fill(renderer, {51, 165, 834, 499}, theme.panel);
    if (mode == ArcadeMode::bank || mode == ArcadeMode::signal) {
        for (int row = 0; row < board.rows; ++row) {
            const auto rect = layout.cell(row, 0);
            fill(renderer, {rect.x, rect.y, 807, rect.h}, theme.page);
        }
    }
    for (int index = 0; index < board.rows * board.columns; ++index) {
        const int col = index % board.columns;
        const int row = index / board.columns;
        const auto rect = layout.cell(row, col);
        const auto& value = board.cells[index];
        const bool launchCell = col < board.choiceColumns && (mode == ArcadeMode::bank || mode == ArcadeMode::signal);
        const auto ground = shoreline && col < board.tideColumn ? Material::paper : Material::recess;
        const auto material = launchCell && !board.inputs[index] && value.face != ArcadeFace::target ? Material::locked :
            value.face == ArcadeFace::choice ? Material::bronze :
            value.face == ArcadeFace::secured ? Material::leaf : ground;
        skin.face(rect, material, .8f);
        if (!launchCell && value.face != ArcadeFace::secured) {
            const SDL_FRect surface{rect.x + 4, rect.y + 4, rect.w - 8, rect.h - 8};
            paintBattleTerrain(renderer, art, surface,
                               shoreline && col < board.tideColumn ? SDL_Color{246, 235, 202, 117}
                                                                  : SDL_Color{160, 185, 187, 69});
        }
        if (col == board.tideColumn) {
            tideStrip(renderer, rect, static_cast<float>(game.tick() % 240) * std::numbers::pi_v<float> / 120.f);
            text.drawCentered(rect.x + rect.w * .5f, rect.y + rect.h - 21, 16, cream,
                              board.tideDrift < 0 ? "↑" : board.tideDrift > 0 ? "↓" : "~");
        }
        if (col == board.bankColumn)
            fill(renderer, {rect.x + 1, rect.y + 3, 3, rect.h - 6}, {237, 203, 120, 255});
        if (row == board.railRow && launchCell && board.inputs[index])
            fill(renderer, {rect.x + 5, rect.y + rect.h - 9, rect.w - 10, 3}, {245, 186, 117, 255});
        if (board.blastCells[index])
            edge(renderer, {rect.x + 5, rect.y + 5, rect.w - 10, rect.h - 10}, {241, 118, 94, 255});
        cellMarks(renderer, text, value, rect, theme, mode, shoreline);
        if (index == cursor && game.status() == ArcadeStatus::playing) {
            edge(renderer, {rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4}, theme.accent);
        }
        if (mode == ArcadeMode::signal && index < board.columns)
            text.drawCentered(rect.x + rect.w * .5f, rect.y - 31, 16, muted, std::to_string(col));
    }
    if (board.projectileRow >= 0) {
        const auto first = layout.cell(0, 0);
        const float x = first.x + first.w * .5f + board.projectileColumn * layout.width;
        const float ground = first.y + first.h * .5f + board.projectileRow * layout.height;
        const float y = ground - board.projectileHeight * 85.0f;
        if (x >= 53 && x < 883) {
            if (shoreline) {
                shape(renderer, x, y + 9, 16, 20, {81, 65, 50, 255});
                drawProjectileArt(renderer, ProjectileArtStyle::pelt, {x, y}, 17,
                    board.projectileColumn * layout.width / 17.f, {242, 184, 99, 255});
            } else {
                shape(renderer, x, y + 3, 13, 20, theme.page);
                shape(renderer, x, y, 13, 20, theme.accent);
                shape(renderer, x - 3, y - 3, 5, 12, cream);
            }
        }
    }

    skin.frame({912, 154, 327, 520}, Material::dark, 8);
    text.draw(934, 186, 20, muted, theme.score);
    text.draw(934, 218, 41, cream, std::to_string(board.score) + " / " + std::to_string(board.target));
    skin.meter({932, 279, 284, 16}, static_cast<float>(board.score) / static_cast<float>(board.target), false);
    text.draw(934, 322, 22, cream, std::string(theme.budget) + "   " + std::to_string(board.remaining));
    float ruleY = 358.0f;
    const auto rule = [&](const std::string& line) {
        text.draw(934, ruleY, 17, theme.accent, line);
        ruleY += 24.0f;
    };
    if (mode == ArcadeMode::signal) {
        const auto wind = board.wind == 0 ? std::string("无风") :
            std::string(board.wind > 0 ? "向右 " : "向左 ") + std::to_string(std::abs(board.wind)) + " 格";
        rule("横风   " + wind);
    } else if (mode == ArcadeMode::pulse) {
        const float fraction = board.pulseLength > 0 ?
            static_cast<float>(board.pulseTicks) / static_cast<float>(board.pulseLength) : 0.0f;
        text.draw(934, 366, 18, muted, "故障灯倒计时");
        skin.meter({932, 399, 284, 13}, fraction, false);
    }
    if (modifiers.rail) rule("轨道车   第 " + std::to_string(board.railRow + 1) + " 行可发射");
    if (modifiers.conveyor)
        rule(std::string("传送带   ") + bankDirections[static_cast<std::size_t>(board.conveyorDirection)] + " 可用");
    if (modifiers.tide)
        rule(std::string("潮流   ") + (board.tideDrift < 0 ? "向上偏移" : board.tideDrift > 0 ? "向下偏移" : "平静"));
    if (modifiers.protect) rule("保护幼苗   " + std::to_string(board.protection) + " / 2");
    if (modifiers.deathExplosion) rule(board.blastTicks > 0 ? "爆裂余波   暂缓射击红框" : "靶标破裂后留下余波");
    const auto status = game.status();
    if (status != ArcadeStatus::playing) {
        const bool won = status == ArcadeStatus::won;
        text.draw(934, 460, 34, theme.accent, won ? "挑战完成" : "挑战结束");
        skin.button(actionButton, won ? Material::leaf : Material::bronze, false);
        text.drawCentered(1073, 561, 20, cream, "返回");
    } else {
        text.draw(934, 502, 16, muted, "方向键选格 · 回车 / 空格操作");
        if (!started) {
            skin.button(actionButton, Material::leaf, false);
            text.drawCentered(1073, 561, 20, cream, "开始");
        }
        skin.button(exitButton, Material::bronze, false);
        text.drawCentered(1073, 620, 18, cream, "离开 [Esc]");
    }
}

void savePreview(SDL_Renderer* renderer, const std::filesystem::path& path) {
    if (path.extension() != ".png") {
        sdl::snapshot(renderer, path);
        return;
    }
    sdl::Surface surface(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
    sdl::require(bool(surface), "read arcade preview");
    sdl::require(IMG_SavePNG(surface.get(), pathUtf8(path).c_str()), "save arcade preview");
}

} // namespace

ArcadeViewResult runStandaloneArcadeView(const std::filesystem::path& assetRoot, ArcadeMode mode,
                                        std::uint32_t seed, int levelIndex,
                                        const std::filesystem::path& preview, ArcadeModifiers modifiers,
                                        const std::string& musicWorld, const std::filesystem::path& contentRoot) {
    sdl::Display display(!preview.empty(), themeFor(mode).title);
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, assetRoot / "ui/font_zh.ttc");
    reimagined::Skin skin(renderer);
    const auto artwork = loadBattleArtwork(renderer, contentRoot / "visuals", musicWorld);
    ArcadeRound game(mode, seed, levelIndex, modifiers);
    const auto initial = game.snapshot();
    const auto layout = geometry(mode, initial);
    int row = 0;
    int col = 0;
    bool started = false;
    if (!preview.empty()) {
        draw(renderer, text, mode, game, initial, layout, 0, false, modifiers, skin, artwork);
        savePreview(renderer, preview);
        return {};
    }

    attachAudio(assetRoot, false);
    playAudioMusicForWorld(musicWorld);
    bool running = true;
    Uint64 last = SDL_GetTicks();
    Uint64 fractional = 0;
    while (running) {
        SDL_Event event{};
        while (running && SDL_PollEvent(&event)) {
            const bool finished = game.status() != ArcadeStatus::playing;
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto key = event.key.key;
                const bool activate = key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE;
                if (key == SDLK_ESCAPE || (finished && activate)) {
                    running = false;
                } else if (!finished) {
                    if (key == SDLK_LEFT) col = std::max(0, col - 1);
                    else if (key == SDLK_RIGHT) col = std::min(initial.choiceColumns - 1, col + 1);
                    else if (key == SDLK_UP) row = std::max(0, row - 1);
                    else if (key == SDLK_DOWN) row = std::min(initial.rows - 1, row + 1);
                    else if (activate) {
                        if (started) (void)game.choose(row * initial.columns + col);
                        else started = true;
                    }
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
                       SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                const SDL_FPoint point{event.button.x, event.button.y};
                if (finished) {
                    if (SDL_PointInRectFloat(&point, &actionButton)) running = false;
                } else if (SDL_PointInRectFloat(&point, &exitButton)) {
                    running = false;
                } else if (!started) {
                    if (SDL_PointInRectFloat(&point, &actionButton)) started = true;
                } else {
                    for (int r = 0; r < initial.rows; ++r) {
                        for (int c = 0; c < initial.choiceColumns; ++c) {
                            const auto rect = layout.cell(r, c);
                            if (!SDL_PointInRectFloat(&point, &rect)) continue;
                            row = r;
                            col = c;
                            (void)game.choose(r * initial.columns + c);
                        }
                    }
                }
            }
        }
        if (!running) break;
        pumpAudio();
        const auto now = SDL_GetTicks();
        if (started) {
            fractional += std::min<Uint64>(now - last, 100) * ArcadeRound::ticksPerSecond;
            while (fractional >= 1000) {
                game.step();
                fractional -= 1000;
            }
        }
        last = now;
        draw(renderer, text, mode, game, game.snapshot(), layout, row * initial.columns + col, started,
             modifiers, skin, artwork);
        sdl::present(renderer, "present arcade");
        SDL_Delay(10);
    }
    const auto result = game.snapshot();
    return {game.status(), std::max<std::uint64_t>(1, game.tick()), game.status() == ArcadeStatus::playing,
            result.score, result.target, result.remaining};
}

} // namespace pvz
