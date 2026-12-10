#pragma once
#include "armor.hpp"            // ArmorLayerState: per-zombie armor layers in sheet order
#include "projectile_table.hpp" // Trajectory carried by every shot
#include "vase.hpp"             // VaseContent: what a vasebreaker vase holds
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pvz::engine {

using EntityId = std::uint64_t;

struct ZombieConditions {
    double chill = 0;
    double freeze = 0;
    double stun = 0;

    bool any() const { return chill > 0 || freeze > 0 || stun > 0; }
};

/// One runtime slot per `content::Action` of the plant type. `kind` mirrors
/// `content::ActionKind` but is kept as a plain string so the engine does not
/// depend on the rules-pack loader for its entity model.
struct ActionSlot {
    std::string kind;           // projectile | sun | explode | special | plantfood | manual | unknown
    std::string rawType;        // original Type text, kept for coverage reporting
    std::string projectileType; // Rtid name, when the action spawns a shot
    std::string specialName;    // Rtid name, when the action dispatches to the registry
    std::string trigger;        // none | instant | column | row | rect
    double damage = 0;
    double splash = 0;
    ZombieConditions conditions;
    double radius = 0;          // explode radius in columns
    double triggerWidth = 0, triggerHeight = 0;
    int cooldownTicks = 0;
    int remainingTicks = 0;
    int initialTicks = 0;
    int pierce = 0;
    EntityId lastConditionTarget = 0;
    /// The runner re-seeds `remainingTicks` once, on the plant's first tick, because
    /// `InitialMinCooldownTime` is only half the rule: when the sheet leaves it out the
    /// first cycle starts at `CooldownTimeMin` (see `action_runner.cpp`).
    bool seeded = false;
    /// An action Type the engine has no behaviour for is reported once, not every frame.
    bool unknownReported = false;
};

struct PlantEntity {
    EntityId id = 0;
    std::string type;
    std::string family; // shoot | lob | produce | wall | instant | mine | chomp | fume | boomerang | support
    int row = 0, col = 0;
    double hp = 0, maxHp = 0;
    std::uint64_t born = 0;
    bool alive = true;
    std::uint64_t frozenUntil = 0;
    double actionTimer = 0; // JSON-driven families only (plants without a rules-pack action list)
    std::vector<ActionSlot> slots;
    /// S5.7 plant food: ticks left in the buff window (0 == not fed) and whether the sheet's
    /// `plantfood` action still has to play once. Kept on the plant, not in `ActionSlot`,
    /// because the buff applies to every action the plant has, not just the plant-food one.
    int plantFoodTicks = 0;
    std::uint64_t chilledUntil = 0;
    std::uint64_t wetUntil = 0;
    bool plantFoodArmed = false;
    /// S5.13 `protectThePlant`: the level fails the moment this plant dies. Set on the plants a
    /// protect mission places, never on anything the player bought.
    bool protectedPlant = false;
    /// C55: how many plants stand *under* this one on the same cell. 0 is the plant the level laid
    /// first (a lilypad, a flowerpot, a plain peashooter); higher numbers were stacked on top by the
    /// protect sheet, and are the ones a zombie eats first - see `World::plantAt` and
    /// `World::protectStackAt`.
    int stackDepth = 0;
    std::optional<std::uint64_t> damagePulse;
};

/// S5.13 grid items: what a level puts on a cell that is not a plant - a gravestone, a puddle, a
/// tombstone. They block planting and are removed by a shovel or an explosion; zombies walk over
/// them, which is why they are not `PlantEntity` (they would be eaten, counted as plants lost and
/// hashed as plants, changing every baseline for a level that only meant to block one cell).
struct GridItemEntity {
    EntityId id = 0;
    std::string type;
    int row = 0, col = 0;
    double hp = 0, maxHp = 0;
    bool alive = true;
    std::uint64_t expires = 0;
};

/// A1 (T80) vasebreaker: one vase standing on a cell. Like a grid item it occupies the cell and is
/// not a plant, but it is not a wall either - it holds something and is opened by a tap, not by
/// damage. `payload` is the id the sheet named (zombie type, plant type, collectable type); it is
/// empty only for a sun vase.
struct VaseEntity {
    EntityId id = 0;
    int row = 0, col = 0;
    VaseContent content = VaseContent::zombie;
    std::string payload;
    int amount = 0; // sun a sun vase pays; 0 for every other class
    bool alive = true;
};

enum class ZombieState { walking, eating, dying };

struct ZombieEntity {
    EntityId id = 0;
    std::string type;
    std::string className;
    std::string family; // walk | jump | steal | summon | gargantuar | fly
    int row = 0;
    double x = 0; // column coordinate of the zombie's front edge
    double spawnColumn = 0;
    double hp = 0, maxHp = 0;
    double armorHp = 0, armorMaxHp = 0;
    /// S5.11: the armor stack in the sheet's stored order (see ArmorTable::zombieArmorLayers —
    /// the order is never sorted). `armorHp`/`armorMaxHp` stay as the sum of the layers that
    /// actually carry hit points, which is what every view and the hash already read; the flags
    /// live here so `damageZombie` can decide per layer instead of draining one flat pool.
    std::vector<ArmorLayerState> armorLayers;
    double speed = 0;  // columns per second
    double eatDps = 0;
    ZombieState state = ZombieState::walking;
    bool alive = true;
    std::uint64_t spawnTick = 0;
    std::optional<std::size_t> waveIndex;
    std::uint64_t airborneUntil = 0;
    bool airborne(std::uint64_t tick) const { return tick < airborneUntil; }
    bool supportSpirit = false;
    std::uint64_t marketAllyUntil = 0;
    std::uint64_t deathTick = 0;
    std::uint64_t nextSpecialTick = 0; // family-specific cooldown (summon / smash / steal)
    std::uint64_t smashImpactTick = 0;
    std::uint64_t rangedImpactTick = 0;
    int rangedTargetColumn = -1;
    EntityId target = 0; // plant being eaten
    double slowUntilTick = 0;
    std::uint64_t frozenUntil = 0;
    std::uint64_t freezeBeganTick = 0;
    std::uint64_t completedFreezeTicks = 0;
    void freezeThrough(std::uint64_t tick, std::uint64_t until) {
        if (frozenUntil <= tick) {
            completedFreezeTicks += frozenUntil - freezeBeganTick;
            freezeBeganTick = tick;
        }
        frozenUntil = std::max(frozenUntil, until);
    }
    std::uint64_t motionTick(std::uint64_t tick) const {
        return tick - completedFreezeTicks - (std::min(tick, frozenUntil) - freezeBeganTick);
    }
    std::uint64_t stunnedUntil = 0;
    std::uint64_t bossRallyUntil = 0;
    std::uint64_t vulnerableUntil = 0;
    double physicalMultiplier = 1.0;
    std::uint64_t elementReactionReady = 0;
    std::vector<std::pair<std::string, std::uint64_t>> elements;
    /// S5.8 boss runtime. `bossStages > 0` marks a staged mechanic boss: it does not walk,
    /// eat or trigger mowers, and its hit points advance through the sheet's stage list.
    /// `isBoss` alone marks the `gargantuar`-marker levels, where the boss is an ordinary
    /// zombie that only carries the flag (3 of the 71 boss levels).
    bool isBoss = false;
    int stageIndex = 0;
    int bossStages = 0;
    EntityId bossOwner = 0;
    double bossHp = 0, bossMaxHp = 0;
    int bossIdleTicks = 0;
    int bossStunTicks = 0;
    std::size_t bossActionCursor = 0; // 1-based most recently selected action
    int bossRepeatsLeft = 0;
    std::size_t bossPendingAction = 0; // 1-based stage action index while casting
    std::uint64_t bossImpactTick = 0;
    double bossCastDamage = 0.0;
    std::vector<std::pair<int, int>> bossTargets;
    // The same action survives contact and recovery so a view can attach mid-cast.
    std::size_t bossPlayedAction = 0;
    std::uint64_t bossStageStartTick = 0, bossStageReadyTick = 0;
    std::uint64_t bossCastStartTick = 0, bossRecoveryStartTick = 0, bossRecoveryEndTick = 0;
    std::uint64_t bossRocketFlightTicks = 0;
    bool bossCastInterrupted = false;
    int bossMoveFromRow = 0;
    double bossMoveFromColumn = 0.0;
    std::uint64_t bossMoveStartTick = 0, bossMoveEndTick = 0;
    std::optional<std::uint64_t> damagePulse;
};

struct ShotEntity {
    EntityId id = 0;
    int row = 0;
    double x = 0, damage = 0, speed = 0;
    int pierce = 0;
    double splash = 0;
    ZombieConditions conditions;
    EntityId owner = 0;
    std::string projectileType;
    std::string element;
    bool alive = true;

    // S5.9: the numbers below come from native/generated/projectiles_from_pack.json, resolved by
    // World::spawnShot. The defaults are the old global constants, so a shot spawned without a
    // table hit behaves exactly as it did before this wiring.
    Trajectory trajectory = Trajectory::straight;
    double hitRadius = 0.25;   // tuning::kShotHitRadius = CollisionRect mode (358/596 rows)
    double splashRadius = 0.6; // columns a neighbour-row splash reaches
    double splashDamage = 0;   // <= 0 falls back to damage * tuning::kSplashNeighbourFactor
    double launchX = 0;        // x at release, retained if the firing plant leaves the board
    double launchYRows = 0;    // presentation offset at release, in lawn rows
    double landX = 0;          // arc/drop: the column the shot returns to the ground at
    bool lobbed = false;       // arc/drop: only the landing zone can be hit
    std::uint64_t expires = 0; // stationary effects with a declared lifetime
    std::vector<EntityId> hitZombies;
};

struct SunEntity {
    EntityId id = 0;
    double x = 0, y = 0;
    int row = 0;
    int value = 25;
    std::uint64_t expires = 0;
};

struct MowerEntity {
    int row = 0;
    double x = -0.5;
    int state = 0; // 0 ready, 1 moving, 2 spent
    int refills = 0;
    std::uint64_t repairUntil = 0;
};

/// A2 (S3): one minecart. The cart is not a `PlantEntity` and not a `GridItemEntity`: it carries a
/// plant instead of being eaten like one, and it moves, which a grid item never does. `col` is the
/// integer cell it stands on; `x` is the continuous left edge (one column per unit) so the view and
/// the hash can see a cart between cells.
struct RailCartEntity {
    EntityId id = 0;
    int row = 0;
    int col = 0;
    double x = 0.0;
    double hp = 0, maxHp = 0;
    bool alive = true;
    /// Parked at the end of its row, or broken. A derailed cart stops moving and blocks the row.
    bool derailed = false;
    /// The plant riding on the cart, or 0. It follows every column the cart enters.
    EntityId plant = 0;
    /// Zombies this cart already crushed while standing in its current column. Cleared on every
    /// column change, so a cart crushes each zombie once per cell instead of once per tick.
    std::vector<EntityId> crushed;
};

/// Value copy handed to views and to the hash. Kept close to the legacy
/// `Battle*` structures so S4 can migrate the view without reshaping data.
struct PlantView {
    EntityId id;
    std::string type, family;
    int row, col;
    double hp, maxHp;
    std::uint64_t born;
    int busyTicks; // ticks until the first ready action, 0 when idle
    /// C55: 0 for the plant at the bottom of a cell, 1+ for the ones the protect sheet stacked on
    /// it. The renderer offsets by it so a stack of seven (`lostcity_45`) is seven visible plants.
    int stackDepth = 0;
    std::optional<std::uint64_t> damagePulse;
};
struct ZombieView {
    EntityId id;
    std::string type, className, family;
    int row;
    double x, hp, maxHp, armor;
    bool eating;
    std::optional<std::uint64_t> damagePulse;
    std::uint64_t deathTick = 0;
    double airborneProgress = 0.0;
    std::vector<std::string> elements;
    bool frozen = false;
    bool visible = true;
    std::uint64_t motionTick = 0;
    bool windingUpSmash = false;
};
struct ShotView {
    EntityId id;
    int row;
    double x, damage;
    std::string projectileType;
};
struct SunView {
    EntityId id;
    double x, y;
    int row, value;
    std::uint64_t expires;
};
struct MowerView {
    int row;
    double x;
    int state;
};
/// A2 (S3): a cart as the view needs it. `x` is the left edge in columns; `col` is the cell.
struct RailCartView {
    EntityId id;
    int row;
    int col;
    double x;
    double hp, maxHp;
    bool derailed;
    EntityId plant;
};

/// A1 (T80): what the view needs to draw a vase. The content is deliberately not shown - the whole
/// point of the mode is that the player cannot see inside - but the id is kept so a debug overlay
/// can print it.
struct VaseView {
    EntityId id;
    int row;
    int col;
    std::string content;
};

struct Snapshot {
    std::string level;
    std::string status;
    std::uint64_t tick = 0;
    bool paused = false;
    std::int64_t sun = 0;
    std::size_t wave = 0;
    std::size_t waves = 0;
    int rows = 0, cols = 0;
    std::uint32_t seed = 1;
    std::uint64_t hash = 0;
    std::vector<PlantView> plants;
    std::vector<ZombieView> zombies;
    std::vector<ShotView> shots;
    std::vector<SunView> suns;
    std::vector<MowerView> mowers;
    std::vector<RailCartView> carts;
    /// A1: empty on every level that is not a vasebreaker level, which is why adding it cannot
    /// change a normal battle frame.
    std::vector<VaseView> vases;
};

} // namespace pvz::engine
