#pragma once
#include "../catalog.hpp"
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pvz::engine {

enum class BossSkill {
    none, summon, laneAttack, freezeRow,
    supply, gridDrop, sandbag, resonator, ray, seal, glacier,
    walk, dive, leap, flare, fan, gust, burst, rally, orb, undertow, dinosaur
};

enum class BossPhase { idle, arrival, transition, windup, impact, recovery, interrupted };
std::string_view bossPhaseName(BossPhase phase);
inline constexpr std::string_view kArtilleryBoss = "zombossmech_modern1";
inline constexpr std::string_view kRiftBoss = "zombossmech_egypt_rift";

struct RiftBatteryState {
    bool active = false;
    bool cleared = false;
    int gems = 0, goldCoins = 0, silverCoins = 0, sprouts = 0;
};

struct BossActionTiming {
    int impactTicks = 8;
    int recoveryTicks = 16;
};

struct BossGridDrop {
    std::string type;
    int count = 0;
};

struct BossBoardProfile {
    std::vector<std::pair<int, int>> fixedCells;
    std::vector<BossGridDrop> gridDrops;
    std::vector<int> excludedRows;
    std::string sourceId;
    int countMin = 1, countMax = 1;
    int rowOffset = 0;
    double seconds = 0.0;
    double strength = 0.0;
    double verticalChance = 0.0;
    double targetPlantChance = 0.0;
    double castDamageScale = 1.0;
    bool displacePlants = false;
};

/// One stage action, with declared payload and timing for the supported skill shapes.
struct BossStageAction {
    std::string type; // e.g. ZombossFireActionDefinition
    std::string alias;
    std::string rtid;
    /// The rectangular rocket volley has a dedicated timer and collision path.
    /// Other actions may use the same column fields to place a persistent object.
    bool fire = false;
    int fireMinColumn = 0;
    int fireMaxColumn = -1; // inclusive; -1 means "to the last column"
    int fireRowRange = 1;   // rows covered, centred on the boss row
    double fireSpeed = 0;   // FireRocketSpeed, informational
    double fireHitTime = 0; // FireRocketHitTime, informational
    int fireRocketMin = 1, fireRocketMax = 1;
    double firePlantWeight = 1, fireTileWeight = 1, fireRailWeight = 1, fireEmptyWeight = 1;
    BossSkill skill = BossSkill::none;
    std::vector<std::string> zombieTypes;
    std::vector<double> zombieWeights;
    int summonMin = 1, summonMax = 1;
    int summonPointsMin = 0, summonPointsMax = 0;
    int minColumn = -1, maxColumn = -1;
    int minRow = -1, maxRow = -1;
    int columnOffset = 0;
    double castSeconds = 0.0, intervalSeconds = 0.0, fallSeconds = 0.0;
    double interruptDamage = 0.0;
    double selectionWeight = 1.0;
    int repeatMin = 0, repeatMax = 0;
    BossBoardProfile board;
    Json fields;            // untouched sheet fields
    bool wired() const { return fire || skill != BossSkill::none; }
    BossActionTiming playbackTiming() const;
};

struct BossStage {
    int index = 0;
    double hitPoints = 0;
    double idleMinSeconds = 0;
    double idleMaxSeconds = 0;
    double stunSeconds = 0;
    double animRate = 1;
    std::vector<BossStageAction> actions;
    std::size_t fireActions() const;
    std::size_t unwiredActions() const;
};

struct BossSpawnPoint {
    int gridX = 0;
    int gridY = 0;
    int reservedColumns = 0;
    int deathRow = 0;
    int deathColumn = 0;
};

struct BossPlacement {
    std::string package;
    BossSpawnPoint spawn;
};

/// One boss definition. The imported table holds 50 definitions, 49 with stages.
/// The Rift module's authored schedule is attached at encounter selection.
struct BossDefinition {
    std::string id;
    std::string className;
    std::string propsName;
    std::string popAnim;
    std::string animRig;
    std::string world; // primary world as the sheet names it
    std::vector<std::string> worlds;
    int stageCount = 0;
    std::vector<BossStage> stages;
    BossSpawnPoint spawn;
    std::vector<BossPlacement> placements;
    bool usable() const { return !stages.empty(); }
    double totalHitPoints() const;
    /// True when the sheet says this boss belongs to `name` - either as its primary
    /// world or through any `placements[].world`.
    bool claimsWorld(const std::string& name) const;
};

class BossTable {
  public:
    static constexpr const char* kFileName = "bosses_from_pack.json";

    /// Parse a generated table. Every failure throws `boss table: <path>: <reason>`: a
    /// half-loaded table would silently turn a boss level into an ordinary one.
    static BossTable load(const std::filesystem::path& file);
    /// The process-wide table from `generatedDir()`, parsed once.
    static const BossTable& shared();

    bool empty() const { return bosses_.empty(); }
    std::size_t size() const { return bosses_.size(); }
    std::size_t usable() const;
    std::size_t stageTotal() const;
    std::size_t fireActionTotal() const;

    const BossDefinition* find(const std::string& id) const;
    /// Deterministic pick for a world: the boss that claims it, preferring the one whose
    /// primary `world` matches, then the fewest stages, then the lexicographic id. Used
    /// when a package-specific placement is unavailable.
    const BossDefinition* forWorld(const std::string& world) const;
    std::size_t candidatesForWorld(const std::string& world) const;
    const std::vector<BossDefinition>& bosses() const { return bosses_; }

  private:
    std::vector<BossDefinition> bosses_;
};

/// What a level's `extra` marker resolved to.
struct BossSelection {
    enum class Kind {
        none,       // no marker, or the marker named something the data cannot back
        mechanic,   // `boss_zombie: "zomboss"` resolved to a staged boss
        gargantuar, // `boss_zombie: "gargantuar"` - a zombie type, not a staged mechanic
    };
    Kind kind = Kind::none;
    const BossDefinition* boss = nullptr;
    const BossSpawnPoint* placement = nullptr;
    std::string zombieType; // set for `gargantuar`
    std::string marker;     // raw value of the level's boss marker, "" when absent
    std::size_t candidates = 0;
    bool spawned() const { return kind != Kind::none; }
};

/// Resolve a level's boss.
///
/// Rule, in order:
///  1. `level.extra["boss_zombie"]` (or `extra["boss"]` when that is a string) names the
///     marker. No marker -> `Kind::none` and the world says nothing about bosses.
///  2. A named boss uses its staged table, and an ordinary zombie marker keeps the boss flag.
///  3. A generic `zomboss` marker uses the exact level package placement, falling back to the
///     world's representative when historical or hand-authored levels have no placement.
BossSelection selectBoss(const Catalog& catalog, const LevelDefinition& level, const BossTable& table);
std::string_view bossSelectionKindName(BossSelection::Kind kind);

} // namespace pvz::engine
