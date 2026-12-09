// T116 (P0): the loop that ties the screens together. See `game_loop.hpp` for why it exists.

#include "game_loop.hpp"

#include "battle_setup.hpp"
#include "bloom_circuit.hpp"
#include "engine/replay.hpp"
#include "engine/tuning.hpp"
#include "flow.hpp"
#include "rewards.hpp"
#include "standalone_arcade.hpp"
#include "worldmap.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <system_error>
#include <vector>

#ifdef PVZ_ENABLE_DESKTOP
#include "art_index.hpp"
#include "battle_view.hpp"
#include "bloom_circuit_view.hpp"
#include "level_select_view.hpp"
#include "menu_view.hpp"
#include "sdl_support.hpp"
#include "standalone_arcade_view.hpp"
#include "worldmap_view.hpp"
#endif

namespace pvz {
namespace {

std::int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::uint64_t ticksOf(double seconds) {
    return static_cast<std::uint64_t>(seconds / engine::World::stepSeconds + 0.5);
}

/// `content/stars.json` and `content/levels/` are what every content tree ships, and `catalog.json`
/// is not a file this repository has (the catalog is a set of registries). `--game` therefore
/// recognises a content directory by the two things it cannot work without.
bool looksLikeContent(const std::filesystem::path& directory) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(directory / "stars.json", error)) return false;
    return std::filesystem::is_directory(directory / "levels", error);
}

/// The `--game` receipt: one line the gate and a human can both read.
void emit(const Json& line) { std::cout << line.dump() << '\n'; }

}  // namespace

std::filesystem::path locateContentRoot(const std::filesystem::path& explicitRoot,
                                        const std::filesystem::path& executableHint) {
    std::vector<std::filesystem::path> candidates;
    if (!explicitRoot.empty()) {
        candidates.push_back(explicitRoot);
    } else {
        // A double click starts the process in the executable's own directory, and an install keeps
        // `content/` right there. A shell run usually starts in the repository root. Both are walked
        // upwards, so either layout is found without a flag.
        if (!executableHint.empty()) candidates.push_back(executableHint.parent_path());
        std::error_code error;
        const std::filesystem::path cwd = std::filesystem::current_path(error);
        if (!error) candidates.push_back(cwd);
    }
    std::vector<std::filesystem::path> probes;
    for (const std::filesystem::path& start : candidates) {
        if (start.empty()) continue;
        std::filesystem::path walk = start;
        for (int depth = 0; depth < 5 && !walk.empty(); ++depth) {
            probes.push_back(walk);
            probes.push_back(walk / "content");
            const std::filesystem::path parent = walk.parent_path();
            if (parent == walk) break;
            walk = parent;
        }
    }
    for (const std::filesystem::path& probe : probes) {
        if (looksLikeContent(probe)) return probe;
    }
    throw std::runtime_error(
        "content root: no directory with stars.json and levels/ was found; pass --content <dir>");
}

std::string continueLevelId(const Catalog& catalog, const Progress& progress) {
    // 1. The level the player finished last, when the catalog still ships it. `recordBattle` writes
    //    it on every settled attempt, win or lose, so this is the honest answer to "继续游戏".
    if (!progress.lastLevel.empty() && catalog.levels.find(progress.lastLevel) != catalog.levels.end()) {
        return progress.lastLevel;
    }
    // 2. A save from before that field existed: the furthest cleared level. Level ids are
    //    `<world>_<n>`, so the highest index of any cleared level is the deepest progress.
    std::string best;
    int bestIndex = -1;
    for (const auto& [id, record] : progress.levels) {
        if (!record.cleared) continue;
        const auto level = catalog.levels.find(id);
        if (level == catalog.levels.end()) continue;
        const int index = level->second.index;
        if (index > bestIndex) {
            bestIndex = index;
            best = id;
        }
    }
    return best;
}

Catalog loadCampaignCatalog(const std::filesystem::path& contentRoot) {
    CatalogOptions options;
    const auto parent = contentRoot.parent_path();
    for (const auto& dir : {contentRoot / "generated", parent / "generated", parent / "native/generated"}) {
        const auto pack = dir / "content.pack";
        std::error_code error;
        if (std::filesystem::is_regular_file(pack, error)) {
            options.contentPack = pack;
            break;
        }
    }
    return loadCatalog(contentRoot, options);
}

BattleOutcome autoPlayLevel(const Catalog& catalog, const std::string& levelId, double seconds,
                            std::uint32_t seed, std::string* status, const Progress* progress) {
    const auto found = catalog.levels.find(levelId);
    if (found == catalog.levels.end()) {
        throw std::runtime_error("game loop: the catalog ships no level named " + levelId);
    }
    if (const auto arcade = standaloneArcadeRoute(levelId)) {
        ArcadeRound round(arcade->mode, standaloneLevelSeed(seed, levelId), found->second.index, arcade->modifiers);
        const auto limit = ticksOf(seconds > 0 ? std::min(seconds, 3600.0) : 0.0);
        while (round.status() == ArcadeStatus::playing && round.tick() < limit) {
            if (round.tick() % 10 == 0) {
                if (const auto move = round.assistedMove()) (void)round.choose(*move);
            }
            round.step();
        }
        BattleOutcome outcome;
        outcome.tick = round.tick();
        outcome.won = round.status() == ArcadeStatus::won;
        outcome.mode = ModePerformance{round.snapshot().remaining, 0};
        if (status != nullptr) *status = arcadeStatusName(round.status());
        return outcome;
    }
    if (isBloomCircuitLevel(levelId)) {
        BloomCircuit board(standaloneLevelSeed(seed, levelId), found->second.index, bloomFrostGoal(levelId));
        BattleOutcome outcome;
        const auto limit = seconds > 0.0 ? ticksOf(seconds) : 0;
        const auto turnTicks = ticksOf(1.0);
        while (board.status() == BloomStatus::playing && outcome.tick + turnTicks <= limit) {
            const auto move = board.hint();
            if (!move || !board.play(*move)) break;
            outcome.tick += turnTicks;
        }
        if (board.canFinish()) (void)board.finish();
        outcome.won = board.status() == BloomStatus::won;
        outcome.mode = ModePerformance{board.movesLeft(), board.frostedCells()};
        if (status != nullptr) *status = bloomStatusName(board.status());
        return outcome;
    }
    engine::World world(catalog, found->second, seed,
                        progress == nullptr ? engine::WorldOptions{} : playerBattleOptions(*progress));
    const engine::Snapshot board = world.snapshot();
    // The same opening the interactive demo plays (battle_view.cpp's `autoPlay`): one sunflower and
    // one peashooter in the top row, then a sweep every 30 ticks that banks the sun and refills the
    // two rightmost-looking columns on every row. It is deliberately dumb — a gate needs a
    // deterministic battle, not a good one.
    (void)world.plant("sunflower", 0, 0);
    (void)world.plant("peashooter", 0, 1);
    (void)world.startLastStand();
    const std::uint64_t limit = ticksOf(seconds);
    for (std::uint64_t i = 0; i < limit && !world.finished(); ++i) {
        if (i % 30 == 0) {
            // Collect by id first: `collect` erases from the sun list, so iterating the live vector
            // would skip entries.
            std::vector<engine::EntityId> ids;
            for (const auto& sun : world.suns()) ids.push_back(sun.id);
            for (const engine::EntityId id : ids) (void)world.collect(id);
            for (int row = 0; row < board.rows; ++row) {
                (void)world.plant("sunflower", row, 0);
                (void)world.plant("peashooter", row, 1);
            }
        }
        world.step();
    }
    if (status != nullptr) *status = world.status();
    return outcomeOf(world);
}

int settleAttempt(const std::filesystem::path& progressPath, Progress& progress,
                  const StarTable& starTable, const std::string& levelId,
                  const BattleOutcome& outcome, std::int64_t now) {
    recordBattle(progress, levelId, outcome, starTable);
    if (!progressPath.empty()) saveProgress(progressPath, progress, now);
    const LevelRecord* record = progress.find(levelId);
    return record == nullptr ? 0 : record->stars;
}

namespace {

/// One battle, whatever the mode. `quit` marks an abandoned run: the player closed the window (or a
/// headless caller asked for it) and the save must stay untouched.
GameAttempt playBattle(const Catalog& catalog, Progress& progress, const std::filesystem::path& progressPath,
                       const std::filesystem::path& assetRoot, const StarTable& starTable,
                       const std::string& levelId, const GameLoopOptions& options) {
    GameAttempt attempt;
    attempt.level = levelId;
    const auto arcade = standaloneArcadeRoute(levelId);
    const bool puzzle = !arcade && isBloomCircuitLevel(levelId);
    RewardGain rewards;
    std::set<std::string> gardenBoostsUsed;
#ifndef PVZ_ENABLE_DESKTOP
    // The audit build has no window: the headless battle below never touches the asset tree.
    (void)assetRoot;
#endif
    if (options.verbose) {
        Json line{{"screen", "battle"}, {"level", levelId}, {"started", true}};
        if (arcade) {
            line["mode"] = arcadeModeName(arcade->mode);
            const auto& rules = arcade->modifiers;
            line["arcadeModifiers"] = Json::array();
            if (rules.rail) line["arcadeModifiers"].push_back("rail");
            if (rules.conveyor) line["arcadeModifiers"].push_back("conveyor");
            if (rules.tide) line["arcadeModifiers"].push_back("tide");
            if (rules.protect) line["arcadeModifiers"].push_back("protecttheplant");
            if (rules.deathExplosion) line["arcadeModifiers"].push_back("deathexplosion");
        }
        else if (puzzle) {
            line["mode"] = "bloom_circuit";
            if (const int frost = bloomFrostGoal(levelId); frost > 0) line["frostGoal"] = frost;
        }
        emit(line);
    }
#ifdef PVZ_ENABLE_DESKTOP
    const bool windowed = !options.headless && options.frames <= 0;
    if (arcade && windowed && options.autoPlaySeconds <= 0 && !options.abandonBattle) {
        const auto& level = catalog.levels.at(levelId);
        const auto root = assetRoot.empty() ? locateAssetRoot(level.file.parent_path().parent_path()) : assetRoot;
        const auto result = runStandaloneArcadeView(root, arcade->mode, standaloneLevelSeed(options.seed, levelId),
                                                   level.index, {},
                                                   arcade->modifiers, level.world,
                                                   level.file.parent_path().parent_path());
        attempt.status = arcadeStatusName(result.status);
        attempt.outcome.won = result.status == ArcadeStatus::won;
        attempt.outcome.tick = result.ticks;
        attempt.outcome.mode = ModePerformance{result.remaining, 0};
        attempt.quit = result.quit;
    } else if (puzzle && windowed && options.autoPlaySeconds <= 0 && !options.abandonBattle) {
        const auto& level = catalog.levels.at(levelId);
        auto root = assetRoot;
        if (root.empty()) root = locateAssetRoot(level.file.parent_path().parent_path());
        const auto result = runBloomCircuitView(root, standaloneLevelSeed(options.seed, levelId), level.index, {},
                                               bloomFrostGoal(levelId),
                                               level.file.parent_path().parent_path(), level.world);
        attempt.status = bloomStatusName(result.status);
        attempt.outcome.won = result.status == BloomStatus::won;
        attempt.outcome.tick = result.ticks;
        attempt.outcome.mode = ModePerformance{result.movesLeft, result.frostedCells};
        attempt.quit = result.quit;
    } else if (!arcade && !puzzle && windowed) {
        BattleRunOptions run;
        run.assetRoot = assetRoot;
        run.seed = options.seed;
        run.headless = false;
        run.autoPlaySeconds = options.autoPlaySeconds;
        run.preferences = progress.battle;
        run.world = playerBattleOptions(progress, options.autoPlaySeconds <= 0);
        run.equippedCostumes = progress.equippedCostumes;
        run.chooseDeck = options.autoPlaySeconds <= 0;
        if (options.autoPlaySeconds <= 0) {
            SettlementOptions settlement;
            settlement.keysUnlocked = keysUnlocked(progress);
            run.settlement = settlement;
            run.items = progress.battleItems;
            run.consumeItem = [&](const std::string& id) {
                Progress updated = progress;
                const auto item = updated.battleItems.find(id);
                if (item == updated.battleItems.end() || item->second <= 0) return false;
                if (--item->second == 0) updated.battleItems.erase(item);
                try {
                    if (!progressPath.empty()) saveProgress(progressPath, updated, nowSeconds());
                } catch (const std::exception&) {
                    return false;
                }
                progress = std::move(updated);
                return true;
            };
        }
        run.ownedPlants = progress.unlockedPlants;
        run.ownedPlants.insert(run.ownedPlants.end(), progress.seeds.begin(), progress.seeds.end());
        BattleRunResult result = runBattleLevel(catalog, levelId, run);
        rewards = std::move(result.rewards);
        gardenBoostsUsed = std::move(result.gardenBoostsUsed);
        attempt.status = result.status;
        attempt.outcome = result.attempt;
        attempt.quit = result.quit;
    } else
#endif
    {
        const double seconds = options.seconds > 0.0
                                   ? options.seconds
                                   : (options.autoPlaySeconds > 0.0 ? options.autoPlaySeconds : 0.0);
        if (options.abandonBattle) {
            attempt.status = "playing";
            attempt.quit = true;
        } else if (seconds <= 0.0) {
            // No clock and no window: there is nothing to step. Reported as `playing` so it is not
            // mistaken for a finished battle, and nothing is written.
            attempt.status = "playing";
        } else {
            std::string status;
            attempt.outcome = autoPlayLevel(catalog, levelId, seconds, options.seed, &status, &progress);
            attempt.status = status;
        }
    }
    if (!attempt.quit && (attempt.status == "won" || attempt.status == "lost")) {
        Progress updated = progress;
        const auto& world = catalog.levels.at(levelId).world;
        const bool manualPlay = options.autoPlaySeconds <= 0 && !options.headless && options.frames <= 0;
        const auto date = manualPlay ? localToday() : std::string{};
        if (!rewards.empty()) (void)applyRewards(updated, rewards, date);
        for (const auto& plant : gardenBoostsUsed) {
            const auto boost = updated.gardenBoosts.find(plant);
            if (boost != updated.gardenBoosts.end() && --boost->second <= 0)
                updated.gardenBoosts.erase(boost);
        }
        if (attempt.outcome.won && !date.empty() && catalog.worlds.contains(world)) {
            auto& wins = updated.daily[date].adventureWins;
            wins = std::min(5, wins + 1);
        }
        attempt.stars = settleAttempt(progressPath, updated, starTable, levelId, attempt.outcome,
                                      nowSeconds());
        progress = std::move(updated);
        attempt.saved = true;
        // A won battle is the only way out of a battle screen, so the next "continue" is this level
        // plus one. That is the flow's own rule (`pickNextLevel`), reused rather than re-derived.
        const FlowPick pick = pickNextLevel(catalog, progress, progress.lastLevel);
        if (options.verbose) {
            Json line{{"screen", "battle"},
                      {"level", levelId},
                      {"status", attempt.status},
                      {"stars", attempt.stars},
                      {"saved", attempt.saved},
                      {"next", pick.level}};
            if (attempt.outcome.mode) {
                line["modePerformance"] = {{"remaining", attempt.outcome.mode->remaining},
                                           {"frostedCells", attempt.outcome.mode->frostedCells}};
            }
            emit(line);
        }
    } else if (options.verbose) {
        emit(Json{{"screen", "battle"},
                  {"level", levelId},
                  {"status", attempt.status},
                  {"quit", attempt.quit},
                  {"saved", false}});
    }
    return attempt;
}

/// The headless walk: menu -> (world map -> level list) -> battle, no window, at most `frames`
/// screens. The screens it records are the evidence the gate diffs; the battle it plays is the
/// engine-only auto-play above, so this path exists in an audit build too.
void walkScreens(const Catalog& catalog, Progress& progress, const std::filesystem::path& progressPath,
                 const std::filesystem::path& assetRoot, const StarTable& starTable,
                 const GameLoopOptions& options, GameLoopResult& result) {
    const int budget = options.frames > 0 ? options.frames : kGameLoopDefaultScreens;
    if (budget < 1) return;

    std::string level = options.level.empty() ? continueLevelId(catalog, progress) : options.level;
    std::string choice = level.empty() ? "worldmap" : "continue";

#ifdef PVZ_ENABLE_DESKTOP
    {
        // Render the real menu, not a stand-in: the frame capture the gate diffs is this screen, and
        // its own default selection decides where the walk goes. `frames = 1` renders one frame with
        // the software renderer and returns without polling for input.
        MenuOptions menu;
        menu.assetRoot = assetRoot;
        menu.progressFile = progressPath;
        menu.snapshot = options.snapshot;
        menu.frames = 1;
        bool drawn = false;
        try {
            const MenuResult menuResult = runMainMenu(catalog, progress, menu);
            choice = menuChoiceName(menuResult.choice);
            if (level.empty() && menuResult.choice == MenuChoice::continueGame) {
                level = continueLevelId(catalog, progress);
            }
            drawn = true;
        } catch (const std::exception& error) {
            // A window build without the fonts still has to be able to walk the chain: the receipt
            // keeps going and says the menu could not be drawn.
            if (options.verbose) {
                emit(Json{{"screen", "menu"}, {"drawn", false}, {"reason", error.what()}});
            }
        }
        result.screens.push_back("menu");
        if (options.verbose && drawn) {
            Json line{{"screen", "menu"}, {"choice", choice}, {"cleared", progress.clearedLevels()},
                      {"continued", !continueLevelId(catalog, progress).empty()}};
            if (!level.empty()) line["level"] = level;
            emit(line);
        }
    }
#else
    result.screens.push_back("menu");
    if (options.verbose) {
        Json line{{"screen", "menu"}, {"choice", choice}, {"headless", true}};
        if (!level.empty()) line["level"] = level;
        if (!options.snapshot.empty()) {
            // This build has no SDL, so there is no frame to write. Saying so beats writing nothing and
            // letting a gate believe it compared a screenshot.
            line["drawn"] = false;
            line["reason"] = "this build has no renderer; use the desktop build for --snapshot";
        }
        emit(line);
    }
#endif
    if (budget < 2) return;

    if (level.empty()) {
        // World map: the starter world is the one the client opens on, and the level list is that
        // world's own order. Both come from `flow.hpp`, so "where does a new save start" has one
        // answer in the whole program.
        const std::string world = starterWorld(catalog);
        if (world.empty()) return;
        result.screens.push_back("worldmap");
        if (options.verbose) {
            emit(Json{{"screen", "worldmap"}, {"world", world}, {"screens", budget}});
        }
        if (budget < 3) return;
        const std::vector<std::string> levels = levelsOfWorld(catalog, world);
        std::string chosen;
        for (const std::string& candidate : levels) {
            const LevelRecord* record = progress.find(candidate);
            if (record == nullptr || !record->cleared) {
                chosen = candidate;
                break;
            }
        }
        if (chosen.empty() && !levels.empty()) chosen = levels.front();
        result.screens.push_back("levelselect");
        if (options.verbose) {
            emit(Json{{"screen", "levelselect"}, {"world", world}, {"levels",
                      static_cast<int>(levels.size())}, {"selected", chosen}});
        }
        if (chosen.empty()) return;
        level = chosen;
        if (budget < 4) return;
    }

    result.screens.push_back("battle");
    const GameAttempt battle = playBattle(catalog, progress, progressPath, assetRoot, starTable, level,
                                          options);
    // A battle the player walked out of is also the walk's end: the window would be gone, so the
    // receipt has to say `quit` rather than pretend the next screen came up.
    if (battle.quit) result.quit = true;
    result.attempts.push_back(battle);
}

#ifdef PVZ_ENABLE_DESKTOP
/// The window loop. Esc walks back one screen at a time; the process only ends when the menu says
/// 退出 (or the window is closed, which `runMainMenu` reports as `quit`).
void windowLoop(const Catalog& catalog, Progress& progress, const std::filesystem::path& contentRoot,
                const std::filesystem::path& progressPath, const std::filesystem::path& assetRoot,
                const StarTable& starTable, const GameLoopOptions& options, GameLoopResult& result) {
    const std::filesystem::path gates = std::filesystem::is_regular_file(contentRoot.parent_path() /
                                                                       "generated/world_gates.json")
                                           ? contentRoot.parent_path() / "generated/world_gates.json"
                                           : contentRoot.parent_path() / "native/generated/world_gates.json";
    const map::WorldMap map = map::WorldMap::load(contentRoot, gates);
    bool running = true;
    while (running) {
        MenuOptions menu;
        menu.assetRoot = assetRoot;
        menu.contentRoot = contentRoot;
        menu.progressFile = progressPath;
        menu.frames = 0;
        const MenuResult picked = runMainMenu(catalog, progress, menu);
        result.screens.push_back("menu");
        std::string level;
        switch (picked.choice) {
            case MenuChoice::quit:
                result.quit = true;
                running = false;
                continue;
            case MenuChoice::continueGame:
                level = continueLevelId(catalog, progress);
                if (level.empty()) continue;  // nothing to continue: back to the menu
                break;
            case MenuChoice::worldMap: {
                WorldMapScreenOptions screen;
                screen.assetRoot = assetRoot;
                screen.progressFile = progressPath;
                while (true) {
                    const WorldMapScreenResult world = runWorldMapScreen(catalog, map, screen);
                    result.screens.push_back("worldmap");
                    if (world.enteredWorld.empty()) break;
                    LevelSelectOptions list;
                    list.assetRoot = assetRoot;
                    list.worldId = world.enteredWorld;
                    list.progressFile = progressPath;
                    const LevelSelectResult chosen = runLevelSelect(catalog, progress, list);
                    result.screens.push_back("levelselect");
                    if (chosen.backToMap) {
                        screen.initialWorld = world.enteredWorld;
                        continue;
                    }
                    level = chosen.selectedLevel;
                    break;
                }
                break;
            }
            default:
                // Almanac, garden, achievements, daily, settings, shop, news: each is a screen of its
                // own that returns here when it closes, which is exactly what `--menu` does.
                (void)openMetaScreen(picked.choice, contentRoot, assetRoot, progressPath, progress);
                continue;
        }
        if (level.empty()) continue;
        result.attempts.push_back(
            playBattle(catalog, progress, progressPath, assetRoot, starTable, level, options));
    }
}
#endif

}  // namespace

GameLoopResult playGame(const std::filesystem::path& contentRoot,
                        const std::filesystem::path& progressPath,
                        const std::filesystem::path& assetRoot, const GameLoopOptions& options) {
    GameLoopResult result;
    const Catalog catalog = loadCampaignCatalog(contentRoot);
    result.usesRulesPack = static_cast<bool>(catalog.rules);
    if (!options.level.empty() && !catalog.levels.contains(options.level)) {
        throw std::runtime_error("game loop: the catalog ships no level named " + options.level);
    }
    const StarTable starTable = loadStarTable(contentRoot / "stars.json");
    Progress progress;
    if (!progressPath.empty()) {
        // Three ways a save can be unusable, told apart because the receipt is what the player sees:
        // a zero-byte file (an interrupted write), a file that is not JSON (a half-written one), and a
        // file from a newer client (a schema this build would drop fields from). None of them may
        // stop the client; all of them have to say why they were ignored.
        std::error_code sizeError;
        const std::uintmax_t bytes = std::filesystem::file_size(progressPath, sizeError);
        if (!sizeError && bytes == 0) {
            result.progressUnreadable = true;
            result.progressNote = "the save file is empty (0 bytes)";
        } else {
            try {
                progress = loadProgress(progressPath);
            } catch (const std::exception& error) {
                progress = Progress{};
                result.progressUnreadable = true;
                result.progressNote = error.what();
            }
            if (!result.progressUnreadable && progress.version > kProgressSchemaVersion) {
                result.progressUnreadable = true;
                result.progressNote = "the save was written by a newer client (version " +
                                      std::to_string(progress.version) + " > " +
                                      std::to_string(kProgressSchemaVersion) + ")";
                progress = Progress{};
            }
        }
    }
    result.launched = true;
    if (options.verbose) {
        // `levels` is what this content ships (the number a player sees in the level list), `cleared`
        // is how much of it the save has finished. Reporting the cleared count under `levels` made the
        // receipt read as "zero levels" on a fresh save, which is not what it meant.
        Json line{{"screen", "game"},        {"launched", true},
                  {"levels", catalog.levels.size()}, {"cleared", progress.clearedLevels()},
                  {"lastLevel", progress.lastLevel}, {"headless", options.headless || options.frames > 0},
                  {"rules", result.usesRulesPack ? "pack" : "json"}};
        if (result.progressUnreadable) {
            line["progress"] = "unreadable";
            line["progressNote"] = result.progressNote;
        }
        emit(line);
    }
#ifdef PVZ_ENABLE_DESKTOP
    if (!options.headless && options.frames <= 0) {
        sdl::ScreenSession window;
        if (!options.level.empty()) {
            result.screens.push_back("battle");
            result.attempts.push_back(
                playBattle(catalog, progress, progressPath, assetRoot, starTable, options.level, options));
        }
        windowLoop(catalog, progress, contentRoot, progressPath, assetRoot, starTable, options, result);
    } else {
        walkScreens(catalog, progress, progressPath, assetRoot, starTable, options, result);
    }
#else
    walkScreens(catalog, progress, progressPath, assetRoot, starTable, options, result);
#endif
    result.levels = static_cast<int>(catalog.levels.size());
    result.lastLevel = progress.lastLevel;
    result.cleared = progress.clearedLevels();
    result.stars = progress.totalStars();
    if (options.verbose) {
        Json line{{"screen", "game"}, {"exit", result.quit ? "quit" : "menu"},
                  {"levels", catalog.levels.size()}, {"cleared", result.cleared},
                  {"lastLevel", result.lastLevel}, {"stars", result.stars}};
        line["screens"] = result.screens;
        emit(line);
    }
    return result;
}

int runGame(const std::filesystem::path& contentRoot, const std::filesystem::path& progressPath,
            const std::filesystem::path& assetRoot, const GameLoopOptions& options) {
    (void)playGame(contentRoot, progressPath, assetRoot, options);
    return 0;
}

}  // namespace pvz
