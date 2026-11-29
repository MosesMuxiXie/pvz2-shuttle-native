#include "worldmap_view.hpp"

#include "audio/audio_runtime.hpp"
#include "engine/plantfood.hpp"  // engine::generatedDir(): where metagame.json lives
#include "progress.hpp"
#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace pvz {
namespace {

using map::WorldInfo;
using map::WorldState;
using map::WorldStatus;

constexpr float kWidth = 1280.0f;
constexpr float kHeight = 720.0f;

SDL_Color rgb(int r, int g, int b, int a = 255) {
    return SDL_Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                     static_cast<Uint8>(a)};
}

struct Palette {
    SDL_Color page = rgb(18, 26, 32);
    SDL_Color panel = rgb(28, 39, 47);
    SDL_Color row = rgb(34, 47, 56);
    SDL_Color rowSelected = rgb(52, 82, 66);
    SDL_Color locked = rgb(30, 33, 38);
    SDL_Color ink = rgb(238, 238, 226);
    SDL_Color muted = rgb(150, 164, 168);
    SDL_Color accent = rgb(150, 216, 96);
    SDL_Color warn = rgb(226, 168, 96);
};

// A world row is one line of the left list: name, level count and the requirement. Selection is
// drawn by the caller; this only fills the row rectangle.
struct Row {
    float x = 0, y = 0, w = 0, h = 0;
    std::size_t index = 0;
};

std::string requirementText(const WorldStatus& status) {
    if (status.state != WorldState::locked) return {};
    if (status.requiredKeys > 0) return std::to_string(status.requiredKeys) + " 把钥匙";
    if (status.requiredStars > 0) return std::to_string(status.requiredStars) + " 颗星";
    return "未开放";
}

// The same fact as `requirementText`, sized for a 148-pixel card. "1 把钥匙" is 52 pixels and covered
// the thumbnail; the badge is 30 and the detail panel keeps the sentence.
std::string gateBadge(const WorldStatus& status) {
    if (status.state != WorldState::locked) return {};
    if (status.requiredKeys > 0) return "钥匙 " + std::to_string(status.requiredKeys);
    if (status.requiredStars > 0) return "★ " + std::to_string(status.requiredStars);
    return "锁";
}

// The panel's status sentence, in the screen's own voice: "frontyard · available" was a debug
// readout, and `available` is a word the rest of the UI never uses.
std::string stateLabel(const WorldStatus& status) {
    if (status.state == WorldState::completed) return "已通关";
    if (status.state == WorldState::available) return "可进入";
    if (status.requiredKeys > 0) return "需要 " + std::to_string(status.requiredKeys) + " 把钥匙";
    if (status.requiredStars > 0) return "需要 " + std::to_string(status.requiredStars) + " 颗星";
    return "尚未开放";
}

// `<world> 第 N 关`, N taken from the id tail: `index` and `extra.level_number` both repeat across a
// world's chapters, so neither can name a level on its own. Mirrors level_select_view's rule; the two
// screens must agree or the same level reads as two different ones.
std::string levelLabel(const LevelDefinition& level, const std::string& worldName) {
    int number = 0;
    const std::size_t underscore = level.id.rfind('_');
    if (underscore != std::string::npos) {
        const std::string tail = level.id.substr(underscore + 1);
        if (!tail.empty() &&
            std::all_of(tail.begin(), tail.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
            number = std::stoi(tail);
    }
    if (number <= 0 && level.extra.is_object()) {
        const auto found = level.extra.find("level_number");
        if (found != level.extra.end() && found->is_number())
            number = static_cast<int>(found->get<double>());
    }
    if (number <= 0) number = level.index > 0 ? level.index : 1;
    return (worldName.empty() ? level.world : worldName) + " 第 " + std::to_string(number) + " 关";
}

// Cuts `utf8` to `maxWidth` and marks the cut: a card name that runs under the next card is worse
// than a shortened one.
std::string ellipsize(TextRenderer& text, const std::string& utf8, int pixelSize, float maxWidth) {
    if (text.width(utf8, pixelSize) <= maxWidth) return utf8;
    std::string out;
    for (const std::uint32_t codepoint : decodeUtf8(utf8)) {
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

// Wraps UTF-8 text to `maxWidth` by measuring each candidate prefix, because the font is loaded at
// runtime and byte offsets say nothing about rendered width.
std::vector<std::string> wrap(TextRenderer& text, const std::string& utf8, int pixelSize,
                              float maxWidth) {
    std::vector<std::string> lines;
    const auto codepoints = decodeUtf8(utf8);
    std::string line;
    std::string candidate;
    for (std::uint32_t codepoint : codepoints) {
        if (codepoint == '\n') {
            lines.push_back(line);
            line.clear();
            continue;
        }
        std::string piece;
        if (codepoint < 0x80) {
            piece.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            piece.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            piece.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint < 0x10000) {
            piece.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            piece.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            piece.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            piece.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            piece.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            piece.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            piece.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
        candidate = line + piece;
        if (!line.empty() && text.width(candidate, pixelSize) > maxWidth) {
            lines.push_back(line);
            line = piece;
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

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

// Card thumbnail: a centre window of the world art, not the whole map scaled down.
//
// The shipped `world/<id>.png` files are clean 1280x720 illustrations (verified by eye: egypt.png is
// a floating island on a starfield, not noise), but the subject occupies roughly the middle third and
// the map is mostly empty sky. Covering a 140x54 card with the whole frame therefore produces the
// "mush" the reviewer saw: the subject ends up ~40 pixels wide. Taking a `kZoom` window of the source
// (aspect-matched, so nothing is stretched) and blowing that up makes the island, the ship or the
// graveyard recognisable at card size.
constexpr float kThumbZoom = 0.32f;

void drawThumbnail(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect& dst) {
    if (texture == nullptr) {
        fill(renderer, dst, rgb(40, 54, 62));
        return;
    }
    float w = 0.0f, h = 0.0f;
    sdl::require(SDL_GetTextureSize(texture, &w, &h), "measure world art");
    if (w <= 0.0f || h <= 0.0f) return;
    // Window height follows the card's aspect, so the crop is never stretched; the window is centred
    // on the art (the subject of every shipped world map is centred).
    const float cropW = w * kThumbZoom;
    const float cropH = cropW * (dst.h / dst.w);
    const SDL_FRect src{std::max(0.0f, (w - cropW) / 2.0f), std::max(0.0f, (h - cropH) / 2.0f), cropW,
                        std::min(cropH, h)};
    sdl::require(SDL_RenderTexture(renderer, texture, &src, &dst), "draw world art");
}

// Full-frame cover for the ambient background: one world's map art behind the whole screen.
void drawBackdrop(SDL_Renderer* renderer, SDL_Texture* texture) {
    if (texture == nullptr) return;
    float w = 0.0f, h = 0.0f;
    sdl::require(SDL_GetTextureSize(texture, &w, &h), "measure backdrop");
    if (w <= 0.0f || h <= 0.0f) return;
    const float scale = std::max(kWidth / w, kHeight / h);
    const float dw = w * scale, dh = h * scale;
    const SDL_FRect dst{(kWidth - dw) / 2.0f, (kHeight - dh) / 2.0f, dw, dh};
    sdl::require(SDL_RenderTexture(renderer, texture, nullptr, &dst), "draw backdrop");
}

std::vector<std::string> levelsOf(const Catalog& catalog, const std::string& world) {
    std::vector<std::string> ids;
    for (const auto& entry : catalog.levels) {
        if (entry.second.world != world) continue;
        ids.push_back(entry.first);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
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

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - World map");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    // The map is a menu screen: one looping menu track and a click per cursor move. A headless
    // screenshot attaches in `headless` mode and therefore never opens a device.
    attachAudio(options.assetRoot, headless);
    playAudioMenuMusic();

    WorldMapScreenResult result;
    result.worlds = static_cast<int>(map.worlds().size());
    result.stars = progress.totalStars();
    result.keys = progress.keys;
    // A7: how much there is to look at beyond the levels. Read once; a checkout without the table
    // keeps the line off the screen instead of failing.
    result.metagame = loadMetagameCounts(engine::generatedDir());

    // One status per world, computed once: the screen must show exactly what the model says, and
    // recomputing it per frame would let the two drift.
    std::vector<WorldStatus> statuses;
    statuses.reserve(map.worlds().size());
    for (const WorldInfo& world : map.worlds()) {
        const int cleared = map::clearedLevelsFor(progress, world.id);
        statuses.push_back(map.status(world.id, progress.totalStars(), progress.keys, cleared));
    }
    for (const WorldStatus& status : statuses) {
        if (status.state == WorldState::available) ++result.unlocked;
        if (status.state == WorldState::completed) ++result.completed;
    }
    // `completed` already means "every level of this world is cleared"; the JSON calls that number
    // `clearedWorlds`, so it gets its own field instead of relying on the reader knowing that.
    result.clearedWorlds = result.completed;

    // Five columns of six keeps all 26 worlds on one screen without scrolling, and every card is
    // the world's own map art: that artwork is what makes this read as a map instead of a list.
    constexpr std::size_t kRowsPerColumn = 6;
    std::vector<Row> rows;
    for (std::size_t i = 0; i < map.worlds().size(); ++i) {
        const std::size_t column = i / kRowsPerColumn;
        const std::size_t line = i % kRowsPerColumn;
        rows.push_back(Row{30.0f + static_cast<float>(column) * 158.0f,
                           92.0f + static_cast<float>(line) * 96.0f, 148.0f, 88.0f, i});
    }
    const std::size_t perColumn = kRowsPerColumn;

    // One texture per world, loaded once. A checkout without the art still draws cards (the helper
    // fills them with a flat colour), so the screen degrades instead of throwing.
    std::vector<sdl::Texture> thumbs;
    thumbs.reserve(map.worlds().size());
    for (const WorldInfo& world : map.worlds()) {
        sdl::Texture art{nullptr, SDL_DestroyTexture};
        const auto file = options.assetRoot / "world" / (world.id + ".png");
        if (artExists(file)) {
            art = sdl::texture(renderer, file);
        } else {
            // Fallback, in this order: the lawn stage image (1280x720 gameplay art, plain but clean),
            // then a flat swatch. The world art is the intended source — it is used when present —
            // but a trimmed checkout or a world whose map art never shipped still gets a card.
            const auto lawn = options.assetRoot / "lawn" / (world.id + ".png");
            if (artExists(lawn)) art = sdl::texture(renderer, lawn);
        }
        thumbs.push_back(std::move(art));
    }

    // Stars per world: the save keys levels as `<world>_<n>`, and the model only exposes cleared
    // counts, so the card total is summed here rather than guessed from the model.
    const auto starsIn = [&progress](const std::string& worldId) {
        int total = 0;
        for (const auto& entry : progress.levels) {
            if (entry.first.rfind(worldId + "_", 0) == 0) total += entry.second.stars;
        }
        return total;
    };

    std::size_t selected = 0;
    std::string enteredWorld;
    std::string enteredLevel;
    bool running = true;
    int frame = 0;
    while (running) {
        const std::size_t selectionBefore = selected;
        bool clicked = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
                    case SDLK_ESCAPE:
                        running = false;
                        break;
                    case SDLK_DOWN:
                        if (selected + 1 < rows.size()) ++selected;
                        break;
                    case SDLK_UP:
                        if (selected > 0) --selected;
                        break;
                    case SDLK_RIGHT:
                        if (selected + perColumn < rows.size()) selected += perColumn;
                        break;
                    case SDLK_LEFT:
                        if (selected >= perColumn) selected -= perColumn;
                        break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER: {
                        const WorldInfo& world = map.worlds()[selected];
                        if (statuses[selected].state != WorldState::locked) {
                            enteredWorld = world.id;
                            const auto levels = levelsOf(catalog, world.id);
                            if (!levels.empty()) enteredLevel = levels.front();
                            running = false;
                        }
                        break;
                    }
                    default:
                        break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                for (const Row& row : rows) {
                    if (event.button.x >= row.x && event.button.x <= row.x + row.w &&
                        event.button.y >= row.y && event.button.y <= row.y + row.h) {
                        selected = row.index;
                        clicked = true;
                    }
                }
            }
        }

        // One click per real interaction, not per frame: a held key must not machine-gun the
        // eight mixer voices that the wave horn needs.
        if (clicked || selected != selectionBefore) playAudioClick();
        pumpAudio();

        // The selected world's own map, dimmed, is the wallpaper. It ties the screen to the map the
        // player is looking at; the scrim keeps the cards readable over a photograph of a board.
        sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend mode");
        drawBackdrop(renderer, thumbs[selected].get());
        fill(renderer, SDL_FRect{0, 0, kWidth, kHeight}, rgb(8, 14, 18, 208));
        fill(renderer, SDL_FRect{0, 0, kWidth, 64}, rgb(10, 17, 21, 236));
        fill(renderer, SDL_FRect{0, 64, kWidth, 2}, palette.accent);
        text.draw(40, 18, 30, palette.ink, "世界地图");
        text.draw(200, 26, 22, palette.muted,
                  "共 " + std::to_string(result.worlds) + " 个世界 · 可进入 " +
                      std::to_string(result.unlocked) + " · 已通关 " +
                      std::to_string(result.completed));
        text.draw(1000, 26, 22, palette.accent,
                  "★ " + std::to_string(result.stars) + "   钥匙 " + std::to_string(result.keys));

        for (const Row& row : rows) {
            const WorldInfo& world = map.worlds()[row.index];
            const WorldStatus& status = statuses[row.index];
            const bool isSelected = row.index == selected;
            const bool locked = status.state == WorldState::locked;
            const SDL_FRect card{row.x, row.y, row.w, row.h};
            const SDL_FRect art{card.x + 4, card.y + 4, card.w - 8, 54};

            fill(renderer, card, isSelected ? palette.rowSelected : palette.row);
            if (locked && thumbs[row.index]) {
                // A locked world is still recognisable, just dimmed: the art is what tells the
                // player *which* world they have not unlocked yet.
                sdl::require(SDL_SetTextureAlphaMod(thumbs[row.index].get(), 96), "dim world art");
            }
            drawThumbnail(renderer, thumbs[row.index].get(), art);
            if (locked && thumbs[row.index]) {
                sdl::require(SDL_SetTextureAlphaMod(thumbs[row.index].get(), 255), "restore world art");
            }
            if (isSelected) border(renderer, card, palette.accent);

            SDL_Color nameColor = locked ? palette.muted : palette.ink;
            const std::string name = world.nameZh.empty() ? world.id : world.nameZh;
            // "神秘埃及" fits 148 pixels, "月虹市场" fits, but nothing guarantees it: measure, cut,
            // and the card stops bleeding into its neighbour.
            text.draw(card.x + 6, card.y + 58, 16, nameColor, ellipsize(text, name, 16, card.w - 12));
            // "95 关 · ★ 0" at 13 pixels measured 92 and touched the border, so the line is 11 pixels
            // and loses the spaces around the separator.
            text.draw(card.x + 6, card.y + 74, 11, palette.muted,
                      std::to_string(world.levels) + "关 ★" + std::to_string(starsIn(world.id)));
            const std::string requirement = requirementText(status);
            if (!requirement.empty()) {
                // A badge, not a sentence: "1 把钥匙" is 52 pixels and covered the art. The card says
                // how big the gate is, the detail panel says what it is made of.
                const std::string badge = gateBadge(status);
                const float width = text.width(badge, 12);
                fill(renderer, SDL_FRect{card.x + card.w - 6 - width - 6, card.y + 4, width + 8, 16},
                     rgb(10, 16, 20, 216));
                text.draw(card.x + card.w - 8 - width, card.y + 5, 12, palette.warn, badge);
            } else if (status.state == WorldState::completed) {
                // A word, not a tick: the bundled font has no U+2713 and renders it as tofu.
                const std::string done = "通关";
                text.draw(card.x + card.w - 6 - text.width(done, 12), card.y + 5, 12,
                          palette.accent, done);
            }
        }

        // Detail panel: banner first, then the same numbers spelled out. This is where a wrong
        // `starsSource` becomes visible: the panel says whether the ticket came from the sheet or
        // from the client, which no badge on the card could say.
        const WorldInfo& world = map.worlds()[selected];
        const WorldStatus& status = statuses[selected];
        const SDL_FRect detail{840, 92, 400, 560};
        fill(renderer, detail, rgb(20, 30, 36, 242));
        border(renderer, detail, palette.muted);
        drawThumbnail(renderer, thumbs[selected].get(), SDL_FRect{detail.x, detail.y, detail.w, 150});
        fill(renderer, SDL_FRect{detail.x, detail.y + 150, detail.w, 2}, palette.accent);
        float y = 258;
        text.draw(860, y, 28, palette.ink, world.nameZh.empty() ? world.id : world.nameZh);
        y += 40;
        // Chinese-only status sentence: `world.id · available` was a debug readout, and `available`
        // is not a word this screen otherwise uses. The gate numbers already live in the card badge.
        text.draw(860, y, 18, palette.accent, stateLabel(status));
        y += 32;
        for (const std::string& line : wrap(text, world.desc, 18, 352.0f)) {
            text.draw(860, y, 18, palette.ink, line);
            y += 28;
        }
        y += 16;
        // The starter's price is a client number that the model deliberately ignores (C48), so
        // the panel says which rule is in force instead of showing a ticket nobody pays.
        std::string ticket;
        if (world.starter) {
            ticket = "初始世界（客户端标价 " + std::to_string(world.unlockCost) + " 颗星，不生效）";
        } else if (status.requiredKeys > 0) {
            ticket = std::to_string(status.requiredKeys) + " 把钥匙";
        } else {
            ticket = std::to_string(status.requiredStars) + " 颗星（来源 " + status.starsSource + "）";
        }
        for (const std::string& line : wrap(text, "门票：" + ticket, 18, 352.0f)) {
            text.draw(860, y, 18, palette.muted, line);
            y += 26;
        }
        y += 8;
        // Same fact, no import dialect: "关卡 175 · 世界门 0" read like a log line.
        text.draw(860, y, 18, palette.muted,
                  std::to_string(world.levels) + " 关 · 世界门 " + std::to_string(world.gateCount));
        y += 30;
        if (status.state == WorldState::locked) {
            for (const std::string& line : wrap(text, status.reason, 18, 352.0f)) {
                text.draw(860, y, 18, palette.warn, line);
                y += 26;
            }
        } else {
            const auto levels = levelsOf(catalog, world.id);
            // The level id belongs to the JSON and to the debug tools; the panel offers the first
            // level by its readable name instead.
            std::string entry = "关卡数据缺失";
            if (!levels.empty()) {
                const auto found = catalog.levels.find(levels.front());
                entry = found == catalog.levels.end()
                            ? "回车进入这一世界"
                            : "回车进入 " + levelLabel(found->second, world.nameZh);
            }
            text.draw(860, y, 18, palette.accent, entry);
        }
        // The hint lives outside the panel: inside, it was wider than the panel and got clipped.
        text.draw(40, 676, 18, palette.muted,
                  "↑↓ 选择 · ←→ 换列 · 回车进入 · Esc 退出");
        // A7: the way in to the two catalogue screens, stated as sizes so it also says how much is
        // behind the door. Right-aligned because the hint on the left already owns the row.
        if (result.metagame.loaded) {
            const std::string entry = "图鉴 " + std::to_string(result.metagame.plants) + "+" +
                                      std::to_string(result.metagame.zombies) + " · 花园 " +
                                      std::to_string(result.metagame.drops);
            text.draw(kWidth - 40 - text.width(entry, 18), 676, 18, palette.accent, entry);
        }

        if (!options.snapshot.empty()) saveSnapshot(renderer, options.snapshot);
        sdl::require(SDL_RenderPresent(renderer), "present world map");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }

    result.selected = static_cast<int>(selected);
    result.selectedWorld = map.worlds()[selected].id;
    result.enteredWorld = enteredWorld;
    result.enteredLevel = enteredLevel;
    return result;
}

Json worldMapScreenJson(const WorldMapScreenResult& result) {
    Json out;
    out["worlds"] = result.worlds;
    out["unlocked"] = result.unlocked;
    out["completed"] = result.completed;
    out["stars"] = result.stars;
    out["keys"] = result.keys;
    out["selected"] = result.selectedWorld;
    out["entered"] = result.enteredWorld;
    out["level"] = result.enteredLevel;
    out["clearedWorlds"] = result.clearedWorlds;
    out["almanac"] = Json{{"plants", result.metagame.plants}, {"zombies", result.metagame.zombies}};
    out["garden"] = Json{{"drops", result.metagame.drops}};
    return out;
}

}  // namespace pvz
