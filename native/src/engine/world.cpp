#include "world.hpp"
#include "../content/model.hpp"
#include "action_runner.hpp"
#include "lane_variants.hpp"
#include "plantfood_levels.hpp"
#include "plant_levels.hpp"
#include "projectile.hpp"
#include "ranged_rules.hpp"
#include "registry.hpp"
#include "plant_family.hpp"
#include "spawn_offsets.hpp"
#include "zombie_family.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace pvz::engine {
namespace {
constexpr std::uint64_t ticksOf(double seconds) {
    return static_cast<std::uint64_t>(seconds / tuning::kStepSeconds + 0.5);
}
constexpr std::string_view volcanoItem = "volcano_blast";
constexpr std::string_view marketFrostPlate = "market_frost_plate";
// The campaign rows supply a wave and target geometry. The warning, damage and flash are
// Reimagined tuning, with one base plant's worth of damage and time to react to the marker.
constexpr auto volcanoWarningTicks = ticksOf(2.5);
constexpr auto volcanoFlashTicks = ticksOf(0.45);
constexpr double volcanoPlantDamage = 300.0;

struct BowlingPacket {
    std::string_view card;
    const char* projectile;
    double damage;
    int pierce;
    double splash;
};

// Reimagined values for the one-use conveyor launchers.
constexpr std::array bowlingPackets{
    BowlingPacket{"tool_projectile_bowlingbulb1", "BowlingBulbDefault", 220, 1, 0.0},
    BowlingPacket{"tool_projectile_bowlingbulb2", "BowlingBulbDefault2", 350, 1, 0.0},
    BowlingPacket{"tool_projectile_bowlingbulb3", "BowlingBulbDefault3", 500, 2, 0.0},
    BowlingPacket{"tool_projectile_bowlingbulb_mega", "BowlingBulbDefaultMiniGame", 950, 4, 0.0},
    BowlingPacket{"tool_projectile_bowlingbulb_explode", "BowlingBulbDefault", 680, 0, 1.0},
};

const BowlingPacket* bowlingPacket(std::string_view card) {
    const auto found = std::find_if(bowlingPackets.begin(), bowlingPackets.end(),
                                   [card](const auto& item) { return item.card == card; });
    return found == bowlingPackets.end() ? nullptr : &*found;
}

int packetRelayGroup(std::string_view card) {
    if (card == "tool_powertile_alpha") return 1;
    if (card == "tool_powertile_beta") return 2;
    if (card == "tool_powertile_gamma") return 3;
    return 0;
}

int clampInt(int value, int low, int high) { return value < low ? low : (value > high ? high : value); }
long long quantize(double value) { return static_cast<long long>(std::llround(value * 1000.0)); }
double numberOr(const Json& object, const char* key, double fallback) {
    const auto it = object.find(key);
    if (it == object.end()) return fallback;
    if (it->is_number()) return it->get<double>();
    if (it->is_boolean()) return it->get<bool>() ? 1.0 : 0.0;
    return fallback;
}
std::string familyOf(const PlantDefinition& def) {
    if (!def.behavior.empty()) return def.behavior;
    return def.damage > 0 ? "shoot" : "wall";
}
int pierceOf(const Json& raw) {
    const auto it = raw.find("pierce");
    if (it == raw.end()) return 0;
    if (it->is_boolean()) return it->get<bool>() ? 1 : 0;
    if (it->is_number()) return static_cast<int>(it->get<double>());
    return 0;
}
/// S5.11: the armor sheet, resolved once per process. `world.hpp` is not in this task's write
/// scope, so there is no `WorldOptions::armor` switch and no member pointer; the table is reached
/// through this accessor and loaded from the constructor so a broken file still fails at load
/// rather than on the first zombie of the level.
const ArmorTable& armorTable() {
    static const ArmorTable& table = ArmorTable::shared();
    return table;
}
/// C4: the plant-action `SpawnOffset` table, resolved once per process for the same reason as
/// the armor sheet above - `world.hpp` is outside this task's write scope, so there is no
/// `WorldOptions` switch and no member pointer, only this accessor, loaded from the constructor
/// so a broken file fails at load rather than on the first shot.
const SpawnOffsets& spawnOffsetsTable() {
    static const SpawnOffsets& table = SpawnOffsets::shared();
    return table;
}
} // namespace

World::World(const Catalog& catalog, const LevelDefinition& level, std::uint32_t seed,
             const WorldOptions& options)
    : catalog_(catalog), level_(level), seed_(seed), rng_(seed), options_(options) {
    // S5.7: plant food and fusion are on by default. Resolving the tables here means a
    // missing/broken generated file fails at construction with a named error instead of
    // quietly feeding nothing at tick 900.
    if (options_.plantfood) plantFood_ = &PlantFoodTable::shared();
    if (options_.laneVariants) levelFood_ = plantFoodLevelFor(level_.id);
    plantFoodCharges_ = std::clamp(options_.startingPlantFood, 0, plantFoodCapacity());
    if (options_.fusion) fusion_ = &FusionTable::shared();
    if (options_.elements) elementRules_ = &ElementRules::shared();
    // B1 (T90): the save's plant levels, clamped once here so nothing downstream has to re-check a
    // ladder it does not own. A plant the sheet has no row for keeps level 1, which is also why an
    // empty request (every ordinary run) leaves both maps empty.
    for (const auto& [type, requested] : options_.plantLevels) {
        const int clamped = clampPlantLevel(type, requested);
        plantLevels_[type] = clamped;
        if (clamped > 1) plantLevelsApplied_[type] = clamped;
    }
    // C4: resolve the spawn-offset table here (fail early on a broken generated file) and start
    // this battle's applied-offset tally at zero, so `--run-level` prints its own battle's count.
    (void)spawnOffsetsTable();
    resetSpawnOffsetsApplied();
    rows_ = clampInt(level.rows > 0 ? level.rows : 5, 1, 8);
    cols_ = clampInt(level.cols > 0 ? level.cols : 9, 1, 12);
    sun_ = level.sun;
    mowers_.reserve(static_cast<std::size_t>(rows_));
    for (int row = 0; row < rows_; ++row) {
        MowerEntity mower;
        mower.row = row;
        mower.x = -0.5;
        mower.state = 0;
        mowers_.push_back(mower);
    }
    director_ = Director(level_, rows_, rng_);
    if (const auto& pacing = level_.wavePacing) {
        waveInitialHealth_.resize(level_.waves.size());
        waveHealthThresholds_.resize(level_.waves.size(), pacing->remainingHealthRatio);
        const double maximum = pacing->remainingHealthRatioMax.value_or(pacing->remainingHealthRatio);
        if (maximum > pacing->remainingHealthRatio) {
            std::mt19937 pacingRng(seed_ ^ 0x1ce9d25bu);
            std::uniform_real_distribution<double> threshold(pacing->remainingHealthRatio, maximum);
            for (auto& value : waveHealthThresholds_) value = threshold(pacingRng);
        }
    }
    // T66: 460.9 taught `WaveManagerProperties` a per-level `SuppressFlagZombie` switch, and the
    // patch sheet has a real value for 271 levels (215 true / 56 false). This is the game's own
    // field, not something invented here: when it is true the level's flag waves must arrive as
    // ordinary waves. Read from `content` (the engine never opens patch_460_9.json), and a missing
    // key means false, which is what 1538 levels say by saying nothing.
    if (level_.extra.is_object()) {
        const auto it = level_.extra.find("suppressFlagZombie");
        if (it != level_.extra.end() && it->is_boolean()) suppressFlagZombie_ = it->get<bool>();
        if (level_.id.starts_with("trial_")) {
            if (level_.id == "trial_light") {
                sunGoal_ = level_.extra.value("offlineSunGoal", 0);
                sunDeadline_ = ticksOf(level_.extra.value("offlineTimeLimit", 0.0));
            }
            const auto skySun = level_.extra.find("offlineSkySun");
            if (skySun != level_.extra.end() && skySun->is_boolean()) skySunEnabled_ = skySun->get<bool>();
            const auto cap = level_.extra.find("offlineSunCap");
            if (cap != level_.extra.end() && cap->is_number_integer()) {
                sunCap_ = std::clamp(cap->get<int>(), 0, 10000);
                if (sunCap_ > 0) sun_ = std::min<std::int64_t>(sun_, sunCap_);
            }
        }
    }
    // A1 (T80): forty-seven levels say `extra.vasebreaker: true` in content, and the generated vase
    // table has exactly those forty-seven keys. The flag is the level's own, so
    // `WorldOptions::vasebreaker = false` replays such a level as an ordinary seed-bank level,
    // which is what the reverse probe and a pre-A1 baseline comparison need. A level whose row has
    // no vases at all (`frontyard_166`, the one preset the client ships without) stays an ordinary
    // level instead of being declared won on tick 1 with an empty lawn.
    bool vaseLevel = false;
    if (level_.extra.is_object()) {
        const auto it = level_.extra.find("vasebreaker");
        if (it != level_.extra.end() && it->is_boolean() && it->get<bool>()) vaseLevel = true;
    }
    if (options_.vasebreaker && vaseLevel) {
        vaseTable_ = options_.vaseTable != nullptr ? options_.vaseTable : &VaseTable::shared();
        vaseSpec_ = vaseTable_->find(level_.id);
        if ((!vaseSpec_ || vaseSpec_->empty()) && options_.laneVariants && options_.vaseTable == nullptr) {
            static const VaseSpec fallback{
                "", {{VaseContent::plant, "peashooter", 3}, {VaseContent::plant, "wallnut", 1},
                     {VaseContent::plant, "potatomine", 1}, {VaseContent::zombie, "basic", 4},
                     {VaseContent::zombie, "conehead", 1}, {VaseContent::sun, "", 1},
                     {VaseContent::collectible, "plantfood", 1}},
                12, 2, 6, {}, ""};
            vaseSpec_ = &fallback;
            event("vase_fallback", Json{{"level", level_.id}, {"vases", fallback.total}});
        }
        if (vaseSpec_ != nullptr && !vaseSpec_->empty()) {
            vasebreaker_ = true;
            vaseRng_.seed(seed_ ^ 0x51ed270bu);
        } else {
            // Named, not dropped: the level carries the arcade flag but the sheet has no vases for
            // it, so it plays as an ordinary level and the run says why.
            event("vase_unavailable", Json{{"level", level_.id}, {"reason", "no vase preset"},
                                           {"table", vaseTable_->size()}});
        }
    }
    // S5.8: resolve the boss before the first tick. A level whose marker names a world the
    // sheet has no boss for must say so once, at load, rather than looking like an ordinary
    // level for 20 minutes.
    if (options_.boss) {
        bossRng_.seed(seed_ ^ 0x47b28195u);
        bossTable_ = &BossTable::shared();
        bossPick_ = selectBoss(catalog_, level_, *bossTable_);
        if (bossPick_.spawned()) {
            bossDefinition_ = bossPick_.kind == BossSelection::Kind::mechanic ? bossPick_.boss : nullptr;
        } else if (!bossPick_.marker.empty()) {
            ++bossUnavailable_;
            event("boss_unavailable", Json{{"marker", bossPick_.marker}, {"world", level_.world},
                                           {"level", level_.id}, {"candidates", bossPick_.candidates}});
        }
    }
    if (vaseBossWithSeedBank()) sun_ = 300;
    // S5.9: the shot table is the source of speed / hit box / trajectory. Loading it here means a
    // broken generated file fails at construction instead of mid-level, and `--run-level` can flip
    // it off to reproduce the pre-S5.9 numbers.
    if (options_.projectiles) projectiles_ = &ProjectileTable::shared();
    // S5.11: armor layers are read from the sheet for every spawn, so pull the table in now — a
    // missing or malformed armors_from_pack.json must fail here, with the other tables, instead
    // of at the first zombie of the level.
    (void)armorTable();
    // S5.13: the per-level mechanics sheet. Loaded here so a broken file fails at construction,
    // and so the lawn, the belt and the mission are already decided before tick 1. A level the
    // sheet has no row for (80 of 1809 declare nothing) simply has `mechanics_ == nullptr`.
    if (options_.mechanics) {
        mechanicsTable_ = &LevelMechanicsTable::shared();
        mechanics_ = mechanicsTable_->find(level_.id);
        conveyorRng_.seed(seed_ ^ 0x9e3779b9u);
        // T66: spawner rows draw their own rows/columns; keeping that off `rng_` means adding a
        // storm to a level cannot change which rows its ordinary waves picked.
        spawnerRng_.seed(seed_ ^ 0x85ebca6bu);
        // A1: a vasebreaker board has no seed bank and no opening plants - the lawn is vases - so
        // the initial field is skipped rather than layered under them.
        if (!vasebreaker_) layInitialField();
        // T88: the mutator that states a rule. `LevelMutatorMaxSunProps.maxSunOverride` caps the
        // sun bank (275 on carnival_51, 50 on lunarrainbowmarket_62, ...). It is applied here, once,
        // and every sun gain clamps to it in `addSunToBank`.
        if (mechanics_ != nullptr && mechanics_->hasSunCap()) {
            sunCap_ = mechanics_->mutators.maxSun;
            event("sun_cap_active", Json{{"level", level_.id}, {"cap", sunCap_}});
            // Seven of the eight levels with a cap open with more sun in `content` than the cap
            // allows (carnival_51 starts at 550 with a 275 cap). A bank above its own maximum is a
            // contradiction, so the opening bank is clamped too - and said out loud, because a
            // silent 550-to-275 rewrite is exactly the kind of drop this stage exists to stop.
            if (sun_ > sunCap_) {
                const std::int64_t opening = sun_;
                sun_ = sunCap_;
                event("sun_capped", Json{{"level", level_.id}, {"from", opening}, {"to", sun_}});
            }
        }
        // T88: the board mask. Carried as data - see `BoardGridSpec`; loading layout 0 is the only
        // thing the sheet allows, since all 49 levels ship a single 5x9 map.
        if (mechanics_ != nullptr && mechanics_->hasBoardGrid()) applyBoardGrid(0);
        // Anything this level declares that the kernel does not run is named once, with how many
        // instances were skipped. A silent drop is how 350 conveyor levels played as seed-bank
        // levels for a whole stage: the run still finished, so nothing ever looked broken.
        if (mechanics_ != nullptr) {
            for (const UnknownMechanic& unknown : mechanics_->unknownMechanics) {
                if (unknown.kind == "mutators" && activeMutatorProfile() != nullptr) continue;
                int count = unknown.count;
                if (unknown.kind == "spawners.gravestone.volcano_hazard" && options_.laneVariants && !vasebreaker_) {
                    // Keep reporting source regions the packaged wave list or board cannot reach.
                    count = static_cast<int>(std::count_if(mechanics_->gravestones.begin(), mechanics_->gravestones.end(),
                        [this](const GravestoneWave& drop) {
                            return drop.region &&
                                   (static_cast<std::size_t>(drop.wave) > director_.waveCount() ||
                                    !inBounds(drop.region->row, drop.region->col)) &&
                                   std::any_of(drop.region->drops.begin(), drop.region->drops.end(),
                                               [](const auto& item) { return item.type == volcanoItem; });
                        }));
                    if (count == 0) continue;
                }
                mechanicUnknown_[unknown.kind] += count;
                event("mechanic_unknown", Json{{"level", level_.id}, {"mechanic", unknown.kind},
                                               {"count", count},
                                               {"tier", mechanicTierName(mechanicTierFor(unknown.kind))}});
            }
        }
    }
    if (options_.laneVariants) laneVariant_ = laneVariantFor(level_.id);
    if (laneVariant_ != nullptr && laneVariant_->lastStand && !vasebreaker_) {
        lastStandWaiting_ = true;
        skySunEnabled_ = laneVariant_->skySun;
        if (laneVariant_->startingSun) {
            sun_ = sunCap_ > 0 ? std::min(*laneVariant_->startingSun, sunCap_) : *laneVariant_->startingSun;
        }
        options_.plantFoodCapacity = std::max(options_.plantFoodCapacity, laneVariant_->startingPlantFood);
        plantFoodCharges_ = std::min(plantFoodCapacity(), laneVariant_->startingPlantFood);
        event("last_stand_ready", Json{{"sun", sun_}, {"charges", plantFoodCharges_}, {"waves", director_.waveCount()}});
    }
    configureMutatorProfile();
    if (nightMode()) {
        skySunEnabled_ = false;
        event("night_mode", Json{{"skySun", false}});
    }
    event("level_start", Json{{"world", level_.world}, {"rows", rows_}, {"cols", cols_},
                              {"waves", director_.waveCount()}, {"seed", seed_}});
    // S3/A2: lay this level's minecarts. A level whose `extra` says nothing about a track never
    // touches the generated rail table, which is what keeps every non-rail level byte-identical.
    if (options_.rail) layRailCarts();
    if (laneVariant_ && !vasebreaker_) configureChallenges();
    // The vases go down after `level_start` so the event stream reads "the level began, then the
    // board was covered" - and because `layVases` reports its own `vase_field_laid` line.
    if (vasebreaker_) layVases();
}

// ------------------------------------------------------------- rail carts -----
void World::layRailCarts() {
    if (!level_.extra.is_object()) return;
    const auto rail = level_.extra.find("rail");
    if (rail == level_.extra.end() || !rail->is_boolean() || !rail->get<bool>()) return;
    railDeclared_ = true;
    std::vector<int> rows;
    // The generated sheet is where a future mechanics compiler would put `RailcartProperties`
    // rows. The shipped table has none for any level, so this is a no-op today and the `content`
    // half below is what actually runs - see RailTable's comment.
    railTable_ = &RailTable::shared();
    const RailRow* generated = railTable_->find(level_.id);
    if (generated != nullptr) rows = generated->rows;
    if (rows.empty()) {
        const auto carts = level_.extra.find("minecarts");
        if (carts != level_.extra.end() && carts->is_array()) {
            for (const Json& entry : *carts) {
                if (!entry.is_number_integer()) continue;
                const int row = entry.get<int>();
                if (row >= 0 && row < rows_) rows.push_back(row);
            }
        }
    }
    std::vector<int> unique;
    for (const int row : rows) {
        if (std::find(unique.begin(), unique.end(), row) == unique.end()) unique.push_back(row);
    }
    for (const int row : unique) {
        RailCartEntity cart;
        cart.id = nextId_++;
        cart.row = row;
        // Neither the starting column nor the track length is in the client data
        // (`extra.minecarts` is rows only), so every cart starts on the left edge and drives
        // right. Kernel fallback, not pack data.
        cart.col = 0;
        cart.x = 0.0;
        cart.hp = cart.maxHp = tuning::kRailCartHitPoints;
        carts_.push_back(cart);
    }
    if (!unique.empty()) {
        event("rail_carts", Json{{"level", level_.id},
                                 {"carts", unique.size()},
                                 {"rows", unique},
                                 {"source", generated != nullptr ? "level_mechanics.json" : "content extra"}});
    }
}

void World::tickRail() {
    if (carts_.empty()) return;
    const double dt = stepSeconds;
    for (auto& cart : carts_) {
        if (!cart.alive) continue;
        // The riding plant died or was dug up: the cart is empty again.
        if (cart.plant != 0 && plantById(cart.plant) == nullptr) cart.plant = 0;
        if (!cart.derailed) {
            const int before = cart.col;
            cart.x += tuning::kRailSpeedColumnsPerSecond * dt;
            int col = static_cast<int>(std::floor(cart.x));
            if (col > cols_ - 1) {
                col = cols_ - 1;
                cart.x = static_cast<double>(col);
            }
            if (col != before) {
                cart.col = col;
                cart.crushed.clear();
                ++railMoved_;
                event("rail_move", Json{{"cart", cart.id}, {"row", cart.row}, {"col", cart.col}});
                // The plant rides along: its cell is the cart's cell from now on.
                if (cart.plant != 0) {
                    if (PlantEntity* riding = plantById(cart.plant)) riding->col = cart.col;
                }
            }
            if (cart.col >= cols_ - 1) derailCart(cart, "row-end");
        }
        // Crush whatever stands in the cart's cell - once per zombie per cell, so a cart that sits
        // still does not deal its damage sixty times a second.
        for (auto& zombie : zombies_) {
            if (!zombie.alive || zombie.airborne(tick_) || zombie.row != cart.row) continue;
            const double centre = static_cast<double>(cart.col) + 0.5;
            if (std::abs(zombie.x - centre) > tuning::kRailCrushReachColumns) continue;
            if (std::find(cart.crushed.begin(), cart.crushed.end(), zombie.id) != cart.crushed.end()) continue;
            cart.crushed.push_back(zombie.id);
            ++railHits_;
            event("rail_hit", Json{{"cart", cart.id}, {"zombie", zombie.id},
                                   {"damage", tuning::kRailCrushDamage}});
            damageZombie(zombie.id, tuning::kRailCrushDamage, false, true);
        }
        // A parked cart is a wall: nothing walks through it while it stands there. Only a zombie
        // that is one cell behind the cart is stopped - one already past it stays past it.
        if (cart.derailed) {
            const double face = static_cast<double>(cart.col) + 1.0;
            for (auto& zombie : zombies_) {
                if (!zombie.alive || zombie.airborne(tick_) || zombie.row != cart.row) continue;
                if (zombie.x >= face || zombie.x < face - 1.0) continue;
                zombie.x = face;
                cart.hp -= zombie.eatDps * dt;
            }
        }
        if (cart.hp <= 0.0) {
            cart.hp = 0.0;
            derailCart(cart, "broken");
            cart.alive = false;
        }
    }
    // A broken cart leaves the lawn; its plant stays where it stood.
    carts_.erase(std::remove_if(carts_.begin(), carts_.end(),
                                [](const RailCartEntity& cart) { return !cart.alive; }),
                 carts_.end());
}

void World::derailCart(RailCartEntity& cart, const char* reason) {
    if (cart.derailed) return;
    cart.derailed = true;
    cart.x = static_cast<double>(cart.col);
    event("rail_derailed", Json{{"cart", cart.id}, {"row", cart.row}, {"col", cart.col},
                                {"reason", reason}});
}

RailCartEntity* World::cartAt(int row, int col) {
    for (auto& cart : carts_) {
        if (cart.alive && cart.row == row && cart.col == col) return &cart;
    }
    return nullptr;
}

std::string World::plantOnCart(const std::string& type, int row, int col) {
    if (finished()) return "level finished";
    if (!inBounds(row, col)) return "cell out of bounds";
    RailCartEntity* cart = cartAt(row, col);
    if (cart == nullptr) return "no cart";
    if (challenge_ == ChallengeMode::courier && challengeCompleted_ < challengeTarget_ && cart->derailed)
        return "courier cart already parked";
    if (moldAt(row, col)) return "cell occupied";
    if (cart->plant != 0) return "cart occupied";
    const auto it = catalog_.plants.find(type);
    const content::PlantType* packed = catalog_.rules ? catalog_.rules->findPlant(type) : nullptr;
    if (it == catalog_.plants.end() && packed == nullptr) return "unknown plant: " + type;
    if (plants_.size() >= static_cast<std::size_t>(tuning::kMaxPlants)) return "too many plants";
    if (conveyorLevel()) return plantFromConveyor(type, row, col, cart);
    if (!level_.deck.empty() &&
        std::find(level_.deck.begin(), level_.deck.end(), type) == level_.deck.end()) {
        return "not-in-deck";
    }
    if (!lastStandWaiting_ && cooldown(type) > tick_) return "cooling down";
    const PlantStats stats = plantStatsOf(type);
    if (static_cast<double>(sun_) < stats.cost) return "not enough sun";
    PlantEntity plant = constructPlant(type, row, col);
    if (!lastStandWaiting_) cooldowns_[type] = tick_ + ticksOf(stats.recharge);
    plants_.push_back(plant);
    cart->plant = plant.id;
    event("planted", Json{{"type", type}, {"row", row}, {"col", col}, {"id", plant.id},
                          {"cart", cart->id}});
    applyGardenBoost(plant);
    return {};
}
// ------------------------------------------------------------------ time -----
void World::advance(double seconds) {
    // A NaN/Inf `dt` used to poison `accumulator_` permanently: every later call then
    // advanced zero ticks while the game looked frozen. Reject it at the door instead
    // (the legacy kernel threw here too).
    if (!std::isfinite(seconds) || seconds < 0 || seconds > 86400) {
        throw std::invalid_argument("World::advance needs a finite dt in [0, 86400]");
    }
    if (seconds <= 0) return;
    accumulator_ += seconds;
    int guard = 0;
    while (accumulator_ + 1e-12 >= stepSeconds && guard < 200000) {
        accumulator_ -= stepSeconds;
        step();
        ++guard;
    }
    // A single call may not consume more than ~55 minutes of wall time; drop the rest
    // explicitly (with an event) instead of leaving it to burn on the next call.
    if (guard >= 200000) {
        event("time_budget_exceeded", Json{{"droppedSeconds", accumulator_}});
        accumulator_ = 0;
    }
    if (accumulator_ < 1e-12) accumulator_ = 0;
}

void World::step() {
    if (finished()) return;
    ++tick_;
    if (lastStandWaiting_) {
        reap();
        return;
    }
    // A1 (T80): a vasebreaker level has no wave director and no sky sun - its zombies come out of the
    // vases. Running the director anyway would also make "clear every vase" unreachable, because
    // `allSpawned()` cannot be true while the level is still dealing waves it will never use.
    if (!vasebreaker_) {
        tickWaves();
        tickSpawners();
        tickVolcanoStrikes();
        if (skySunEnabled_) tickSkySun();
    } else if (vaseBossWithSeedBank()) {
        trySpawnBoss();
        tickSpawners();
        if (skySunEnabled_) tickSkySun();
    }
    tickPlants();
    tickZombies();
    if (mutatorMeasure_) {
        for (const auto& zombie : zombies_) {
            if (zombie.isBoss || zombie.supportSpirit) continue;
            mutatorFarthestDistance_ = std::max(mutatorFarthestDistance_, zombie.spawnColumn - zombie.x);
        }
    }
    stepShots(*this);
    tickMarketCrates();
    tickSuns();
    std::erase_if(plantFoodPickups_, [this](const PlantFoodPickup& pickup) { return pickup.expires <= tick_; });
    tickMowers();
    tickRail();
    if (laneVariant_ && !vasebreaker_) tickChallenges();
    if (!deathExplosions_.empty()) resolveDeathExplosions();
    reap();
    resolveOutcome();
    if (finished()) volcanoStrikes_.clear();
}

bool World::startLastStand() {
    if (!lastStandWaiting_ || finished() || paused_) return false;
    lastStandWaiting_ = false;
    combatStartTick_ = tick_;
    event("last_stand_started", Json{{"sun", sun_}, {"waves", director_.waveCount()}});
    return true;
}

bool World::tideMode() const {
    return laneVariant_ && laneVariant_->tide && !vasebreaker_;
}

bool World::waterlogged(int col) const {
    return tideMode() && col >= 0 && col >= tideColumn_ && col < cols_ &&
           (col != drainedTideColumn_ || tick_ >= tideDrainedUntil_);
}

bool World::pumpTideColumn(int col) {
    if (finished() || paused() || tick_ < tidePumpReadyTick_ || !waterlogged(col)) return false;
    drainedTideColumn_ = col;
    tideDrainedUntil_ = tick_ + ticksOf(8.0);
    tidePumpReadyTick_ = tick_ + ticksOf(16.0);
    event("tide_pumped", Json{{"column", col}, {"until", tideDrainedUntil_}});
    return true;
}

double World::outsizeScale() const {
    return challenge_ == ChallengeMode::outsize ? laneVariant_->outsizeScale : 1.0;
}

ChallengeProgress World::challengeProgress() const {
    const auto elapsed = tick_ - combatStartTick_;
    ChallengeProgress progress{challenge_, challengeCompleted_, challengeTarget_, 0};
    if (challenge_ == ChallengeMode::duel) {
        progress.current = static_cast<int>(std::min(killed_, static_cast<std::size_t>(challengeTarget_)));
        progress.remainingTicks = lastStandWaiting_ ? challengeDuration_ :
            challengeDuration_ > elapsed ? challengeDuration_ - elapsed : 0;
    }
    return progress;
}

void World::supplyCourierCart() {
    RailCartEntity cart;
    cart.id = nextId_++;
    cart.row = rows_ / 2;
    cart.hp = cart.maxHp = tuning::kRailCartHitPoints;
    carts_.push_back(cart);
    railDeclared_ = true;
    event("courier_cart", Json{{"id", cart.id}, {"row", cart.row}});
}

void World::configureChallenges() {
    if (tideMode()) tideColumn_ = std::clamp(laneVariant_->initialTideColumn.value_or(std::min(5, cols_ - 2)), 0, cols_);
    if (laneVariant_->columnRelay) {
        columnGoal_ = std::min(2, cols_);
        addSunToBank(static_cast<int>(std::max<std::int64_t>(0, 325 - sun_)));
    }
    challenge_ = laneVariant_->challenge;
    if (challenge_ == ChallengeMode::courier && !options_.rail) challenge_ = ChallengeMode::none;
    switch (challenge_) {
        case ChallengeMode::courier:
            challengeTarget_ = 1;
            if (carts_.empty()) supplyCourierCart();
            if (sun_ < 100) addSunToBank(static_cast<int>(100 - sun_));
            break;
        case ChallengeMode::duel: {
            challengeDuration_ = ticksOf(laneVariant_->timeLimit);
            const auto scheduled = std::count_if(director_.schedule().begin(), director_.schedule().end(),
                [this](const Spawn& spawn) { return spawn.tick < challengeDuration_; });
            challengeTarget_ = static_cast<int>(std::clamp<std::ptrdiff_t>(scheduled / 2, 1, 18));
            break;
        }
        case ChallengeMode::constellation:
        case ChallengeMode::nursery:
            challengeTarget_ = std::min(rows_, 3);
            for (int slot = 0; slot < challengeTarget_; ++slot) {
                const int row = challengeTarget_ == 1 ? 0 : slot * (rows_ - 1) / (challengeTarget_ - 1);
                int column = (level_.index + slot * 2) % std::min(cols_, 4);
                for (int attempt = 0; attempt < cols_ && gridItemAt(row, column); ++attempt)
                    column = (column + 1) % cols_;
                challengeCells_.emplace_back(row, column);
            }
            if (sun_ < 275) addSunToBank(static_cast<int>(275 - sun_));
            break;
        default:
            break;
    }
    if (challenge_ != ChallengeMode::none || tideMode() || columnGoal_) {
        event("local_challenge_ready", Json{{"mode", static_cast<int>(challenge_)},
              {"target", challengeTarget_}, {"durationTicks", challengeDuration_}, {"cells", challengeCells_},
              {"tide", tideMode()}, {"columnGoal", columnGoal_}});
    }
}

void World::tickChallenges() {
    if (columnGoal_ > 0 && columnRelays() < columnGoal_) {
        for (int col = 0; col < cols_; ++col) {
            if (columnCharged(col)) continue;
            std::vector<EntityId> planted;
            for (int row = 0; row < rows_; ++row) {
                if (const auto* plant = plantAt(row, col); plant && plant->alive) planted.push_back(plant->id);
            }
            if (static_cast<int>(planted.size()) < std::min(3, rows_)) continue;
            chargedColumns_.insert(col);
            for (const auto id : planted) (void)feed(id);
            event("column_relay_ready", Json{{"column", col}, {"relays", columnRelays()}});
        }
    }
    if (challenge_ == ChallengeMode::courier && challengeCompleted_ < challengeTarget_) {
        for (const auto& cart : carts_) {
            if (cart.col < cols_ - 1 || !cart.alive || !cart.plant) continue;
            const auto* carrier = plantById(cart.plant);
            if (!carrier || !carrier->alive) continue;
            ++challengeCompleted_;
            addSunToBank(75);
            event("courier_delivery", Json{{"cart", cart.id}, {"row", cart.row}, {"sun", 75}});
            break;
        }
        if (challengeCompleted_ < challengeTarget_ && std::none_of(carts_.begin(), carts_.end(),
                [](const RailCartEntity& cart) { return cart.alive && !cart.derailed; })) {
            std::erase_if(carts_, [](const RailCartEntity& cart) { return cart.derailed && !cart.plant; });
            supplyCourierCart();
        }
    }
    if (challenge_ == ChallengeMode::constellation || challenge_ == ChallengeMode::nursery) {
        challengeCompleted_ = 0;
        for (const auto& [row, col] : challengeCells_) {
            const auto* plant = plantAt(row, col);
            if (challenge_ == ChallengeMode::constellation) {
                if (plant && plant->alive) ++challengeCompleted_;
                continue;
            }
            const auto cell = std::pair(row, col);
            if (!plant || !plant->alive) {
                rooting_.erase(cell);
                continue;
            }
            auto& [occupant, since] = rooting_[cell];
            if (occupant != plant->id) {
                occupant = plant->id;
                since = tick_;
            } else if (tick_ - since >= ticksOf(8.0)) {
                ++challengeCompleted_;
            }
        }
    }
}

bool World::resolveChallengeOutcome() {
    if (challenge_ == ChallengeMode::duel) {
        const auto progress = challengeProgress();
        if (progress.current >= progress.target) {
            status_ = "won";
            event("level_won", Json{{"tick", tick_}, {"reason", "duel_score"}, {"score", killed_}});
            return true;
        }
        if (!progress.remainingTicks) {
            status_ = "lost";
            event("level_lost", Json{{"tick", tick_}, {"reason", "duel_deadline"}});
            return true;
        }
    }
    if (challenge_ == ChallengeMode::guard) {
        for (const auto& zombie : zombies_) {
            if (!zombie.alive || zombie.airborne(tick_)) continue;
            if (zombie.x >= guardLineColumn) {
                guardsAhead_.insert(zombie.id);
            } else if (guardsAhead_.contains(zombie.id)) {
                status_ = "lost";
                event("level_lost", Json{{"tick", tick_}, {"reason", "guard_line"}, {"zombie", zombie.id}});
                return true;
            }
        }
    }
    return false;
}

void World::tickWaves() {
    const auto previousWave = director_.spawnedWaves();
    const auto combatTick = tick_ - combatStartTick_;
    if (const auto& pacing = level_.wavePacing) {
        const auto eligible = director_.waveEligibleForAdvance(combatTick, ticksOf(pacing->minimumGapSeconds));
        if (eligible && waveInitialHealth_[*eligible] > 0.0) {
            double remainingHealth = 0.0;
            for (const auto& zombie : zombies_) {
                if (zombie.alive && zombie.waveIndex == eligible) remainingHealth += zombie.hp + zombie.armorHp;
            }
            const double ratio = remainingHealth / waveInitialHealth_[*eligible];
            const double threshold = waveHealthThresholds_[*eligible];
            if (ratio <= threshold) {
                director_.advanceNextWave(combatTick);
                event("wave_advanced", Json{{"wave", *eligible + 1}, {"remainingHealthRatio", ratio},
                                            {"threshold", threshold}});
            }
        }
    }
    for (const auto& spawn : director_.takeDue(combatTick)) {
        // T66: this kernel has no separate flag-zombie entity - a flag wave differs only by the
        // marker the director carries on each spawn (the spread window is baked in when the
        // schedule is built). So honouring 460.9's `SuppressFlagZombie` means the wave arrives as
        // an ordinary wave: the marker is dropped, the spawn itself is untouched, and the wave is
        // counted once so `--run-level` can show that the switch did something.
        const bool flagDropped = spawn.flag && suppressFlagZombie_;
        if (flagDropped &&
            std::find(suppressedFlagWaves_.begin(), suppressedFlagWaves_.end(), spawn.wave) ==
                suppressedFlagWaves_.end()) {
            suppressedFlagWaves_.push_back(spawn.wave);
            event("flag_wave_suppressed", Json{{"wave", spawn.wave}, {"level", level_.id}});
        }
        // S5.13/T66: a portal row for this wave reroutes the wave's own spawns through the portal
        // cell instead of the right edge. The sheet names only the portal's cell (`portalRow`,
        // `portalColumn`), not a destination, so "the zombies arrive at the portal" is the whole
        // mechanic this kernel can honour without inventing a second endpoint.
        int row = spawn.row;
        double x = static_cast<double>(cols_) + 0.6;
        if (mechanics_ != nullptr) {
            if (const SpawnerSpec* portals = mechanics_->spawner(SpawnerKind::portal); portals != nullptr) {
                for (const SpawnerRow& portal : portals->rows) {
                    if (!portal.scheduled() || static_cast<std::size_t>(portal.wave - 1) != spawn.wave) continue;
                    if (!inBounds(portal.row, portal.columnEnd)) continue;
                    row = portal.row;
                    x = spawnerColumnFor(portal);
                    if (portalWavesServed_.insert(spawn.wave).second) {
                        ++spawnerSpawned_[spawnerKindName(SpawnerKind::portal)];
                        event("portal_opened", Json{{"wave", spawn.wave}, {"row", row},
                                                    {"column", portal.columnEnd}, {"level", level_.id}});
                    }
                    break;
                }
            }
        }
        if (!spawnZombieAt(spawn.type, row, x)) {
            ++rejectedSpawns_;
            event("wave_spawn_rejected", Json{{"type", spawn.type}, {"row", row}, {"wave", spawn.wave}});
            continue;
        }
        if (!waveInitialHealth_.empty()) {
            auto& zombie = zombies_.back();
            zombie.waveIndex = spawn.wave;
            waveInitialHealth_[spawn.wave] += zombie.hp + zombie.armorHp;
        }
        event("wave_spawn", Json{{"type", spawn.type}, {"row", row}, {"wave", spawn.wave},
                                 {"flag", spawn.flag && !flagDropped}, {"final", spawn.final}});
    }
    // The opening markers and each completed wave own their hazards and pickups. A single
    // step can complete several overlapping waves, so visit each one in order.
    if (previousWave == 0) {
        spawnGravestonesForWave(0);
        dropWavePlantFood(0);
    }
    for (auto wave = previousWave + 1; wave <= director_.spawnedWaves(); ++wave) {
        applyConveyorWave(static_cast<int>(wave));
        spawnGravestonesForWave(wave);
        scheduleSpawnersForWave(static_cast<int>(wave));
        applyWaveEvents(static_cast<int>(wave));
        dropWavePlantFood(static_cast<int>(wave));
    }
    // The boss arrives after the last scheduled wave has been handed to the spawner. Doing it
    // here (not in the constructor) keeps a boss level's first 20 seconds identical to a
    // normal level, which is what the shipped recordings show.
    trySpawnBoss();
}

// ------------------------------------------------------ T88: Events + mask + mutators -----

void World::applyWaveEvents(int wave) {
    if (mechanics_ == nullptr || wave <= 0) return;
    // The tide moved 1285 times in a 60 s run before this guard existed: `tickWaves` asks on every
    // tick, and a wave is "already spawned" for hundreds of ticks. One wave, one wind, one change.
    if (wave <= eventsServedWave_) return;
    eventsServedWave_ = wave;
    for (const TideChange& change : mechanics_->events.tide) {
        if (change.wave != wave) continue;
        tideColumn_ = change.column;
        tideWaves_.push_back(wave);
        // The sheet gives `ChangeAmount` + `ChangeType: absolute`: the waterline *is* that column
        // from this wave on. The kernel has no water to drown anything in, so the state and the
        // event are the mechanic - inventing drowning damage would be a rule the sheet never
        // stated.
        event("tide_changed", Json{{"level", level_.id}, {"wave", wave}, {"column", tideColumn_},
                                   {"type", change.changeType}});
    }
    for (const FrostWind& wind : mechanics_->events.frost) {
        if (wind.wave != wave) continue;
        int pushed = 0;
        for (ZombieEntity& zombie : zombies_) {
            if (!zombie.alive || zombie.airborne(tick_)) continue;
            if (!wind.rows.empty() &&
                std::find(wind.rows.begin(), wind.rows.end(), zombie.row) == wind.rows.end() &&
                std::find(wind.rows.begin(), wind.rows.end(), -1) == wind.rows.end()) {
                continue;
            }
            // The sheet names a direction and a row, never a distance - `kFrostWindPushColumns`
            // is the one fallback this mechanic needs (see tuning.hpp).
            zombie.x += wind.direction == "left" ? -tuning::kFrostWindPushColumns
                                                 : tuning::kFrostWindPushColumns;
            if (zombie.x < 0.0) zombie.x = 0.0;
            ++pushed;
        }
        frostWaves_.push_back(wave);
        event("frost_wind", Json{{"level", level_.id}, {"wave", wave}, {"rows", wind.rows},
                                 {"direction", wind.direction}, {"pushed", pushed}});
    }
}

bool World::applyBoardGrid(int index) {
    if (mechanics_ == nullptr || !mechanics_->hasBoardGrid()) return false;
    // All 49 shipped levels declare exactly one 5x9 map; `tools/contentc/level_extra_rules.py`
    // counts `boardGridMultiMapLevels` and no level has two. So there is no second layout to
    // switch to, and refusing is the honest answer - the alternative would be to pretend the
    // board changed shape when the sheet only ever carried one mask.
    if (index != 0) {
        event("board_grid_rejected", Json{{"level", level_.id}, {"index", index},
                                          {"layouts", 1}});
        return false;
    }
    const BoardGridSpec& spec = mechanics_->boardGrid;
    boardGridCells_ = spec.cells;
    boardGridMarked_ = spec.marked();
    boardGridIndex_ = 0;
    event("board_grid_applied", Json{{"level", level_.id}, {"index", 0}, {"width", spec.width},
                                     {"height", spec.height}, {"marked", boardGridMarked_},
                                     {"alias", spec.alias}});
    return true;
}

bool World::boardGridMarked(int row, int col) const {
    if (row < 0 || col < 0) return false;
    if (static_cast<std::size_t>(row) >= boardGridCells_.size()) return false;
    const std::vector<int>& cells = boardGridCells_[static_cast<std::size_t>(row)];
    if (static_cast<std::size_t>(col) >= cells.size()) return false;
    return cells[static_cast<std::size_t>(col)] != 0;
}

void World::addSunToBank(int value) {
    sun_ += value;
    // `LevelMutatorMaxSunProps.maxSunOverride`: the bank may not hold more than the cap. Clamping
    // (rather than refusing the pick-up) keeps the sun where the player can see it, which is what
    // the modifier means: the level caps what you can bank, not what you can collect.
    if (sunCap_ > 0 && sun_ > sunCap_) sun_ = sunCap_;
}

void World::tickSkySun() {
    skySunTimer_ += stepSeconds;
    double threshold = sunGoal_ > 0 ? (firstSkySunSpawned_ ? 4.0 : 2.0) :
        (firstSkySunSpawned_ ? tuning::kSkySunIntervalSeconds : tuning::kFirstSkySunSeconds);
    if (const auto* profile = activeMutatorProfile(); profile != nullptr && sunGoal_ == 0) {
        const double override = firstSkySunSpawned_ ? profile->skySunInterval : profile->initialSkySun;
        if (override > 0.0) threshold = override;
    }
    if (skySunTimer_ + 1e-9 < threshold) return;
    // Subtract instead of zeroing: zeroing silently loses the overshoot and makes
    // the sun cadence drift slower than `kSkySunIntervalSeconds`.
    skySunTimer_ -= threshold;
    firstSkySunSpawned_ = true;
    const int col = cols_ > 0 ? static_cast<int>(randomBelow(static_cast<std::uint32_t>(cols_))) : 0;
    spawnSun(centerOf(col), -1, tuning::kSkySunValue);
}

namespace {
bool sealedGuardedPlant(const World& world, const PlantEntity& plant) {
    return world.options().laneVariants && plant.protectedPlant &&
           (plant.family == "mine" || plant.family == "instant") && world.requiredProtectedPlants() > 0;
}
std::string_view spiritBoon(const ZombieEntity& zombie, std::uint64_t tick) {
    const auto boon = std::ranges::find_if(zombie.elements, [tick](const auto& entry) {
        return entry.first.starts_with("spirit_") && entry.second > tick;
    });
    return boon == zombie.elements.end() ? std::string_view{} : std::string_view(boon->first);
}
} // namespace

void World::tickPlants() {
    for (auto& plant : plants_) {
        if (!plant.alive || sealedGuardedPlant(*this, plant)) continue;
        // Counted down for every plant, not only the ones with action slots: the buff window
        // has to expire on the same schedule whether the plant runs slots or a family hook.
        if (plant.plantFoodTicks > 0) --plant.plantFoodTicks;
        if (plant.frozenUntil > tick_) continue;
        if (plant.chilledUntil > tick_ && (tick_ + plant.id) % 2 != 0) continue;
        if (waterlogged(plant.col) && (tick_ + plant.id) % 2 != 0) continue;
        const bool cadenceTick = plant.family != "produce" && (tick_ + plant.id) % 4 == 0;
        if (cadenceTick && marketEffectActive(MarketEffect::slowPlants)) continue;
        const int passes = cadenceTick && marketEffectActive(MarketEffect::hastePlants) ? 2 : 1;
        for (int pass = 0; pass < passes && plant.alive; ++pass) {
            if (options_.laneVariants && plant.type == "magnifyinggrass") {
                plant.actionTimer = std::max(0.0, plant.actionTimer - stepSeconds);
                continue;
            }
            if (options_.elements && plant.family == "support") {
                if (const auto* ability = Registry::shared().reimaginedSupport(plant.type)) {
                    (*ability)(*this, plant.id);
                    continue;
                }
            }
            if (!plant.slots.empty()) {
                runActionSlots(*this, plant);
                continue;
            }
            const auto* behavior = Registry::shared().plantBehavior(plant.family);
            if (!behavior) {
                noteUnwiredPlant(plant.family);
                behavior = Registry::defaultPlant();
            }
            (*behavior)(*this, plant.id);
        }
    }
}

void World::tickSupportSpirit(ZombieEntity& spirit) {
    ZombieEntity* closest = nullptr;
    double distance = std::numeric_limits<double>::infinity();
    for (auto& zombie : zombies_) {
        if (!zombie.alive || zombie.row != spirit.row || zombie.supportSpirit || zombie.marketAllyUntil != 0 ||
            zombie.isBoss ||
            zombie.airborne(tick_) || !spiritBoon(zombie, tick_).empty()) continue;
        const double gap = std::abs(zombie.x - spirit.x);
        if (gap >= distance) continue;
        closest = &zombie;
        distance = gap;
    }
    if (closest && distance <= 0.8) {
        closest->elements.emplace_back(spirit.type, tick_ + ticksOf(12.0));
        event("spirit_boon", Json{{"spirit", spirit.id}, {"type", spirit.type}, {"target", closest->id},
                                  {"row", closest->row}, {"x", closest->x}});
        removeZombie(spirit.id);
        return;
    }
    if (tick_ - spirit.spawnTick >= ticksOf(10.0)) {
        removeZombie(spirit.id);
        return;
    }
    const double direction = closest && closest->x < spirit.x ? -1.0 : 1.0;
    spirit.x = std::clamp(spirit.x + direction * 0.65 * stepSeconds, 0.0, static_cast<double>(cols_));
}

void World::tickZombies() {
    const double dt = stepSeconds;
    inZombieLoop_ = true;
    for (auto& zombie : zombies_) {
        if (!zombie.alive) continue;
        if (zombie.state == ZombieState::dying) continue;
        if (zombie.airborne(tick_)) continue;
        if (zombie.airborneUntil != 0) {
            zombie.airborneUntil = 0;
            event("airdrop_landed", Json{{"id", zombie.id}, {"type", zombie.type}, {"row", zombie.row}, {"x", zombie.x}});
        }
        if (!zombie.elements.empty()) {
            std::erase_if(zombie.elements, [this](const auto& attached) { return attached.second <= tick_; });
        }
        if (zombie.marketAllyUntil != 0) {
            tickMarketAlly(zombie);
            continue;
        }
        if (zombie.supportSpirit) {
            tickSupportSpirit(zombie);
            continue;
        }
        // A staged boss owns its own timeline: it does not walk, eat, vault or reach the
        // mower line, so it is handled here and skipped by everything below. The plain
        // `gargantuar`-marker levels keep `bossStages == 0` and run the normal path.
        if (zombie.isBoss && zombie.bossStages > 0) {
            tickBoss(zombie);
            continue;
        }
        if (zombie.frozenUntil > tick_ || zombie.stunnedUntil > tick_) {
            zombie.smashImpactTick = 0;
            zombie.state = ZombieState::walking;
            zombie.target = 0;
            continue;
        }
        const bool windupSmash = options_.laneVariants && zombie.family == "gargantuar";
        if (zombie.smashImpactTick != 0) {
            if (tick_ < zombie.smashImpactTick) continue;
            const auto* plant = plantById(zombie.target);
            if (plant && plant->alive && plant->row == zombie.row &&
                std::abs(zombie.x - centerOf(plant->col)) <= tuning::kEatStartCols) {
                double damage = 1500.0;
                if (const auto* definition = findZombie(zombie.type); definition && definition->raw.is_object()) {
                    const auto extra = definition->raw.find("extra");
                    if (extra != definition->raw.end() && extra->is_object())
                        damage = std::max(1.0, numberOr(*extra, "smash_damage", numberOr(*extra, "push_damage", damage)));
                }
                event("zombie_smash", Json{{"id", zombie.id}, {"plant", plant->type}, {"row", zombie.row},
                                           {"column", plant->col}, {"damage", damage}});
                damagePlant(plant->id, damage);
            }
            zombie.smashImpactTick = 0;
            zombie.target = 0;
            zombie.state = ZombieState::walking;
            continue;
        }
        if (tickRangedZombie(zombie)) continue;
        PlantEntity* target = nullptr;
        // A jumper vaults the plant it is walking into instead of eating it. This runs
        // before the eat scan below; the family hook runs after it, which is why the old
        // placement let a pole vaulter chew through wall-nuts and never hop.
        if (zombie.family == "jump") tryVault(zombie);
        // Only flyers ignore plants entirely. A jumper vaults the first plant and then
        // eats normally, so it must not be excluded here.
        if (zombie.family != "fly") {
            // An existing bite can survive some displacement. A new bite starts at contact
            // with the nearest cell, then selects the top plant in that cell.
            for (auto& plant : plants_) {
                if (!plant.alive || plant.row != zombie.row) continue;
                if (plant.family == "spike") continue; // walk-over plants never block a zombie
                const double distance = zombie.x - centerOf(plant.col);
                const double reach = zombie.target == plant.id && zombie.family != "jump"
                                         ? tuning::kEatRangeCols : tuning::kEatStartCols;
                if (distance < -tuning::kEatStartCols || distance > reach) continue;
                if (target == nullptr || plant.col > target->col ||
                    (plant.col == target->col && plant.stackDepth > target->stackDepth)) target = &plant;
            }
        }
        if (target) {
            zombie.state = ZombieState::eating;
            zombie.target = target->id;
            if (windupSmash && tick_ >= zombie.nextSpecialTick &&
                std::abs(zombie.x - centerOf(target->col)) <= tuning::kEatStartCols) {
                zombie.smashImpactTick = tick_ + ticksOf(0.8);
                zombie.nextSpecialTick = zombie.smashImpactTick + ticksOf(3.0);
                event("zombie_smash_windup", Json{{"id", zombie.id}, {"attack", "heavy_strike"},
                                                {"row", zombie.row}, {"x", zombie.x},
                                                {"targetRow", target->row}, {"targetColumn", target->col},
                                                {"impactTick", zombie.smashImpactTick}});
                continue;
            }
            double biteScale = 1.0;
            if (marketEffectActive(MarketEffect::weakBites)) biteScale *= 0.65;
            if (marketEffectActive(MarketEffect::strongBites)) biteScale *= 1.30;
            damagePlant(target->id, zombie.eatDps * dt * biteScale);
        } else {
            zombie.state = ZombieState::walking;
            zombie.target = 0;
            double speed = zombie.speed;
            if (marketEffectActive(MarketEffect::slowEnemies)) speed *= 0.65;
            if (marketEffectActive(MarketEffect::hasteEnemies)) speed *= 1.25;
            if (zombie.bossRallyUntil > tick_) speed *= 1.45;
            const auto boon = spiritBoon(zombie, tick_);
            if (boon == "spirit_white") speed *= 1.15;
            if (boon == "spirit_green") speed *= 1.30;
            if (zombie.slowUntilTick > static_cast<double>(tick_) ||
                std::any_of(zombie.elements.begin(), zombie.elements.end(), [](const auto& element) {
                    return element.first == "ice";
                })) speed *= 0.5;
            zombie.x -= speed * dt;
        }
        const auto* behavior = Registry::shared().zombieBehavior(zombie.family);
        if (!behavior) {
            noteUnwiredZombie(zombie.family);
            behavior = Registry::defaultZombie();
        }
        if (!windupSmash) (*behavior)(*this, zombie.id);
        if (!zombie.alive) continue;
        auto& mower = mowers_[static_cast<std::size_t>(clampInt(zombie.row, 0, rows_ - 1))];
        // Mower trigger and defeat are two different lines: the mower leaves at
        // `kMowerTriggerX`, the house is breached at `kLoseX`. Gating defeat on
        // `state == 2` let a second zombie in the same lane walk past a mower that was
        // still driving, and the world kept reporting `playing`.
        if (zombie.x < tuning::kLoseX) {
            if (mower.state != 0) {
                ++leaked_;
                status_ = "lost";
                event("level_lost", Json{{"row", zombie.row}, {"x", zombie.x}, {"mower", mower.state}});
                inZombieLoop_ = false;
                return;
            }
        }
        if (zombie.x < tuning::kMowerTriggerX && mower.state == 0) {
            mower.state = 1;
            event("mower_triggered", Json{{"row", zombie.row}});
        }
    }
    inZombieLoop_ = false;
    // Spawns requested from inside the loop are applied here, after iteration, so the
    // vector never reallocates under the references the loop just used.
    if (!pendingSpawns_.empty()) {
        auto queued = std::move(pendingSpawns_);
        pendingSpawns_.clear();
        for (const auto& spawn : queued) spawnZombieAt(spawn.type, spawn.row, spawn.x);
    }
}

bool World::tryVault(ZombieEntity& zombie) {
    if (static_cast<double>(tick_) < zombie.nextSpecialTick) return false;
    for (int col = 0; col < cols_; ++col) {
        auto* plant = plantAt(zombie.row, col);
        if (!plant || !plant->alive) continue;
        if (plant->family == "spike") continue; // ground cover never blocks a walk
        const double centre = centerOf(col);
        // S5.12: contact-sized window. The hop used to start anywhere inside the eating reach
        // (`kEatRangeCols`, 1.15 columns), which meant a vaulter launched a whole column before
        // it ever touched the plant and the event could not say what it had stepped over.
        const double ahead = zombie.x - centre;
        if (ahead < -0.05 || ahead > tuning::kVaultTriggerMaxCols) continue;
        // Land beyond the far (left) edge of the plant so the same plant can never be
        // the vault target again; the cooldown is a second line of defence only.
        const double landing = centre - tuning::kVaultLandingCols;
        const double from = zombie.x;
        zombie.x = landing;
        zombie.state = ZombieState::walking;
        zombie.target = 0;
        zombie.nextSpecialTick = tick_ + static_cast<std::uint64_t>(ticksOf(2.0));
        // `jump` separates "stepped over the plant" from "was already past its centre and only
        // got nudged back to the far side"; `distance` is the horizontal travel the hop claims.
        const int jumped = (from > centre && landing < centre) ? 1 : 0;
        event("zombie_hop", Json{{"id", zombie.id}, {"row", zombie.row}, {"col", col},
                                 {"x", landing}, {"from", from}, {"to", landing},
                                 {"distance", from - landing}, {"jump", jumped}});
        return true;
    }
    return false;
}

void World::tickSuns() {
    // Suns are decayed in `reap`; the tick hook exists so audio/animation can be
    // attached in S5 without touching the kernel.
}

void World::tickMowers() {
    const double dt = stepSeconds;
    for (auto& mower : mowers_) {
        if (mower.repairUntil != 0 && tick_ >= mower.repairUntil) {
            mower.state = 0;
            mower.x = -0.5;
            mower.repairUntil = 0;
            event("mower_restored", Json{{"row", mower.row}});
        }
        if (mower.state != 1) continue;
        mower.x += tuning::kMowerSpeedColsPerSec * dt;
        for (auto& zombie : zombies_) {
            if (!zombie.alive || zombie.airborne(tick_) || zombie.row != mower.row) continue;
            // A boss entry survives the mower. `damageZombie` routes a staged boss into
            // `damageBoss`, which spends one stage per hit, so a mower rolling past for a few
            // ticks would delete the whole boss encounter (measured: modern_93 lost its boss
            // to `mowerKills` before this guard).
            if (zombie.isBoss) continue;
            if (std::abs(zombie.x - mower.x) > 0.6) continue;
            const bool aliveBefore = zombie.alive;
            damageZombie(zombie.id, 100000, false, false);
            if (aliveBefore && !zombie.alive) ++mowerKills_;
        }
        if (mower.x > static_cast<double>(cols_) + 1.0) {
            mower.state = 2;
            if (mower.refills != 0) {
                if (mower.refills > 0) --mower.refills;
                mower.repairUntil = tick_ + ticksOf(6.0);
            }
            event("mower_spent", Json{{"row", mower.row}});
        }
    }
}

void World::reap() {
    plants_.erase(std::remove_if(plants_.begin(), plants_.end(),
                                 [](const PlantEntity& plant) { return !plant.alive; }),
                  plants_.end());
    // Grid items leave immediately: a broken gravestone does not need a death animation, and a
    // corpse that still occupied the cell would keep the cell unplantable.
    gridItems_.erase(std::remove_if(gridItems_.begin(), gridItems_.end(),
                                    [](const GridItemEntity& item) { return !item.alive; }),
                     gridItems_.end());
    // A1: a smashed vase leaves at once, for the same reason a broken gravestone does - the cell has
    // to be free on the tick the player opened it, and "every vase is gone" is the win condition.
    vases_.erase(std::remove_if(vases_.begin(), vases_.end(),
                                [](const VaseEntity& vase) { return !vase.alive; }),
                 vases_.end());
    // Corpses linger for `kZombieDeathFadeSeconds` so the view can play a death
    // animation; every gameplay loop skips `!alive`, so this is cosmetic only.
    const std::uint64_t fadeTicks = ticksOf(tuning::kZombieDeathFadeSeconds);
    zombies_.erase(std::remove_if(zombies_.begin(), zombies_.end(),
                                  [this, fadeTicks](const ZombieEntity& zombie) {
                                      if (zombie.alive) return false;
                                      return tick_ >= zombie.deathTick + fadeTicks;
                                  }),
                   zombies_.end());
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(),
                                [](const ShotEntity& shot) { return !shot.alive; }),
                 shots_.end());
    const auto now = tick_;
    suns_.erase(std::remove_if(suns_.begin(), suns_.end(),
                               [now](const SunEntity& sun) { return now > sun.expires; }),
                suns_.end());
}

bool World::nightMode() const {
    if (!options_.laneVariants || !level_.extra.is_object()) return false;
    const auto night = level_.extra.find("night");
    return night != level_.extra.end() && night->is_boolean() && night->get<bool>();
}

const MutatorSpec* World::activeMutatorProfile() const {
    return options_.laneVariants && mechanics_ != nullptr && mechanics_->mutators.withProfile
               ? &mechanics_->mutators : nullptr;
}

int World::seedSlotsOverride() const {
    const auto* profile = activeMutatorProfile();
    return profile == nullptr ? 0 : profile->seedSlots;
}

bool World::moldAt(int row, int col) const {
    const auto* profile = activeMutatorProfile();
    return profile != nullptr && std::find(profile->moldCells.begin(), profile->moldCells.end(),
                                          std::pair{row, col}) != profile->moldCells.end();
}

const PlantFamilyFactor* World::mutatorFactor(const std::string& plant) const {
    const auto* profile = activeMutatorProfile();
    if (profile == nullptr || profile->familyFactors.empty() || catalog_.rules == nullptr) return nullptr;
    const auto* packed = catalog_.rules->findPlant(plant);
    if (packed == nullptr) return nullptr;
    const auto found = std::find_if(profile->familyFactors.begin(), profile->familyFactors.end(),
        [packed](const auto& row) {
            return std::find(packed->families.begin(), packed->families.end(), row.family) != packed->families.end();
        });
    return found == profile->familyFactors.end() ? nullptr : &*found;
}

void World::configureMutatorProfile() {
    const auto* profile = activeMutatorProfile();
    if (profile == nullptr) return;
    if (profile->profileSunCap > 0)
        sunCap_ = sunCap_ > 0 ? std::min(sunCap_, profile->profileSunCap) : profile->profileSunCap;
    sun_ = std::max<std::int64_t>(0, sun_ + profile->startSunDelta);
    if (sunCap_ > 0) sun_ = std::min<std::int64_t>(sun_, sunCap_);
    if (profile->startingFood) {
        options_.plantFoodCapacity = std::max(options_.plantFoodCapacity, *profile->startingFood);
        plantFoodCharges_ = std::min(plantFoodCapacity(), *profile->startingFood);
    }
    if (profile->firstWaveSeconds > 0) director_.retimeOpening(profile->firstWaveSeconds);
    for (auto& mower : mowers_) mower.refills = profile->mowerRefills;
    for (const auto& item : profile->gridItems) addGridItem(item.item, item.gridY, item.gridX);
    for (const auto& [row, col] : profile->moldCells) addGridItem("mold", row, col);
    if (vasebreaker_ && std::any_of(profile->objectives.begin(), profile->objectives.end(),
            [](const auto& goal) { return goal.kind == "destroyGridItems"; })) {
        for (const auto& item : mechanics_->initialGridItems)
            addGridItem(item.item, item.gridY, item.gridX);
    }
    mutatorMeasure_ = std::any_of(profile->objectives.begin(), profile->objectives.end(), [](const auto& goal) {
        return goal.kind == "simultaneousPlants" || goal.kind == "zombieDistance" || goal.kind == "conditions" ||
               goal.kind == "sunProduced" || goal.kind == "score";
    });
    if (mutatorMeasure_) mutatorPeakPlants_ = static_cast<int>(std::count_if(plants_.begin(), plants_.end(),
        [](const auto& plant) { return plant.alive; }));
    auto unapplied = profile->unapplied;
    // The Rift encounter resolves these two profile declarations in its own runtime.
    if (bossDefinition_ != nullptr && bossDefinition_->id == kRiftBoss) {
        std::erase(unapplied, "ZombossBatterySystem_Easy");
        if (bossDefinition_->stages.size() == 5) std::erase(unapplied, "OverrideZombossPhases5");
    }
    if (!unapplied.empty()) {
        mechanicUnknown_["mutators"] += static_cast<int>(unapplied.size());
        event("mutator_profile_unapplied", Json{{"aliases", std::move(unapplied)}});
    }
    event("mutator_profile_active", Json{{"sun", sun_}, {"cap", sunCap_},
          {"seedSlots", profile->seedSlots}, {"startingFood", plantFoodCharges_}, {"objectives", profile->objectives.size()}});
}

bool World::finishMutatorObjectives() {
    const auto* profile = activeMutatorProfile();
    if (profile == nullptr || profile->objectives.empty()) return true;
    bool success = true;
    for (const auto& goal : profile->objectives) {
        bool passed = true;
        double observed = 0;
        if (goal.kind == "plantsLost") {
            observed = plantsLost();
            passed = observed <= goal.value;
        } else if (goal.kind == "timer") {
            observed = static_cast<double>(tick_ - combatStartTick_) * stepSeconds;
            passed = observed <= goal.value;
        } else if (goal.kind == "killsInTime") {
            const auto until = combatStartTick_ + ticksOf(std::max(0, goal.seconds));
            const auto kills = std::count_if(events_.begin(), events_.end(), [until](const Json& entry) {
                const auto& type = entry.at("type");
                return (type == "zombie_died" || type == "boss_died") && entry.at("tick").get<std::uint64_t>() <= until;
            });
            observed = static_cast<double>(kills);
            passed = observed >= goal.value;
        } else if (goal.kind == "simultaneousPlants") {
            observed = mutatorPeakPlants_;
            passed = observed <= goal.value;
        } else if (goal.kind == "zombieDistance") {
            observed = mutatorFarthestDistance_;
            passed = observed <= goal.value;
        } else if (goal.kind == "sunProduced") {
            observed = mutatorProducedSun_;
            passed = observed >= goal.value;
        } else if (goal.kind == "score") {
            observed = static_cast<double>(mutatorScore_);
            passed = observed >= goal.value;
        } else if (goal.kind == "protect") {
            observed = aliveProtectedPlants();
            passed = observed >= goal.value;
        } else if (goal.kind == "conditions") {
            for (const auto& filter : goal.filters) {
                const auto count = mutatorConditions_.find(filter);
                if (count != mutatorConditions_.end()) observed += count->second;
            }
            passed = observed >= goal.value;
        } else if (goal.kind == "destroyGridItems") {
            observed = static_cast<double>(std::count_if(events_.begin(), events_.end(), [&goal](const auto& entry) {
                if (entry.at("type") != "grid_item_destroyed" && entry.at("type") != "grid_item_removed") return false;
                const auto type = entry.at("details").value("type", std::string{});
                return std::any_of(goal.filters.begin(), goal.filters.end(), [&type](const auto& target) {
                    return type == target || (target == "gravestone" && type.starts_with(target));
                });
            }));
            passed = observed >= goal.value;
        }
        if (goal.required && !passed) success = false;
        event("mutator_objective", Json{{"kind", goal.kind}, {"passed", passed}, {"required", goal.required},
                                       {"target", goal.value}, {"observed", observed}});
    }
    if (!success) {
        status_ = "lost";
        event("level_lost", Json{{"tick", tick_}, {"reason", "mutator_objective"}});
    }
    return success;
}

void World::resolveOutcome() {
    if (finished()) return;
    if (resolveChallengeOutcome()) return;
    if (sunGoal_ > 0) {
        if (collectedSuns_ >= sunGoal_) {
            status_ = "won";
            event("level_won", Json{{"tick", tick_}, {"collectedSuns", collectedSuns_}});
        } else if (tick_ >= sunDeadline_) {
            status_ = "lost";
            event("level_lost", Json{{"tick", tick_}, {"reason", "sun_deadline"}});
        }
        return;
    }
    // A1 (T80): the vasebreaker win condition. Everything the level holds has to be smashed and the
    // zombies the vases let out have to be gone; a leak still ends the run through the ordinary
    // `lost` path in `tickZombies`, which is why that branch is not repeated here.
    if (vasebreaker_) {
        if (!vases_.empty() || !pendingSpawns_.empty() || !zombies_.empty()) return;
        if (vaseBossWithSeedBank() && (!bossSpawned_ || !spawnerQueue_.empty())) return;
        if (!finishMutatorObjectives()) return;
        status_ = "won";
        event("level_won", Json{{"tick", tick_}, {"spawned", spawned_}, {"killed", killed_},
                                {"vases", vaseTally_.broke}});
        return;
    }
    // `allSpawned()` already implies the director's cursor passed the last tick;
    // the old extra `tick_ + flush < lastTick` guard could never be true and only
    // looked like a rule. What still has to drain is the deferred spawn queue and
    // the zombie list itself.
    if (!director_.allSpawned() || !pendingSpawns_.empty() || !spawnerQueue_.empty()) return;
    if (!zombies_.empty()) return;
    if (std::any_of(volcanoStrikes_.begin(), volcanoStrikes_.end(),
                    [this](const VolcanoStrike& strike) { return strike.impactTick > tick_; })) return;
    if (challenge_ == ChallengeMode::duel || columnRelays() < columnGoal_) {
        status_ = "lost";
        event("level_lost", Json{{"tick", tick_}, {"reason", challenge_ == ChallengeMode::duel ?
                                                                   "duel_target" : "column_relay"}});
        return;
    }
    if (challengeCompleted_ < challengeTarget_) return;
    if (!finishMutatorObjectives()) return;
    status_ = "won";
    event("level_won", Json{{"tick", tick_}, {"spawned", spawned_}, {"killed", killed_}});
}

// ------------------------------------------------------------ plant builds ---
World::PlantStats World::plantStatsOf(const std::string& type) const {
    PlantStats stats;
    const auto it = catalog_.plants.find(type);
    if (it != catalog_.plants.end()) {
        stats.cost = static_cast<double>(it->second.cost);
        stats.hp = it->second.hp > 0 ? it->second.hp : 300.0;
        stats.recharge = it->second.cooldown > 0 ? it->second.cooldown : 5.0;
    } else {
        // The pack knows 339 original types while content names 147: a pack-only type still has
        // a cost, a hitpoint total and a recharge, so resolve them from the sheet.
        const content::PlantType* packed = catalog_.rules ? catalog_.rules->findPlant(type) : nullptr;
        if (packed == nullptr) return stats;
        stats.cost = packed->cost.value_or(100.0);
        stats.hp = packed->hitpoints.value_or(300.0);
        stats.recharge = packed->packetCooldown.value_or(5.0);
        if (stats.hp <= 0) stats.hp = 300.0;
        if (stats.recharge <= 0) stats.recharge = 5.0;
    }
    // B1 (T90): the sheet's per-level ladder, applied AFTER the lookup above and only through the
    // identity guard inside `leveledValue`. The guard compares the ladder's level-1 value with the
    // number just resolved, so at level 1 every column is rejected by construction and a run without
    // `--set-plant-level` returns exactly what it returned before this patch.
    const int level = plantLevel(type);
    if (level > 1) {
        if (const auto hp = leveledValue(type, "Hitpoints", level, stats.hp)) stats.hp = *hp;
        if (const auto cost = leveledValue(type, "Cost", level, stats.cost)) stats.cost = *cost;
        if (const auto recharge = leveledValue(type, "PacketCooldown", level, stats.recharge)) {
            stats.recharge = *recharge;
        }
    }
    return stats;
}

int World::plantLevel(const std::string& type) const {
    const auto found = plantLevels_.find(type);
    return found == plantLevels_.end() ? 1 : found->second;
}

int World::plantSunCost(const std::string& type) const {
    return static_cast<int>(std::llround(plantStatsOf(type).cost));
}

double World::plantPacketCooldown(const std::string& type) const {
    return plantStatsOf(type).recharge;
}

double World::levelDamage(const std::string& type, double current) const {
    const int level = plantLevel(type);
    if (level <= 1 || current <= 0.0) return current;
    if (const auto* definition = findPlant(type); definition != nullptr && definition->raw.is_object()) {
        const auto authored = definition->raw.find("damageByLevel");
        const auto index = static_cast<std::size_t>(level - 1);
        if (authored != definition->raw.end() && authored->is_array() && authored->size() > index &&
            authored->front().is_number() && authored->front().get<double>() == current &&
            authored->at(index).is_number()) return authored->at(index).get<double>();
    }
    const PlantLevelRow* row = PlantLevelTable::shared().find(type);
    if (row == nullptr || row->damageStat.empty()) return current;
    // The same identity guard the stats use: only the column that reproduces today's pack damage at
    // level 1 is allowed to move it. This is also what makes the call idempotent - a slot that
    // already carries a levelled number fails the check and is left alone rather than scaled twice.
    const std::optional<double> base = row->value(row->damageStat, 1);
    if (!base.has_value() || *base != current) return current;
    const std::optional<double> value = row->value(row->damageStat, level);
    return value.has_value() ? *value : current;
}

PlantEntity World::constructPlant(const std::string& type, int row, int col, bool chargeSun) {
    const PlantStats stats = plantStatsOf(type);
    const auto it = catalog_.plants.find(type);
    PlantEntity plant;
    plant.id = nextId_++;
    plant.type = type;
    if (it != catalog_.plants.end()) {
        plant.family = familyOf(it->second);
    } else {
        const std::string_view judged = plantFamilyFor(type);
        plant.family = judged.empty() ? "support" : std::string(judged);
        if (judged.empty()) noteUnwiredPlant(type);
    }
    plant.row = row;
    plant.col = col;
    plant.hp = stats.hp;
    plant.maxHp = stats.hp;
    plant.born = tick_;
    if (const auto* profile = catalog_.plantActionProfile(type)) {
        for (const auto& action : profile->actions) {
            ActionSlot slot;
            slot.kind = std::string(content::actionKindName(action.kind));
            slot.rawType = action.rawType;
            if (action.projectile) slot.projectileType = action.projectile->name;
            slot.trigger = action.trigger;
            slot.damage = action.damage.value_or(0);
            slot.splash = action.splashDamage.value_or(0);
            slot.conditions = {action.chillDuration.value_or(0), action.freezeDuration.value_or(0),
                               action.stunDuration.value_or(0)};
            slot.radius = action.explodeRadius.value_or(0);
            if (action.triggerRect) {
                slot.triggerWidth = action.triggerRect->width;
                slot.triggerHeight = action.triggerRect->height;
            }
            slot.cooldownTicks = static_cast<int>(ticksOf(action.cooldownMin.value_or(1.0)));
            slot.initialTicks = static_cast<int>(ticksOf(action.initialMin.value_or(0.0)));
            slot.remainingTicks = slot.initialTicks;
            slot.pierce = it != catalog_.plants.end() ? pierceOf(it->second.raw) : 0;
            plant.slots.push_back(slot);
        }
    }
    // Sun costs are integers in the pack (`Cost`); the double path only exists so the three
    // sources can share one variable. Round instead of truncating so a fractional cost never
    // quietly costs less than the sheet says. Fusion calls this without a balance check,
    // which is why the subtraction lives here rather than in `plant()`.
    const auto charged = static_cast<std::int64_t>(std::llround(stats.cost));
    if (chargeSun) {
        sun_ -= charged;
        // S6: the spend total lives next to the charge itself, so every path that costs sun
        // (planting and fusion) is counted exactly once. A conveyor card and a plant the level
        // laid down itself never reach here with `chargeSun == true`.
        sunSpent_ += charged;
    }
    return plant;
}

// ------------------------------------------------------- level mechanics (S5.13) ---
void World::layInitialField() {
    if (mechanics_ == nullptr) return;
    // C55: how many plants already stand on a cell. The sheet stacks protect targets on one square
    // (`egypt_74` three on (2,3), `lostcity_45` seven on (4,3)) and also places them on cells its
    // own `initialPlants` filled (`sky_31` puts a tallnut on five cells that already hold a
    // jalapeno or a bombardmint). Counting instead of looking for "the" plant is the whole fix.
    const auto stackAt = [this](int row, int col) {
        int depth = 0;
        for (const auto& plant : plants_) {
            if (plant.row == row && plant.col == col) ++depth;
        }
        return depth;
    };
    const auto place = [this, &stackAt](const InitialPlant& placement, bool isProtected) {
        if (!inBounds(placement.gridY, placement.gridX)) return;
        if (gridItemAt(placement.gridY, placement.gridX) != nullptr) {
            // A gravestone or a puddle is not a plant: nothing may stand on it, protect target or
            // not. This is the only remaining reason a protect target goes unplaced.
            if (isProtected) {
                ++unplacedProtectedPlants_;
                event("protect_plant_unplaced", Json{{"level", level_.id},
                                                     {"plant", placement.plant},
                                                     {"row", placement.gridY},
                                                     {"col", placement.gridX}});
            }
            return;
        }
        const int depth = stackAt(placement.gridY, placement.gridX);
        // The level's own `initialPlants` keep the old rule - one plant per cell - so no non-protect
        // level changes shape. Only the protect sheet may stack, and only up to the bound.
        if ((!isProtected && depth > 0) || depth >= kMaxProtectStack) {
            if (isProtected) {
                ++unplacedProtectedPlants_;
                event("protect_plant_unplaced", Json{{"level", level_.id},
                                                     {"plant", placement.plant},
                                                     {"row", placement.gridY},
                                                     {"col", placement.gridX}});
            }
            return;
        }
        PlantEntity plant = constructPlant(placement.plant, placement.gridY, placement.gridX, false);
        plant.protectedPlant = isProtected;
        plant.stackDepth = depth;
        plants_.push_back(plant);
        ++initialPlantsLaid_;
        if (isProtected) ++protectedPlants_;
        event(isProtected ? "protect_plant_placed" : "initial_plant",
              Json{{"type", plant.type}, {"row", plant.row}, {"col", plant.col}, {"id", plant.id}});
    };
    for (const InitialPlant& placement : mechanics_->initialPlants) place(placement, false);
    // The protect mission's targets are part of the opening board even when `initialPlants` did
    // not name them (`beach_14` names them in both, `dark_*` levels often only here).
    for (const InitialPlant& placement : mechanics_->protect.plants) place(placement, true);
    // C55: a sheet may still ask for more survivors than its list holds. Fill the gap by stacking
    // more of the same protect plants on the cells the sheet already chose, in board order, until
    // the ask is met or every chosen cell is at `kMaxProtectStack`. Only when even that cannot reach
    // the ask does the requirement get clamped - and then it is reported, not silently relaxed.
    protectRequested_ = mechanics_->protect.requiredSurvivors();
    if (protectRequested_ > protectedPlants_) {
        bool grew = true;
        while (protectedPlants_ < protectRequested_ && grew) {
            grew = false;
            for (int row = 0; row < rows_ && protectedPlants_ < protectRequested_; ++row) {
                for (int col = 0; col < cols_ && protectedPlants_ < protectRequested_; ++col) {
                    if (gridItemAt(row, col) != nullptr) continue;
                    const PlantEntity* deepest = nullptr;
                    int depth = 0;
                    for (const auto& plant : plants_) {
                        if (plant.row != row || plant.col != col) continue;
                        ++depth;
                        if (plant.protectedPlant) deepest = &plant;
                    }
                    if (deepest == nullptr || depth >= kMaxProtectStack) continue;
                    PlantEntity extra = constructPlant(deepest->type, row, col, false);
                    extra.protectedPlant = true;
                    extra.stackDepth = depth;
                    plants_.push_back(extra);
                    ++initialPlantsLaid_;
                    ++protectedPlants_;
                    grew = true;
                    event("protect_plant_stacked",
                          Json{{"type", extra.type}, {"row", row}, {"col", col},
                               {"depth", depth}, {"id", extra.id}});
                }
            }
        }
    }
    // T59's report, kept: the gap is now zero on every shipped level (C55 lands the sheet's own
    // stacks) and only reappears on a board whose cells are blocked by grid items.
    if (protectRequested_ > protectedPlants_) {
        protectCapacityShortfall_ = protectRequested_ - protectedPlants_;
        protectClamped_ = true;
        event("protect_requirement_clamped", Json{{"level", level_.id},
                                                  {"must", protectRequested_},
                                                  {"placed", protectedPlants_}});
        event("protect_capacity_shortfall", Json{{"level", level_.id},
                                                 {"placed", protectedPlants_},
                                                 {"must", protectRequested_},
                                                 {"delta", protectCapacityShortfall_}});
    }
    for (const GridItemPlacement& placement : mechanics_->initialGridItems) {
        addGridItem(placement.item, placement.gridY, placement.gridX);
    }
    if (mechanics_->hasConveyor()) setupConveyor();
}

EntityId World::addGridItem(const std::string& type, int row, int col) {
    if (!inBounds(row, col)) return 0;
    const bool frostPlate = options_.laneVariants && level_.id == "lunarrainbowmarket_63" && type == "traptile_1";
    if (!frostPlate && (plantAt(row, col) != nullptr || gridItemAt(row, col) != nullptr)) return 0;
    GridItemEntity item;
    item.id = nextId_++;
    item.type = frostPlate ? std::string(marketFrostPlate) : type;
    item.row = row;
    item.col = col;
    // The default Egypt, tutorial and dark gravestone sheets and both reward variants declare 700.
    const bool standardGrave = type == "gravestone_egypt" || type == "gravestone_tutorial" ||
                               type == "gravestone_dark" || type == "gravestoneSunOnDestruction" ||
                               type == "gravestonePlantfoodOnDestruction";
    item.hp = standardGrave ? 700.0 : tuning::kGridItemHitPoints;
    if (options_.laneVariants && marketCrateOf(type)) {
        if (moldAt(row, col) || vaseAt(row, col) || cartAt(row, col)) return 0;
        item.hp = kMarketCrateHp;
        item.expires = tick_ + ticksOf(kMarketCrateLifetime);
    }
    item.maxHp = item.hp;
    gridItems_.push_back(item);
    event("grid_item_spawned", Json{{"id", item.id}, {"type", item.type}, {"row", row}, {"col", col}});
    return item.id;
}

void World::damageGridItem(GridItemEntity& item, double amount) {
    if (!item.alive || item.type == "mold" || item.type == "market_crater" || item.type == marketFrostPlate ||
        (item.expires != 0 && tick_ >= item.expires) || amount <= 0.0) return;
    item.hp -= amount;
    if (item.hp > 0) return;
    item.hp = 0;
    item.alive = false;
    event("grid_item_destroyed", Json{{"id", item.id}, {"type", item.type}, {"row", item.row}, {"col", item.col}});
    if (item.expires != 0 && marketCrateOf(item.type)) {
        pendingMarketCrates_.push_back(item);
    } else if (item.type == "gravestoneSunOnDestruction") {
        constexpr int amount = 100;
        if (spawnSun(centerOf(item.col), item.row, amount, false) != 0) {
            event("grid_item_reward", Json{{"id", item.id}, {"kind", "sun"}, {"amount", amount}});
        }
    } else if (item.type == "gravestonePlantfoodOnDestruction" && dropPlantFood(item.row, centerOf(item.col), true)) {
        event("grid_item_reward", Json{{"id", item.id}, {"kind", "plantfood"}, {"amount", 1}});
    }
}

bool World::marketEffectActive(MarketEffect effect) const {
    return marketEffects_[static_cast<std::size_t>(effect)] > tick_;
}

double World::marketPlantDamage() const {
    const double bonus = marketEffectActive(MarketEffect::damageUp) ? 1.45 : 1.0;
    return marketEffectActive(MarketEffect::damageDown) ? bonus * 0.72 : bonus;
}

void World::tickMarketAlly(ZombieEntity& ally) {
    if (tick_ >= ally.marketAllyUntil) {
        removeZombie(ally.id);
        return;
    }
    ZombieEntity* closest = nullptr;
    for (auto& enemy : zombies_) {
        if (!enemy.alive || enemy.row != ally.row || enemy.marketAllyUntil != 0 ||
            enemy.supportSpirit || enemy.bossOwner != 0 || enemy.airborne(tick_)) continue;
        if (enemy.x < ally.x - 0.3 || (closest != nullptr && enemy.x >= closest->x)) continue;
        closest = &enemy;
    }
    if (closest && closest->x - ally.x <= 0.95) {
        if (tick_ < ally.nextSpecialTick) return;
        ally.nextSpecialTick = tick_ + ticksOf(0.6);
        damageZombie(closest->id, 180.0, false, true, true);
        event("market_ally_strike", Json{{"id", ally.id}, {"target", closest->id}});
        return;
    }
    ally.x = std::min(ally.x + 0.9 * stepSeconds, static_cast<double>(cols_) + 0.4);
}

void World::applyMarketCrate(const GridItemEntity& crate) {
    const auto* rule = marketCrateOf(crate.type);
    if (rule == nullptr) return;
    std::mt19937 rng(seed_ ^ static_cast<std::uint32_t>(crate.id) ^ 0x11c7b0a9u);
    if (rule->effect == MarketEffect::mystery) rule = &kMarketCrates[rng() % (kMarketCrates.size() - 1)];
    event("market_crate_opened", Json{{"id", crate.id}, {"type", crate.type}, {"effect", rule->type},
                                     {"row", crate.row}, {"col", crate.col}});
    const auto enemy = [this](const ZombieEntity& zombie) {
        return zombie.alive && !zombie.supportSpirit && zombie.marketAllyUntil == 0 &&
               !zombie.airborne(tick_) && zombie.bossOwner == 0;
    };
    switch (rule->effect) {
    case MarketEffect::sun:
        addSunToBank(kMarketCrateSunReward);
        break;
    case MarketEffect::barrage:
        for (const auto& zombie : zombies_) {
            if (enemy(zombie)) damageZombie(zombie.id, zombie.isBoss ? 500.0 : 1000.0, false, true, true);
        }
        break;
    case MarketEffect::allies: {
        std::vector<ZombieEntity*> choices;
        for (auto& zombie : zombies_) {
            if (enemy(zombie) && !zombie.isBoss) choices.push_back(&zombie);
        }
        std::ranges::sort(choices, [](const ZombieEntity* a, const ZombieEntity* b) {
            return std::tie(a->x, a->id) < std::tie(b->x, b->id);
        });
        const auto count = std::min<std::size_t>(3, choices.size());
        for (std::size_t i = 0; i < count; ++i) {
            auto& ally = *choices[i];
            ally.marketAllyUntil = tick_ + ticksOf(8.0);
            ally.nextSpecialTick = tick_;
            ally.rangedImpactTick = ally.smashImpactTick = 0;
            ally.target = 0;
            ally.state = ZombieState::walking;
            event("market_ally_joined", Json{{"id", ally.id}, {"row", ally.row}, {"x", ally.x}});
        }
        break;
    }
    case MarketEffect::craters: {
        std::vector<std::pair<int, int>> cells;
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const auto* plant = plantAt(row, col);
                if ((plant && plant->protectedPlant) || moldAt(row, col) || gridItemAt(row, col) ||
                    cartAt(row, col) || vaseAt(row, col)) continue;
                cells.emplace_back(row, col);
            }
        }
        std::shuffle(cells.begin(), cells.end(), rng);
        const auto count = std::min<std::size_t>(3, cells.size());
        for (std::size_t i = 0; i < count; ++i) {
            const auto [row, col] = cells[i];
            if (const auto* plant = plantAt(row, col); plant != nullptr) removePlant(plant->id);
            for (const auto& zombie : zombies_) {
                if (enemy(zombie) && !zombie.isBoss && zombie.row == row &&
                    std::abs(zombie.x - centerOf(col)) <= 0.5) {
                    damageZombie(zombie.id, 900.0, true, true);
                }
            }
            if (addGridItem("market_crater", row, col) != 0) {
                gridItemAt(row, col)->expires = tick_ + ticksOf(10.0);
            }
        }
        break;
    }
    default:
        marketEffects_[static_cast<std::size_t>(rule->effect)] = tick_ + ticksOf(kMarketEffectSeconds);
        break;
    }
}

void World::tickMarketCrates() {
    for (auto& item : gridItems_) {
        if (!item.alive) continue;
        if (item.type == marketFrostPlate && tick_ % ticksOf(5.0) == item.id % ticksOf(5.0)) {
            int affected = 0;
            if (auto* plant = plantAt(item.row, item.col)) {
                plant->chilledUntil = std::max(plant->chilledUntil, tick_ + ticksOf(1.0));
                ++affected;
            }
            for (auto& zombie : zombies_) {
                if (!zombie.alive || zombie.supportSpirit || zombie.marketAllyUntil != 0 ||
                    zombie.row != item.row || std::abs(zombie.x - centerOf(item.col)) > 0.5) continue;
                applyZombieConditions(zombie, ZombieConditions{.chill = 1.8});
                ++affected;
            }
            if (affected > 0) event("market_frost_pulse", Json{{"row", item.row}, {"col", item.col},
                                                             {"affected", affected}});
        }
        if (item.expires == 0 || tick_ < item.expires) continue;
        item.alive = false;
        if (marketCrateOf(item.type)) {
            event("market_crate_removed", Json{{"id", item.id}, {"reason", "expiry"}});
        }
    }
    // Impact code visits the grid vector. Resolve effects after its iterators are gone.
    for (const auto& crate : pendingMarketCrates_) applyMarketCrate(crate);
    pendingMarketCrates_.clear();
}

std::string World::openMarketCrate(int row, int col) {
    if (finished()) return "level finished";
    if (paused_ || lastStandWaiting_) return "battle not running";
    auto* item = gridItemAt(row, col);
    if (item == nullptr || item->expires <= tick_ || !marketCrateOf(item->type)) return "no market crate";
    if (sun_ < kMarketCrateOpenSun) return "not enough sun";
    sun_ -= kMarketCrateOpenSun;
    sunSpent_ += kMarketCrateOpenSun;
    event("market_crate_purchased", Json{{"id", item->id}, {"row", row}, {"col", col},
                                        {"sunCost", kMarketCrateOpenSun}});
    damageGridItem(*item, item->hp);
    return {};
}

void World::spawnGravestonesForWave(std::size_t wave) {
    if (mechanics_ == nullptr || mechanics_->gravestones.empty()) return;
    const int asInt = static_cast<int>(wave);
    if (asInt <= gravestonesServedWave_) return;
    gravestonesServedWave_ = asInt;
    std::optional<std::mt19937> placementRng;
    for (const GravestoneWave& drop : mechanics_->gravestones) {
        if (drop.wave != asInt) continue;
        if (!drop.destroyTypes.empty()) {
            int removed = 0;
            for (auto& item : gridItems_) {
                if (!item.alive || std::find(drop.destroyTypes.begin(), drop.destroyTypes.end(), item.type) ==
                                       drop.destroyTypes.end()) continue;
                if (item.expires != 0 && marketCrateOf(item.type)) {
                    item.alive = false;
                    event("market_crate_removed", Json{{"id", item.id}, {"reason", "wave"}});
                } else {
                    damageGridItem(item, item.hp);
                }
                if (!item.alive) ++removed;
            }
            event("grid_item_wave_clear", Json{{"wave", asInt}, {"removed", removed}});
        }
        for (const GridItemPlacement& placement : drop.positions) {
            if (placement.item == volcanoItem && options_.laneVariants) {
                queueVolcanoStrike(asInt, placement.gridY, placement.gridX);
            } else {
                addGridItem(placement.item, placement.gridY, placement.gridX);
            }
        }
        if (!drop.region) continue;
        const GridItemRegion& region = *drop.region;
        std::vector<std::pair<int, int>> cells;
        for (int row = region.row; row < rows_ && row - region.row < region.height; ++row) {
            for (int col = region.col; col < cols_ && col - region.col < region.width; ++col) {
                cells.emplace_back(row, col);
            }
        }
        // Sample distinct cells on a wave-specific seed so placements leave the zombie RNG independent.
        if (!placementRng) placementRng.emplace(seed_ ^ static_cast<std::uint32_t>(asInt) ^ 0xa1881327u);
        for (const auto& item : region.drops) {
            if (!options_.laneVariants && marketCrateOf(item.type)) continue;
            for (int placed = 0; placed < item.count && !cells.empty();) {
                const auto index = (*placementRng)() % cells.size();
                const auto [row, col] = cells[index];
                cells[index] = cells.back();
                cells.pop_back();
                if (item.type == volcanoItem) {
                    if (options_.laneVariants) {
                        if (queueVolcanoStrike(asInt, row, col)) ++placed;
                    } else {
                        event("volcano_targeted", Json{{"wave", asInt}, {"row", row}, {"col", col}});
                        ++placed;
                    }
                } else if (!moldAt(row, col) && !vaseAt(row, col) && !cartAt(row, col) &&
                           addGridItem(item.type, row, col) != 0) {
                    ++placed;
                }
            }
        }
    }
}

bool World::queueVolcanoStrike(int wave, int row, int col) {
    if (!inBounds(row, col)) return false;
    const auto impactTick = tick_ + volcanoWarningTicks;
    if (std::any_of(volcanoStrikes_.begin(), volcanoStrikes_.end(), [=](const VolcanoStrike& strike) {
            return strike.row == row && strike.col == col && strike.impactTick == impactTick;
        })) return false;
    volcanoStrikes_.push_back({row, col, wave, tick_, impactTick, impactTick + volcanoFlashTicks});
    event("volcano_targeted", Json{{"wave", wave}, {"row", row}, {"col", col}, {"impactTick", impactTick}});
    return true;
}

void World::tickVolcanoStrikes() {
    for (const auto& strike : volcanoStrikes_) {
        if (strike.impactTick != tick_) continue;
        int plantsHit = 0;
        for (const auto& plant : plants_) {
            if (!plant.alive || plant.row != strike.row || plant.col != strike.col || plant.protectedPlant) continue;
            damagePlant(plant.id, volcanoPlantDamage);
            ++plantsHit;
        }
        event("volcano_impact", Json{{"wave", strike.wave}, {"row", strike.row}, {"col", strike.col},
                                      {"plantsHit", plantsHit}});
    }
    std::erase_if(volcanoStrikes_, [this](const VolcanoStrike& strike) { return strike.visibleUntil <= tick_; });
}

void World::setupConveyor() {
    const auto& spec = mechanics_->conveyor;
    conveyorPool_ = spec.slots;
    if (!options_.laneVariants) {
        for (const auto& change : spec.changes)
            conveyorPool_.insert(conveyorPool_.end(), change.add.begin(), change.add.end());
    } else {
        if (conveyorPool_.empty()) {
            // These boards have no opening table. Use the earliest group as the opening
            // supply, so the player has cards before the first wave enters.
            for (const auto& change : spec.changes) {
                if (!change.add.empty() && change.wave >= 0 &&
                    (conveyorOpeningWave_ < 0 || change.wave < conveyorOpeningWave_))
                    conveyorOpeningWave_ = change.wave;
            }
            for (const auto& change : spec.changes) {
                if (change.wave == conveyorOpeningWave_ && conveyorOpeningWave_ > 0)
                    conveyorPool_.insert(conveyorPool_.end(), change.add.begin(), change.add.end());
            }
        }
        // Authored PC supply gives a few support-only boards a sustainable opening.
        if (!level_.pcConveyorSupply.empty()) {
            const auto start = conveyorPool_.size();
            for (const auto& [plant, weight] : level_.pcConveyorSupply) {
                if (catalog_.plants.contains(plant)) conveyorPool_.push_back({plant, weight, false});
            }
            if (start < conveyorPool_.size()) {
                const auto opening = std::max_element(conveyorPool_.begin() + start, conveyorPool_.end(),
                    [](const auto& a, const auto& b) { return a.weight < b.weight; });
                conveyorCards_.push_back(opening->plant);
                conveyorBoosts_.push_back(false);
            }
        }
        applyConveyorWave(0);
    }
    if (conveyorCards_.empty()) refillConveyor();
}

void World::applyConveyorWave(int wave) {
    if (!options_.laneVariants || !conveyorLevel()) return;
    for (const auto& change : mechanics_->conveyor.changes) {
        if (change.wave != wave) continue;
        std::erase_if(conveyorPool_, [&](const auto& slot) {
            return std::find(change.remove.begin(), change.remove.end(), slot.plant) != change.remove.end();
        });
        if (wave != conveyorOpeningWave_ || wave == 0)
            conveyorPool_.insert(conveyorPool_.end(), change.add.begin(), change.add.end());
        event("conveyor_pool_changed", Json{{"wave", wave}, {"pool", conveyorPool_.size()}});
    }
    if (conveyorCards_.size() < static_cast<std::size_t>(tuning::kConveyorHandSize)) refillConveyor();
}

void World::refillConveyor() {
    if (conveyorPool_.empty()) return;
    const auto handSize = static_cast<std::size_t>(tuning::kConveyorHandSize);
    while (conveyorCards_.size() < handSize) {
        int total = 0;
        for (const ConveyorSlotRow& slot : conveyorPool_) total += static_cast<int>(slot.weight * 100.0 + 0.5);
        if (total <= 0) return;
        std::uniform_int_distribution<int> dist(0, total - 1);
        int pick = dist(conveyorRng_);
        for (const ConveyorSlotRow& slot : conveyorPool_) {
            const int weight = static_cast<int>(slot.weight * 100.0 + 0.5);
            if (pick < weight) {
                conveyorCards_.push_back(slot.plant);
                conveyorBoosts_.push_back(options_.laneVariants && slot.boosted);
                break;
            }
            pick -= weight;
        }
    }
    event("conveyor_dealt", Json{{"cards", conveyorCards_}, {"hand", conveyorCards_.size()}});
}

bool World::isConveyorTool(std::string_view type) const {
    return options_.laneVariants && conveyorLevel() &&
           (bowlingPacket(type) != nullptr || packetRelayGroup(type) != 0);
}

bool World::canUseConveyorTool(std::string_view type, int row, int col) const {
    return isConveyorTool(type) && inBounds(row, col) && !moldAt(row, col) &&
           !vaseAt(row, col) && std::none_of(carts_.begin(), carts_.end(), [row, col](const auto& cart) {
               return cart.alive && cart.row == row && cart.col == col;
           }) && std::none_of(gridItems_.begin(), gridItems_.end(), [row, col](const auto& item) {
               return item.alive && item.row == row && item.col == col;
           });
}

int World::relayTileGroup(int row, int col) const {
    const auto found = relayTiles_.find({row, col});
    return found == relayTiles_.end() ? 0 : found->second;
}

std::string World::plantFromConveyor(const std::string& type, int row, int col, RailCartEntity* cart) {
    if (!inBounds(row, col)) return "cell out of bounds";
    const bool tool = isConveyorTool(type);
    if (tool ? !canUseConveyorTool(type, row, col) :
               !cart && (plantAt(row, col) || gridItemAt(row, col) || moldAt(row, col))) return "cell occupied";
    const auto card = std::find(conveyorCards_.begin(), conveyorCards_.end(), type);
    if (card == conveyorCards_.end()) return "not on the conveyor";
    if (tool) {
        if (const auto* packet = bowlingPacket(type)) {
            if (spawnShot(row, centerOf(col), packet->damage, packet->projectile, packet->pierce, packet->splash) == 0)
                return "too many projectiles";
        } else {
            relayTiles_.insert_or_assign({row, col}, packetRelayGroup(type));
        }
        event("conveyor_tool_used", Json{{"type", type}, {"row", row}, {"col", col}});
    }
    const auto index = card - conveyorCards_.begin();
    const bool boosted = conveyorBoosts_[static_cast<std::size_t>(index)];
    conveyorBoosts_.erase(conveyorBoosts_.begin() + index);
    conveyorCards_.erase(card);
    if (tool) {
        refillConveyor();
        return {};
    }
    PlantEntity plant = constructPlant(type, row, col, false);
    plants_.push_back(plant);
    // The belt is the economy: no sun, no recharge, and the hand refills itself afterwards.
    Json placement{{"type", type}, {"row", row}, {"col", col}, {"id", plant.id}, {"conveyor", true}};
    if (cart) {
        cart->plant = plant.id;
        placement["cart"] = cart->id;
    }
    event("planted", std::move(placement));
    if (boosted) (void)feed(plant.id);
    refillConveyor();
    return {};
}

// ----------------------------------------------------- T66 special spawners ---
void World::scheduleSpawnersForWave(int wave) {
    if (mechanics_ == nullptr || wave <= 0 || wave <= spawnerServedWave_) return;
    for (const SpawnerSpec& spec : mechanics_->spawners) {
        // A portal is not a generator: it reroutes the wave's own spawns (see `tickWaves`), so
        // there is nothing for it to queue here.
        if (spec.kind == SpawnerKind::portal) continue;
        for (const SpawnerRow& row : spec.rows) {
            if (row.wave <= spawnerServedWave_ || row.wave > wave) continue;
            scheduleSpawnerRow(row);
        }
    }
    spawnerServedWave_ = wave;
}

void World::scheduleSpawnerRow(const SpawnerRow& row) {
    // This grid action repeats a weather marker. It contains no combat enemies.
    if (options_.laneVariants && row.kind == SpawnerKind::grid && row.alias == "FoggyEvent2" &&
        !row.zombies.empty() && std::all_of(row.zombies.begin(), row.zombies.end(),
            [](const SpawnerZombie& spawn) { return spawn.type == "fog2"; })) {
        fogBankEnd_ = tick_ + ticksOf(tuning::kFogBankSeconds);
        event("fog_bank_started", Json{{"wave", row.wave}, {"untilTick", fogBankEnd_}});
        return;
    }
    if (row.kind == SpawnerKind::spider) {
        if (!row.waveStartMessage.empty()) {
            event("airdrop_warning", Json{{"wave", row.wave}, {"message", row.waveStartMessage}});
        }
        if (row.count <= 0 || row.zombies.empty()) return;
        const int first = row.columnStart >= 0 ? row.columnStart : cols_ - 1;
        const int last = row.columnEnd >= 0 ? row.columnEnd : first;
        const int low = clampInt(std::min(first, last), 0, cols_ - 1);
        const int high = clampInt(std::max(first, last), 0, cols_ - 1);
        const int groupSize = std::max(row.groupSize, 1);
        const auto& type = row.zombies.front().type;
        for (int index = 0; index < row.count; ++index) {
            const int targetRow = spawnerRowFor(row);
            const int targetCol = low + static_cast<int>(spawnerRng_() % static_cast<unsigned>(high - low + 1));
            const double delay = row.betweenGroups * static_cast<double>(index / groupSize);
            queueSpawnerZombie(spawnerKindName(row.kind), type, targetRow, centerOf(targetCol), delay, row.fallSeconds);
        }
        return;
    }
    // `spawners.dino`: the sheet names no zombie and no damage, only the row a dinosaur walks
    // down and how long it takes. Letting it eat the lawn would be invented damage, so the sweep
    // is an event and still counts as the arrival it is.
    if (row.kind == SpawnerKind::dino) {
        const int target = spawnerRowFor(row);
        ++spawnerSpawned_[spawnerKindName(row.kind)];
        event("dino_sweep", Json{{"wave", row.wave}, {"row", target},
                                 {"seconds", row.betweenGroups}, {"level", level_.id}});
        return;
    }
    std::vector<SpawnerZombie> pool = row.zombies;
    int count = static_cast<int>(pool.size());
    std::string_view marketSpirit;
    if (options_.laneVariants && pool.empty() && row.kind == SpawnerKind::beach) {
        if (row.alias == "SpiritRedSpawner") marketSpirit = "spirit_red";
        else if (row.alias == "SpiritGreenSpawner") marketSpirit = "spirit_green";
        else if (row.alias == "SpiritCyanSpawner") marketSpirit = "spirit_cyan";
        else if (row.alias == "SpiritWhiteSpawner") marketSpirit = "spirit_white";
    }
    if (!marketSpirit.empty()) {
        pool.push_back(SpawnerZombie{std::string(marketSpirit), row.row});
        count = std::max(1, row.count > 0 ? row.count : row.groupSize);
    } else if (pool.empty() && row.kind == SpawnerKind::beach) {
        // `spawners.beach` names no type at all: the tide brings in whatever that wave was already
        // sending, so the level's own wave pool is the only source the sheets give. The row's
        // `zombieCount`/`groupSize` say how many of them come in this way.
        const auto index = static_cast<std::size_t>(row.wave - 1);
        if (index < level_.waves.size()) {
            for (const ZombieSpawn& entry : level_.waves[index].zombies) {
                pool.push_back(SpawnerZombie{entry.type, entry.row.value_or(-1)});
            }
        }
        if (pool.empty()) {
            // No pool to take from: this row cannot be honoured without inventing zombies.
            mechanicUnknown_["spawners.beach.notypes"] += 1;
            event("spawner_row_skipped", Json{{"kind", spawnerKindName(row.kind)}, {"wave", row.wave},
                                              {"level", level_.id}, {"reason", "no zombie pool"}});
            return;
        }
        count = row.count > 0 ? row.count : row.groupSize;
        if (count <= 0) count = 1;
    } else if (pool.empty()) {
        return;
    }
    std::vector<const GridItemEntity*> gridOrigins;
    if (!row.gridSourceTypes.empty()) {
        for (const auto& item : gridItems_) {
            if (item.alive && std::find(row.gridSourceTypes.begin(), row.gridSourceTypes.end(), item.type) !=
                                  row.gridSourceTypes.end()) {
                gridOrigins.push_back(&item);
            }
        }
    }
    // This seasonal trap names an iceblock as its only source. The frost plates are terrain,
    // so they never turn a missing iceblock into a cannon deployment at the regular entry.
    const bool requiresIceblock = options_.laneVariants && level_.id == "lunarrainbowmarket_63" &&
        row.kind == SpawnerKind::grid &&
        std::ranges::find(row.gridSourceTypes, "planttarget_iceblock") != row.gridSourceTypes.end();
    int skipped = 0;
    for (int index = 0; index < count; ++index) {
        const SpawnerZombie& zombie = pool[static_cast<std::size_t>(index) % pool.size()];
        const GridItemEntity* origin = nullptr;
        if (!gridOrigins.empty()) {
            const std::size_t start = gridOrigins.size() == 1 ? 0 : spawnerRng_() % gridOrigins.size();
            for (std::size_t offset = 0; offset < gridOrigins.size(); ++offset) {
                const auto* item = gridOrigins[(start + offset) % gridOrigins.size()];
                if (zombie.row < 0 || item->row == zombie.row) {
                    origin = item;
                    break;
                }
            }
        }
        if (origin == nullptr && (row.requiresGridSource || requiresIceblock)) {
            ++skipped;
            continue;
        }
        // A spawner row may pin each zombie's row (ground/fish/storm do); when it does not, the
        // arrival is drawn from the spawner generator so a level's first run is not the only run.
        const int target = origin ? origin->row : zombie.row >= 0 ? zombie.row : spawnerRowFor(row);
        const double x = origin ? centerOf(origin->col) : spawnerColumnFor(row);
        if (origin != nullptr) {
            event("grid_spawner_origin", Json{{"id", origin->id}, {"type", origin->type}, {"row", target},
                                              {"col", origin->col}, {"alias", row.alias}, {"wave", row.wave}});
        }
        double delay = 0.0;
        if (row.kind == SpawnerKind::grid) delay = row.waitSeconds * static_cast<double>(index);
        else if (row.kind == SpawnerKind::storm) {
            delay = row.betweenGroups * static_cast<double>(index / std::max(row.groupSize, 1));
        }
        queueSpawnerZombie(spawnerKindName(row.kind), zombie.type, target, x, delay);
    }
    if (skipped > 0) {
        event("spawner_row_skipped", Json{{"kind", spawnerKindName(row.kind)}, {"wave", row.wave},
                                          {"level", level_.id}, {"alias", row.alias}, {"count", skipped},
                                          {"reason", "no matching grid source"}});
    }
}

void World::tickSpawners() {
    if (spawnerQueue_.empty()) return;
    std::vector<QueuedSpawner> keep;
    keep.reserve(spawnerQueue_.size());
    for (const QueuedSpawner& queued : spawnerQueue_) {
        if (queued.dueTick > tick_) {
            keep.push_back(queued);
            continue;
        }
        if (!spawnZombieAt(queued.type, queued.row, queued.x)) {
            ++rejectedSpawns_;
            event("spawner_spawn_rejected", Json{{"kind", queued.kind}, {"type", queued.type},
                                                 {"row", queued.row}});
            continue;
        }
        if (queued.fallTicks > 0) zombies_.back().airborneUntil = tick_ + queued.fallTicks;
        ++spawnerSpawned_[queued.kind];
        event("spawner_spawn", Json{{"kind", queued.kind}, {"type", queued.type},
                                    {"row", queued.row}, {"x", queued.x}});
    }
    spawnerQueue_ = std::move(keep);
}

void World::queueSpawnerZombie(const std::string& kind, const std::string& type, int row, double x,
                               double delaySeconds, double fallSeconds) {
    QueuedSpawner queued;
    queued.dueTick = tick_ + ticksOf(delaySeconds > 0.0 ? delaySeconds : 0.0);
    queued.kind = kind;
    queued.type = type;
    queued.row = row;
    queued.x = x;
    queued.fallTicks = ticksOf(std::max(0.0, fallSeconds));
    spawnerQueue_.push_back(queued);
}

int World::spawnerRowFor(const SpawnerRow& row) {
    if (rows_ <= 0) return 0;
    if (row.row >= 0) return std::min(row.row, rows_ - 1);
    // Never the wave RNG: a storm must not reshuffle the wave schedule of the level it hits.
    const auto draw = static_cast<unsigned>(spawnerRng_() % static_cast<unsigned>(rows_));
    return static_cast<int>(draw);
}

double World::spawnerColumnFor(const SpawnerRow& row) {
    int col = row.columnEnd >= 0 ? row.columnEnd : row.columnStart;
    if (col < 0) return static_cast<double>(cols_) + 0.6;
    if ((row.kind == SpawnerKind::storm || row.kind == SpawnerKind::ground) && row.columnStart >= 0) {
        const int low = std::min(std::min(row.columnStart, col), cols_ - 1);
        const int high = std::min(std::max(row.columnStart, col), cols_ - 1);
        if (low < high) col = std::uniform_int_distribution<int>{low, high}(spawnerRng_);
    }
    if (col >= cols_) col = cols_ - 1;
    return centerOf(col);
}

int World::mechanicUnknownInstances() const {
    int total = 0;
    for (const auto& [kind, count] : mechanicUnknown_) total += count;
    return total;
}

// ------------------------------------------------------------ player input ---
std::string World::plant(const std::string& type, int row, int col) {
    if (finished()) return "level finished";
    if (sunGoal_ > 0) return "collection trial has no cards";
    if (isConveyorTool(type)) return plantFromConveyor(type, row, col);
    const auto it = catalog_.plants.find(type);
    // 147 plants carry a content entry; the pack knows 339 original types. A
    // pack-only type is real data, so plant it with the pack's cost/hitpoints
    // and the family table's judgement instead of refusing it.
    const content::PlantType* packed = catalog_.rules ? catalog_.rules->findPlant(type) : nullptr;
    if (it == catalog_.plants.end() && packed == nullptr) return "unknown plant: " + type;
    if (plants_.size() >= static_cast<std::size_t>(tuning::kMaxPlants)) return "too many plants";
    // S5.13: a conveyor level has no seed bank. The cards come off the belt, cost no sun and
    // ignore both the deck list and the recharge table, but only a card that is actually in the
    // hand can be played - so a script that planted with sun still works (nothing is charged),
    // while planting something the belt never dealt is refused instead of being silently free.
    if (conveyorLevel()) return plantFromConveyor(type, row, col);
    // A1 (T80): a vasebreaker board has no seed bank either. The only plants that reach the lawn are
    // the ones a plant vase hands over (`plantVaseCard`), so buying is refused instead of quietly
    // charging sun for a card the mode does not have.
    if (vasebreaker_ && !vaseBossWithSeedBank()) return "no seed bank";
    // The level deck is the authority on what may be planted; the legacy kernel
    // returned "not-in-deck" here and dropping that check let scripts and UI plant
    // anything at all, which also makes a replay's legality unverifiable.
    if (!level_.deck.empty() && std::find(level_.deck.begin(), level_.deck.end(), type) == level_.deck.end()) {
        return "not-in-deck";
    }
    if (!inBounds(row, col)) return "cell out of bounds";
    if (plantAt(row, col) || vaseAt(row, col)) return "cell occupied";
    // A grid item (gravestone, puddle) blocks the cell just like a plant does.
    if (gridItemAt(row, col) != nullptr || moldAt(row, col)) return "cell occupied";
    // S3/A2: a rail cart holds exactly one plant and the cell is the cart's. Planting into it
    // goes through `plantOnCart` (the view and the tests use that), so a plain `plant` on a cart
    // cell is refused instead of stacking a second plant on the same cell.
    if (cartAt(row, col) != nullptr) return "cell occupied";
    if (!lastStandWaiting_ && cooldown(type) > tick_) return "cooling down";

    const PlantStats stats = plantStatsOf(type);
    if (static_cast<double>(sun_) < stats.cost) return "not enough sun";

    PlantEntity plant = constructPlant(type, row, col);
    if (!lastStandWaiting_) cooldowns_[type] = tick_ + ticksOf(stats.recharge);
    plants_.push_back(plant);
    event("planted", Json{{"type", type}, {"row", row}, {"col", col}, {"id", plant.id}});
    applyGardenBoost(plant);
    return {};
}

std::string World::activatePlant(int row, int col) {
    if (finished()) return "level finished";
    if (paused_ || lastStandWaiting_) return "battle not running";
    auto* plant = plantAt(row, col);
    if (!options_.laneVariants || plant == nullptr || plant->type != "magnifyinggrass") {
        return "no plant ability";
    }
    if (plant->frozenUntil > tick_) return "plant frozen";
    if (plant->actionTimer > 1e-9) return "plant ability cooling down";
    const auto* def = findPlant(plant->type);
    if (def == nullptr || !def->raw.contains("extra")) return "no plant ability";
    const auto& extra = def->raw.at("extra");
    if (!extra.is_object()) return "no plant ability";
    const int cost = extra.value("sun_cost_per_shot", 0);
    if (cost <= 0) return "no plant ability";
    if (sun_ < cost) return "not enough sun";
    const auto projectile = def->raw.value("projectile", plant->type);
    const double damage = levelDamage(plant->type, def->damage) *
        (plant->plantFoodTicks > 0 ? tuning::kPlantFoodDamageScale : 1.0);
    if (!spawnShot(row, centerOf(col) + tuning::kShotStartOffsetCols, damage, projectile,
                   0, 0.0, {}, plant->id)) return "too many shots";
    sun_ -= cost;
    sunSpent_ += cost;
    plant->actionTimer = std::max(stepSeconds, def->interval);
    event("plant_ability", Json{{"plant", plant->id}, {"type", plant->type}, {"row", row},
                               {"col", col}, {"sunCost", cost}});
    return {};
}

bool World::shovel(int row, int col) {
    auto* plant = plantAt(row, col);
    if (plant) {
        // A protect mission's target is the objective, not a plant the player may harvest: digging
        // it up would fail the level through a path that never looks like a failure.
        if (plant->protectedPlant) {
            event("shovel_blocked", Json{{"id", plant->id}, {"type", plant->type}, {"reason", "protected"}});
            return false;
        }
        const auto id = plant->id;
        plant->alive = false;
        event("shovelled", Json{{"row", row}, {"col", col}, {"id", id}});
        return true;
    }
    // S5.13: a gravestone or puddle can be dug out as well. Before this the shovel only knew
    // plants, so a blocked cell stayed blocked for the whole level.
    for (auto& item : gridItems_) {
        if (!item.alive || item.row != row || item.col != col) continue;
        if (item.type == "mold") return false;
        item.alive = false;
        item.hp = 0;
        event("grid_item_removed", Json{{"id", item.id}, {"type", item.type}, {"row", row}, {"col", col}});
        return true;
    }
    return false;
}

bool World::collect(EntityId id) {
    if (sunGoal_ > 0 && finished()) return false;
    for (auto it = suns_.begin(); it != suns_.end(); ++it) {
        if (it->id != id) continue;
        addSunToBank(it->value);
        if (sunGoal_ > 0) ++collectedSuns_;
        event("sun_collected", Json{{"id", id}, {"value", it->value}});
        suns_.erase(it);
        return true;
    }
    return false;
}

// ------------------------------------------------------- plant food / fusion ---
int World::plantFoodCapacity() const {
    return plantFood_ == nullptr ? 0 : std::clamp(options_.plantFoodCapacity, 0, 5);
}

bool World::plantFoodPurchaseSuppressed() const {
    return levelFood_ != nullptr && levelFood_->suppressPurchase;
}

void World::dropWavePlantFood(int wave) {
    if (levelFood_ == nullptr || plantFoodCapacity() == 0) return;
    while (levelFoodWave_ < levelFood_->waves.size() && levelFood_->waves[levelFoodWave_].first <= wave) {
        const auto [scheduledWave, count] = levelFood_->waves[levelFoodWave_++];
        const auto before = plantFoodPickups_.size();
        for (int i = 0; i < count; ++i) {
            const int row = (scheduledWave + i) % rows_;
            const int column = std::min(cols_ - 1, std::max(0, cols_ / 2 - i / rows_));
            dropPlantFood(row, centerOf(column), true);
        }
        event("wave_plant_food", Json{{"wave", scheduledWave}, {"requested", count},
                                      {"dropped", plantFoodPickups_.size() - before}});
    }
}

bool World::dropPlantFood(int row, double x, bool scheduled) {
    if (!scheduled && levelFood_ != nullptr && !levelFood_->waves.empty()) return false;
    if (plantFoodCapacity() == 0 || plantFoodPickups_.size() >= 8) return false;
    x = std::clamp(x, 0.5, static_cast<double>(cols_) - 0.5);
    const EntityId id = nextId_++;
    plantFoodPickups_.push_back({id, row, x, tick_ + ticksOf(15.0)});
    event("plant_food_dropped", Json{{"id", id}, {"row", row}, {"x", x}});
    return true;
}

bool World::collectPlantFood(EntityId id) {
    if (finished() || paused() || plantFoodCharges_ >= plantFoodCapacity()) return false;
    const auto pickup = std::find_if(plantFoodPickups_.begin(), plantFoodPickups_.end(),
                                    [id](const PlantFoodPickup& item) { return item.id == id; });
    if (pickup == plantFoodPickups_.end()) return false;
    plantFoodPickups_.erase(pickup);
    ++plantFoodCharges_;
    event("plant_food_collected", Json{{"id", id}, {"charges", plantFoodCharges_}});
    return true;
}

bool World::usePlantFood(EntityId id) {
    if (finished() || lastStandWaiting_ || paused() || plantFoodCharges_ == 0 || !feed(id)) return false;
    --plantFoodCharges_;
    const auto* origin = plantById(id);
    const int group = relayTileGroup(origin->row, origin->col);
    if (group != 0) {
        int linked = 0;
        for (const auto& plant : plants_) {
            if (plant.id != id && plant.alive && relayTileGroup(plant.row, plant.col) == group && feed(plant.id))
                ++linked;
        }
        event("relay_fed", Json{{"group", group}, {"source", id}, {"linked", linked}});
    }
    return true;
}

bool World::gardenBoostReady(const std::string& type) const {
    return plantFood_ != nullptr && !vasebreaker_ && !conveyorLevel() &&
           options_.gardenBoosts.contains(type) && !gardenBoostsUsed_.contains(type);
}

void World::applyGardenBoost(const PlantEntity& plant) {
    if (!gardenBoostReady(plant.type) || !feed(plant.id)) return;
    gardenBoostsUsed_.insert(plant.type);
    event("garden_boost_used", Json{{"type", plant.type}, {"id", plant.id}});
}

bool World::canUseBattleItem(const std::string& item, EntityId id) {
    if (finished() || paused()) return false;
    const auto* zombie = zombieById(id);
    if (zombie == nullptr || !zombie->alive || zombie->supportSpirit || zombie->marketAllyUntil != 0 ||
        zombie->airborne(tick_)) return false;
    if (item == "gust_charge") return !zombie->isBoss;
    return item == "ice_charge" || item == "shock_charge";
}

bool World::useBattleItem(const std::string& item, EntityId id) {
    if (!canUseBattleItem(item, id)) return false;
    auto* zombie = zombieById(id);
    event("battle_item_used", Json{{"item", item}, {"id", id}, {"row", zombie->row}, {"x", zombie->x}});
    if (item == "ice_charge") {
        zombie->freezeThrough(tick_, tick_ + ticksOf(4.0));
    } else if (item == "gust_charge") {
        zombie->x = std::min(zombie->x + 2.0, static_cast<double>(cols_) + 0.6);
        zombie->state = ZombieState::walking;
        zombie->target = 0;
    } else {
        damageZombie(id, 300.0);
    }
    return true;
}

bool World::canFeed(const std::string& type) const {
    return options_.plantfood && plantFood_ != nullptr && plantFood_->has(type);
}

bool World::feed(EntityId id) {
    PlantEntity* plant = plantById(id);
    if (plant == nullptr || !plant->alive || sealedGuardedPlant(*this, *plant)) return false;
    if (!options_.plantfood || plantFood_ == nullptr) return false;
    const PlantFoodRow* row = plantFood_->find(plant->type);
    // 293 of the 339 pack types carry a duration; anything else uses the tuning constant so a
    // feed always has a length instead of quietly doing nothing.
    const double seconds = row != nullptr && row->durationSeconds && *row->durationSeconds > 0
                               ? *row->durationSeconds
                               : tuning::kPlantFoodFallbackSeconds;
    plant->plantFoodTicks = std::max(1, static_cast<int>(ticksOf(seconds)));
    bool usesAction = false;
    for (auto& slot : plant->slots) {
        if (slot.kind != "plantfood") continue;
        // `action_runner` stays the only place that turns a declaration into entities: the
        // feed arms the slot and the next tick plays it, so the sheet's SpawnOffset,
        // projectile and cooldown keep one code path instead of a second one here.
        slot.remainingTicks = 0;
        plant->plantFoodArmed = true;
        usesAction = true;
        break;
    }
    event("plant_fed",
          Json{{"id", id}, {"type", plant->type}, {"ticks", plant->plantFoodTicks}, {"action", usesAction}});
    return true;
}

std::vector<PlantFoodState> World::plantFoodStates() const {
    std::vector<PlantFoodState> states;
    for (const auto& plant : plants_) {
        if (!plant.alive || plant.plantFoodTicks <= 0) continue;
        PlantFoodState state;
        state.plant = plant.id;
        state.type = plant.type;
        state.remainingTicks = plant.plantFoodTicks;
        for (const auto& slot : plant.slots) {
            if (slot.kind != "plantfood") continue;
            state.usesActionSlot = true;
            break;
        }
        states.push_back(state);
    }
    return states;
}

bool World::tryFuse(EntityId a, EntityId b, bool requireSun) {
    if (!options_.fusion || fusion_ == nullptr || a == b) return false;
    if (requireSun && (finished() || paused())) return false;
    PlantEntity* first = plantById(a);
    PlantEntity* second = plantById(b);
    // `plantById` keeps dead entries (removal only clears `alive`) so a stale id from a previous
    // fusion would look alive enough to pair again; both plants must still stand.
    if (first == nullptr || second == nullptr || !first->alive || !second->alive) return false;
    if (first->protectedPlant || second->protectedPlant || first->stackDepth > 0 || second->stackDepth > 0 ||
        cartAt(first->row, first->col) != nullptr || cartAt(second->row, second->col) != nullptr) return false;
    // Fusion is a neighbour reaction. The same cell cannot happen (a cell holds one plant),
    // so "same or adjacent" means Chebyshev distance 1, diagonals included.
    if (std::abs(first->row - second->row) > 1 || std::abs(first->col - second->col) > 1) return false;
    const FusionRecipe* recipe = fusion_->find(first->type, second->type);
    if (recipe == nullptr) return false;
    // Results are client ids (`fused_snowpea`) even when the ingredients are pack ids, and a
    // recipe may name a type only the pack knows; both must be buildable.
    const bool plantable = catalog_.plants.count(recipe->result) > 0 ||
                           (catalog_.rules && catalog_.rules->findPlant(recipe->result) != nullptr);
    if (!plantable) return false;
    // Copy what is needed before `plants_` may reallocate under the two pointers.
    const EntityId firstId = first->id;
    const EntityId secondId = second->id;
    const int row = first->row;
    const int col = first->col;
    const double cost = plantStatsOf(recipe->result).cost;
    if (requireSun && static_cast<double>(sun_) < cost) return false;
    first->alive = false;
    second->alive = false;
    PlantEntity fused = constructPlant(recipe->result, row, col);
    plants_.push_back(fused);
    ++fusions_;
    event("fusion", Json{{"a", firstId},
                         {"b", secondId},
                         {"into", fused.id},
                         {"result", recipe->result},
                         {"row", row},
                         {"col", col},
                         {"cost", cost},
                         {"sound", recipe->sound}});
    return true;
}

// ----------------------------------------------------------------- boss (S5.8) -----
bool World::vaseBossWithSeedBank() const {
    // pkg_1557 explicitly activates the chooser, vase arcade and a staged boss together.
    return vasebreaker_ && options_.laneVariants && bossDefinition_ != nullptr && level_.id == "pirate_41";
}

const BossDefinition* World::bossDefinitionFor(const ZombieEntity& zombie) const {
    return zombie.bossOwner == 0 ? bossDefinition_ : bossTable_->find(zombie.type);
}

void World::trySpawnBoss() {
    if (bossSpawned_ || bossTable_ == nullptr || !bossPick_.spawned()) return;
    // The sheet records *where* the boss stands, not when it arrives; the arrival beat is the
    // end of the wave schedule, which is also the first tick the player has cleared the lawn.
    if (!pendingSpawns_.empty()) return;
    const bool vaseEncounter = vaseBossWithSeedBank();
    if (vaseEncounter) {
        if (!vases_.empty() || !zombies_.empty() ||
            std::any_of(mowers_.begin(), mowers_.end(), [](const auto& mower) { return mower.state == 1; })) return;
    } else if (!director_.allSpawned()) return;
    const BossDefinition* boss = bossPick_.kind == BossSelection::Kind::mechanic ? bossPick_.boss : nullptr;
    if (boss != nullptr && !boss->stages.empty()) {
        if (zombies_.size() >= static_cast<std::size_t>(tuning::kMaxZombies)) return;
        ZombieEntity zombie;
        zombie.id = nextId_++;
        zombie.type = boss->id;
        zombie.className = boss->className;
        // `boss` is a behaviour the registry deliberately does not have: `tickBoss` drives this
        // entity instead of the walker families below it.
        zombie.family = "boss";
        const auto& spawn = bossPick_.placement != nullptr ? *bossPick_.placement : boss->spawn;
        zombie.row = clampInt(spawn.gridY, 0, rows_ - 1);
        // The sheet gives a grid cell; the kernel stands entities on column centres.
        zombie.x = centerOf(clampInt(spawn.gridX, 0, cols_ - 1));
        zombie.hp = boss->stages.front().hitPoints;
        zombie.maxHp = zombie.hp;
        // A staged boss neither walks nor eats: its timeline comes from the sheet.
        zombie.speed = 0.0;
        zombie.eatDps = 0.0;
        zombie.state = ZombieState::walking;
        zombie.alive = true;
        zombie.spawnTick = tick_;
        zombie.isBoss = true;
        zombie.stageIndex = 0;
        zombie.bossStages = static_cast<int>(boss->stages.size());
        zombie.bossHp = zombie.hp;
        zombie.bossMaxHp = zombie.hp;
        zombies_.push_back(zombie);
        bossSpawned_ = true;
        if (vaseEncounter) {
            int repaired = 0;
            for (auto& mower : mowers_) {
                if (mower.state != 2) continue;
                mower.state = 0;
                mower.x = -0.5;
                mower.repairUntil = 0;
                ++repaired;
            }
            event("vase_encounter_resupply", Json{{"mowers", repaired}});
        }
        ++spawned_;
        event("boss_spawn", Json{{"id", zombies_.back().id},
                                 {"type", zombies_.back().type},
                                 {"row", zombies_.back().row},
                                 {"x", zombies_.back().x},
                                 {"stages", zombies_.back().bossStages},
                                 {"hp", zombies_.back().hp}});
        activateBossStage(zombies_.back());
        if (zombie.type == kRiftBoss) startRiftBattery();
        // Only pkg_1252 activates the two auxiliary modules. The same definitions are present in
        // pkg_1029, whose level Modules list activates only its body.
        if (level_.id == "fairy_27" && boss->id == "zombossmech_fairytale") {
            const auto bodyId = zombie.id;
            for (int offset : {-1, 1}) {
                const auto* head = bossTable_->find(offset < 0 ? "zombossmech_fairytale_head1"
                                                               : "zombossmech_fairytale_head2");
                if (head == nullptr || !head->usable() ||
                    zombies_.size() >= static_cast<std::size_t>(tuning::kMaxZombies)) continue;
                ZombieEntity part = zombie;
                part.id = nextId_++;
                part.type = head->id;
                part.className = head->className;
                part.bossOwner = bodyId;
                part.bossStages = static_cast<int>(head->stages.size());
                part.row = clampInt(zombie.row + offset, 0, rows_ - 1);
                zombies_.push_back(std::move(part));
                ++spawned_;
                event("boss_part_spawned", Json{{"id", zombies_.back().id}, {"owner", bodyId},
                                                 {"type", head->id}, {"row", zombies_.back().row}});
                activateBossStage(zombies_.back());
            }
        }
        return;
    }
    // The 3 `gargantuar`-marker levels name a plain zombie type: it goes through the normal
    // spawner (content first, pack fallback) and only carries the flag. It has no spawn cell,
    // so it walks in on the middle row like any other wave.
    const std::size_t before = zombies_.size();
    if (!spawnZombie(bossPick_.zombieType, rows_ / 2)) return;
    if (zombies_.size() == before) {
        // Deferred through `pendingSpawns_` (a family spawned it mid-loop); the flag would be
        // lost, so say so rather than silently shipping an unmarked boss.
        event("boss_unavailable", Json{{"marker", bossPick_.marker}, {"world", level_.world},
                                       {"level", level_.id}, {"reason", "deferred-spawn"}});
        ++bossUnavailable_;
        return;
    }
    ZombieEntity& zombie = zombies_.back();
    zombie.isBoss = true;
    zombie.bossStages = 0; // no stage list: this one is an ordinary zombie with a flag
    zombie.bossHp = zombie.maxHp = zombie.hp;
    zombie.bossMaxHp = zombie.hp;
    bossSpawned_ = true;
    event("boss_spawn", Json{{"id", zombie.id},
                             {"type", zombie.type},
                             {"row", zombie.row},
                             {"x", zombie.x},
                             {"stages", 0},
                             {"hp", zombie.hp}});
}

void World::activateBossStage(ZombieEntity& zombie) {
    const BossDefinition* boss = bossDefinitionFor(zombie);
    if (boss == nullptr || zombie.stageIndex < 0 ||
        static_cast<std::size_t>(zombie.stageIndex) >= boss->stages.size()) {
        zombie.bossIdleTicks = 0;
        zombie.bossStunTicks = 0;
        return;
    }
    const BossStage& stage = boss->stages[static_cast<std::size_t>(zombie.stageIndex)];
    // `hp`/`bossHp` hold the *current* stage's hit points, so a stage change is a refill rather
    // than a running total: the sheet lists per-stage HP, not cumulative.
    zombie.bossHp = stage.hitPoints;
    zombie.hp = stage.hitPoints;
    zombie.bossMaxHp = stage.hitPoints;
    zombie.maxHp = stage.hitPoints;
    zombie.bossIdleTicks = sampleBossIdle(stage);
    zombie.bossStunTicks = static_cast<int>(ticksOf(stage.stunSeconds));
    zombie.bossStageStartTick = tick_;
    zombie.bossStageReadyTick = tick_ + static_cast<std::uint64_t>(zombie.stageIndex == 0 ? 24 :
        std::clamp(zombie.bossStunTicks, 30, 84));
    zombie.bossActionCursor = 0;
    zombie.bossRepeatsLeft = 0;
    zombie.bossPendingAction = 0;
    zombie.bossImpactTick = 0;
    zombie.bossCastDamage = 0.0;
    zombie.bossPlayedAction = 0;
    zombie.bossCastStartTick = 0;
    zombie.bossRocketFlightTicks = 0;
    zombie.bossRecoveryStartTick = 0;
    zombie.bossRecoveryEndTick = 0;
    zombie.bossCastInterrupted = false;
    zombie.bossTargets.clear();
    zombie.nextSpecialTick = tick_ + static_cast<std::uint64_t>(std::max(0, zombie.bossIdleTicks));
    // Count action classes that still have no playable implementation for this stage.
    std::vector<std::string> unwired;
    for (const auto& action : stage.actions) {
        if (action.wired() || action.type.empty()) continue;
        if (std::find(unwired.begin(), unwired.end(), action.type) == unwired.end()) unwired.push_back(action.type);
    }
    if (!unwired.empty()) {
        bossActionUnwired_ += unwired.size();
        event("boss_action_unwired", Json{{"stage", zombie.stageIndex}, {"types", unwired}});
    }
    event("boss_stage", Json{{"id", zombie.id},
                             {"stage", zombie.stageIndex},
                             {"stages", zombie.bossStages},
                             {"hp", zombie.bossHp},
                             {"idleTicks", zombie.bossIdleTicks},
                             {"stunTicks", zombie.bossStunTicks},
                             {"fireActions", stage.fireActions()}});
}

int World::sampleBossIdle(const BossStage& stage) {
    const int first = static_cast<int>(ticksOf(stage.idleMinSeconds));
    const int last = static_cast<int>(ticksOf(stage.idleMaxSeconds));
    return first == last ? first : std::uniform_int_distribution<int>(first, last)(bossRng_);
}

std::size_t World::chooseBossAction(ZombieEntity& zombie, const BossStage& stage) {
    const auto available = [&zombie](const auto& action) {
        const auto& excluded = action.board.excludedRows;
        return action.wired() && std::find(excluded.begin(), excluded.end(), zombie.row) == excluded.end();
    };
    const auto& actions = stage.actions;
    if (zombie.bossRepeatsLeft > 0 && available(actions[zombie.bossActionCursor - 1])) {
        --zombie.bossRepeatsLeft;
        return zombie.bossActionCursor;
    }
    std::vector<double> weights;
    weights.reserve(actions.size());
    std::size_t opening = 0;
    for (std::size_t index = 0; index < actions.size(); ++index) {
        const auto& action = actions[index];
        weights.push_back(available(action) ? action.selectionWeight : 0.0);
        if (zombie.bossActionCursor == 0 && opening == 0 && action.fire && weights.back() > 0)
            opening = index + 1;
    }
    const auto positive = [](double weight) { return weight > 0; };
    if (std::none_of(weights.begin(), weights.end(), positive)) {
        // A sheet containing only zero-weight actions still gets a cycle when none can be drawn.
        std::transform(actions.begin(), actions.end(), weights.begin(),
                       [&](const auto& action) { return available(action) ? 1.0 : 0.0; });
    }
    const auto candidates = std::count_if(weights.begin(), weights.end(), positive);
    if (candidates == 0) return 0;
    if (zombie.bossActionCursor != 0 && candidates > 1) weights[zombie.bossActionCursor - 1] = 0;
    const auto selected = opening != 0 ? opening :
        std::discrete_distribution<std::size_t>(weights.begin(), weights.end())(bossRng_) + 1;
    const auto& action = actions[selected - 1];
    zombie.bossRepeatsLeft = action.repeatMin == action.repeatMax ? action.repeatMin :
        std::uniform_int_distribution<int>(action.repeatMin, action.repeatMax)(bossRng_);
    zombie.bossActionCursor = selected;
    return selected;
}

void World::tickBoss(ZombieEntity& zombie) {
    const BossDefinition* boss = bossDefinitionFor(zombie);
    if (boss == nullptr || zombie.stageIndex < 0 ||
        static_cast<std::size_t>(zombie.stageIndex) >= boss->stages.size()) {
        return;
    }
    if (zombie.type == kRiftBoss) tickRiftBattery();
    // Stun first: a stunned boss cannot start a volley, and the sheet's `stunSeconds` is the
    // recovery window after a stage drops, not a second timeline.
    if (zombie.bossStunTicks > 0) {
        --zombie.bossStunTicks;
        return;
    }
    const BossStage& stage = boss->stages[static_cast<std::size_t>(zombie.stageIndex)];
    if (zombie.bossPendingAction != 0) {
        if (zombie.bossRocketFlightTicks > 0 && tick_ == zombie.bossImpactTick - zombie.bossRocketFlightTicks) {
            event("boss_rocket_launched", Json{{"id", zombie.id}, {"flightTicks", zombie.bossRocketFlightTicks},
                                               {"impactTick", zombie.bossImpactTick}, {"targets", zombie.bossTargets}});
        }
        if (tick_ >= zombie.bossImpactTick) {
            const auto& action = stage.actions[zombie.bossPendingAction - 1];
            resolveBossSkill(zombie, action);
            finishBossCast(zombie, action, false);
        }
        return;
    }
    // Committed impacts and the Rift battery keep their clocks while a condition prevents new casts.
    if (zombie.frozenUntil > tick_ || zombie.stunnedUntil > tick_) return;
    if (zombie.bossIdleTicks > 0) {
        --zombie.bossIdleTicks;
        if (zombie.bossIdleTicks > 0) return;
    }
    if (tick_ < zombie.bossStageReadyTick || tick_ < zombie.bossRecoveryEndTick) return;
    // The pirate encounter includes a separate vase battle. Keep its reinforcement volleys
    // readable by finishing each deployment before the captain starts another cast.
    if (vaseBossWithSeedBank() &&
        std::any_of(spawnerQueue_.begin(), spawnerQueue_.end(),
                    [](const auto& summon) { return summon.kind == "boss"; })) return;
    if (const auto selected = chooseBossAction(zombie, stage); selected != 0) {
        const auto& action = stage.actions[selected - 1];
        zombie.bossCastDamage = 0.0;
        prepareBossTargets(zombie, action);
        zombie.bossRocketFlightTicks = action.fire && zombie.type == kArtilleryBoss && !zombie.bossTargets.empty() ?
            std::max<std::uint64_t>(12, ticksOf(action.fireHitTime)) : 0;
        const auto castTicks = zombie.bossRocketFlightTicks > 0 ?
            32 + zombie.bossRocketFlightTicks : std::max<std::uint64_t>(12, ticksOf(action.castSeconds));
        const auto [targetRow, targetColumn] = zombie.bossTargets.empty() ? std::pair{-1, -1} : zombie.bossTargets.front();
        event("boss_skill", Json{{"id", zombie.id}, {"action", action.type}, {"stage", zombie.stageIndex},
                                 {"actionAlias", action.alias}, {"repeatsLeft", zombie.bossRepeatsLeft},
                                 {"row", zombie.row}, {"column", static_cast<int>(zombie.x)}, {"castTicks", castTicks},
                                 {"flightTicks", zombie.bossRocketFlightTicks},
                                 {"targetRow", targetRow}, {"targetColumn", targetColumn},
                                 {"targets", zombie.bossTargets}, {"source", action.board.sourceId}});
        zombie.bossPendingAction = selected;
        zombie.bossPlayedAction = selected;
        zombie.bossCastStartTick = tick_;
        zombie.bossImpactTick = tick_ + castTicks;
        zombie.bossCastInterrupted = false;
    }
    zombie.bossIdleTicks = sampleBossIdle(stage);
    zombie.nextSpecialTick = tick_ + static_cast<std::uint64_t>(std::max(0, zombie.bossIdleTicks));
}

void World::finishBossCast(ZombieEntity& zombie, const BossStageAction& action, bool interrupted) {
    zombie.bossPendingAction = 0;
    zombie.bossCastInterrupted = interrupted;
    const auto timing = action.playbackTiming();
    zombie.bossRecoveryStartTick = tick_ + (interrupted ? 0 : timing.impactTicks);
    zombie.bossRecoveryEndTick = zombie.bossRecoveryStartTick + (interrupted ? 24 : timing.recoveryTicks);
    if (interrupted) {
        zombie.bossTargets.clear();
        zombie.bossRepeatsLeft = 0;
    }
}

void World::resolveBossSkill(ZombieEntity& zombie, const BossStageAction& action) {
    const auto origin = std::pair(zombie.row, zombie.x);
    if (action.skill == BossSkill::ray) {
        std::erase_if(zombie.bossTargets, [this](const auto& cell) {
            const auto* speaker = gridItemAt(cell.first, cell.second);
            return speaker == nullptr || speaker->type != "boss_resonator";
        });
    }
    int affected = 0;
    if (action.fire) {
        for (const auto& [row, col] : zombie.bossTargets) {
            for (auto& plant : plants_) {
                if (!plant.alive || plant.row != row || plant.col != col) continue;
                damagePlant(plant.id, tuning::kBossFireDamage);
                ++affected;
            }
        }
        event("boss_fire", Json{{"id", zombie.id}, {"stage", zombie.stageIndex}, {"action", action.type},
                                 {"minColumn", action.fireMinColumn}, {"maxColumn", action.fireMaxColumn},
                                 {"row", zombie.row}, {"rows", action.fireRowRange}, {"speed", action.fireSpeed},
                                 {"hitTime", action.fireHitTime}, {"hits", affected}});
    } else if (action.skill == BossSkill::summon || action.skill == BossSkill::dinosaur) {
        const bool dinosaur = action.skill == BossSkill::dinosaur;
        if (dinosaur) affected += resolveBossBoardSkill(zombie, action);
        const auto pick = [this](int low, int high) {
            return std::uniform_int_distribution<int>(low, std::max(low, high))(bossRng_);
        };
        const bool pointsBudget = action.summonPointsMax > 0;
        int points = pointsBudget ? pick(action.summonPointsMin, action.summonPointsMax) : 0;
        const int count = pointsBudget ? 32 : pick(action.summonMin, action.summonMax);
        const int lowRow = dinosaur && !zombie.bossTargets.empty() ? zombie.bossTargets.front().first :
                           action.minRow >= 0 ? clampInt(action.minRow, 0, rows_ - 1) : 0;
        const int highRow = dinosaur ? lowRow :
                            action.maxRow >= 0 ? clampInt(action.maxRow, lowRow, rows_ - 1) : rows_ - 1;
        const int lowCol = action.minColumn >= 0 ? clampInt(action.minColumn, 0, cols_ - 1) : cols_ - 1;
        const int highCol = action.maxColumn >= 0 ? clampInt(action.maxColumn, lowCol, cols_ - 1) : lowCol;
        const bool weighted = action.zombieWeights.size() == action.zombieTypes.size();
        std::vector<int> costs;
        std::vector<double> candidateWeights;
        for (std::size_t i = 0; i < action.zombieTypes.size(); ++i) {
            const auto& type = action.zombieTypes[i];
            const auto* packed = catalog_.rules ? catalog_.rules->findZombie(type) : nullptr;
            const auto* local = findZombie(type);
            if (packed == nullptr && local == nullptr) {
                costs.push_back(0);
                candidateWeights.push_back(0.0);
                continue;
            }
            const int cost = packed != nullptr ? static_cast<int>(packed->wavePointCost.value_or(100)) : 100;
            costs.push_back(std::max(cost, 1));
            candidateWeights.push_back(weighted ? std::max(action.zombieWeights[i], 0.0) : 1.0);
        }
        int summoned = 0;
        for (int index = 0; index < count; ++index) {
            if (pointsBudget) {
                for (std::size_t i = 0; i < costs.size(); ++i) {
                    if (costs[i] > points) candidateWeights[i] = 0.0;
                }
            }
            if (std::none_of(candidateWeights.begin(), candidateWeights.end(), [](double weight) { return weight > 0.0; })) break;
            const auto typeIndex = std::discrete_distribution<std::size_t>(candidateWeights.begin(), candidateWeights.end())(bossRng_);
            if (pointsBudget) points -= costs[typeIndex];
            const int row = pick(lowRow, highRow);
            double x = static_cast<double>(cols_) + 0.6;
            if (action.minColumn >= 0) x = centerOf(pick(lowCol, highCol));
            else if (action.columnOffset != 0) {
                x = centerOf(clampInt(static_cast<int>(zombie.x) + action.columnOffset, 0, cols_ - 1));
            }
            queueSpawnerZombie("boss", action.zombieTypes[typeIndex], row, x,
                                action.intervalSeconds * static_cast<double>(index), action.fallSeconds);
            const auto entry = std::pair{row, clampInt(static_cast<int>(x), 0, cols_ - 1)};
            if (std::find(zombie.bossTargets.begin(), zombie.bossTargets.end(), entry) == zombie.bossTargets.end())
                zombie.bossTargets.push_back(entry);
            ++summoned;
            ++affected;
        }
        // Recovery belongs to this caster. Other parts, normal waves and board hazards
        // continue while it waits for the final arrival of its own reinforcement group.
        if (options_.laneVariants && summoned > 1 && action.intervalSeconds > 0.0) {
            const auto deployment = ticksOf(action.intervalSeconds * (summoned - 1));
            const int wait = static_cast<int>(std::min(deployment,
                static_cast<std::uint64_t>(std::numeric_limits<int>::max())));
            zombie.bossIdleTicks = std::max(zombie.bossIdleTicks, wait);
        }
    } else if (action.skill == BossSkill::freezeRow || action.skill == BossSkill::laneAttack) {
        for (auto& plant : plants_) {
            if (!plant.alive || plant.row != zombie.row || centerOf(plant.col) > zombie.x) continue;
            if (action.skill == BossSkill::freezeRow) {
                plant.frozenUntil = std::max(plant.frozenUntil, tick_ + ticksOf(2.0));
            } else {
                damagePlant(plant.id, tuning::kBossFireDamage);
            }
            ++affected;
        }
    } else {
        affected += resolveBossBoardSkill(zombie, action);
    }
    Json details{{"id", zombie.id}, {"action", action.type}, {"stage", zombie.stageIndex},
                  {"row", zombie.row}, {"affected", affected}, {"targets", zombie.bossTargets}};
    if (origin != std::pair(zombie.row, zombie.x)) {
        details["moveFrom"] = {origin.first, origin.second};
        zombie.bossMoveFromRow = origin.first;
        zombie.bossMoveFromColumn = origin.second;
        zombie.bossMoveStartTick = tick_;
        zombie.bossMoveEndTick = tick_ + action.playbackTiming().impactTicks;
    }
    event("boss_skill_resolved", std::move(details));
}

void World::damageBoss(ZombieEntity& zombie, double amount, bool countsAsKill) {
    if (amount <= 0 || zombie.bossOwner != 0) return;
    const BossDefinition* boss = bossDefinitionFor(zombie);
    const BossStageAction* casting = nullptr;
    if (boss != nullptr && zombie.bossPendingAction != 0) {
        casting = &boss->stages[static_cast<std::size_t>(zombie.stageIndex)]
                       .actions[zombie.bossPendingAction - 1];
        amount *= casting->board.castDamageScale;
        if (amount <= 0.0) return;
        zombie.bossCastDamage += amount;
        if (casting->interruptDamage > 0.0 && zombie.bossCastDamage >= casting->interruptDamage) {
            finishBossCast(zombie, *casting, true);
            event("boss_skill_interrupted", Json{{"id", zombie.id}, {"action", casting->type}, {"stage", zombie.stageIndex},
                                                  {"reason", "damage"}});
        }
    }
    zombie.bossHp -= amount;
    zombie.hp = std::max(0.0, zombie.bossHp);
    if (zombie.bossHp > 0) return;
    if (casting != nullptr && zombie.bossPendingAction != 0) {
        event("boss_skill_interrupted", Json{{"id", zombie.id}, {"action", casting->type}, {"stage", zombie.stageIndex},
                                              {"reason", "stage-ended"}});
        zombie.bossPendingAction = 0;
        zombie.bossTargets.clear();
    }
    const int stages = boss != nullptr ? static_cast<int>(boss->stages.size()) : zombie.bossStages;
    if (boss != nullptr && zombie.stageIndex + 1 < stages) {
        ++zombie.stageIndex;
        // A single hit never skips a stage: the overflow is dropped rather than carried, because
        // each stage has its own idle/retreat beat and swallowing one would hide a volley.
        activateBossStage(zombie);
        return;
    }
    zombie.bossHp = 0;
    zombie.hp = 0;
    zombie.alive = false;
    zombie.state = ZombieState::dying;
    zombie.deathTick = tick_;
    if (zombie.type == kRiftBoss) {
        riftBattery_.active = false;
        riftBattery_.cleared = true;
        event("rift_battery_secured", Json{{"gems", riftBattery_.gems}, {"goldCoins", riftBattery_.goldCoins},
                                           {"silverCoins", riftBattery_.silverCoins}, {"sprouts", riftBattery_.sprouts}});
    }
    if (laneVariant_ != nullptr && laneVariant_->deathExplosion) deathExplosions_.emplace_back(zombie.row, zombie.x);
    if (countsAsKill && ++killed_ % 6 == 0) dropPlantFood(zombie.row, zombie.x);
    event("boss_died", Json{{"id", zombie.id}, {"type", zombie.type}, {"stage", zombie.stageIndex},
                            {"stages", zombie.bossStages}});
    for (auto& part : zombies_) {
        if (!part.alive || part.bossOwner != zombie.id) continue;
        part.bossHp = part.hp = 0;
        part.alive = false;
        part.state = ZombieState::dying;
        part.deathTick = tick_;
        event("boss_part_retired", Json{{"id", part.id}, {"owner", zombie.id}, {"type", part.type}});
    }
}

std::vector<BossState> World::bossStates() const {
    std::vector<BossState> out;
    for (const auto& zombie : zombies_) {
        if (!zombie.alive || !zombie.isBoss) continue;
        BossState state;
        state.id = zombie.id;
        state.type = zombie.type;
        state.row = zombie.row;
        state.column = zombie.x;
        state.renderRow = zombie.row;
        state.renderColumn = zombie.x;
        if (zombie.bossMoveEndTick > tick_) {
            const double ratio = static_cast<double>(tick_ - zombie.bossMoveStartTick) /
                                 static_cast<double>(zombie.bossMoveEndTick - zombie.bossMoveStartTick);
            const double progress = ratio * ratio * (3 - 2 * ratio);
            state.renderRow = std::lerp(static_cast<double>(zombie.bossMoveFromRow), state.renderRow, progress);
            state.renderColumn = std::lerp(zombie.bossMoveFromColumn, state.renderColumn, progress);
        }
        const auto phase = [&](BossPhase value, std::uint64_t start, std::uint64_t end) {
            state.phase = value;
            state.phaseElapsedTicks = tick_ - start;
            state.phaseTotalTicks = end - start;
        };
        if (zombie.bossStageReadyTick > tick_) {
            phase(zombie.stageIndex == 0 ? BossPhase::arrival : BossPhase::transition,
                  zombie.bossStageStartTick, zombie.bossStageReadyTick);
        }
        const auto* boss = bossDefinitionFor(zombie);
        if (boss != nullptr && zombie.bossPlayedAction != 0 &&
            (zombie.bossPendingAction != 0 || zombie.bossRecoveryEndTick > tick_)) {
            const auto& action = boss->stages[static_cast<std::size_t>(zombie.stageIndex)]
                                     .actions[zombie.bossPlayedAction - 1];
            if (zombie.bossPendingAction != 0) {
                phase(BossPhase::windup, zombie.bossCastStartTick, zombie.bossImpactTick);
                state.castRemainingTicks = zombie.bossImpactTick - tick_;
                state.canInterrupt = action.interruptDamage > 0 && action.board.castDamageScale > 0;
                if (zombie.bossRocketFlightTicks > 0) {
                    const auto launchTick = zombie.bossImpactTick - zombie.bossRocketFlightTicks;
                    state.rocketInFlight = tick_ >= launchTick;
                    if (state.rocketInFlight) state.rocketFlightElapsedTicks = tick_ - launchTick;
                }
            } else if (zombie.bossCastInterrupted) {
                phase(BossPhase::interrupted, zombie.bossRecoveryStartTick, zombie.bossRecoveryEndTick);
            } else if (tick_ < zombie.bossRecoveryStartTick) {
                phase(BossPhase::impact, zombie.bossImpactTick, zombie.bossRecoveryStartTick);
            } else {
                phase(BossPhase::recovery, zombie.bossRecoveryStartTick, zombie.bossRecoveryEndTick);
            }
            const auto timing = action.playbackTiming();
            const auto end = zombie.bossImpactTick + timing.impactTicks + timing.recoveryTicks;
            const auto playhead = zombie.bossCastInterrupted ? zombie.bossRecoveryStartTick : tick_;
            state.actionElapsedTicks = playhead - zombie.bossCastStartTick;
            state.actionTotalTicks = end - zombie.bossCastStartTick;
            state.rocketFlightTicks = zombie.bossRocketFlightTicks;
            state.castAction = action.type;
            state.targets = zombie.bossTargets;
            if (action.skill == BossSkill::gust || action.skill == BossSkill::fan ||
                action.skill == BossSkill::laneAttack || action.skill == BossSkill::freezeRow) {
                state.targets.clear();
                for (const auto& [row, origin] : zombie.bossTargets) {
                    const int from = action.skill == BossSkill::gust ? std::max(0, action.minColumn) : 0;
                    const int to = action.skill == BossSkill::gust ?
                        (action.maxColumn < 0 ? cols_ - 1 : std::min(cols_ - 1, action.maxColumn)) :
                        action.skill == BossSkill::fan ? origin - 1 : static_cast<int>(zombie.x - .5);
                    for (int col = from; col <= std::min(cols_ - 1, to); ++col)
                        state.targets.emplace_back(row, col);
                }
            }
            if (!zombie.bossTargets.empty()) {
                state.targetRow = zombie.bossTargets.front().first;
                state.targetColumn = zombie.bossTargets.front().second;
            }
        }
        state.stageIndex = zombie.stageIndex;
        state.stages = zombie.bossStages;
        state.hp = zombie.bossHp;
        state.maxHp = zombie.bossMaxHp;
        state.idleTicks = zombie.bossIdleTicks;
        state.stunTicks = zombie.bossStunTicks;
        out.push_back(std::move(state));
    }
    return out;
}

bool World::tickRangedZombie(ZombieEntity& zombie) {
    const auto* rule = rangedZombieRule(zombie.type);
    if (rule == nullptr) return false;
    const std::string_view action(rule->action);
    if (zombie.rangedImpactTick != 0) {
        if (tick_ < zombie.rangedImpactTick) return true;
        const int column = zombie.rangedTargetColumn;
        zombie.rangedImpactTick = 0;
        zombie.rangedTargetColumn = -1;
        int affected = 0;
        const auto hit = [&](PlantEntity& plant, double damage) {
            damagePlant(plant.id, damage);
            ++affected;
        };
        auto* target = plantAt(zombie.row, column);
        if (action == "frost_lob") {
            for (auto& plant : plants_) {
                if (!plant.alive || std::abs(zombie.row - plant.row) > 1 || std::abs(column - plant.col) > 1)
                    continue;
                plant.chilledUntil = std::max(plant.chilledUntil, tick_ + ticksOf(3.0));
                hit(plant, &plant == target ? rule->damage : 40.0);
            }
        } else if (target != nullptr) {
            if (action == "reed_chain") {
                std::set<EntityId> hitPlants;
                auto* link = target;
                for (int hop = 0; hop <= 3 && link != nullptr; ++hop) {
                    hitPlants.insert(link->id);
                    hit(*link, rule->damage * (link->wetUntil > tick_ ? 1.25 : 1.0));
                    PlantEntity* next = nullptr;
                    for (auto& plant : plants_) {
                        if (!plant.alive || hitPlants.contains(plant.id) ||
                            std::abs(plant.col - link->col) > 1 || std::abs(plant.row - link->row) > 1) continue;
                        if (next == nullptr || plant.id < next->id) next = &plant;
                    }
                    link = next;
                }
            } else {
                if (action == "lotus_drop") target->wetUntil = std::max(target->wetUntil, tick_ + ticksOf(5.0));
                hit(*target, rule->damage);
                if (action == "draft_gust") {
                    if (auto* nearby = plantAt(zombie.row, column - 1); nearby != nullptr) hit(*nearby, rule->damage);
                }
            }
        }
        event("zombie_ranged_impact", Json{{"id", zombie.id}, {"type", zombie.type}, {"attack", rule->action},
                                            {"row", zombie.row}, {"column", column}, {"affected", affected}});
        return true;
    }
    if (tick_ < zombie.nextSpecialTick) return false;
    const PlantEntity* target = nullptr;
    for (const auto& plant : plants_) {
        const double distance = zombie.x - centerOf(plant.col);
        if (!plant.alive || plant.row != zombie.row || distance <= tuning::kEatRangeCols || distance > rule->range)
            continue;
        if (target == nullptr || plant.col > target->col ||
            (plant.col == target->col && plant.stackDepth > target->stackDepth)) target = &plant;
    }
    if (target == nullptr) return false;
    zombie.state = ZombieState::walking;
    zombie.target = 0;
    zombie.rangedImpactTick = tick_ + ticksOf(rule->flight);
    zombie.rangedTargetColumn = target->col;
    zombie.nextSpecialTick = tick_ + ticksOf(rule->interval);
    event("zombie_ranged_cast", Json{{"id", zombie.id}, {"type", zombie.type}, {"attack", rule->action},
                                     {"row", zombie.row}, {"x", zombie.x}, {"targetRow", target->row},
                                     {"targetColumn", target->col}, {"impactTick", zombie.rangedImpactTick}});
    return true;
}

bool World::spawnZombie(const std::string& type, int row) {
    return spawnZombieAt(type, row, static_cast<double>(cols_) + 0.6);
}

bool World::spawnZombieAt(const std::string& type, int row, double x) {
    // C4: the shipped `spawn_offsets.json` has no row-keyed rows (its 487 rows are plant-action
    // muzzle heights - see `spawn_offsets.hpp`), so this is 0 for every row and the landing row
    // is exactly the one the spawner asked for. The call stays so the decision is executable and
    // unit-tested rather than a comment, and the event fires only if a future table ever does
    // move a row.
    const int adjustedRow = row + spawnOffsetsTable().rowAdjustmentForZombie(row);
    if (adjustedRow != row) {
        event("zombie_spawn_offset",
              Json{{"row", adjustedRow}, {"x", x}, {"y", adjustedRow - row}});
    }
    row = adjustedRow;
    if (row < 0 || row >= rows_) return false;
    if (zombies_.size() >= static_cast<std::size_t>(tuning::kMaxZombies)) return false;
    const auto it = catalog_.zombies.find(type);
    // The compiled pack carries 1127 zombie types while the shipped content
    // JSON only names 55; a type that exists only in the pack is still real
    // data, so spawn it from the pack instead of refusing it.
    const content::ZombieType* packed = catalog_.rules ? catalog_.rules->findZombie(type) : nullptr;
    const bool ranged = rangedZombieRule(type) != nullptr;
    if (it == catalog_.zombies.end() && packed == nullptr && !ranged) return false;
    if (inZombieLoop_) {
        // Called from a zombie behaviour while `tickZombies` iterates `zombies_`:
        // defer the insert to `flushPendingSpawns` at the end of that loop.
        pendingSpawns_.push_back(PendingSpawn{type, row, x});
        return true;
    }
    ZombieEntity zombie;
    zombie.id = nextId_++;
    zombie.type = type;
    // Family resolution order: original `ZombieClass` (generated table) > shipped
    // content `behavior` > `walk`. The pack-only branch below has no content
    // behaviour at all, so its family always comes from the class table.
    std::string family = (it != catalog_.zombies.end() && !it->second.behavior.empty()) ? it->second.behavior
                                                                                       : std::string("walk");
    if (packed != nullptr) {
        zombie.className = packed->className;
        zombie.supportSpirit = options_.laneVariants && zombie.className == "ZombieSpirit";
        const std::string_view mapped = zombieFamilyFor(zombie.className);
        if (!mapped.empty()) family = std::string(mapped);
    }
    zombie.family = std::move(family);
    zombie.row = row;
    zombie.x = x;
    zombie.spawnColumn = x;
    if (it != catalog_.zombies.end()) {
        const auto& def = it->second;
        zombie.hp = def.hp > 0 ? def.hp : 190;
        zombie.speed = def.speed > 0 ? def.speed : 0.185;
        zombie.eatDps = def.eatDps > 0 ? def.eatDps : 100;
        // Armor is not summed here any more: S5.11 builds the layer stack below, which reads the
        // same `def.armor` numbers when the sheet has no bridge for this zombie.
    } else if (packed != nullptr) {
        zombie.hp = packed->hitpoints.value_or(190);
        if (zombie.hp <= 0) zombie.hp = 190;
        zombie.speed = packed->speed.value_or(0.185);
        if (zombie.speed <= 0) zombie.speed = 0.185;
        zombie.eatDps = packed->eatDps.value_or(100);
        if (zombie.eatDps <= 0) zombie.eatDps = 100;
    } else {
        zombie.hp = 190.0;
        zombie.speed = .185;
        zombie.eatDps = 100.0;
    }
    if (challenge_ == ChallengeMode::outsize) {
        const double scale = outsizeScale();
        zombie.hp *= scale < 1.0 ? .75 : 1.5;
        zombie.speed *= scale < 1.0 ? 1.4 : .82;
        event("outsize_spawn", Json{{"id", zombie.id}, {"size", scale}, {"hp", zombie.hp},
                                   {"speed", zombie.speed}});
    }
    zombie.maxHp = zombie.hp;
    zombie.spawnTick = tick_;
    zombie.nextSpecialTick = tick_ + ticksOf(2.0);
    // ---- S5.11 armor layers --------------------------------------------------------------
    // Sheet first: a content zombie reaches it through `contentComparison` (10 of the 55), a
    // pack-only zombie through its own id. Everything else keeps the pre-S5.11 reading — one
    // damageable layer per `content/zombies.json` armor entry, no flags — which is why the 45
    // unbridged content zombies keep their exact numbers.
    {
        const ArmorTable& table = armorTable();
        // Two id spaces, two lookups, and they must not be mixed: 20 content zombie ids also have
        // a `zombies[]` row in the sheet (cowboy, mummy, gang_gargantuar, ...) and 6 of those rows
        // carry armor the content definition does not give the zombie (cowboy -> CowboyHatDefault).
        // A content zombie is therefore described by the content definition plus the bridge row
        // only; the sheet's own zombie id is read for pack-only zombies, where it is the only
        // source. Mixing the two moved `world cowboy` and `world muji` in the smoke baseline.
        const bool fromContent = it != catalog_.zombies.end();
        std::vector<ArmorLayer> spec =
            fromContent ? table.contentArmorLayers(zombie.type) : table.zombieArmorLayers(zombie.type);
        for (const ArmorLayer& layer : spec) {
            ArmorLayerState state;
            state.armorId = layer.armorId;
            state.flags = layer.flags;
            state.artLayer = layer.artLayer;
            // `poolsHitPoints()` is false for invincible and sentinel rows: they keep a zero pool
            // so the damage walk can never break them, and only their flags decide the outcome.
            state.maxHp = layer.poolsHitPoints() ? layer.hitpoints : 0.0;
            state.hp = state.maxHp;
            zombie.armorLayers.push_back(std::move(state));
        }
        if (zombie.armorLayers.empty() && fromContent) {
            for (double hitpoints : it->second.armor) {
                ArmorLayerState state;
                state.armorId = "content";
                state.flags = kArmorDamageable;
                state.maxHp = hitpoints;
                state.hp = hitpoints;
                zombie.armorLayers.push_back(std::move(state));
            }
        }
        for (const ArmorLayerState& layer : zombie.armorLayers) zombie.armorHp += layer.hp;
        zombie.armorMaxHp = zombie.armorHp;
    }
    zombies_.push_back(zombie);
    ++spawned_;
    return true;
}

// ---------------------------------------------------------------- services ---
bool World::inBounds(int row, int col) const {
    return row >= 0 && row < rows_ && col >= 0 && col < cols_;
}

PlantEntity* World::plantAt(int row, int col) {
    // C55: a cell can hold a stack, and the plant on top is the one a zombie meets first. Returning
    // the outermost keeps `plantAt()` meaning "the plant standing here" for every caller that only
    // wants one (occupancy checks, shovel, drag-and-drop) while the rest stay reachable through
    // `protectStackAt()`.
    PlantEntity* outermost = nullptr;
    for (auto& plant : plants_) {
        if (!plant.alive || plant.row != row || plant.col != col) continue;
        if (outermost == nullptr || plant.stackDepth > outermost->stackDepth) outermost = &plant;
    }
    return outermost;
}

std::vector<PlantEntity*> World::protectStackAt(int row, int col) {
    std::vector<PlantEntity*> stack;
    for (auto& plant : plants_) {
        if (plant.row == row && plant.col == col) stack.push_back(&plant);
    }
    std::stable_sort(stack.begin(), stack.end(), [](const PlantEntity* a, const PlantEntity* b) {
        return a->stackDepth < b->stackDepth;
    });
    return stack;
}

int World::deepestProtectStack() const {
    std::map<std::pair<int, int>, int> perCell;
    int deepest = 0;
    for (const auto& plant : plants_) {
        if (!plant.protectedPlant) continue;
        const int depth = ++perCell[{plant.row, plant.col}];
        deepest = std::max(deepest, depth);
    }
    return deepest;
}

PlantEntity* World::plantById(EntityId id) {
    for (auto& plant : plants_) {
        if (plant.id == id) return &plant;
    }
    return nullptr;
}

GridItemEntity* World::gridItemAt(int row, int col) {
    for (auto& item : gridItems_) {
        if (item.alive && item.type != marketFrostPlate && item.row == row && item.col == col) return &item;
    }
    return nullptr;
}

ZombieEntity* World::zombieById(EntityId id) {
    for (auto& zombie : zombies_) {
        if (zombie.id == id) return &zombie;
    }
    return nullptr;
}

ZombieEntity* World::firstZombieAhead(int row, double from, double range) {
    ZombieEntity* best = nullptr;
    for (auto& zombie : zombies_) {
        if (!zombie.alive || zombie.supportSpirit || zombie.marketAllyUntil != 0 ||
            zombie.airborne(tick_) || zombie.row != row) continue;
        if (zombie.x < from - tuning::kShotBehindToleranceCols) continue; // already walked past
        if (zombie.x - from > range) continue;
        if (!best || zombie.x < best->x) best = &zombie;
    }
    return best;
}

void World::damagePlant(EntityId id, double amount) {
    auto* plant = plantById(id);
    if (!plant || !plant->alive) return;
    if (amount > 0 && (!plant->damagePulse || tick_ - *plant->damagePulse >= 12))
        plant->damagePulse = tick_;
    plant->hp -= amount;
    if (plant->hp > 0) return;
    plant->hp = 0;
    plant->alive = false;
    // S6: this is the single exit for a plant that died of damage - eaten, smashed by a
    // gargantuar, burned by a boss, spiked - so counting here cannot miss a path. `shovel()`
    // and the two fusion halves clear `alive` themselves and stay out of the count.
    ++plantsLost_;
    event("plant_died", Json{{"id", id}, {"type", plant->type}, {"row", plant->row}, {"col", plant->col}});
    // S5.13 protect mission: the sheet says how many of the protected plants must survive, not
    // "lose on the first death". Eighteen missions require fewer than they list (`beach_88` 4 of
    // 5, `carnival_90` 1 of 2), so dying plants are only a loss once the count drops below the
    // threshold - and `egypt_56` lists fifteen with a threshold of zero, which is a mission that
    // cannot be lost this way at all.
    if (plant->protectedPlant && mechanics_ != nullptr && status_ != "lost") {
        // C55: judge by the total, with the threshold clamped to what the board holds.
        const int required = requiredProtectedPlants();
        const int alive = aliveProtectedPlants();
        if (required > 0 && alive < required) {
            ++protectFailures_;
            status_ = "lost";
            event("protect_failed", Json{{"level", level_.id}, {"id", id}, {"type", plant->type},
                                         {"row", plant->row}, {"col", plant->col},
                                         {"mustProtect", mechanics_->protect.mustProtectCount},
                                         {"required", required}, {"alive", alive}});
            event("level_lost", Json{{"reason", "protected_plant_died"}, {"row", plant->row},
                                     {"x", centerOf(plant->col)}});
        }
    }
}

int World::requiredProtectedPlants() const {
    if (mechanics_ == nullptr) return 0;
    if (const auto* profile = activeMutatorProfile(); profile != nullptr &&
        std::any_of(profile->objectives.begin(), profile->objectives.end(),
                    [](const auto& goal) { return goal.kind == "protect" && !goal.required; })) return 0;
    // C55: never ask for more survivors than actually stand. On every shipped level the stacks now
    // reach the sheet's own number, so this is the sheet's value; it only differs on a board whose
    // cells are blocked by grid items, where `protectClamped()` says the level is zero-tolerance.
    return std::min(mechanics_->protect.requiredSurvivors(), protectedPlants_);
}

int World::requestedProtectedPlants() const {
    return mechanics_ != nullptr ? mechanics_->protect.requiredSurvivors() : 0;
}

int World::aliveProtectedPlants() const {
    int alive = 0;
    for (const auto& plant : plants_)
        if (plant.alive && plant.protectedPlant) ++alive;
    return alive;
}

int World::mowersLeft() const {
    int ready = 0;
    for (const auto& mower : mowers_) {
        if (mower.state == 0) ++ready;
    }
    return ready;
}

void World::damageZombie(EntityId id, double amount, bool ignoreArmor, bool countsAsKill) {
    damageZombie(id, amount, ignoreArmor, countsAsKill, false);
}

void World::damageZombie(EntityId id, double amount, bool ignoreArmor, bool countsAsKill, bool bypassShovel) {
    auto* zombie = zombieById(id);
    if (!zombie || !zombie->alive || zombie->supportSpirit || zombie->marketAllyUntil != 0 ||
        zombie->airborne(tick_)) return;
    const auto boon = spiritBoon(*zombie, tick_);
    if (boon == "spirit_cyan") amount *= 0.8;
    if (boon == "spirit_red") amount *= 0.65;
    if (amount > 0 && (!zombie->damagePulse || tick_ - *zombie->damagePulse >= 12))
        zombie->damagePulse = tick_;
    if (zombie->isBoss && zombie->bossStages > 0) {
        damageBoss(*zombie, amount, countsAsKill);
        return;
    }
    double rest = amount;
    // ---- S5.11: the layer walk -----------------------------------------------------------
    // Order is the sheet's `armorIds` order, never sorted. Per layer:
    //   invincible + passdamage -> immune, and the hit carries on to the next layer
    //   invincible              -> immune *and* blocking: nothing behind it takes damage
    //   pooled                  -> takes min(hp, rest); a break emits `armor_broken`, plus
    //                              `armor_dropped` when the sheet says droppable
    //   break + absorboverflow  -> the hit that breaks it loses whatever was left
    //   break + passdamage      -> the leftover continues to the next layer
    //   break, neither flag     -> the leftover skips the rest of the stack and reaches hp,
    //                              which is exactly what the old single pool did
    if (!ignoreArmor) {
        for (ArmorLayerState& layer : zombie->armorLayers) {
            if (bypassShovel && layer.armorId == "ShovelDefault") continue;
            if (!layer.poolsHitPoints()) {
                if (layer.invincible() && !layer.passDamage()) {
                    event("armor_blocked",
                          Json{{"id", id}, {"type", zombie->type}, {"armor", layer.armorId},
                               {"flags", layer.flagNames()}});
                    return; // 打不穿也传不过去：后面的层和本体都不掉血
                }
                continue; // invincible+passdamage, or a dangling id with no row behind it
            }
            if (layer.hp <= 0.0) continue; // broken earlier in the level
            const double absorbed = std::min(layer.hp, rest);
            layer.hp -= absorbed;
            rest -= absorbed;
            zombie->armorHp -= absorbed;
            if (layer.hp > 0.0) return; // the layer held; everything behind it is untouched
            event("armor_broken",
                  Json{{"id", id}, {"type", zombie->type}, {"armor", layer.armorId},
                       {"flags", layer.flagNames()}});
            if (layer.droppable())
                event("armor_dropped", Json{{"id", id}, {"armor", layer.armorId}, {"layer", layer.artLayer}});
            if (rest <= 0.0) return;
            if (layer.absorbOverflow()) {
                event("armor_absorbed", Json{{"id", id}, {"armor", layer.armorId}, {"lost", rest}});
                return;
            }
            if (!layer.passDamage()) break; // 溢出直达本体（S5.11 之前的单池行为）
        }
    }
    zombie->hp -= rest;
    if (zombie->hp > 0) return;
    zombie->hp = 0;
    zombie->alive = false;
    zombie->state = ZombieState::dying;
    zombie->deathTick = tick_;
    if (laneVariant_ != nullptr && laneVariant_->deathExplosion) deathExplosions_.emplace_back(zombie->row, zombie->x);
    if (countsAsKill) {
        if (++killed_ % 6 == 0) dropPlantFood(zombie->row, zombie->x);
        if (mutatorMeasure_) {
            const auto* packed = catalog_.rules ? catalog_.rules->findZombie(zombie->type) : nullptr;
            const double points = packed ? packed->wavePointCost.value_or(100.0) : 100.0;
            mutatorScore_ += static_cast<std::uint64_t>(std::clamp(points, 1.0, 10000.0) * 100);
        }
    }
    event("zombie_died", Json{{"id", id}, {"type", zombie->type}, {"row", zombie->row}, {"x", zombie->x}});
}

void World::resolveDeathExplosions() {
    const auto& profile = *laneVariant_;
    // The mode sheet specifies damage by target type. A blast reaches the surrounding cells.
    for (std::size_t index = 0; index < deathExplosions_.size(); ++index) {
        const auto [row, x] = deathExplosions_[index];
        const auto inBlast = [row, x](int targetRow, double targetX) {
            return std::abs(targetRow - row) <= 1 && std::abs(targetX - x) <= 1.05;
        };
        event("zombie_death_explosion", Json{{"row", row}, {"x", x}, {"radius", 1.05},
                                             {"zombieDamage", profile.explosionZombieDamage},
                                             {"plantDamage", profile.explosionPlantDamage},
                                             {"gridDamage", profile.explosionGridDamage}});
        if (profile.explosionZombieDamage > 0.0) {
            for (const auto& zombie : zombies_) {
                if (zombie.alive && inBlast(zombie.row, zombie.x)) damageZombie(zombie.id, profile.explosionZombieDamage);
            }
        }
        if (profile.explosionPlantDamage > 0.0) {
            for (const auto& plant : plants_) {
                if (plant.alive && inBlast(plant.row, centerOf(plant.col))) damagePlant(plant.id, profile.explosionPlantDamage);
            }
        }
        if (profile.explosionGridDamage > 0.0) {
            for (auto& item : gridItems_) {
                if (item.alive && inBlast(item.row, centerOf(item.col))) damageGridItem(item, profile.explosionGridDamage);
            }
        }
    }
    deathExplosions_.clear();
}

void World::removePlant(EntityId id) {
    auto* plant = plantById(id);
    if (!plant || !plant->alive) return;
    if (options_.laneVariants && !finished() && plant->protectedPlant && requiredProtectedPlants() > 0) {
        damagePlant(id, plant->hp);
        return;
    }
    plant->alive = false;
    event("plant_removed", Json{{"id", id}, {"type", plant->type}});
}

void World::removeZombie(EntityId id) {
    auto* zombie = zombieById(id);
    if (!zombie || !zombie->alive) return;
    zombie->alive = false;
    zombie->hp = 0;
    zombie->state = ZombieState::dying;
    zombie->deathTick = tick_;
    // A despawn is not a kill: `killed_` stays reserved for damage kills so the
    // clear-rate shown in reports cannot be inflated by cleanup.
    ++removed_;
    event("zombie_removed", Json{{"id", id}, {"type", zombie->type}});
}

void World::plantStrikeZombie(EntityId id, double amount, EntityId sourcePlant) {
    const auto* source = plantById(sourcePlant);
    if (source != nullptr) {
        amount *= marketPlantDamage();
        if (const auto* factor = mutatorFactor(source->type); factor != nullptr) amount *= factor->damage;
    }
    const auto element = source != nullptr && elementRules_ != nullptr
        ? elementRules_->plantElement(source->type, findPlant(source->type)) : std::string{};
    strikeZombie(id, amount, element);
}

void World::applyZombieCondition(ZombieEntity& zombie, std::string_view kind, double seconds) {
    if (!zombie.alive || zombie.bossOwner != 0 || seconds <= 0) return;
    bool newlyActive = false;
    if (kind == "freeze") {
        newlyActive = zombie.frozenUntil <= tick_;
        zombie.freezeThrough(tick_, tick_ + ticksOf(seconds));
    } else if (kind == "chill") {
        newlyActive = zombie.slowUntilTick <= static_cast<double>(tick_);
        zombie.slowUntilTick = std::max(zombie.slowUntilTick, static_cast<double>(tick_ + ticksOf(seconds)));
    } else if (kind == "stun") {
        newlyActive = zombie.stunnedUntil <= tick_;
        zombie.stunnedUntil = std::max(zombie.stunnedUntil, tick_ + ticksOf(seconds));
    }
    if (mutatorMeasure_ && newlyActive) ++mutatorConditions_[std::string(kind)];
}

void World::applyZombieConditions(ZombieEntity& zombie, const ZombieConditions& conditions) {
    if (!conditions.any()) return;
    applyZombieCondition(zombie, "chill", conditions.chill);
    applyZombieCondition(zombie, "freeze", conditions.freeze);
    applyZombieCondition(zombie, "stun", conditions.stun);
}

void World::strikeZombie(EntityId id, double amount, std::string_view element) {
    strikeZombie(id, amount, element, false);
}

void World::strikeZombie(EntityId id, double amount, std::string_view element, bool lobbed) {
    const bool bypassShovel = options_.laneVariants && lobbed;
    const auto applyImpact = [&](double damage) { damageZombie(id, damage, false, true, bypassShovel); };
    if (elementRules_ == nullptr) {
        applyImpact(amount);
        return;
    }
    auto* zombie = zombieById(id);
    if (zombie == nullptr || !zombie->alive || zombie->airborne(tick_)) return;
    if (elementRules_->attachmentSeconds(element) <= 0.0) {
        applyImpact(amount * (zombie->vulnerableUntil > tick_ ? zombie->physicalMultiplier : 1.0));
        return;
    }
    const auto attach = [this](ZombieEntity& target, std::string_view name) {
        if (name == "wind") return;
        const auto expiry = tick_ + ticksOf(elementRules_->attachmentSeconds(name));
        const auto existing = std::find_if(target.elements.begin(), target.elements.end(),
                                           [&](const auto& entry) { return entry.first == name; });
        if (existing == target.elements.end()) target.elements.emplace_back(std::string(name), expiry);
        else existing->second = std::max(existing->second, expiry);
    };
    const ElementReaction* reaction = nullptr;
    std::string attached;
    if (tick_ >= zombie->elementReactionReady) {
        for (const auto& entry : zombie->elements) {
            if (entry.second <= tick_) continue;
            reaction = elementRules_->reaction(element, entry.first);
            if (reaction == nullptr) continue;
            attached = entry.first;
            break;
        }
    }
    if (reaction == nullptr) {
        attach(*zombie, element);
        applyImpact(amount);
        return;
    }
    zombie->elementReactionReady = tick_ + ticksOf(2.0);
    const bool directionalHeat = element == "fire" && (attached == "water" || attached == "ice") ||
                                 attached == "fire" && (element == "water" || element == "ice");
    const auto consumed = [&](std::string_view name) {
        if (directionalHeat) return name == attached;
        return std::find(reaction->clear.begin(), reaction->clear.end(), name) != reaction->clear.end();
    };
    std::erase_if(zombie->elements, [&](const auto& entry) { return consumed(entry.first); });
    if (!consumed(element)) attach(*zombie, element);
    double multiplier = reaction->multiplier;
    const auto& directional = reaction->directional;
    if (directional.value("attack", std::string{}) == element &&
        directional.value("attached", std::string{}) == attached) {
        multiplier = directional.value("mult", multiplier);
    }
    if (element == "fire" && attached == "water") multiplier = 1.5;
    const int row = zombie->row;
    const double x = zombie->x;
    event("element_reaction", Json{{"id", id}, {"type", zombie->type}, {"attack", element},
                                   {"attached", attached}, {"name", reaction->name}, {"row", row}, {"x", x}});
    applyImpact(amount * multiplier);
    for (const auto& effect : reaction->effects) {
        const auto kind = effect.value("type", std::string{});
        if (kind == "freeze") {
            applyZombieCondition(*zombie, "freeze", effect.at("seconds").get<double>());
        } else if (kind == "vulnerable") {
            zombie->vulnerableUntil = std::max(zombie->vulnerableUntil, tick_ + ticksOf(effect.at("seconds").get<double>()));
            zombie->physicalMultiplier = 1.0 + effect.at("mult").get<double>();
        } else if (kind == "aoe" || kind == "spread") {
            const bool electricity = (element == "thunder" && attached == "water") ||
                                     (element == "water" && attached == "thunder");
            for (auto& other : zombies_) {
                if (!other.alive || other.airborne(tick_) || std::abs(other.row - row) > 1 ||
                    std::abs(std::floor(other.x) - std::floor(x)) > 1.0) continue;
                if (kind == "spread") {
                    if (other.id != id) {
                        const auto spread = effect.at("element").get<std::string>();
                        const bool conflicting = std::any_of(other.elements.begin(), other.elements.end(),
                            [&](const auto& state) { return state.second > tick_ && state.first != spread; });
                        if (conflicting) {
                            std::erase_if(other.elements, [&](const auto& state) { return state.first != spread; });
                        } else {
                            attach(other, spread);
                        }
                        damageZombie(other.id, 10.0);
                    }
                    continue;
                }
                if (electricity) {
                    if (other.id == id || std::none_of(other.elements.begin(), other.elements.end(),
                            [this](const auto& state) { return state.first == "water" && state.second > tick_; }))
                        continue;
                }
                const auto& damage = effect.at("damage");
                const auto burst = damage.is_number() ? damage.get<double>() : std::min(amount, effect.at("cap").get<double>());
                damageZombie(other.id, burst); // secondary damage never recursively triggers reactions
            }
        }
    }
}

void World::explode(int row, double x, double radius, double damage, double splash,
                    EntityId sourcePlant, ZombieConditions conditions, std::string_view shape) {
    const auto before = killed_;
    if (const auto* plant = plantById(sourcePlant); plant != nullptr) {
        if (const auto* factor = mutatorFactor(plant->type); factor != nullptr) {
            conditions.chill *= factor->condition;
            conditions.freeze *= factor->condition;
            conditions.stun *= factor->condition;
        }
    }
    for (auto& zombie : zombies_) {
        if (!zombie.alive || zombie.airborne(tick_)) continue;
        const int rowDistance = std::abs(zombie.row - row);
        const double columnDistance = std::abs(zombie.x - x);
        const double factor = rowDistance == 0 ? 1.0 : splash;
        if (rowDistance <= 1 && columnDistance <= radius && factor > 0 && damage > 0)
            plantStrikeZombie(zombie.id, damage * factor, sourcePlant);
        const bool affected = shape == "board" ? true :
                              shape == "row" ? rowDistance == 0 :
                              shape == "row_adjacent" ? rowDistance == 1 :
                              shape == "column_gridwide" ? columnDistance <= radius :
                              rowDistance <= 1 && columnDistance <= radius && factor > 0;
        if (affected) applyZombieConditions(zombie, conditions);
    }
    if (const auto* source = plantById(sourcePlant); source != nullptr) {
        event("plant_blast", Json{{"id", sourcePlant}, {"type", source->type}, {"defeats", killed_ - before}});
    }
    // S5.13: an explosion also clears grid items in its cell radius - that is the whole point of
    // "墓碑可被炸". Rows are handled like zombies: full damage on the blast row, `splash` on the
    // neighbours, and no damage when the caller passed no splash factor.
    for (auto& item : gridItems_) {
        if (!item.alive) continue;
        if (std::abs(item.row - row) > 1) continue;
        if (std::abs(centerOf(item.col) - x) > radius) continue;
        const double factor = item.row == row ? 1.0 : (splash > 0 ? splash : 0.0);
        if (factor <= 0 || damage <= 0) continue;
        damageGridItem(item, damage * factor);
    }
    event("explosion", Json{{"row", row}, {"x", x}, {"radius", radius}, {"damage", damage}});
}

EntityId World::spawnShot(int row, double x, double damage, const std::string& projectileType, int pierce,
                          double splash, ZombieConditions conditions, EntityId owner) {
    if (shots_.size() >= static_cast<std::size_t>(tuning::kMaxShots)) return 0;
    ShotEntity shot;
    shot.id = nextId_++;
    shot.row = row;
    shot.x = x;
    shot.launchX = x;
    shot.damage = damage;
    shot.speed = tuning::kShotSpeedColsPerSec;
    shot.pierce = pierce;
    shot.splash = splash;
    shot.conditions = conditions;
    shot.owner = owner;
    shot.projectileType = projectileType;
    // Keep the launch offset for presentation when the firing plant leaves the board.
    if (const PlantEntity* shooter = plantById(owner); shooter != nullptr) {
        const auto& offsets = spawnOffsetsTable();
        const double launchY = offsets.launchYPixels(shooter->type);
        shot.launchYRows = launchY / offsets.pxPerRow();
        noteSpawnOffsetApplied(launchY);
        if (elementRules_ != nullptr) shot.element = elementRules_->plantElement(shooter->type, findPlant(shooter->type));
    }
    shot.speed = tuning::kShotSpeedColsPerSec;
    shot.hitRadius = tuning::kShotHitRadius;
    shot.splashRadius = tuning::kShotSplashRadiusCols;
    shot.landX = x;

    // S5.9: a shot id that the table knows overrides the two global constants. An unknown id keeps
    // them and says so once per spawn: silently firing a pea at the old speed hid the miss, and
    // throwing would turn a data gap into a crash.
    const ProjectileSpec* spec = projectiles_ ? projectiles_->find(projectileType) : nullptr;
    if (spec) {
        shot.conditions.stun = std::max(shot.conditions.stun, spec->stunSeconds);
        if (spec->speedCols > 0.0) shot.speed = spec->speedCols;
        if (spec->hitRadiusCols > 0.0) shot.hitRadius = spec->hitRadiusCols;
        shot.trajectory = spec->trajectory;
        if (shot.trajectory == Trajectory::stationary && spec->lifetimeSeconds > 0.0) {
            const auto duration = static_cast<std::uint64_t>(std::ceil(spec->lifetimeSeconds / tuning::kStepSeconds));
            shot.expires = tick_ + duration;
        }
        shot.lobbed = spec->trajectory == Trajectory::arc || spec->trajectory == Trajectory::drop;
        if (shot.lobbed) shot.landX = x + std::max(0.0, shot.speed) * tuning::kLobFlightSeconds;
        if (spec->hasSplash) {
            if (shot.splash <= 0.0) shot.splash = 1.0; // "this shot splashes at all"
            shot.splashDamage = spec->splashDamage;
            if (spec->splashRadiusCells > 0.0) shot.splashRadius = spec->splashRadiusCells;
        }
        // The table caps total targets. The live shot stores hits after the first one.
        if (spec->hasPierce && spec->pierceHits > 0 && shot.pierce <= 0) shot.pierce = spec->pierceHits - 1;
        if (shot.damage <= 0.0 && spec->hasDamage) shot.damage = spec->damage;
        // A pkg-specific copy exists but the sheet records only *which* keys differ, never their
        // values, so the canonical numbers are used and the substitution is named once per id.
        if (!spec->variantPkgs.empty() && notedProjectiles_.insert(spec->id).second) {
            event("projectile_variant_fallback",
                  Json{{"projectile", spec->id}, {"pkg", spec->pkg}, {"variants", spec->variantPkgs}});
        }
    } else if (projectiles_ && !projectileType.empty() && notedProjectiles_.insert(projectileType).second) {
        event("projectile_unknown", Json{{"projectile", projectileType}, {"row", row}, {"x", x}});
    }
    if (const auto* shooter = plantById(owner); shooter != nullptr) {
        if (const auto* def = findPlant(shooter->type); spec != nullptr && def != nullptr && def->raw.is_object()) {
            const auto overrideSpeed = def->raw.find("projectile_speed");
            if (overrideSpeed != def->raw.end() && overrideSpeed->is_number() && overrideSpeed->get<double>() > 0.0) {
                shot.speed = overrideSpeed->get<double>();
                if (shot.lobbed) shot.landX = x + shot.speed * tuning::kLobFlightSeconds;
            }
        }
        shot.damage *= marketPlantDamage();
        shot.splashDamage *= marketPlantDamage();
        if (const auto* factor = mutatorFactor(shooter->type); factor != nullptr) {
            shot.damage *= factor->damage;
            shot.splashDamage *= factor->damage;
            shot.conditions.chill *= factor->condition;
            shot.conditions.freeze *= factor->condition;
            shot.conditions.stun *= factor->condition;
        }
    }
    shots_.push_back(shot);
    // Presentation-only hook (T38 audio): the engine never plays sounds, but it must say when a
    // shot and a sun came into being, otherwise the audio layer can only guess from health deltas.
    // Events are not part of hash(), so adding them cannot move a single existing hash.
    event("shot_fired", Json{{"id", shot.id}, {"owner", owner}, {"row", row}, {"x", x},
                             {"projectile", projectileType}, {"damage", shot.damage}});
    return shot.id;
}

EntityId World::spawnSun(double x, int row, int value, bool producedByPlant) {
    if (suns_.size() >= static_cast<std::size_t>(tuning::kMaxSuns)) return 0;
    SunEntity sun;
    sun.id = nextId_++;
    sun.x = x;
    sun.y = row < 0 ? 0.0 : static_cast<double>(row) + 0.5;
    sun.row = row;
    sun.value = value;
    sun.expires = tick_ + static_cast<std::uint64_t>(tuning::kSunLifetimeTicks);
    suns_.push_back(sun);
    if (mutatorMeasure_ && producedByPlant) mutatorProducedSun_ += value;
    event("sun_spawned", Json{{"id", sun.id}, {"row", row}, {"x", x}, {"value", value}});
    return sun.id;
}

void World::event(const std::string& type, Json details) {
    if (mutatorMeasure_ && type == "planted") {
        const auto count = std::count_if(plants_.begin(), plants_.end(), [](const auto& plant) { return plant.alive; });
        mutatorPeakPlants_ = std::max(mutatorPeakPlants_, static_cast<int>(count));
    }
    events_.push_back(Json{{"tick", tick_}, {"type", type}, {"details", std::move(details)}});
}

void World::noteUnwiredPlant(const std::string& name) {
    // `tickPlants` calls this every frame for a family without an implementation.
    // Count the family once, otherwise 60 ticks == 60 "unwired plants" in reports.
    if (unwiredPlantNames_.insert(name).second) ++unwiredPlants_;
}

void World::noteUnwiredZombie(const std::string& name) {
    if (unwiredZombieNames_.insert(name).second) ++unwiredZombies_;
}

std::uint32_t World::randomBelow(std::uint32_t bound) {
    if (bound == 0) return 0;
    std::uniform_int_distribution<std::uint32_t> dist(0, bound - 1);
    return dist(rng_);
}

double World::randomRange(double low, double high) {
    if (high <= low) return low;
    std::uniform_real_distribution<double> dist(low, high);
    return dist(rng_);
}

const PlantDefinition* World::findPlant(const std::string& type) const {
    const auto it = catalog_.plants.find(type);
    return it == catalog_.plants.end() ? nullptr : &it->second;
}

const ZombieDefinition* World::findZombie(const std::string& type) const {
    const auto it = catalog_.zombies.find(type);
    return it == catalog_.zombies.end() ? nullptr : &it->second;
}

std::uint64_t World::cooldown(const std::string& type) const {
    const auto it = cooldowns_.find(type);
    return it == cooldowns_.end() ? 0 : it->second;
}

// ----------------------------------------------------------- snapshot/hash ---
std::uint64_t World::hash() const {
    std::uint64_t value = 1469598103934665603ULL;
    const auto mix = [&value](const std::string& text) {
        for (unsigned char byte : text) {
            value ^= byte;
            value *= 1099511628211ULL;
        }
    };
    std::ostringstream out;
    if (nightMode()) out << "night;";
    out << tick_ << '|' << status_ << '|' << sun_ << '|' << director_.spawnedWaves() << '|' << zombies_.size()
        << '|' << plants_.size() << '|' << shots_.size() << '|' << suns_.size() << '|' << nextId_ << '|'
        << spawned_ << '|' << killed_ << '|' << removed_ << '|' << quantize(skySunTimer_) << '|'
        << (firstSkySunSpawned_ ? 1 : 0) << '|';
    if (!waveInitialHealth_.empty() && !director_.allSpawned()) {
        out << 'W' << director_.lastTick();
        for (const double health : waveInitialHealth_) out << ',' << quantize(health);
        out << ';';
    }
    // Pending player cooldowns change what can happen next, so a hash that skipped
    // them would report "identical" for two worlds that diverge on the next click.
    for (const auto& [type, readyTick] : cooldowns_) out << 'C' << type << ',' << readyTick << ';';
    for (const auto& plant : plants_) {
        out << 'P' << plant.id << ',' << plant.row << ',' << plant.col << ',' << quantize(plant.hp) << ','
            << plant.type << ',' << quantize(plant.actionTimer) << ';';
        for (const auto& slot : plant.slots) {
            out << 'p' << slot.kind << ',' << slot.remainingTicks << ';';
            if (slot.lastConditionTarget != 0) out << 'l' << slot.lastConditionTarget << ';';
        }
        // S5.7 state, but only while it is in play: appending `plantFoodTicks=0` to every plant
        // would move every recorded baseline hash for a difference that cannot exist.
        if (plant.plantFoodTicks > 0 || plant.plantFoodArmed) {
            out << 'f' << plant.plantFoodTicks << ',' << (plant.plantFoodArmed ? 1 : 0) << ';';
        }
        if (plant.chilledUntil > tick_ || plant.wetUntil > tick_)
            out << 'w' << plant.chilledUntil << ',' << plant.wetUntil << ';';
        if (plant.frozenUntil > tick_) out << 'i' << plant.frozenUntil << ';';
    }
    // S5.13: grid items and the belt's hand decide what can be planted next, so both are state.
    // Appended only when they exist, which keeps every non-mechanics level byte-identical.
    for (const auto& item : gridItems_) {
        out << 'I' << item.id << ',' << item.row << ',' << item.col << ',' << item.type << ','
            << quantize(item.hp) << ';';
        if (item.expires != 0) out << "MI" << item.expires << ';';
    }
    for (const auto& item : pendingMarketCrates_) out << "MP" << item.id << ',' << item.type << ';';
    for (std::size_t index = 0; index < marketEffects_.size(); ++index) {
        if (marketEffects_[index] > tick_) out << "ME" << index << ',' << marketEffects_[index] << ';';
    }
    for (const auto& strike : volcanoStrikes_) {
        if (strike.impactTick > tick_) out << "VB" << strike.row << ',' << strike.col << ',' << strike.impactTick << ';';
    }
    if (!conveyorCards_.empty()) {
        out << 'Y';
        for (std::size_t index = 0; index < conveyorCards_.size(); ++index) {
            out << conveyorCards_[index];
            if (conveyorCardBoosted(index)) out << '^';
            out << ',';
        }
        out << ';' << conveyorRng_;
    }
    for (const auto& [cell, group] : relayTiles_)
        out << "RT" << cell.first << ',' << cell.second << ',' << group << ';';
    // A1 (T80): which vases are still standing is the whole state of a vasebreaker board, and the
    // generator decides which cells the level's remaining vases would take, so both are hashed -
    // only on a vasebreaker level, which keeps every other baseline byte-identical.
    if (vasebreaker_) {
        for (const auto& vase : vases_) {
            out << 'V' << vase.id << ',' << vase.row << ',' << vase.col << ','
                << static_cast<int>(vase.content) << ',' << vase.payload << ',' << vase.amount << ';';
        }
        for (const auto& card : vaseCards_) out << 'K' << card.plant << ',' << card.row << ',' << card.col << ';';
        out << 'Q' << vaseRng_;
    }
    // Fusion changes what stands on the lawn, so the count belongs in the hash; it is only
    // mixed in once something fused, which keeps pre-S5 baselines byte-identical.
    if (fusions_ > 0) out << 'G' << fusions_ << ';';
    if (lastStandWaiting_ || combatStartTick_ != 0) out << 'L' << lastStandWaiting_ << ',' << combatStartTick_ << ';';
    if (challenge_ != ChallengeMode::none) {
        out << "CH" << static_cast<int>(challenge_) << ',' << challengeCompleted_ << ','
            << challengeTarget_ << ',' << challengeDuration_ << ';';
        for (const auto id : guardsAhead_) out << 'a' << id << ';';
        for (const auto& [cell, rooting] : rooting_)
            out << 'n' << cell.first << ',' << cell.second << ',' << rooting.first << ',' << rooting.second << ';';
    }
    if (tideMode()) out << "WP" << tideColumn_ << ',' << drainedTideColumn_ << ',' << tideDrainedUntil_ << ','
                        << tidePumpReadyTick_ << ';';
    for (const auto col : chargedColumns_) out << "CR" << col << ';';
    for (const auto& [row, x] : deathExplosions_) out << 'E' << row << ',' << quantize(x) << ';';
    if (plantFoodCapacity() > 0) {
        out << 'F' << plantFoodCapacity() << ',' << plantFoodCharges_ << ';';
        if (levelFood_ != nullptr && !levelFood_->waves.empty()) out << 'K' << levelFoodWave_ << ';';
        for (const auto& pickup : plantFoodPickups_)
            out << 'f' << pickup.id << ',' << pickup.row << ',' << quantize(pickup.x) << ',' << pickup.expires << ';';
    }
    for (const auto& type : options_.gardenBoosts) {
        out << 'g' << type << ',' << gardenBoostsUsed_.contains(type) << ';';
    }
    for (const auto& zombie : zombies_) {
        out << 'Z' << zombie.id << ',' << zombie.row << ',' << quantize(zombie.x) << ',' << quantize(zombie.hp) << ','
            << quantize(zombie.armorHp) << ',' << static_cast<int>(zombie.state) << ','
            << quantize(zombie.slowUntilTick) << ',' << zombie.nextSpecialTick << ',' << zombie.target << ','
            << quantize(zombie.speed) << ',' << zombie.family << ',' << zombie.deathTick << ';';
        // Boss state is appended only for a staged boss, so a world without one hashes
        // exactly as it did before S5.8.
        if (zombie.isBoss && zombie.bossStages > 0) {
            out << 'B' << zombie.stageIndex << ',' << zombie.bossStages << ',' << quantize(zombie.bossHp) << ','
                << zombie.bossIdleTicks << ',' << zombie.bossStunTicks << ',' << zombie.bossStageReadyTick << ','
                << zombie.bossRecoveryEndTick << ';';
            if (zombie.bossActionCursor > 0 || zombie.bossPendingAction > 0) {
                out << 'b' << zombie.bossActionCursor << ',' << zombie.bossRepeatsLeft << ','
                    << zombie.bossPendingAction << ',' << zombie.bossImpactTick << ','
                    << quantize(zombie.bossCastDamage) << ';';
                for (const auto& [row, col] : zombie.bossTargets) out << '(' << row << ',' << col << ')';
            }
        }
        if (zombie.airborne(tick_)) out << 'D' << zombie.airborneUntil << ';';
        if (zombie.waveIndex && !director_.allSpawned()) out << 'A' << *zombie.waveIndex << ';';
        if (zombie.frozenUntil > tick_) out << 'F' << zombie.frozenUntil << ';';
        if (zombie.stunnedUntil > tick_) out << 'T' << zombie.stunnedUntil << ';';
        if (zombie.bossRallyUntil > tick_) out << 'j' << zombie.bossRallyUntil << ';';
        if (zombie.marketAllyUntil != 0) out << "MA" << zombie.marketAllyUntil << ';';
        if (zombie.vulnerableUntil > tick_) {
            out << 'v' << zombie.vulnerableUntil << ',' << quantize(zombie.physicalMultiplier) << ';';
        }
        for (const auto& [element, expires] : zombie.elements) out << 'e' << element << ',' << expires << ';';
        if (zombie.elementReactionReady > tick_) out << 'E' << zombie.elementReactionReady << ';';
        if (zombie.smashImpactTick != 0) out << 'H' << zombie.smashImpactTick << ';';
        if (zombie.rangedImpactTick != 0) out << 's' << zombie.rangedImpactTick << ',' << zombie.rangedTargetColumn << ';';
        // S5.11: per-layer hit points are state only once a zombie carries more than one layer
        // (kongfu_armor3's three cloths, mausoleum_drunk's five jars). A single layer is fully
        // described by `armorHp`, so single-layer zombies keep the pre-S5.11 hash byte for byte.
        if (zombie.armorLayers.size() > 1) {
            out << 'A';
            for (const ArmorLayerState& layer : zombie.armorLayers) out << quantize(layer.hp) << ',';
            out << ';';
        }
    }
    for (const auto& shot : shots_) {
        out << 'S' << shot.id << ',' << shot.row << ',' << quantize(shot.x) << ',' << quantize(shot.damage) << ','
            << quantize(shot.speed) << ',' << shot.pierce << ',' << quantize(shot.splash) << ','
            << quantize(shot.conditions.chill) << ',' << shot.owner << ';';
        if (shot.conditions.freeze > 0 || shot.conditions.stun > 0)
            out << 't' << quantize(shot.conditions.freeze) << ',' << quantize(shot.conditions.stun) << ';';
        if (!shot.element.empty()) out << 's' << shot.element << ';';
        if (shot.expires != 0) out << 'e' << shot.expires << ';';
        for (const auto target : shot.hitZombies) out << 'h' << target << ';';
    }
    for (const auto& queued : spawnerQueue_) {
        if (queued.kind != "spawners.spider" && queued.kind != "boss") continue;
        out << 'd' << queued.kind << ',' << queued.type << ',' << queued.row << ',' << quantize(queued.x) << ','
            << queued.dueTick << ',' << queued.fallTicks << ';';
    }
    for (const auto& sun : suns_) {
        out << 'U' << sun.id << ',' << quantize(sun.x) << ',' << sun.row << ',' << sun.value << ',' << sun.expires
            << ';';
    }
    for (const auto& mower : mowers_) {
        out << 'M' << mower.row << ',' << quantize(mower.x) << ',' << mower.state << ';';
        if (mower.refills != 0 || mower.repairUntil != 0)
            out << 'm' << mower.refills << ',' << mower.repairUntil << ';';
    }
    // S3/A2: a cart's cell, position and rider decide what can happen next. Written only when a
    // level has carts, so every non-rail baseline keeps its old hash byte for byte.
    for (const auto& cart : carts_) {
        out << 'X' << cart.id << ',' << cart.row << ',' << cart.col << ',' << quantize(cart.x) << ','
            << quantize(cart.hp) << ',' << cart.plant << ',' << (cart.derailed ? 1 : 0) << ';';
    }
    // The generator's state is the only record of future random draws; without it
    // two worlds that will pick different rows can hash the same.
    if (bossDefinition_ != nullptr && bossSpawned_) out << 'r' << bossRng_;
    if (riftEncounter() && bossSpawned_) {
        out << 'G' << riftBattery_.active << ',' << riftBattery_.cleared << ',' << riftBattery_.gems << ','
            << riftBattery_.goldCoins << ',' << riftBattery_.silverCoins << ',' << riftBattery_.sprouts << ';';
        for (const auto charge : riftChargeTicks_) out << charge << ',';
        out << riftBatteryRng_;
    }
    out << 'R' << rng_;
    mix(out.str());
    return value;
}

Snapshot World::snapshot() const {
    Snapshot snap;
    snap.level = level_.id;
    snap.status = status_;
    snap.tick = tick_;
    snap.paused = paused_;
    snap.sun = sun_;
    snap.wave = director_.spawnedWaves();
    snap.waves = director_.waveCount();
    snap.rows = rows_;
    snap.cols = cols_;
    snap.seed = seed_;
    snap.hash = hash();
    snap.plants.reserve(plants_.size());
    for (const auto& plant : plants_) {
        PlantView view{plant.id, plant.type, plant.family, plant.row, plant.col, plant.hp, plant.maxHp,
                       plant.born, 0, plant.stackDepth, plant.damagePulse};
        for (const auto& slot : plant.slots) view.busyTicks = std::max(view.busyTicks, slot.remainingTicks);
        snap.plants.push_back(view);
    }
    snap.zombies.reserve(zombies_.size());
    for (const auto& zombie : zombies_) {
        ZombieView view{zombie.id, zombie.type, zombie.className, zombie.family, zombie.row,
                        zombie.x, zombie.hp, zombie.maxHp, zombie.armorHp, zombie.state == ZombieState::eating,
                        zombie.damagePulse, zombie.deathTick, 0.0, {}, zombie.frozenUntil > tick_, true,
                        zombie.motionTick(tick_), zombie.smashImpactTick != 0};
        if (zombie.airborne(tick_)) {
            view.airborneProgress = static_cast<double>(zombie.airborneUntil - tick_) /
                                    static_cast<double>(zombie.airborneUntil - zombie.spawnTick);
        }
        for (const auto& [element, expires] : zombie.elements) {
            if (expires > tick_) view.elements.push_back(element);
        }
        if (laneVariant_ != nullptr && laneVariant_->invisible) {
            // The original Invisighoul objects have empty parameters. Use a short reveal
            // after hits, plus enemies in contact with plants, so players get readable feedback.
            view.visible = zombie.isBoss || !zombie.alive || zombie.state == ZombieState::eating ||
                           (zombie.damagePulse && tick_ - *zombie.damagePulse < ticksOf(1.0));
        }
        snap.zombies.push_back(std::move(view));
    }
    snap.shots.reserve(shots_.size());
    for (const auto& shot : shots_) {
        snap.shots.push_back(ShotView{shot.id, shot.row, shot.x, shot.damage, shot.projectileType});
    }
    snap.suns.reserve(suns_.size());
    for (const auto& sun : suns_) {
        snap.suns.push_back(SunView{sun.id, sun.x, sun.y, sun.row, sun.value, sun.expires});
    }
    snap.mowers.reserve(mowers_.size());
    for (const auto& mower : mowers_) snap.mowers.push_back(MowerView{mower.row, mower.x, mower.state});
    snap.vases.reserve(vases_.size());
    for (const auto& vase : vases_) {
        snap.vases.push_back(VaseView{vase.id, vase.row, vase.col, vaseContentName(vase.content)});
    }
    snap.carts.reserve(carts_.size());
    for (const auto& cart : carts_) {
        snap.carts.push_back(RailCartView{cart.id, cart.row, cart.col, cart.x, cart.hp, cart.maxHp,
                                          cart.derailed, cart.plant});
    }
    return snap;
}

// ----------------------------------------------------------- vasebreaker (A1) ---
void World::layVases() {
    if (vaseSpec_ == nullptr || vaseSpec_->empty()) return;
    const int lowColumn = std::max(0, vaseSpec_->minColumn);
    const int highColumn = vaseSpec_->maxColumn < 0 ? cols_ - 1 : std::min(cols_ - 1, vaseSpec_->maxColumn);
    const auto excluded = [this](int row, int col) {
        for (const auto& cell : vaseSpec_->excluded) {
            if (cell.first == row && cell.second == col) return true;
        }
        return false;
    };
    std::vector<std::pair<int, int>> band;
    std::vector<std::pair<int, int>> spill;
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            if (excluded(row, col) || gridItemAt(row, col) != nullptr) continue;
            if (col >= lowColumn && col <= highColumn) {
                band.emplace_back(row, col);
            } else {
                spill.emplace_back(row, col);
            }
        }
    }
    // All 459 entries of the shipped sheet carry `row: null, col: null`: the level says how many
    // vases hold each content type and which columns they may stand in, never which cell. So the
    // cells are drawn from that band with the level's own generator. This is a deterministic
    // inference (one seed per level), not a reading of the sheet - see the report.
    const auto shuffle = [](std::vector<std::pair<int, int>>& cells, std::mt19937& rng) {
        for (std::size_t i = cells.size(); i > 1; --i) {
            const std::size_t pick = static_cast<std::size_t>(rng() % i);
            std::swap(cells[i - 1], cells[pick]);
        }
    };
    shuffle(band, vaseRng_);
    shuffle(spill, vaseRng_);
    std::vector<std::pair<int, int>> cells = band;
    cells.insert(cells.end(), spill.begin(), spill.end());

    std::size_t cursor = 0;
    for (const VaseEntry& entry : vaseSpec_->entries) {
        for (int i = 0; i < entry.count; ++i) {
            if (cursor >= cells.size()) {
                // Four levels list more vases than their own column band holds (`egypt_57` asks for
                // 30 in a three-column band that fits 15), which is why the spill list exists; if
                // even the whole board runs out, the remainder is counted and named, never dropped.
                ++vasesUnplaced_;
                event("vase_unplaced", Json{{"level", level_.id},
                                            {"content", vaseContentName(entry.content)},
                                            {"value", entry.id}});
                continue;
            }
            VaseEntity vase;
            vase.id = nextId_++;
            vase.row = cells[cursor].first;
            vase.col = cells[cursor].second;
            vase.content = entry.content;
            vase.payload = entry.id;
            if (vase.content == VaseContent::sun) vase.amount = kVaseSunValue;
            ++cursor;
            vases_.push_back(vase);
        }
    }
    vaseTally_.total = static_cast<int>(vases_.size());
    event("vase_field_laid", Json{{"level", level_.id},
                                  {"vases", vaseTally_.total},
                                  {"columns", Json::array({lowColumn, highColumn})},
                                  {"unplaced", vasesUnplaced_}});
}

const VaseEntity* World::vaseAt(int row, int col) const {
    for (const auto& vase : vases_) {
        if (vase.alive && vase.row == row && vase.col == col) return &vase;
    }
    return nullptr;
}

World::VaseBreak World::breakVase(int row, int col) {
    VaseBreak result;
    if (finished()) return result;
    const auto it = std::find_if(vases_.begin(), vases_.end(), [row, col](const VaseEntity& vase) {
        return vase.alive && vase.row == row && vase.col == col;
    });
    // Nothing on that cell - including a second tap on a vase already smashed. The tap is a no-op
    // rather than a second payout, which is what makes the mode's economy honest.
    if (it == vases_.end()) return result;
    const VaseEntity vase = *it;
    it->alive = false;
    result.ok = true;
    result.kind = vaseContentName(vase.content);
    result.value = vase.payload;
    ++vaseTally_.broke;
    switch (vase.content) {
    case VaseContent::zombie: {
        ++vaseTally_.zombies;
        // The vase's own row is the only placement the level carries: the sheet never says where a
        // vase zombie walks in from, so it enters on that row at the vase's column.
        const bool spawned = spawnZombieAt(vase.payload, vase.row, centerOf(vase.col));
        if (!spawned) {
            event("vase_zombie_rejected", Json{{"level", level_.id}, {"zombie", vase.payload},
                                               {"row", vase.row}, {"col", vase.col}});
        }
        event("vase_spawn_zombie", Json{{"zombie", vase.payload}, {"row", vase.row}, {"col", vase.col}});
        break;
    }
    case VaseContent::plant:
        ++vaseTally_.plants;
        vaseCards_.push_back(VaseCard{vase.payload, vase.row, vase.col});
        event("vase_pickup", Json{{"kind", "plant"}, {"value", vase.payload},
                                  {"row", vase.row}, {"col", vase.col}});
        break;
    case VaseContent::collectible:
        ++vaseTally_.collectibles;
        if (vase.payload == "plantfood") dropPlantFood(vase.row, centerOf(vase.col), true);
        event("vase_pickup", Json{{"kind", "collectible"}, {"value", vase.payload}, {"sun", 0}});
        break;
    case VaseContent::sun:
        ++vaseTally_.sun;
        result.sun = vase.amount > 0 ? vase.amount : kVaseSunValue;
        addSunToBank(result.sun);
        event("vase_pickup", Json{{"kind", "sun"}, {"value", vase.payload}, {"sun", result.sun}});
        break;
    }
    event("vase_broken", Json{{"row", row}, {"col", col}, {"kind", result.kind}, {"value", result.value}});
    return result;
}

std::string World::plantVaseCard(std::size_t index, int row, int col) {
    if (finished()) return "level finished";
    if (index >= vaseCards_.size()) return "no such vase card";
    const VaseCard card = vaseCards_[index];
    if (!inBounds(row, col)) return "cell out of bounds";
    // The card belongs to the vase it came out of: the arcade hands the player a plant for the cell
    // right next to the broken vase, so anything further is refused instead of teleporting greenery.
    if (std::abs(row - card.row) + std::abs(col - card.col) > 1) return "too far from its vase";
    if (plantAt(row, col) || vaseAt(row, col) || gridItemAt(row, col) || moldAt(row, col) || cartAt(row, col))
        return "cell occupied";
    PlantEntity plant = constructPlant(card.plant, row, col, false);
    plants_.push_back(plant);
    vaseCards_.erase(vaseCards_.begin() + static_cast<std::ptrdiff_t>(index));
    event("planted", Json{{"type", card.plant}, {"row", row}, {"col", col}, {"id", plant.id},
                          {"vase", true}});
    return {};
}

} // namespace pvz::engine
