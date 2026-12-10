#include "bloom_circuit_view.hpp"
#include "battle_art.hpp"
#include "audio/audio_runtime.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace pvz {
namespace {

constexpr SDL_Color ink{237, 244, 230, 255};
constexpr SDL_Color muted{160, 184, 176, 255};
constexpr SDL_Color gold{249, 209, 120, 255};
constexpr SDL_Color lime{173, 244, 125, 255};
constexpr std::array<SDL_Color, BloomCircuit::tileKinds> tileColor{{
    {249, 194, 91, 255}, {94, 221, 160, 255}, {244, 128, 148, 255},
    {110, 188, 244, 255}, {186, 149, 246, 255},
}};
const std::array<std::string, BloomCircuit::tileKinds> tileName{"芽", "叶", "果", "露", "藤"};
constexpr float step = 79.0f;
constexpr float cell = 70.0f;
constexpr float gridX = 137.0f;
constexpr float gridY = 166.0f;
constexpr SDL_FRect hintButton{698.0f, 573.0f, 161.0f, 47.0f};
constexpr SDL_FRect exitButton{877.0f, 573.0f, 219.0f, 47.0f};
constexpr SDL_FRect finishButton{698.0f, 573.0f, 398.0f, 47.0f};

void color(SDL_Renderer* r, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
}

void panel(SDL_Renderer* r, const SDL_FRect& rect, SDL_Color fill, SDL_Color border) {
    color(r, fill);
    SDL_RenderFillRect(r, &rect);
    color(r, border);
    SDL_RenderRect(r, &rect);
}

bool hits(const SDL_FRect& rect, float x, float y) {
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

SDL_FRect tileRect(int index) {
    return {gridX + static_cast<float>(index % BloomCircuit::side) * step,
            gridY + static_cast<float>(index / BloomCircuit::side) * step, cell, cell};
}

void polygon(SDL_Renderer* r, float x, float y, float size, int sides, SDL_Color tint) {
    constexpr int segments = 20;
    std::array<SDL_Vertex, segments + 1> vertices{};
    std::array<int, segments * 3> indices{};
    const SDL_FColor c{static_cast<float>(tint.r) / 255.0f, static_cast<float>(tint.g) / 255.0f,
                       static_cast<float>(tint.b) / 255.0f, static_cast<float>(tint.a) / 255.0f};
    vertices.front() = {{x, y}, c, {0.0f, 0.0f}};
    for (int i = 0; i < sides; ++i) {
        const float angle = std::numbers::pi_v<float> * (2.0f * static_cast<float>(i) /
                                                                  static_cast<float>(sides) - 0.5f);
        vertices[static_cast<std::size_t>(i + 1)] = {{x + size * std::cos(angle), y + size * std::sin(angle)},
                                                     c, {0.0f, 0.0f}};
        const std::size_t triangle = static_cast<std::size_t>(i) * 3;
        indices[triangle] = 0;
        indices[triangle + 1] = i + 1;
        indices[triangle + 2] = (i + 1) % sides + 1;
    }
    SDL_RenderGeometry(r, nullptr, vertices.data(), sides + 1, indices.data(), sides * 3);
}

void drawTileIcon(SDL_Renderer* r, int tile, float x, float y, float scale) {
    const auto c = tileColor[static_cast<std::size_t>(tile)];
    if (tile == 3) {
        for (const auto& [dx, dy] : std::array<SDL_FPoint, 4>{{{-7, 0}, {7, 0}, {0, -7}, {0, 7}}}) {
            polygon(r, x + dx * scale, y + dy * scale, 8.0f * scale, 16, c);
        }
        polygon(r, x, y, 5.0f * scale, 16, ink);
    } else {
        constexpr std::array<int, BloomCircuit::tileKinds> edges{20, 4, 3, 20, 6};
        polygon(r, x + 1.0f, y + 4.0f, 17.0f * scale, edges[static_cast<std::size_t>(tile)], {9, 19, 29, 255});
        polygon(r, x, y, 17.0f * scale, edges[static_cast<std::size_t>(tile)], c);
        polygon(r, x, y - 2.0f * scale, 5.0f * scale, edges[static_cast<std::size_t>(tile)], ink);
    }
}

struct Selection {
    int cursor = 0;
    int marked = -1;
    std::optional<BloomMove> hint;
    std::string message;

    void pick(BloomCircuit& board, int choice) {
        cursor = choice;
        hint.reset();
        if (marked < 0 || marked == choice) {
            marked = marked < 0 ? choice : -1;
            message.clear();
            return;
        }
        if (const auto turn = board.play({marked, choice})) {
            message = "获得 " + std::to_string(turn->points) + " 点能量";
            if (turn->cascades > 1) message += " · " + std::to_string(turn->cascades) + " 连锁";
            if (turn->refreshed) message += " · 花圃已重排";
            marked = -1;
        } else {
            message = "交换相邻花芽，凑成一排同色花芽。";
            marked = choice;
        }
    }

    void showHint(const BloomCircuit& board) {
        marked = -1;
        hint = board.hint();
        if (hint) message = "试着交换亮框中的两枚花芽。";
    }
};

void draw(SDL_Renderer* r, TextRenderer& text, const BloomCircuit& board, const Selection& selection,
          const BattleArtwork& artwork) {
    reimagined::Skin skin(r);
    using reimagined::Material;
    sdl::beginFrame(r);
    for (int band = 0; band < 48; ++band) {
        const auto tint = static_cast<std::uint8_t>(band / 3);
        color(r, {static_cast<std::uint8_t>(12 + tint), static_cast<std::uint8_t>(22 + tint),
                  static_cast<std::uint8_t>(32 + tint), 255});
        const SDL_FRect strip{0, static_cast<float>(band * 15), 1280, 15};
        SDL_RenderFillRect(r, &strip);
    }
    paintBattleTerrain(r, artwork, {0, 0, 1280, 720}, {112, 146, 138, 110});
    reimagined::title(text, 125, 48, 45, "花芽回路");
    text.draw(128, 111, 21, muted, "交换相邻花芽，连成三个或更多同色花芽。");
    skin.frame({121, 150, 497, 497}, Material::dark, 8);
    for (int i = 0; i < BloomCircuit::side * BloomCircuit::side; ++i) {
        const int tile = board.board()[static_cast<std::size_t>(i)];
        const auto rect = tileRect(i);
        const bool hinted = selection.hint && (selection.hint->first == i || selection.hint->second == i);
        const auto c = tileColor[static_cast<std::size_t>(tile)];
        const SDL_Color border = i == selection.marked || hinted ? gold :
                                 i == selection.cursor ? ink : SDL_Color{58, 78, 88, 255};
        skin.face(rect, i == selection.marked || hinted ? Material::bronze : Material::recess);
        color(r, {c.r, c.g, c.b, 32});
        const SDL_FRect inset{rect.x + 5, rect.y + 5, rect.w - 10, rect.h - 11};
        SDL_RenderFillRect(r, &inset);
        if (hinted || i == selection.cursor || i == selection.marked) {
            color(r, border);
            SDL_RenderRect(r, &inset);
        }
        const float centre = rect.x + rect.w * 0.5f;
        drawTileIcon(r, tile, centre, rect.y + 28.0f, 1.0f);
        text.drawCentered(centre, rect.y + 50.0f, 15, ink, tileName[static_cast<std::size_t>(tile)]);
        if (tile == board.featured()) {
            polygon(r, rect.x + 59.0f, rect.y + 11.0f, 4.0f, 4, gold);
        }
    }
    skin.frame({665, 150, 464, 497}, Material::dark, 8);
    text.draw(698, 178, 21, muted, "花圃能量");
    text.draw(698, 215, 45, ink, std::to_string(board.points()) + " / " + std::to_string(board.target()));
    panel(r, {698, 285, 398, 11}, {33, 53, 61, 255}, {33, 53, 61, 255});
    const float fraction = std::min(1.0f, static_cast<float>(board.points()) / static_cast<float>(board.target()));
    if (fraction > 0.0f) panel(r, {698, 285, 398.0f * fraction, 11}, lime, lime);
    text.draw(698, 329, 23, ink, "剩余 " + std::to_string(board.movesLeft()) + " 次交换");
    drawTileIcon(r, board.featured(), 712.0f, 394.0f, 0.72f);
    text.draw(739, 381, 20, gold, "带标记的花芽获得双倍能量");
    if (board.frostGoal() > 0)
        text.draw(698, 416, 18, board.frostedCells() >= board.frostGoal() ? lime : muted,
                  "附加目标 · 冷露覆盖 " + std::to_string(board.frostedCells()) + " / " + std::to_string(board.frostGoal()));

    const bool finished = board.status() != BloomStatus::playing;
    if (finished) {
        const bool won = board.status() == BloomStatus::won;
        text.draw(698, 453, 31, won ? lime : gold, won ? "花圃能量充满！" : "交换次数用完了");
        skin.face(finishButton, Material::leaf);
        text.drawCentered(897, 586, 20, ink, "返回");
    } else {
        text.draw(698, 474, 17, gold, selection.message);
        text.draw(698, 524, 16, muted, board.canFinish() ? "能量已满，可以完成或继续收集冷露"
                                                        : "方向键选格 · 回车交换 · H 提示");
        skin.face(hintButton, Material::bronze);
        skin.face(exitButton, Material::leaf);
        text.drawCentered(778, 586, 20, ink, "提示");
        text.drawCentered(986, 586, 20, ink, board.canFinish() ? "完成 [F]" : "离开");
    }
    sdl::present(r, "present bloom circuit");
}

} // namespace

BloomCircuitViewResult runBloomCircuitView(const std::filesystem::path& assetRoot, std::uint32_t seed,
                                           int levelIndex, const std::filesystem::path& preview, int frostGoal,
                                           const std::filesystem::path& contentRoot, const std::string& world) {
    sdl::Display display(!preview.empty(), "花芽回路");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, assetRoot / "ui" / "font_zh.ttc");
    sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "set puzzle blend mode");
    BloomCircuit board(seed, levelIndex, frostGoal);
    const auto artwork = loadBattleArtwork(renderer, contentRoot / "visuals", world);
    Selection selection;
    if (!preview.empty()) {
        draw(renderer, text, board, selection, artwork);
        sdl::snapshot(renderer, preview);
        return {};
    }
    attachAudio(assetRoot, false);
    playAudioMusicForWorld("chinesegarden");
    const auto start = SDL_GetTicks();
    std::uint64_t resultTime = 0;
    bool done = false;
    while (!done) {
        draw(renderer, text, board, selection, artwork);
        pumpAudio();
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            const bool finished = board.status() != BloomStatus::playing;
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                done = true;
                break;
            }
            if (event.type == SDL_EVENT_KEY_DOWN) {
                const auto key = event.key.key;
                if (key == SDLK_ESCAPE || (finished && (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE))) {
                    done = true;
                    break;
                }
                if (finished) continue;
                const int row = selection.cursor / BloomCircuit::side;
                const int col = selection.cursor % BloomCircuit::side;
                if (key == SDLK_LEFT && col > 0) --selection.cursor;
                if (key == SDLK_RIGHT && col + 1 < BloomCircuit::side) ++selection.cursor;
                if (key == SDLK_UP && row > 0) selection.cursor -= BloomCircuit::side;
                if (key == SDLK_DOWN && row + 1 < BloomCircuit::side) selection.cursor += BloomCircuit::side;
                if (event.key.repeat) continue;
                if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) selection.pick(board, selection.cursor);
                if (key == SDLK_H) selection.showHint(board);
                if (key == SDLK_F) board.finish();
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
                SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                const float x = event.button.x;
                const float y = event.button.y;
                if (hits(finished ? finishButton : exitButton, x, y)) {
                    if (!board.finish()) {
                        done = true;
                        break;
                    }
                } else if (!finished) {
                    if (hits(hintButton, x, y)) selection.showHint(board);
                    for (int i = 0; i < BloomCircuit::side * BloomCircuit::side; ++i) {
                        if (hits(tileRect(i), x, y)) {
                            selection.pick(board, i);
                            break;
                        }
                    }
                }
            }
            if (resultTime == 0 && board.status() != BloomStatus::playing) resultTime = SDL_GetTicks();
        }
        SDL_Delay(12);
    }
    const bool quit = board.status() == BloomStatus::playing;
    const auto elapsed = (resultTime == 0 ? SDL_GetTicks() : resultTime) - start;
    return {board.status(), std::max<std::uint64_t>(1, elapsed * 60 / 1000), quit, board.points(), board.target(),
            board.movesLeft(), board.frostedCells(), board.frostGoal(), board.frostBonusEarned()};
}

} // namespace pvz
