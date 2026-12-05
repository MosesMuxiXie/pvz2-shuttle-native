#pragma once

// T116 (P0): the loop the client has never had.
//
// Every screen in this repository is its own `run*Screen()` function behind its own CLI flag, and
// `--menu` stops as soon as the player picks "world map" or "continue" — `main.cpp` says so itself
// (`break; // continue / world map / quit leave the menu for good`). A launched binary therefore
// had no path from the menu into a battle, no path from a finished battle back into the menu, and
// no path from a save into "continue". This file is that path:
//
//     menu -> (world map -> level list ->) battle -> settle -> save -> back to the menu
//
// Two modes, one policy:
//  * window mode (the `PVZ_ENABLE_DESKTOP` build, `headless == false`) drives the real views —
//    `runMainMenu`, `runWorldMapScreen`, `runLevelSelect`, `runBattleLevel` — and loops until the
//    player quits. Esc returns one screen at a time; the process only ends at the menu's 退出.
//  * headless mode (`headless` or `frames > 0`) walks the same screens without a window so the gate
//    can prove the chain in one process. The battle is played by `autoPlayLevel`, which is
//    engine-only on purpose: an audit build has no SDL, and a test that cannot run in the audit
//    build is a test nobody runs.
//
// Settlement lives here too, because "won is recorded, lost is recorded, quit is not" is a rule
// about this loop and nowhere else: `recordBattle` + `saveProgress` are called exactly once per
// finished attempt, and closing the window mid-battle writes nothing.

#include "catalog.hpp"
#include "progress.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pvz {

/// How many screens the loop may visit before it has to stop. `--frames` reuses this in headless
/// mode: a gate that asks for 4 screens gets at most menu, map, list and battle.
inline constexpr int kGameLoopDefaultScreens = 4;

/// One settled attempt, as the loop saw it.
struct GameAttempt {
    std::string level;
    /// `won`, `lost`, or `playing` when the clock ran out before the level ended.
    std::string status;
    BattleOutcome outcome;
    /// Stars the save holds for this level after the attempt (0 for a loss).
    int stars = 0;
    /// True when the run was abandoned (window closed / Esc out of the battle). Such an attempt
    /// is not folded into the save and writes no progress file.
    bool quit = false;
    /// True when this attempt was written to the save.
    bool saved = false;
};

struct GameLoopOptions {
    /// Holds `ui/font_zh.ttc`; empty lets the desktop views use `locateAssetRoot`.
    std::filesystem::path assetRoot;
    /// Optional frame capture for the first screen, handed to the views like `--menu --snapshot`.
    std::filesystem::path snapshot;
    /// >0 walks this many screens headless and returns; 0 opens the window (desktop build only).
    int frames = 0;
    /// Force the headless walk even in a window build (`--game --headless`).
    bool headless = false;
    /// Open this battle directly. Empty starts the normal menu or headless save-based flow.
    std::string level;
    /// >0 settles a battle without a window; 0 in window mode plays it by hand.
    double autoPlaySeconds = 0.0;
    /// Simulated seconds cap for the headless battle (0 = `autoPlaySeconds`, else 600).
    double seconds = 0.0;
    std::uint32_t seed = 1;
    /// Headless stand-in for closing the window mid-battle: the battle is abandoned instead of
    /// played, which must leave the save byte-identical. The real window build gets the same flag
    /// from `BattleRunResult::quit`.
    bool abandonBattle = false;
    /// Emit one JSON line per screen (`screen:"game"` is the launch/exit pair).
    bool verbose = true;
};

struct GameLoopResult {
    bool launched = true;
    bool usesRulesPack = false;
    /// The screens visited, in order: `menu`, `worldmap`, `levelselect`, `battle`.
    std::vector<std::string> screens;
    std::vector<GameAttempt> attempts;
    /// The save's continue pointer after the run (`progress.lastLevel`).
    std::string lastLevel;
    /// Levels this content ships (what the level list shows), not how many are cleared.
    int levels = 0;
    int cleared = 0;
    int stars = 0;
    /// True when the player closed the window / picked 退出.
    bool quit = false;
    /// True when the save could not be read and an empty save was used instead.
    bool progressUnreadable = false;
    std::string progressNote;
};

/// The level "继续游戏" would resume: `progress.lastLevel` when the catalog still ships it, else the
/// highest-index cleared level of the save, else empty (a save with nothing to continue).
std::string continueLevelId(const Catalog& catalog, const Progress& progress);

/// Plays one level without a window and returns the recorded outcome. `status` receives
/// `won`/`lost`/`playing`. Deterministic for a given (level, seconds, seed).
BattleOutcome autoPlayLevel(const Catalog& catalog, const std::string& levelId, double seconds,
                            std::uint32_t seed = 1, std::string* status = nullptr,
                            const Progress* progress = nullptr);

/// Folds one outcome into `progress` and writes the save. A `playing` attempt (the clock ran out)
/// is not a finished battle and writes nothing; `quit` is handled by the caller.
/// Returns the stars the save holds for the level afterwards.
int settleAttempt(const std::filesystem::path& progressPath, Progress& progress,
                  const StarTable& starTable, const std::string& levelId,
                  const BattleOutcome& outcome, std::int64_t now);

/// Resolves the content directory a launched binary should use: `--content`, then the directory of
/// the running executable (a double click starts there), then the working directory and its parents,
/// taking the first tree that ships `stars.json` next to a `levels` directory. Throws when nothing
/// matches — a client that cannot find its own content must say so instead of opening an empty menu.
std::filesystem::path locateContentRoot(const std::filesystem::path& explicitRoot = {},
                                        const std::filesystem::path& executableHint = {});

/// Load the campaign's registries and the rules pack present in the installed or checkout layout.
Catalog loadCampaignCatalog(const std::filesystem::path& contentRoot);

/// Runs the loop and returns what it did. Prints the JSON lines when `options.verbose`.
GameLoopResult playGame(const std::filesystem::path& contentRoot,
                        const std::filesystem::path& progressPath,
                        const std::filesystem::path& assetRoot, const GameLoopOptions& options);

/// `playGame` + the two stdout lines the P0 asks for:
/// `{"screen":"game","launched":true,...}` on entry and `{"screen":"game","exit":...}` on exit.
int runGame(const std::filesystem::path& contentRoot, const std::filesystem::path& progressPath,
            const std::filesystem::path& assetRoot, const GameLoopOptions& options);

}  // namespace pvz
