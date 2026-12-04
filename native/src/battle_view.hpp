#pragma once
#include "catalog.hpp"
#include "engine/replay.hpp"
#include "engine/world.hpp"
#include "progress.hpp"
#include "rewards.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <set>

namespace pvz {
// Interactive battle preview over the real kernel (`engine::World`): seed bank, planting,
// shovelling, sun collection and the HUD all drive the same world the simulation uses.
void runBattlePreview(const Catalog& catalog, const std::filesystem::path& assetRoot, bool smokeTest = false,
                      const std::filesystem::path& snapshot = {});

/// What a `--play-script` run actually achieved. `planted`/`collected`/`shoveled` count the
/// inputs the world accepted; `rejected` counts inputs the world refused (deck, sun, cooldown,
/// occupancy), so a script cannot look successful by having its clicks silently dropped.
struct PlayStats {
    std::size_t planted = 0, collected = 0, shoveled = 0, rejected = 0;
};

struct PlayScriptOptions {
    /// Empty means "probe next to the level content and the executable".
    std::filesystem::path assetRoot;
    /// Empty means no frame is captured (the kernel still runs the whole script).
    std::filesystem::path snapshot;
    double seconds = 30.0;
    bool laneVariants = false;
};

/// `engine::summarize()` plus the interaction counters above.
Json playScriptSummary(const engine::World& world, const PlayStats& stats);

/// One interactive (or scripted) battle on a named level.
struct BattleRunOptions {
    std::filesystem::path assetRoot;   ///< empty: probe next to the level content
    std::filesystem::path snapshot;    ///< empty: no frame is written
    std::uint32_t seed = 1;
    /// Headless renders one frame and returns; the window never opens.
    bool headless = false;
    /// > 0 runs the built-in auto-play (a back line of sunflowers and a peashooter per row,
    /// suns collected as they land) until the level finishes or this many seconds elapse.
    /// 0 keeps the battle interactive: it returns when the player settles the result or quits.
    double autoPlaySeconds = 0.0;
    BattlePreferences preferences;
    engine::WorldOptions world;
    std::map<std::string, int> items;
    std::map<std::string, std::string> equippedCostumes;
    std::function<bool(const std::string&)> consumeItem;
    bool chooseDeck = false;
    std::vector<std::string> ownedPlants;
    std::optional<SettlementOptions> settlement;
};

struct BattleRunResult {
    std::string levelId;
    std::string status;          ///< playing / won / lost
    RewardGain rewards;
    pvz::BattleOutcome attempt;  ///< the same value `recordBattle` folds into the save
    std::set<std::string> gardenBoostsUsed;
    bool quit = false;           ///< the window was closed instead of the level finishing
};

/// Plays `levelId` and returns what happened, so the caller owns the save: the battle view
/// never writes progress itself.
BattleRunResult runBattleLevel(const Catalog& catalog, const std::string& levelId,
                               const BattleRunOptions& options);

/// Replays `script` on `levelId` and returns one line of statistics. The snapshot, when
/// requested, is the same view `--play` renders, drawn from the world read-only.
Json runPlayScript(const Catalog& catalog, const std::string& levelId, const engine::Script& script,
                   const PlayScriptOptions& options);
} // namespace pvz
