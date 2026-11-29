#include "level_select_view.hpp"

#include "audio/audio_runtime.hpp"
#include "engine/plantfood.hpp"  // engine::generatedDir(): where minigames/level_mechanics live
#include "level_badges.hpp"
#include "loc.hpp"  // the compiled LawnStrings table: the real level names live there
#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>
#include <string>
#include <system_error>

namespace pvz {
namespace {

constexpr float kWidth = 1280.0f;
constexpr float kHeight = 720.0f;
constexpr int kVisibleRows = 14;

SDL_Color rgb(int r, int g, int b, int a = 255) {
    return SDL_Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                     static_cast<Uint8>(a)};
}

struct Palette {
    SDL_Color page = rgb(16, 24, 30);
    SDL_Color panel = rgb(26, 37, 45);
    SDL_Color row = rgb(34, 47, 56);
    SDL_Color rowSelected = rgb(52, 82, 66);
    SDL_Color rowCleared = rgb(30, 46, 40);
    SDL_Color ink = rgb(238, 238, 226);
    SDL_Color muted = rgb(150, 164, 168);
    // A7: the badge chips need a third tone between `muted` and the panel floor, otherwise the
    // "·" separators are as loud as the chips they separate.
    SDL_Color dim = rgb(92, 104, 110);
    SDL_Color accent = rgb(150, 216, 96);
    SDL_Color warn = rgb(226, 168, 96);
};

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a), "set draw color");
    sdl::require(SDL_RenderFillRect(renderer, &rect), "fill rectangle");
}

void border(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a), "set draw color");
    sdl::require(SDL_RenderRect(renderer, &rect), "draw rectangle");
}

std::string starText(int stars) {
    if (stars <= 0) return "-";
    return std::string(static_cast<std::size_t>(stars), '*') + " " + std::to_string(stars);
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

bool chipWired(const std::string& chip) {
    const std::string kind = badgeKindOfLabel(chipLabel(chip));
    return !kind.empty() && badgeWired(kind);
}

// Draws the chips left to right, breaking on a chip boundary (a chip is never cut in half) and
// colouring each chip by its own `wired` flag: a mechanic the simulation does not run yet gets the
// muted colour plus a `（未接入）` suffix, so "the level has a vasebreaker board" and "you can play it
// here" are two visibly different statements. Returns the y below the last line.
float drawChips(TextRenderer& text, float x, float y, float right,
                const std::vector<std::string>& chips, const Palette& palette) {
    constexpr int kSize = 18;
    const float dotWidth = text.width("·", kSize);
    float cursor = x;
    bool firstOnLine = true;
    for (const std::string& chip : chips) {
        const bool wired = chipWired(chip);
        const std::string shown = wired ? chip : chip + "（未接入）";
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
    return y + 26;
}

bool artExists(const std::filesystem::path& file) {
    std::error_code error;
    return std::filesystem::is_regular_file(file, error);
}

// Paints `art` over `dst` preserving its aspect ratio (cover, not stretch: a stretched map is worse
// than a cropped one). `bias` picks where the crop keeps its centre — 0 is the top, 0.5 the middle,
// 1 the bottom. A null texture paints nothing, so a missing file leaves the caller's fill visible.
void drawArt(SDL_Renderer* renderer, SDL_Texture* art, const SDL_FRect& dst, float bias) {
    if (art == nullptr) return;
    float width = 0.0f;
    float height = 0.0f;
    SDL_GetTextureSize(art, &width, &height);
    if (width <= 0.0f || height <= 0.0f) return;
    const float scale = std::max(dst.w / width, dst.h / height);
    const float drawn = width * scale;
    const float drawnHeight = height * scale;
    const SDL_FRect source{(width - dst.w / scale) * 0.5f,
                           (height - dst.h / scale) * std::clamp(bias, 0.0f, 1.0f),
                           dst.w / scale, dst.h / scale};
    const SDL_FRect target{dst.x + (dst.w - drawn) * 0.5f,
                           dst.y + (dst.h - drawnHeight) * std::clamp(bias, 0.0f, 1.0f),
                           drawn, drawnHeight};
    SDL_RenderTexture(renderer, art, &source, &target);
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
    if (!key.empty()) {
        const std::string resolved = loc::resolve(strings, key, "");
        // `SHUTTLE` is the rebuild's internal name: a title that carries it describes our import,
        // not the level, so it is rejected the same way an empty string is.
        if (!resolved.empty() && resolved.find("SHUTTLE") == std::string::npos && resolved != key)
            return resolved;
    }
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
    for (const auto& entry : catalog.levels) {
        if (entry.second.world != world) continue;
        LevelSelectRow row;
        row.id = entry.first;
        row.index = entry.second.index;
        row.title = entry.second.title;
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
    for (const LevelSelectRow& row : result.rows) {
        if (row.cleared) ++result.cleared;
    }

    // A7: the level's own gameplay, from the two generated tables. Loaded once — re-reading 4.8 MB
    // of `level_mechanics.json` per frame would be absurd — and tolerant of a checkout whose content
    // tools have not run yet: no tables means no badge line, never a crash.
    const LevelBadges badges = loadBadges(engine::generatedDir());

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Levels");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    // Optional artwork: every screen keeps working from the flat palette when the assets folder has
    // nothing, so each load is guarded by `artExists` before `sdl::texture` (which throws on a miss).
    sdl::Texture backdrop{nullptr, SDL_DestroyTexture};
    if (catalog.worlds.find(options.worldId) != catalog.worlds.end()) {
        // Key off the id we were asked for, not `WorldDefinition::id`: the app's own screens have
        // always addressed worlds by key, and a catalog whose entries carry an empty `id` still gets
        // its artwork instead of a blank page.
        const std::filesystem::path map = options.assetRoot / "world" / (options.worldId + ".png");
        if (artExists(map)) backdrop = sdl::texture(renderer, map);
    }
    // A menu screen: looping theme plus one click per cursor move. A headless run attaches in
    // `headless` mode, so a screenshot never opens an audio device.
    attachAudio(options.assetRoot, headless);
    playAudioMenuMusic();

    // A 4x4 card grid instead of a 14-row list: the card is where the level's own name, its stars
    // and its mechanic count can live together, which a 32-pixel row cannot carry.
    constexpr int kColumns = 4;
    constexpr int kRowsOnScreen = 4;
    constexpr int kPerPage = kColumns * kRowsOnScreen;
    constexpr float kGridX = 40.0f;
    constexpr float kGridY = 116.0f;
    constexpr float kCardW = 176.0f;
    constexpr float kCardH = 112.0f;
    constexpr float kCardStepX = 190.0f;
    constexpr float kCardStepY = 122.0f;
    (void)kVisibleRows;

    // Names come from the compiled LawnStrings table; `resolve` is asked per row so the card, the
    // panel and the JSON all spell the level the same way.
    const loc::Strings strings = loc::load(pathUtf8(engine::generatedDir()));
    std::string worldNameZh;
    if (const auto found = catalog.worlds.find(options.worldId); found != catalog.worlds.end())
        worldNameZh = found->second.name;
    std::vector<std::string> titles;
    titles.reserve(result.rows.size());
    for (const LevelSelectRow& row : result.rows) {
        std::string title = row.title;
        if (const auto level = catalog.levels.find(row.id); level != catalog.levels.end())
            title = levelTitle(strings, level->second, worldNameZh);
        titles.push_back(std::move(title));
    }

    int selected = 0;
    bool entered = result.levels > 0;  // headless reports what Enter would pick
    bool running = true;
    int frame = 0;
    while (running) {
        const int selectionBefore = selected;
        bool clicked = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                entered = false;
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                const int last = result.levels - 1;
                switch (event.key.key) {
                    case SDLK_ESCAPE:
                        entered = false;
                        running = false;
                        break;
                    case SDLK_DOWN:
                        if (selected + kColumns <= last) selected += kColumns;
                        else selected = last;
                        break;
                    case SDLK_UP:
                        if (selected - kColumns >= 0) selected -= kColumns;
                        else selected = 0;
                        break;
                    case SDLK_RIGHT:
                        if (selected < last) ++selected;
                        break;
                    case SDLK_LEFT:
                        if (selected > 0) --selected;
                        break;
                    case SDLK_PAGEDOWN:
                        selected = std::min(last, selected + kPerPage);
                        break;
                    case SDLK_PAGEUP:
                        selected = std::max(0, selected - kPerPage);
                        break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER:
                        if (result.levels > 0) {
                            entered = true;
                            running = false;
                        }
                        break;
                    default:
                        break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                // The grid shows one page around the cursor, so a click is mapped through the same
                // window the drawing code uses instead of guessing a global row number.
                const int first = (selected / kPerPage) * kPerPage;
                for (int slot = 0; slot < kPerPage; ++slot) {
                    const int index = first + slot;
                    if (index >= result.levels) break;
                    const int column = slot % kColumns;
                    const int line = slot / kColumns;
                    const SDL_FRect rect{kGridX + static_cast<float>(column) * kCardStepX,
                                         kGridY + static_cast<float>(line) * kCardStepY, kCardW,
                                         kCardH};
                    if (event.button.x >= rect.x && event.button.x <= rect.x + rect.w &&
                        event.button.y >= rect.y && event.button.y <= rect.y + rect.h) {
                        selected = index;
                        clicked = true;
                    }
                }
            }
        }

        // One click per interaction, then top the device queue back up: a held key must not
        // machine-gun the mixer.
        if (clicked || selected != selectionBefore) playAudioClick();
        pumpAudio();

        // Blending is what turns the scrims and card washes into shadows; without it SDL writes the
        // alpha straight into the target, which saves as a translucent PNG that viewers composite on
        // white — the screen looked like a grey sheet even though the artwork was there.
        sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend mode");
        fill(renderer, SDL_FRect{0, 0, kWidth, kHeight}, palette.page);
        // The world's own map, well behind a scrim: it makes the screen belong to the world the
        // player picked (and it is the same artwork the map screen showed one keystroke ago) without
        // competing with 16 cards for attention. Missing art stays a flat page rather than throwing.
        drawArt(renderer, backdrop.get(), SDL_FRect{0, 0, kWidth, kHeight}, 0.62f);
        // 150 was heavy enough that the world art vanished and the cards turned grey; 100 keeps the
        // map readable while the card fill (opaque) still separates them.
        fill(renderer, SDL_FRect{0, 0, kWidth, kHeight}, rgb(9, 15, 19, 92));
        // A vertical wash behind the grid: the cards sit on a darker column, which is what makes the
        // right-hand panel read as a separate surface instead of more background.
        fill(renderer, SDL_FRect{0, 96, 820, 544}, rgb(12, 19, 24, 72));
        fill(renderer, SDL_FRect{0, 0, kWidth, 76}, palette.panel);
        fill(renderer, SDL_FRect{0, 76, kWidth, 2}, palette.accent);
        text.draw(40, 16, 30, palette.ink, "选择关卡");
        text.draw(200, 24, 20, palette.muted,
                  (worldNameZh.empty() ? options.worldId : worldNameZh) + " · 共 " +
                      std::to_string(result.levels) + " 关 · 已通关 " +
                      std::to_string(result.cleared));
        const std::string stats = "★ " + std::to_string(result.stars) + "　钥匙 " +
                                  std::to_string(result.keys);
        text.draw(kWidth - 40 - text.width(stats, 22), 26, 22, palette.accent, stats);

        if (result.levels == 0) {
            text.draw(kGridX, kGridY + 20, 24, palette.warn,
                      "该世界没有关卡：" + options.worldId);
        } else {
            // One page of 16 cards around the cursor. The grid is the page, so paging never leaves a
            // half-decorated edge: a page boundary is always a 4x4 block.
            const int first = (selected / kPerPage) * kPerPage;
            const int last = std::min(result.levels, first + kPerPage);
            for (int i = first; i < last; ++i) {
                const LevelSelectRow& row = result.rows[static_cast<std::size_t>(i)];
                const int slot = i - first;
                const SDL_FRect card{kGridX + static_cast<float>(slot % kColumns) * kCardStepX,
                                     kGridY + static_cast<float>(slot / kColumns) * kCardStepY,
                                     kCardW, kCardH};
                SDL_Color background = row.cleared ? palette.rowCleared : palette.row;
                if (i == selected) background = palette.rowSelected;
                fill(renderer, card, background);
                // Cleared levels keep a green spine: at card size a full border would compete with
                // the cursor's own border, so the state is a 4-pixel stripe instead.
                if (row.cleared) fill(renderer, SDL_FRect{card.x, card.y, 4, card.h}, palette.accent);
                // Every card gets an outline so it reads as a card lying on the artwork, and the
                // cursor's is thicker: 1 px vs 2 px is visible at this size where a colour change
                // alone was not.
                if (i == selected) {
                    border(renderer, card, palette.accent);
                    border(renderer, SDL_FRect{card.x - 1, card.y - 1, card.w + 2, card.h + 2},
                           palette.accent);
                } else {
                    border(renderer, card, palette.dim);
                }

                text.draw(card.x + 12, card.y + 6, 14, palette.muted,
                          "#" + std::to_string(row.index));
                drawStars(text, card.x + card.w - 8, card.y + 6, row.stars);
                const std::string title =
                    ellipsize(text, titles[static_cast<std::size_t>(i)], 18, card.w - 20);
                text.draw(card.x + 10, card.y + 28, 18, palette.ink, title);
                text.draw(card.x + 10, card.y + 54, 13, palette.muted, row.id);
                if (badges.loaded) {
                    const std::size_t count = badgesOf(badges, row.id).size();
                    if (count > 0) {
                        text.draw(card.x + 10, card.y + 76, 14, palette.accent,
                                  "玩法 " + std::to_string(count));
                    }
                }
                if (row.cleared) {
                    // A word, not a tick: the bundled font has no U+2713 and renders it as tofu.
                    const std::string done = "通关";
                    text.draw(card.x + card.w - 10 - text.width(done, 14), card.y + 76, 14,
                              palette.accent, done);
                }
                if (i == selected) {
                    result.selectedRect = ScreenRect{card.x, card.y, card.w, card.h};
                }
            }
            const int shownLast = std::min(result.levels, first + kPerPage);
            text.draw(kGridX, kGridY + static_cast<float>(kRowsOnScreen) * kCardStepY + 8, 16,
                      palette.muted,
                      std::to_string(first + 1) + "–" + std::to_string(shownLast) + " / " +
                          std::to_string(result.levels));
        }

        // Detail panel: what Enter would start, spelled out, so the CLI's `selected` id is visible
        // on screen too. It carries the readable name; the card carries only what fits.
        fill(renderer, SDL_FRect{840, 116, 400, 504}, palette.panel);
        border(renderer, SDL_FRect{840, 116, 400, 504}, palette.muted);
        if (result.levels > 0) {
            const LevelSelectRow& row = result.rows[static_cast<std::size_t>(selected)];
            float y = 136;
            const std::string title =
                ellipsize(text, titles[static_cast<std::size_t>(selected)], 24, 352.0f);
            text.draw(864, y, 24, palette.ink, title);
            y += 38;
            // Position inside the world, in words. The id used to sit one line below this and only
            // repeated it in import spelling (`frontyard_1`); it stays in the JSON, which is where
            // tools and tests read it.
            const int position = (selected + 1);
            text.draw(864, y, 18, palette.muted,
                      "第 " + std::to_string(position) + " 关 · 共 " +
                          std::to_string(result.levels) + " 关");
            y += 34;
            text.draw(864, y, 18, palette.accent, "星数 " + std::to_string(row.stars));
            // The pips go to the panel's own right edge: drawn right after the digits they would
            // overlap them, because "星数 N" is 66 pixels wide and the pips are 60.
            drawStars(text, 864 + 352.0f, y - 1, row.stars);
            y += 32;
            text.draw(864, y, 20, row.cleared ? palette.accent : palette.muted,
                      row.cleared ? "已通关" : "未通关");
            y += 40;
            // A7: what makes this level different from the one above it. `badges.loaded` false means
            // the generated tables are missing, and then the panel says nothing at all instead of
            // claiming the level has no mechanics.
            if (badges.loaded) {
                const std::vector<std::string> chips = badgesFor(badges, row.id);
                text.draw(864, y, 18, palette.muted, "玩法");
                y += 26;
                if (chips.empty()) {
                    text.draw(864, y, 18, palette.muted, "无特殊机制");
                    y += 26;
                } else {
                    y = drawChips(text, 864, y, 864 + 352.0f, chips, palette);
                }
                y += 14;
            }
            text.draw(864, y, 18, palette.ink, "回车开始这一关");
        } else {
            text.draw(864, 136, 20, palette.warn, "没有可选的关卡");
        }

        text.draw(40, 664, 18, palette.muted, "↑↓←→ 选择 · PgUp/PgDn 翻页 · 回车开始 · Esc 返回");
        if (!options.progressFile.empty()) {
            // Clipped by the screen edge before this got the ellipsis: a path is the longest string
            // on the screen and the least important, so it yields.
            const std::string where = "存档：" + pathUtf8(options.progressFile);
            text.draw(40, 692, 16, palette.muted, ellipsize(text, where, 16, 1200.0f));
        }

        result.selected = selected;
        if (result.levels > 0 && entered) {
            result.selectedLevel = result.rows[static_cast<std::size_t>(selected)].id;
        } else {
            result.selectedLevel.clear();
        }
        // The chips belong to whichever level the panel is describing, so they are recomputed with
        // the selection and never go stale between a key press and the snapshot.
        if (result.levels > 0) {
            result.badges = badgesFor(badges, result.rows[static_cast<std::size_t>(selected)].id);
            result.badgeLine = badgeLine(result.badges);
        } else {
            result.badges.clear();
            result.badgeLine.clear();
        }

        if (!options.snapshot.empty()) saveScreenSnapshot(renderer, options.snapshot);
        sdl::require(SDL_RenderPresent(renderer), "present level list");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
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
        item["wired"] = !kind.empty() && badgeWired(kind);
        // `+N` is the "there are more" marker, not a mechanic: it has no label of its own and nothing
        // to wire, so it is flagged instead of pretending to be a badge.
        if (chipLabel(chip).empty() && !chip.empty()) item["marker"] = true;
        out["badges"].push_back(std::move(item));
    }
    return out;
}

}  // namespace pvz
