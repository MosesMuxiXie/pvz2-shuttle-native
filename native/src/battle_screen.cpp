#include "battle_screen.hpp"
#include "app_paths.hpp"

#include "battle.hpp"
#include "catalog.hpp"
#include "save.hpp"
#include "video.hpp"

#include <stdexcept>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <iostream>
#include <memory>

namespace shuttle {
namespace {

using Phase = Battle::Phase;
constexpr float boardX = 73, boardY = 85, cellW = 58, cellH = 44;
constexpr SDL_FRect startButton{218, 225, 204, 32};
constexpr SDL_FRect shovelButton{525, 315, 85, 25};
constexpr SDL_FRect foodButton{430, 315, 87, 25};
constexpr SDL_FRect replayButton{249, 202, 142, 28};
constexpr SDL_Color paper{247, 239, 198, 255};
constexpr SDL_Color ink{27, 44, 33, 255};

void color(SDL_Renderer* renderer, SDL_Color value) {
    SDL_SetRenderDrawColor(renderer, value.r, value.g, value.b, value.a);
}

void fill(SDL_Renderer* renderer, SDL_FRect rectangle, SDL_Color value) {
    color(renderer, value);
    SDL_RenderFillRect(renderer, &rectangle);
}

void label(SDL_Renderer* renderer, float x, float y, const std::string& text, SDL_Color value = paper) {
    color(renderer, value);
    SDL_RenderDebugText(renderer, x, y, text.c_str());
}

struct PlantStyle {
    SDL_Color body;
    const char* tag;
};

// Every PlantKind needs its own entry: the deck may hold any of them, and a
// missing entry used to read past the end of a four-colour table (F01).
PlantStyle plantStyle(Battle::PlantKind kind) {
    switch (kind) {
        case Battle::PlantKind::producer: return {{236, 194, 44, 255}, "SUN"};
        case Battle::PlantKind::shooter: return {{119, 214, 75, 255}, "PEA"};
        case Battle::PlantKind::blocker: return {{169, 100, 52, 255}, "NUT"};
        case Battle::PlantKind::mine: return {{226, 144, 68, 255}, "MINE"};
        case Battle::PlantKind::lobber: return {{214, 126, 59, 255}, "LOB"};
        case Battle::PlantKind::spike: return {{122, 170, 86, 255}, "SPK"};
        case Battle::PlantKind::boomerang: return {{203, 170, 72, 255}, "BOOM"};
        case Battle::PlantKind::instant: return {{214, 74, 60, 255}, "BOMB"};
        case Battle::PlantKind::chomper: return {{146, 86, 168, 255}, "CHOMP"};
        case Battle::PlantKind::fumer: return {{128, 168, 148, 255}, "FUME"};
        case Battle::PlantKind::support: return {{232, 150, 88, 255}, "SUP"};
    }
    return {{210, 210, 210, 255}, "?"};
}

// Decks can hold more than four seeds (the corpus goes up to eight), so the
// card strip has to stay inside the 640x360 viewport for every size.
SDL_FRect cardRect(int index, Phase phase, int count) {
    if (count <= 4) {
        return {17.0f + index * 154.0f, phase == Phase::choosing ? 146.0f : 13.0f, 143, 40};
    }
    if (phase == Phase::choosing) {
        const int columns = (count + 1) / 2;
        const float gap = 6.0f;
        const float width = std::min(143.0f, (606.0f - gap * static_cast<float>(columns - 1)) / columns);
        return {17.0f + static_cast<float>(index % columns) * (width + gap),
                118.0f + static_cast<float>(index / columns) * 46.0f, width, 40};
    }
    const int columns = (count + 1) / 2;
    const float gap = 4.0f;
    const float width = std::min(143.0f, (606.0f - gap * static_cast<float>(columns - 1)) / columns);
    return {17.0f + static_cast<float>(index % columns) * (width + gap),
            13.0f + static_cast<float>(index / columns) * 24.0f, width, 22};
}

// The mouse path every card click takes, shared by the event loop and the
// headless smoke so the smoke cannot pass on a path players never use.
bool pickCard(Battle& battle, int& held, bool& shovel, bool& foodMode, bool paused, float x, float y) {
    const SDL_FPoint click{x, y};
    bool picked = false;
    for (int i = 0; i < static_cast<int>(battle.cards().size()); ++i) {
        const auto card = cardRect(i, battle.phase(), static_cast<int>(battle.cards().size()));
        if (!SDL_PointInRectFloat(&click, &card)) {
            continue;
        }
        if (battle.phase() == Phase::choosing) {
            battle.toggleCard(i);
            picked = true;
        } else if (battle.phase() == Phase::playing && !paused && battle.canSelectCard(i)) {
            held = i;
            shovel = foodMode = false;
            picked = true;
        }
    }
    return picked;
}

SDL_FRect square(int row, int col) {
    return {boardX + col * cellW, boardY + row * cellH, cellW, cellH};
}

SDL_FRect sunMarker(int row, int col) {
    const auto tile = square(row, col);
    return {tile.x + 32, tile.y + 3, 22, 16};
}

SDL_FRect foodMarker(int row, int col) {
    const auto tile = square(row, col);
    return {tile.x + 3, tile.y + 3, 23, 16};
}

void drawCards(SDL_Renderer* renderer, const Battle& battle, int held) {
    for (int i = 0; i < static_cast<int>(battle.cards().size()); ++i) {
        const auto& card = battle.cards()[i];
        const auto rect = cardRect(i, battle.phase(), static_cast<int>(battle.cards().size()));
        fill(renderer, rect, i == held ? SDL_Color{243, 193, 69, 255} :
            card.selected ? SDL_Color{190, 213, 147, 255} : SDL_Color{143, 156, 135, 255});
        const auto fit = [&](std::string text) {
            const auto room = static_cast<std::size_t>(std::max(3.0f, (rect.w - 12) / 8));
            if (text.size() > room) {
                text.resize(room);
            }
            return text;
        };
        const float nameY = rect.h < 30 ? 3.0f : 8.0f;
        const float detailY = rect.h < 30 ? 12.0f : 23.0f;
        label(renderer, rect.x + 7, rect.y + nameY, fit(std::to_string(i + 1) + " " + card.name), ink);
        auto details = std::to_string(card.cost) + " sun";
        if (battle.phase() == Phase::choosing) {
            details += card.selected ? " / selected" : " / select";
        } else if (card.availableAt > battle.tick() && rect.w >= 100) {
            details += " / " + std::to_string((card.availableAt - battle.tick() + 59) / 60) + "s";
        }
        label(renderer, rect.x + 7, rect.y + detailY, fit(details), ink);
    }
}

void drawBoard(SDL_Renderer* renderer, const Battle& battle) {
    for (int row = 0; row < Battle::rows; ++row) {
        for (int col = 0; col < Battle::columns; ++col) {
            fill(renderer, square(row, col), (row + col) % 2 == 0 ? SDL_Color{77, 130, 53, 255} :
                 SDL_Color{86, 144, 61, 255});
        }
        const auto& mower = battle.mowers()[row];
        if (mower.state != Battle::Mower::spent) {
            fill(renderer, {boardX + static_cast<float>(mower.x) * cellW - 24, square(row, 0).y + 22, 22, 13},
                 {201, 67, 53, 255});
        }
    }
    for (const auto& cart : battle.minecarts()) {
        const float railX = boardX + static_cast<float>(cart.col) * cellW + cellW * 0.5f - 2;
        const float top = square(cart.railStart, 0).y + 4;
        const float bottom = square(cart.railEnd, 0).y + cellH - 4;
        fill(renderer, {railX, top, 4, bottom - top}, {92, 74, 58, 255});
        const float cartX = boardX + static_cast<float>(cart.col) * cellW + cellW * 0.5f - 13;
        const float cartY = boardY + static_cast<float>(cart.y) * cellH + 8;
        fill(renderer, {cartX, cartY, 26, 16}, {124, 78, 41, 255});
        fill(renderer, {cartX + 4, cartY + 16, 7, 5}, {54, 50, 46, 255});
        fill(renderer, {cartX + 15, cartY + 16, 7, 5}, {54, 50, 46, 255});
    }
    for (const auto& vase : battle.vases()) {
        if (vase.broken) {
            continue;
        }
        const auto cell = square(vase.row, vase.col);
        fill(renderer, {cell.x + 12, cell.y + 6, cell.w - 24, cell.h - 12}, {176, 142, 96, 255});
        fill(renderer, {cell.x + 12, cell.y + 6, cell.w - 24, 5}, {208, 176, 126, 255});
    }
    if (battle.hasBoss() && battle.boss().active) {
        const auto& boss = battle.boss();
        const auto tile = square(boss.row, 0);
        const float left = boardX + static_cast<float>(boss.x) * cellW - cellW * 0.5f;
        fill(renderer, {left, tile.y + 4, cellW * 2.2f, cellH - 8}, {104, 76, 132, 255});
        fill(renderer, {left + 6, tile.y + 10, cellW * 2.2f - 12, 10}, {168, 132, 196, 255});
        label(renderer, left + 12, tile.y + 22, "BOSS", {255, 236, 168, 255});
        color(renderer, {255, 236, 168, 255});
        const SDL_FRect frame{left, tile.y + cellH - 7, 120.0f, 5.0f};
        SDL_RenderRect(renderer, &frame);
    }
    for (const auto& plant : battle.plants()) {
        auto tile = square(plant.row, plant.col);
        if (plant.landingAt > battle.tick()) {
            const auto origin = square(plant.flightFromRow, plant.flightFromCol);
            const auto& card = battle.cards()[plant.card];
            const int flight = card.plantfood ? std::max(1, card.plantfood->duplicateFlight) : 60;
            const float progress = 1.0f - static_cast<float>(plant.landingAt - battle.tick()) / flight;
            tile.x = origin.x + (tile.x - origin.x) * progress;
            tile.y = origin.y + (tile.y - origin.y) * progress - 120 * progress * (1 - progress);
        }
        const auto style = plantStyle(battle.cards()[plant.card].kind);
        fill(renderer, {tile.x + 9, tile.y + 10, 40, 25}, style.body);
        if (plant.armor > 0 || plant.foodEndsAt > battle.tick()) {
            color(renderer, plant.armor > 0 ? SDL_Color{209, 232, 255, 255} : SDL_Color{255, 220, 98, 255});
            const SDL_FRect outline{tile.x + 6, tile.y + 7, 46, 31};
            SDL_RenderRect(renderer, &outline);
        }
        label(renderer, tile.x + 13, tile.y + 18, style.tag, ink);
        if (battle.cards()[plant.card].kind == Battle::PlantKind::mine && plant.actionAt <= battle.tick()) {
            label(renderer, tile.x + 17, tile.y + 34, "ARM", {255, 239, 165, 255});
        }
    }
    for (const auto& z : battle.zombies()) {
        const auto x = boardX + static_cast<float>(z.x) * cellW;
        const auto y = square(z.row, 0).y;
        fill(renderer, {x - 10, y + 11, 22, 29}, {103, 113, 150, 255});
        fill(renderer, {x - 8, y + 6, 18, 14}, z.armored ? SDL_Color{213, 131, 53, 255} :
             SDL_Color{165, 182, 127, 255});
        if (z.carriesPlantfood) {
            label(renderer, x - 5, y + 20, "F", {145, 255, 129, 255});
        }
    }
    for (const auto& shot : battle.shots()) {
        fill(renderer, {boardX + static_cast<float>(shot.x) * cellW, square(shot.row, 0).y + 20, 6, 5},
             shot.plantfood ? SDL_Color{255, 211, 76, 255} : SDL_Color{207, 242, 102, 255});
    }
    for (const auto& sun : battle.suns()) {
        const auto marker = sunMarker(sun.row, sun.col);
        fill(renderer, marker, {255, 221, 83, 255});
        label(renderer, marker.x + 3, marker.y + 4, std::to_string(sun.value), ink);
    }
    for (const auto& drop : battle.plantfoodDrops()) {
        const auto marker = foodMarker(drop.row, drop.col);
        fill(renderer, marker, {126, 239, 145, 255});
        label(renderer, marker.x + 3, marker.y + 4, "+1", ink);
    }
}

void render(SDL_Renderer* renderer, const Battle& battle, int held, bool shovel, bool paused, bool saveFailed,
            bool foodMode = false, const std::string& levelLabel = "FRONT YARD / DAY 1") {
    color(renderer, {32, 56, 44, 255});
    requireSdl(SDL_RenderClear(renderer), "clear battle frame");
    drawCards(renderer, battle, held);
    const auto phase = battle.phase();
    if (phase == Phase::choosing) {
        label(renderer, 205, 98, levelLabel);
        label(renderer, 174, 116, "Choose seeds by clicking their cards.");
        fill(renderer, startButton, {185, 206, 125, 255});
        label(renderer, 250, 237, "START BATTLE / ENTER", ink);
    } else {
        label(renderer, 18, 65, "SUN " + std::to_string(battle.sun()) + "    WAVE " +
              std::to_string(battle.wavesStarted()) + "/" + std::to_string(battle.waveCount()) +
              "    FOOD " + std::to_string(battle.plantfood()));
        drawBoard(renderer, battle);
        if (battle.flagWarning() && !paused) {
            fill(renderer, {180, 151, 280, 28}, {128, 46, 38, 255});
            label(renderer, 212, 162, "A HUGE WAVE IS APPROACHING");
        }
        fill(renderer, shovelButton, shovel ? SDL_Color{243, 193, 69, 255} : SDL_Color{190, 213, 147, 255});
        label(renderer, 532, 324, "SHOVEL X", ink);
        fill(renderer, foodButton, foodMode ? SDL_Color{243, 193, 69, 255} : SDL_Color{126, 206, 133, 255});
        label(renderer, 438, 324, "FOOD F", ink);
        label(renderer, 18, 324, "1-4 seeds   Space pause   X shovel");
        if (foodMode) { label(renderer, 18, 346, "Click a plant to use food. Press F to cancel."); }
        if (phase == Phase::won || phase == Phase::lost || paused) {
            fill(renderer, {171, 125, 298, 118}, {25, 46, 39, 255});
            label(renderer, 277, 150, paused ? "PAUSED" : phase == Phase::won ? "YOU WIN" : "YOU LOST");
            if (paused) {
                label(renderer, 226, 175, "Press Space to resume");
            } else {
                label(renderer, 194, 175, saveFailed ? "Save failed. Press S to retry." :
                      "Waves cleared: " + std::to_string(battle.wavesStarted()));
                fill(renderer, replayButton, {185, 206, 125, 255});
                label(renderer, 268, 212, "PLAY AGAIN / R", ink);
            }
        }
    }
    requireSdl(SDL_RenderPresent(renderer), "present battle frame");
}

}

void runPlantRenderSmoke(const std::filesystem::path& content) {
    const auto catalog = loadCatalog(content);
    auto level = catalog.firstBattleLevel();
    // One plant per implemented behaviour, in an order that deliberately does
    // not start with the sunflower.
    level.deck = {"peashooter", "sunflower", "wallnut", "potatomine", "cabbagepult", "spikeweed",
                  "bloomerang", "cherry_bomb", "chomper", "fumeshroom", "torchwood"};
    level.seedBank = static_cast<int>(level.deck.size());
    level.sun = 10000;
    level.waves.clear();
    level.extra.erase("wave_timing");
    Battle battle(catalog, level, 7);
    for (int i = 0; i < static_cast<int>(battle.cards().size()); ++i) {
        battle.toggleCard(i);
    }
    battle.start();
    for (int i = 0; i < static_cast<int>(battle.cards().size()); ++i) {
        if (!battle.plant(i, i / 8, i % 8)) {
            throw std::runtime_error("Could not plant card " + std::to_string(i));
        }
    }
    const VideoSession video;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("plant render smoke", 1280, 720, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    requireSdl(window != nullptr, "create plant smoke window");
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateRenderer(window.get(), "software"), SDL_DestroyRenderer);
    requireSdl(renderer != nullptr, "create plant smoke renderer");
    requireSdl(SDL_SetRenderLogicalPresentation(renderer.get(), 640, 360, SDL_LOGICAL_PRESENTATION_LETTERBOX),
               "set plant smoke viewport");
    render(renderer.get(), battle, -1, false, false, false, false, "PLANT SMOKE");
    // Optional artifact for the manual review; CTest leaves the variable unset.
    if (const char* shot = SDL_getenv("PVZ_SMOKE_PNG"); shot != nullptr && *shot != '\0') {
        SDL_Surface* frame = SDL_RenderReadPixels(renderer.get(), nullptr);
        requireSdl(frame != nullptr, "read plant smoke frame");
        const bool saved = SDL_SaveBMP(frame, shot);
        SDL_DestroySurface(frame);
        requireSdl(saved, "save plant smoke frame");
    }
    std::cout << "plants=" << battle.plants().size() << " cards=" << battle.cards().size() << '\n';
}

void runRewardCardSmoke(const std::filesystem::path& content) {
    const auto require = [](bool ok, const char* what) {
        if (!ok) {
            throw std::runtime_error(what);
        }
    };
    const auto catalog = loadCatalog(content);
    auto level = catalog.firstBattleLevel();
    // A vasebreaker board with a single seed jar and a deck that cannot buy it:
    // the only way to plant is the reward path under test.
    level.vasebreaker = true;
    level.deck = {"sunflower"};
    level.sun = 0;
    level.waves.clear();
    level.extra.erase("wave_timing");
    level.extra["vases"] = nlohmann::json::array({{{"row", 1}, {"col", 2}, {"plant", "bonkchoy"}}});
    Battle battle(catalog, level, 5);
    int held = -1;
    bool shovel = false;
    bool foodMode = false;
    require(!battle.canSelectCard(0), "An unearned card answered selectable");
    require(battle.start(), "Vasebreaker board refused to start");
    require(battle.breakVase(1, 2), "Could not open the seed jar");
    const int slot = static_cast<int>(battle.cards().size()) - 1;
    require(slot >= 0 && battle.cards()[slot].id == "bonkchoy", "The jar did not add its card");
    require(!battle.cards()[slot].selected, "The reward card should start unselected");
    require(battle.canSelectCard(slot), "The earned card refused selection");

    const auto rect = cardRect(slot, battle.phase(), static_cast<int>(battle.cards().size()));
    require(pickCard(battle, held, shovel, foodMode, false, rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f),
            "Clicking the reward card picked nothing");
    require(held == slot, "Clicking the reward card held the wrong slot");

    const auto cell = square(3, 4);
    require(!pickCard(battle, held, shovel, foodMode, false, cell.x - 5, cell.y),
            "A lawn click was treated as a card click");
    require(held == slot, "A lawn click dropped the held card");
    require(battle.plant(held, 3, 4), "The held reward card could not be planted");
    require(battle.cards()[slot].selected == false, "Planting mutated the reward card's selected flag");
    require(battle.sun() == 0, "A free reward planting charged sun");
    require(!battle.canSelectCard(slot), "A spent reward still answered selectable");
    held = -1;
    std::cout << "reward_card=bonkchoy sun=" << battle.sun() << " plants=" << battle.plants().size() << '\n';
}

std::filesystem::path defaultSavePath() {
    const std::unique_ptr<char, decltype(&SDL_free)> folder(SDL_GetPrefPath("PvZ2SHUTTLE", "Native"), SDL_free);
    requireSdl(folder != nullptr, "find native save directory");
    return std::filesystem::u8path(folder.get()) / "save.json";
}

std::filesystem::path bundledContentPath() {
    const auto* folder = SDL_GetBasePath();
    requireSdl(folder != nullptr, "find application resources");
    // The launcher may be started from any directory (a shortcut, a file manager,
    // another shell), so the data is located beside the executable.
    return shuttle::findContentRoot(std::filesystem::u8path(folder));
}

void runFirstBattle(const std::filesystem::path& content, const std::filesystem::path& save, bool smoke,
                    const std::string& levelId) {
    const auto catalog = loadCatalog(content);
    // A start request names one entry and is answered by name: an entry that is
    // missing, untrusted or unplayable is refused instead of being replaced by the
    // curated first battle.
    const auto decision = shuttle::decideStart(catalog, levelId);
    if (!decision.allowed) {
        std::string message = "entry " + levelId + " is " + decision.category;
        for (const auto& reason : decision.reasons) {
            message += " [" + reason + "]";
        }
        throw std::runtime_error(message);
    }
    const auto* levelEntry = catalog.findLevel(levelId);
    if (levelEntry == nullptr) {
        throw std::runtime_error("entry " + levelId + " disappeared after its start decision");
    }
    const auto& level = *levelEntry;
    Battle battle(catalog, level);
    std::string levelLabel = level.world.empty() ? std::string("FRONT YARD") : level.world;
    for (auto& letter : levelLabel) {
        letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    }
    levelLabel += " / DAY " + std::to_string(level.index);
    // Vasebreaker levels keep their mode in the name key, so the day number
    // alone would mislabel them.
    if (const auto key = level.extra.find("name_key");
        level.vasebreaker && key != level.extra.end() && key->is_string()) {
        levelLabel = key->get<std::string>();
        std::erase(levelLabel, '[');
        std::erase(levelLabel, ']');
        std::replace(levelLabel.begin(), levelLabel.end(), '_', ' ');
    }
    // An original sample carries the title its author gave it; the imported
    // "FRONT YARD / DAY 901" label would describe a file that never had a day.
    if (level.original && !level.title.empty()) {
        levelLabel = level.title;
    }
    const VideoSession video;
    const auto flags = smoke ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    const auto title = "PvZ 2 SHUTTLE - " + levelId;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow(title.c_str(), 1280, 720, flags), SDL_DestroyWindow);
    requireSdl(window != nullptr, "create battle window");
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateRenderer(window.get(), smoke ? "software" : nullptr), SDL_DestroyRenderer);
    requireSdl(renderer != nullptr, "create battle renderer");
    requireSdl(SDL_SetRenderLogicalPresentation(renderer.get(), 640, 360, SDL_LOGICAL_PRESENTATION_LETTERBOX),
               "set battle viewport");
    if (smoke) {
        render(renderer.get(), battle, -1, false, false, false, false, levelLabel);
        battle.toggleCard(0);
        battle.start();
        battle.plant(0, 0, 0);
        battle.step();
        render(renderer.get(), battle, 0, false, false, false, false, levelLabel);
        // A packaged launch is verified by starting the real binary without
        // arguments, so the smoke leaves a frame behind when asked for one.
        if (const char* shot = SDL_getenv("PVZ_SMOKE_PNG"); shot != nullptr && *shot != '\0') {
            SDL_Surface* frame = SDL_RenderReadPixels(renderer.get(), nullptr);
            requireSdl(frame != nullptr, "read smoke frame");
            const bool saved = SDL_SaveBMP(frame, shot);
            SDL_DestroySurface(frame);
            requireSdl(saved, "save smoke frame");
        }
        // The packaged launch is also checked for what it opened, not only that it
        // drew: the facts file names the entry the no-argument route reached.
        if (const char* facts = SDL_getenv("PVZ_SMOKE_FACTS"); facts != nullptr && *facts != '\0') {
            std::ofstream out(std::filesystem::u8path(facts), std::ios::binary | std::ios::trunc);
            if (!out.good()) { throw std::runtime_error("open smoke facts"); }
            const nlohmann::json record{{"entry", levelId}, {"title", level.title}, {"level_label", levelLabel}};
            out << record.dump();
            out.flush();
            if (!out.good()) { throw std::runtime_error("write smoke facts"); }
        }
        return;
    }

    const auto savePath = save.empty() ? defaultSavePath() : save;
    int held = -1;
    bool shovel = false, paused = false, saveFailed = false, foodMode = false;
    const auto saveWin = [&] {
        try {
            recordBattleWin(savePath, level.world, level.index);
            saveFailed = false;
        } catch (const std::exception& error) {
            saveFailed = true;
            std::cerr << error.what() << '\n';
        }
    };
    const auto replay = [&] {
        battle = Battle(catalog, level);
        held = -1;
        shovel = paused = saveFailed = foodMode = false;
    };
    const auto select = [&](int card) {
        if (battle.phase() == Phase::choosing) {
            battle.toggleCard(card);
        } else if (battle.phase() == Phase::playing && !paused && battle.canSelectCard(card)) {
            held = card;
            shovel = foodMode = false;
        }
    };
    const auto phaseName = [](Phase phase) {
        switch (phase) {
            case Phase::choosing: return "choosing";
            case Phase::playing: return "playing";
            case Phase::won: return "won";
            case Phase::lost: return "lost";
        }
        return "unknown";
    };
    // A real window leaves no readable state behind unless it is written down. Every
    // edge the manual session relies on -- minimize, restore, pause, click, settlement --
    // appends one line, so the recorded run can be checked against the same state the
    // renderer showed instead of against a screenshot description.
    const auto facts = [&](const char* what, float x = -1, float y = -1) {
        const char* path = SDL_getenv("PVZ_WINDOW_FACTS");
        if (path == nullptr || *path == '\0') {
            return;
        }
        const nlohmann::json row{{"event", what},
                                 {"entry", level.id},
                                 {"tick", battle.tick()},
                                 {"waves", battle.wavesStarted()},
                                 {"sun", battle.sun()},
                                 {"plants", battle.plants().size()},
                                 {"paused", paused},
                                 {"held", held},
                                 {"phase", phaseName(battle.phase())}};
        nlohmann::json fields = row;
        if (x >= 0) { fields["x"] = x; fields["y"] = y; }
        std::ofstream out(path, std::ios::app);
        out << fields.dump() << '\n';
    };

    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    double pending = 0;
    constexpr double step = 1.0 / Battle::ticksPerSecond;
    for (;;) {
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            const auto phase = battle.phase();
            const bool finished = phase == Phase::won || phase == Phase::lost;
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                facts("quit");
                return;
            }
            // A hidden window has no frames to pace against. Sleeping on the wall clock
            // while minimized would run the wave clock where the player cannot see or act,
            // so hide and focus loss pause; only an explicit key resumes.
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_MINIMIZED) {
                if (battle.phase() == Phase::playing) {
                    paused = true;
                }
                pending = 0;
                facts("minimized");
            }
            // Coming back must not replay the hidden interval as a burst of steps.
            if (event.type == SDL_EVENT_WINDOW_RESTORED || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                last = Clock::now();
                pending = 0;
                facts("restored");
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto key = event.key.key;
                if (key == SDLK_ESCAPE) {
                    if (foodMode || shovel || held >= 0) { foodMode = shovel = false; held = -1; }
                    else { facts("quit"); return; }
                }
                if (key >= SDLK_1 && key < SDLK_1 + battle.cards().size()) { select(key - SDLK_1); }
                if (key == SDLK_RETURN && phase == Phase::choosing) { battle.start(); }
                if (key == SDLK_SPACE && phase == Phase::playing) { paused = !paused; facts("space"); }
                if (key == SDLK_X && phase == Phase::playing && !paused) { shovel = !shovel; foodMode = false; held = -1; }
                if (key == SDLK_F && phase == Phase::playing && !paused) {
                    foodMode = !foodMode && battle.plantfood() > 0;
                    shovel = false;
                    held = -1;
                }
                if (key == SDLK_R && finished) { facts("retry"); replay(); }
                if (key == SDLK_S && phase == Phase::won && saveFailed) { saveWin(); }
            }
            if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN || event.button.button != SDL_BUTTON_LEFT ||
                !SDL_ConvertEventToRenderCoordinates(renderer.get(), &event)) {
                continue;
            }
            const SDL_FPoint click{event.button.x, event.button.y};
            facts("click", click.x, click.y);
            if (!pickCard(battle, held, shovel, foodMode, paused, click.x, click.y)) {
                for (int i = 0; i < static_cast<int>(battle.cards().size()); ++i) {
                    const auto card = cardRect(i, phase, static_cast<int>(battle.cards().size()));
                    if (SDL_PointInRectFloat(&click, &card)) { select(i); }
                }
            }
            if (phase == Phase::choosing && SDL_PointInRectFloat(&click, &startButton)) { battle.start(); }
            if (finished && SDL_PointInRectFloat(&click, &replayButton)) { facts("retry"); replay(); }
            if (phase != Phase::playing || paused) { continue; }
            if (SDL_PointInRectFloat(&click, &shovelButton)) { shovel = !shovel; foodMode = false; held = -1; }
            if (SDL_PointInRectFloat(&click, &foodButton)) {
                foodMode = !foodMode && battle.plantfood() > 0;
                shovel = false;
                held = -1;
            }
            const SDL_FRect lawn{boardX, boardY, Battle::columns * cellW, Battle::rows * cellH};
            if (!SDL_PointInRectFloat(&click, &lawn)) { continue; }
            const int row = static_cast<int>((click.y - boardY) / cellH);
            const int col = static_cast<int>((click.x - boardX) / cellW);
            const auto marker = sunMarker(row, col);
            if (SDL_PointInRectFloat(&click, &marker) && battle.collectSun(row, col)) { continue; }
            const auto food = foodMarker(row, col);
            if (SDL_PointInRectFloat(&click, &food) && battle.collectPlantfood(row, col)) { continue; }
            if (foodMode) {
                if (battle.usePlantfood(row, col)) { foodMode = false; }
                continue;
            }
            if (shovel) { if (battle.shovel(row, col)) { shovel = false; } }
            else if (held >= 0 && battle.plant(held, row, col)) { held = -1; }
            else { battle.breakVase(row, col); }
        }

        const auto now = Clock::now();
        if (battle.phase() == Phase::playing && !paused) {
            pending += std::min(0.25, std::chrono::duration<double>(now - last).count());
            while (pending >= step && battle.phase() == Phase::playing) {
                battle.step();
                pending -= step;
                if (battle.phase() == Phase::won) { saveWin(); facts("won"); break; }
                if (battle.phase() == Phase::lost) { facts("lost"); break; }
            }
        } else {
            pending = 0;
        }
        last = now;
        render(renderer.get(), battle, held, shovel, paused, saveFailed, foodMode, levelLabel);
        SDL_Delay(8);
    }
}

}
