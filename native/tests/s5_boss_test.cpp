#include "catalog.hpp"
#include "content/model.hpp"
#include "engine/boss.hpp"
#include "engine/tuning.hpp"
#include "engine/world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

pvz::Catalog load(const std::filesystem::path& content, const std::filesystem::path& pack) {
    pvz::CatalogOptions options;
    options.contentPack = pack;
    return pvz::loadCatalog(content, options);
}

/// A level with its wave schedule removed. The boss arrives after the last scheduled wave, so
/// this is the cheapest way to see one; `level.extra` (the module data the boss comes from) is
/// left exactly as shipped.
pvz::LevelDefinition bossArena(const pvz::LevelDefinition& source) {
    pvz::LevelDefinition level = source;
    level.waves.clear();
    level.sun = 9999;
    level.deck.clear(); // an empty deck disables the deck gate, so a test can plant freely
    return level;
}

bool hasBossMarker(const pvz::LevelDefinition& level) {
    if (!level.extra.is_object()) return false;
    const auto marker = level.extra.find("boss_zombie");
    if (marker != level.extra.end() && marker->is_string() && !marker->get<std::string>().empty()) return true;
    const auto alternate = level.extra.find("boss");
    return alternate != level.extra.end() && alternate->is_string() && !alternate->get<std::string>().empty();
}

/// The first boss level of a world, chosen by id so the test does not depend on file order.
std::string firstBossLevel(const pvz::Catalog& catalog, const std::string& world) {
    std::string best;
    for (const auto& [id, level] : catalog.levels) {
        if (!hasBossMarker(level)) continue;
        if (!world.empty() && level.world != world) continue;
        if (best.empty() || id < best) best = id;
    }
    return best;
}

const pvz::engine::ZombieEntity* bossEntity(const pvz::engine::World& world) {
    for (const auto& zombie : world.zombies()) {
        if (zombie.alive && zombie.isBoss) return &zombie;
    }
    return nullptr;
}

/// Step until `predicate` holds, up to `limit` ticks. Returns the tick it held, or 0.
template <typename Predicate>
std::uint64_t stepUntil(pvz::engine::World& world, std::uint64_t limit, Predicate predicate) {
    for (std::uint64_t i = 0; i < limit; ++i) {
        if (predicate()) return world.tick();
        world.step();
    }
    return predicate() ? world.tick() : 0;
}

void testBossSpawnsInBossLevel(const pvz::Catalog& catalog) {
    // Every boss level must either put a boss on the lawn or say that it could not - a silent
    // no-op is the bug this task exists to fix. The one exception is a level that is *also* a
    // vasebreaker board: since A1/T80 those run no wave director at all (`world.cpp:352`), so a
    // boss marker there can neither fire nor be refused. That combination is counted separately
    // and pinned, so a new one cannot slip in unnoticed.
    std::size_t marked = 0, spawned = 0, unavailable = 0, vaseMode = 0;
    std::set<std::string> campaignClasses;
    for (const auto& [id, source] : catalog.levels) {
        if (!hasBossMarker(source)) continue;
        ++marked;
        if (source.extra.is_object()) {
            const auto vase = source.extra.find("vasebreaker");
            if (vase != source.extra.end() && vase->is_boolean() && vase->get<bool>()) {
                ++vaseMode;
                continue;
            }
        }
        pvz::engine::World world(catalog, bossArena(source), 7);
        world.step();
        if (world.bossSpawned()) {
            ++spawned;
            if (const auto* boss = world.boss(); boss != nullptr) {
                for (const auto& stage : boss->stages) {
                    for (const auto& action : stage.actions) campaignClasses.insert(action.type);
                }
            }
        } else if (world.bossUnavailable() > 0) {
            ++unavailable;
        } else {
            throw std::runtime_error("boss level " + id + " neither spawned a boss nor reported boss_unavailable");
        }
    }
    check(marked == 71, "the shipped levels carry exactly 71 boss markers, got " + std::to_string(marked));
    check(vaseMode == 1, "exactly one boss level is also a vasebreaker board (pirate_41), got " +
                             std::to_string(vaseMode));
    check(spawned + unavailable + vaseMode == marked, "every boss level must be accounted for");
    check(spawned == 70 && unavailable == 0, "every lane encounter must use its own available boss");
    check(campaignClasses.size() == 34, "all boss action classes must be reachable from the campaign");
    const std::pair<const char*, const char*> recovered[] = {
        {"frontyard_67", "zombossmech_adventure2"}, {"frontyard_74", "zombossmech_adventure"},
        {"frontyard_165", "zombossmech_kongfu_qigong"}, {"muji_16", "zombossmech_added_roman"},
        {"chinesegarden_69", "zombossmech_added_chinesegarden"},
    };
    for (const auto& [levelId, bossId] : recovered) {
        pvz::engine::World named(catalog, bossArena(catalog.levels.at(levelId)), 7);
        named.step();
        const auto* boss = bossEntity(named);
        check(boss != nullptr && boss->type == bossId, std::string(levelId) + " must use its authored boss");
    }

    const std::string levelId = firstBossLevel(catalog, "egypt");
    check(!levelId.empty(), "the egypt world has no boss level to test against");
    const auto level = bossArena(catalog.levels.at(levelId));
    pvz::engine::World world(catalog, level, 11);
    check(world.boss() != nullptr, "an egypt boss level must resolve to a boss definition");
    check(world.bossStageCount() == 3,
          "the egypt boss ships 3 stages, got " + std::to_string(world.bossStageCount()));
    check(!world.bossSpawned(), "the boss must not stand on the lawn before the waves are done");
    world.step();
    check(world.bossSpawned(), "the boss must spawn on the first tick after the wave schedule ends");
    const auto states = world.bossStates();
    check(states.size() == 1, "exactly one boss must be live, got " + std::to_string(states.size()));
    check(states.front().phase == pvz::engine::BossPhase::arrival && states.front().phaseElapsedTicks == 0,
          "a newly spawned boss must start the arrival cue at its beginning");
    const auto* boss = world.boss();
    check(boss != nullptr, "the world must keep the resolved boss definition");
    check(std::abs(states.front().hp - boss->stages.front().hitPoints) < 1e-6,
          "stage 0 must start at the sheet's hitPoints");
    check(states.front().stages == 3, "the live boss must know it has 3 stages");
    const auto* entity = bossEntity(world);
    check(entity != nullptr, "the boss must be an entity on the lawn, not just a counter");
    check(entity->family == "boss", "the staged boss uses its own family, got " + entity->family);
    check(entity->speed == 0.0, "a staged boss does not walk");
    // The contract asks for the boss to reach `snapshot()`, i.e. the view path, not only the
    // internal pool.
    const auto snapshot = world.snapshot();
    const auto inSnapshot = std::find_if(snapshot.zombies.begin(), snapshot.zombies.end(),
                                         [&](const pvz::engine::ZombieView& view) { return view.type == entity->type; });
    check(inSnapshot != snapshot.zombies.end(), "the boss must appear in the snapshot the view reads");
}

void testEveryDeclaredActionClassCanRun() {
    std::set<std::string> classes;
    std::size_t actionCount = 0;
    const auto& table = pvz::engine::BossTable::shared();
    for (const auto& boss : table.bosses()) {
        for (const auto& stage : boss.stages) {
            for (const auto& action : stage.actions) {
                ++actionCount;
                classes.insert(action.type);
                check(action.wired(), boss.id + " must have an implementation for " + action.type);
                const auto timing = action.playbackTiming();
                check(timing.impactTicks > 0 && timing.recoveryTicks > 0,
                      boss.id + " must have impact and recovery time for " + action.type);
            }
        }
    }
    check(table.size() == 50 && table.usable() == 49 && actionCount == 634,
          "the audit must include all source bosses and 634 stage action references");
    check(classes.size() == 34, "coverage must include all 34 shipped boss action classes");
}

void testStageProgression(const pvz::Catalog& catalog) {
    const std::string levelId = firstBossLevel(catalog, "egypt");
    check(!levelId.empty(), "the egypt world has no boss level to test against");
    pvz::engine::World world(catalog, bossArena(catalog.levels.at(levelId)), 13);
    world.step();
    check(world.bossSpawned(), "the boss must spawn before the stage test can run");
    const auto* boss = world.boss();
    check(boss != nullptr && boss->stages.size() == 3, "the egypt boss must have three stages");
    const pvz::engine::EntityId id = world.bossStates().front().id;

    // Drop stage 0 by exactly enough to cross it.
    world.damageZombie(id, boss->stages[0].hitPoints + 1.0);
    auto states = world.bossStates();
    check(states.size() == 1, "the boss must survive a stage change");
    check(states.front().stageIndex == 1, "crossing stage 0 must advance to stage 1");
    check(states.front().phase == pvz::engine::BossPhase::transition && states.front().phaseTotalTicks >= 30,
          "a stage change must give the player a visible transition before the next windup");
    check(states.front().id == id && states.front().castAction.empty() && states.front().targets.empty(),
          "the same actor must enter the next stage with the previous warning cleared");
    check(std::abs(states.front().hp - boss->stages[1].hitPoints) < 1e-6,
          "a stage change refills to the next stage's hitPoints");
    const auto earliestIdle = static_cast<int>(boss->stages[1].idleMinSeconds / pvz::engine::World::stepSeconds + 0.5);
    const auto latestIdle = static_cast<int>(boss->stages[1].idleMaxSeconds / pvz::engine::World::stepSeconds + 0.5);
    const auto stunTicks = static_cast<int>(boss->stages[1].stunSeconds / pvz::engine::World::stepSeconds + 0.5);
    check(states.front().idleTicks >= earliestIdle && states.front().idleTicks <= latestIdle,
          "the idle wait must fall within the declared range");
    check(states.front().stunTicks == stunTicks,
          "the stun window must be the sheet's stunSeconds, got " + std::to_string(states.front().stunTicks) + " want " +
              std::to_string(stunTicks));

    // One hit never skips a stage, no matter how big it is.
    world.damageZombie(id, boss->stages[1].hitPoints * 10.0);
    states = world.bossStates();
    check(states.front().stageIndex == 2, "a huge hit must still advance exactly one stage");
    check(std::abs(states.front().hp - boss->stages[2].hitPoints) < 1e-6,
          "stage 2 must start at its own hitPoints");

    // The last stage is the kill.
    world.damageZombie(id, boss->stages[2].hitPoints + 1.0);
    check(world.bossStates().empty(), "killing the last stage must leave no live boss");
    check(world.killedZombies() == 1, "the boss counts as one kill");
}

void testFireActionHitsColumns(const pvz::Catalog& catalog) {
    // Find a boss whose first stage really declares a `Fire` window.
    std::string levelId;
    const pvz::engine::BossDefinition* chosen = nullptr;
    pvz::engine::WorldOptions options;
    options.mechanics = false;
    for (const auto& [id, source] : catalog.levels) {
        if (!hasBossMarker(source)) continue;
        pvz::engine::World probe(catalog, bossArena(source), 1, options);
        const auto* boss = probe.boss();
        if (boss == nullptr || boss->stages.empty()) continue;
        if (boss->stages.front().fireActions() == 0) continue;
        if (levelId.empty() || id < levelId) {
            levelId = id;
            chosen = boss;
        }
    }
    check(!levelId.empty() && chosen != nullptr, "no boss level declares a Fire action in its first stage");

    const auto level = bossArena(catalog.levels.at(levelId));
    pvz::engine::World world(catalog, level, 17, options);
    world.step();
    check(world.bossSpawned(), "the boss must spawn before the fire test can run");
    const auto* entity = bossEntity(world);
    check(entity != nullptr, "the boss must be on the lawn");
    const int bossRow = entity->row;
    const auto& stage = chosen->stages.front();
    const auto& action = [&]() -> const pvz::engine::BossStageAction& {
        for (const auto& entry : stage.actions) {
            if (entry.fire) return entry;
        }
        throw std::runtime_error("the chosen stage lost its fire action");
    }();
    const int low = std::min(action.fireMinColumn, action.fireMaxColumn);
    const int high = std::max(action.fireMinColumn, action.fireMaxColumn);
    const int inside = std::clamp(low, 0, world.cols() - 1);
    const int outside = low > 0 ? 0 : high + 1 < world.cols() ? high + 1 : -1;

    // The boss row is where the volley lands; `fireRowRange` widens that downward.
    const auto refusal = world.plant("peashooter", bossRow, inside);
    check(refusal.empty(), levelId + ": the target plant must be plantable: " + refusal);
    const pvz::engine::EntityId target = world.plantAt(bossRow, inside) != nullptr ? world.plantAt(bossRow, inside)->id : 0;
    check(target != 0, "the target plant must exist");
    if (outside >= 0) {
        // A different species on purpose: planting the same card twice at tick 0 is refused by
        // the recharge gate, which is not what this test measures.
        check(world.plant("sunflower", bossRow, outside).empty(), "the control plant must be plantable");
    }

    const std::uint64_t firedAt = stepUntil(world, 900, [&]() {
        return world.plantById(target) == nullptr || !world.plantById(target)->alive;
    });
    check(firedAt != 0, "the boss never fired its declared column window");
    check(world.plantById(target) == nullptr || !world.plantById(target)->alive,
          "a plant inside FireMinColumn..FireMaxColumn must be destroyed by the volley");
    if (outside >= 0) {
        const auto* control = world.plantAt(bossRow, outside);
        check(control != nullptr && control->alive, "a plant outside the column window must survive");
    }
}

void testUnavailableBossIsCounted(const pvz::Catalog& catalog) {
    auto arena = bossArena(catalog.levels.at("frontyard_1"));
    arena.id = "missing_boss_probe";
    arena.extra = pvz::Json{{"boss_zombie", "no_such_boss"}};
    pvz::engine::World world(catalog, arena, 19);
    check(world.boss() == nullptr, "an unresolvable boss marker must not invent a boss");
    check(world.bossUnavailable() == 1, "an unresolvable boss marker must be counted exactly once");
    world.step();
    check(!world.bossSpawned(), "an unresolvable boss marker must not spawn anything");
    const auto& events = world.events();
    const auto reported = std::find_if(events.begin(), events.end(), [](const pvz::Json& entry) {
        return entry.value("type", std::string{}) == "boss_unavailable";
    });
    check(reported != events.end(), "the refusal must be visible as a boss_unavailable event");
    check(reported->value("details", pvz::Json::object()).value("level", std::string{}) == arena.id,
          "the boss_unavailable event must name its level");
}

void testBossSummonsFromItsStageRoster(const pvz::Catalog& catalog) {
    const auto level = bossArena(catalog.levels.at(firstBossLevel(catalog, "egypt")));
    pvz::engine::World world(catalog, level, 18);
    const auto summoner = [&]() {
        return std::any_of(world.zombies().begin(), world.zombies().end(),
                           [](const auto& zombie) { return zombie.alive && !zombie.isBoss; });
    };
    check(stepUntil(world, 1800, summoner) != 0, "the first stage must call real reinforcements");
    for (const auto& zombie : world.zombies()) {
        if (zombie.isBoss) continue;
        check(zombie.type == "mummy" || zombie.type == "mummy_armor1" ||
                  zombie.type == "mummy_armor2" || zombie.type == "tomb_raiser",
              "a summon should come from the first stage's declared roster");
    }
    check(std::any_of(world.events().begin(), world.events().end(), [](const auto& entry) {
              return entry.value("type", std::string{}) == "boss_skill";
          }), "the boss skill should publish presentation feedback");
}

void testFutureBossFinishesItsOwnReinforcements(const pvz::Catalog& catalog) {
    const auto level = bossArena(catalog.levels.at("future_28"));
    pvz::engine::WorldOptions options;
    options.laneVariants = true;
    pvz::engine::World world(catalog, level, 1, options);
    const auto clearSupport = [&] {
        for (const auto& zombie : world.zombies())
            if (!zombie.isBoss) world.removeZombie(zombie.id);
    };
    int queued = 0;
    for (int tick = 0; tick < 3600 && !queued; ++tick) {
        const auto start = world.events().size();
        world.step();
        for (std::size_t i = start; i < world.events().size(); ++i) {
            const auto& event = world.events()[i];
            if (event.at("type") != "boss_skill_resolved") continue;
            const auto& details = event.at("details");
            if (details.at("action") == "ZombossSpawnActionDefinition" && details.at("affected") >= 8)
                queued = details.at("affected").get<int>();
        }
        clearSupport();
    }
    check(queued >= 8, "future boss must schedule a long reinforcement volley");
    const auto countCasts = [&] {
        return std::count_if(world.events().begin(), world.events().end(),
            [](const auto& entry) { return entry.at("type") == "boss_skill"; });
    };
    const auto before = countCasts();
    for (int tick = 0; tick < (queued - 1) * 30 - 1; ++tick) {
        world.step();
        clearSupport();
    }
    check(countCasts() == before, "a staged boss must finish deploying its own reinforcements before another cast");
}

void testBossRushCanBeInterrupted(const pvz::Catalog& catalog) {
    const auto level = bossArena(catalog.levels.at(firstBossLevel(catalog, "egypt")));
    pvz::engine::World world(catalog, level, 20);
    const auto actionEvents = [&](const char* type) {
        return std::count_if(world.events().begin(), world.events().end(), [type](const auto& entry) {
            return entry.value("type", std::string{}) == type &&
                   entry.at("details").value("action", std::string{}) == "ZombossRushActionDefinition";
        });
    };
    for (int tick = 0; tick < 3600 && actionEvents("boss_skill") == 0; ++tick) {
        world.step();
        for (const auto& zombie : world.zombies()) {
            if (!zombie.isBoss && zombie.alive) world.damageZombie(zombie.id, 99999.0);
        }
    }
    check(actionEvents("boss_skill") == 1, "the rush must telegraph before hitting the lane");
    check(actionEvents("boss_skill_resolved") == 0, "the charge windup must precede damage");
    const auto* boss = bossEntity(world);
    check(boss != nullptr, "the boss must remain live during the windup");
    world.damageZombie(boss->id, 100.0);
    check(actionEvents("boss_skill_interrupted") == 1, "the declared 100 damage must interrupt the rush");
    const auto interrupted = world.bossStates().front();
    check(interrupted.phase == pvz::engine::BossPhase::interrupted &&
          interrupted.castAction == "ZombossRushActionDefinition" &&
          interrupted.castRemainingTicks == 0 && interrupted.targets.empty(),
          "an interrupted rush must retain its recoil cue and clear every threatened cell");
    world.step();
    const auto recoil = world.bossStates().front();
    check(recoil.phaseElapsedTicks == 1 && recoil.actionElapsedTicks == interrupted.actionElapsedTicks,
          "interruption must advance recoil while keeping the interrupted cast frame");
    world.advance(3.5);
    check(actionEvents("boss_skill_resolved") == 0, "an interrupted rush must never hit the lane");
}

pvz::engine::World exactBossArena(const pvz::Catalog& catalog, const std::string& id, unsigned seed) {
    auto level = bossArena(catalog.levels.at("frontyard_1"));
    level.id = "s5_boss_action_probe";
    level.extra = pvz::Json{{"boss_zombie", id}};
    return pvz::engine::World(catalog, level, seed);
}

pvz::engine::BossState waitForCast(pvz::engine::World& world, const std::string& type) {
    const auto watching = [&]() {
        const auto states = world.bossStates();
        return !states.empty() && states.front().phase == pvz::engine::BossPhase::windup &&
               states.front().castAction == type;
    };
    check(stepUntil(world, 6000, watching) != 0, type + " must telegraph a cast");
    return world.bossStates().front();
}

void finishCast(pvz::engine::World& world, const pvz::engine::BossState& cast) {
    for (std::uint64_t tick = 0; tick < cast.castRemainingTicks; ++tick) world.step();
}

void testModernRocketHasALaunchAndSingleContact(const pvz::Catalog& catalog) {
    auto level = bossArena(catalog.levels.at("modern_93"));
    pvz::engine::WorldOptions options;
    options.mechanics = false;
    pvz::engine::World world(catalog, level, 91, options);
    world.step();
    check(world.boss() != nullptr && world.boss()->id == "zombossmech_modern1",
          "modern_93 must resolve its package's artillery boss");
    const int row = world.bossStates().front().row;
    check(world.plant("wallnut", row, 2).empty(), "a marked contact needs a planted target");
    const auto target = world.plantAt(row, 2)->id;
    const double targetHp = world.plantById(target)->hp;
    const auto cast = waitForCast(world, "ZombossFireActionDefinition");
    check(cast.targets.size() == 1 && cast.targetColumn == 2,
          "the one declared rocket must lock the weighted plant cell");
    check(world.plant("sunflower", row, 1).empty(), "a later plant must be legal in an unmarked cell");
    const auto untouched = world.plantAt(row, 1)->id;
    const auto flight = std::find_if(world.events().rbegin(), world.events().rend(), [](const auto& entry) {
        return entry.at("type") == "boss_skill";
    });
    check(flight != world.events().rend() && flight->at("details").value("flightTicks", 0) == 45,
          "the 0.75-second rocket flight must be published with the cast");
    const auto aimTime = cast.castRemainingTicks - 45;
    check(aimTime > 0 && !cast.rocketInFlight, "the barrel must aim before any projectile is launched");
    check(world.useBattleItem("ice_charge", cast.id), "the boss can be frozen during the warning");
    for (std::uint64_t tick = 0; tick < aimTime; ++tick) world.step();
    const auto launched = world.bossStates().front();
    check(launched.rocketInFlight && launched.rocketFlightElapsedTicks == 0,
          "the engine must expose the rocket at a zero-age launch frame");
    check(std::any_of(world.events().rbegin(), world.events().rend(), [&world](const auto& event) {
        return event.at("type") == "boss_rocket_launched" && event.at("tick") == world.tick();
    }),
          "a committed rocket must emit its launch even when the boss is frozen");
    for (int tick = 0; tick < 44; ++tick) world.step();
    const auto approach = world.bossStates().front();
    check(approach.rocketInFlight && approach.rocketFlightElapsedTicks == 44,
          "the rocket must still exist one tick before contact");
    check(world.plantById(target) != nullptr && world.plantById(target)->hp == targetHp,
          "a rocket is still in flight one tick before contact");
    world.step();
    check(!world.bossStates().front().rocketInFlight, "impact must consume the airborne rocket");
    check(world.plantById(target) == nullptr || world.plantById(target)->hp < targetHp,
          "the locked cell must take damage on contact");
    check(world.plantById(untouched) != nullptr && world.plantById(untouched)->alive,
          "a later plant in an unmarked cell must survive the single rocket");
}

void testFairyHeadsFollowOnlyTheActiveModule(const pvz::Catalog& catalog) {
    pvz::engine::World world(catalog, bossArena(catalog.levels.at("fairy_27")), 7);
    world.step();
    const auto states = world.bossStates();
    check(states.size() == 3, "fairy_27 must spawn a body and both head modules");
    const auto id = states.front().id;
    for (std::size_t i = 1; i < states.size(); ++i) {
        const auto* part = world.zombieById(states[i].id);
        check(part != nullptr && part->bossOwner == id, "a fairy head must belong to the body");
        world.damageZombie(part->id, part->hp);
        check(part->alive, "a support head must not consume a separate victory health pool");
    }
    for (int i = 0; i < 3; ++i)
        world.damageZombie(id, world.zombieById(id)->hp);
    check(world.bossStates().empty(), "defeating the body must retire both support heads");
    pvz::engine::World eventStage(catalog, bossArena(catalog.levels.at("fairy_48")), 7);
    eventStage.step();
    check(eventStage.bossStates().size() == 1, "fairy_48 does not activate its auxiliary modules");
}

void testVaseThenBoss(const pvz::Catalog& catalog) {
    pvz::engine::WorldOptions options;
    options.laneVariants = true;
    pvz::engine::World world(catalog, catalog.levels.at("pirate_41"), 25, options);
    const auto vases = world.snapshot().vases;
    check(world.vaseBossWithSeedBank() && !world.conveyorLevel() && vases.size() == 35 && world.sun() == 300,
          "pirate_41 must keep the source chooser and 35 vases");
    check(world.plant("peashooter", 0, 0).empty(), "pirate_41 must accept defense before opening vases");
    check(world.plant("wallnut", vases.front().row, vases.front().col) == "cell occupied",
          "pirate_41 must keep the covered cells unavailable");
    world.step();
    check(!world.bossSpawned(), "pirate_41 must clear the open-vase phase before its boss");
    const auto emptyRow = std::find_if(vases.begin(), vases.end(), [](const auto& vase) { return vase.row == 4; });
    check(emptyRow != vases.end() && world.breakVase(emptyRow->row, emptyRow->col).ok,
          "a vase can open in an undefended lane");
    check(stepUntil(world, 60 * 120, [&] { return world.mowers()[4].state == 2; }) != 0,
          "a real vase enemy can spend the lane mower before the boss");
    check(!world.finished() && !world.bossSpawned(), "the first mower is spent during the vase phase");
    for (const auto& vase : world.snapshot().vases)
        check(world.breakVase(vase.row, vase.col).ok, "the remaining vases must open on the live board");
    for (const auto& zombie : world.zombies()) world.removeZombie(zombie.id);
    check(stepUntil(world, 180, [&] { return world.bossSpawned(); }) != 0,
          "clearing the vase enemies must start the boss phase");
    check(!world.finished() && world.bossStates().front().type == "zombossmech_modern_pirate",
          "the vase phase must never count as victory by itself");
    check(world.mowers()[4].state == 0 && world.mowers()[4].x == -0.5,
          "the encounter transition repairs the spent mower for the boss phase");
    const auto id = world.bossStates().front().id;
    const auto clearSupport = [&] {
        for (const auto& zombie : world.zombies())
            if (!zombie.isBoss) world.removeZombie(zombie.id);
    };
    int queued = 0;
    for (int tick = 0; tick < 3600 && !queued; ++tick) {
        const auto start = world.events().size();
        world.step();
        for (std::size_t i = start; i < world.events().size(); ++i) {
            const auto& entry = world.events()[i];
            if (entry.at("type") != "boss_skill_resolved") continue;
            const auto& details = entry.at("details");
            const auto type = details.at("action").get<std::string>();
            const int count = details.at("affected").get<int>();
            if ((type == "ZombossSpawnActionDefinition" || type == "ZombossImpCannonActionDefinition") && count >= 8)
                queued = count;
        }
        clearSupport();
    }
    check(queued >= 8, "pirate boss must have a multi-second reinforcement volley");
    const auto countCasts = [&] {
        return std::count_if(world.events().begin(), world.events().end(),
                             [](const auto& entry) { return entry.at("type") == "boss_skill"; });
    };
    const auto before = countCasts();
    for (int tick = 0; tick < (queued - 1) * 30 - 1; ++tick) {
        world.step();
        clearSupport();
    }
    check(countCasts() == before, "pirate boss must finish deploying its volley before beginning another cast");
    for (int i = 0; i < 3; ++i)
        world.damageZombie(id, world.zombieById(id)->hp);
    const auto settled = stepUntil(world, 1800, [&] {
        clearSupport();
        return world.finished();
    });
    check(settled != 0 && world.snapshot().status == "won",
          "defeating the staged boss must settle after its remaining summons clear");
}

void testRiftDefaultEncounterAndBatteryClocks(const pvz::Catalog& catalog) {
    auto level = bossArena(catalog.levels.at("mausoleum_40"));
    pvz::engine::WorldOptions options;
    options.mechanics = false;
    pvz::engine::World world(catalog, level, 71, options);
    world.step();
    check(world.bossStageCount() == 5 && world.boss() != nullptr &&
          world.boss()->id == "zombossmech_egypt_rift",
          "the default Rift module must replace the single gargantuar with five phases");
    const auto first = world.bossStates().front();
    const auto batteryStart = world.tick();
    check(first.row == 3 && static_cast<int>(first.column) == 6,
          "the staged Rift body must use the source module's spawn cell");
    const auto flushMinions = [&world] {
        for (const auto& enemy : world.zombies()) {
            if (!enemy.isBoss && enemy.alive) world.removeZombie(enemy.id);
        }
    };
    for (int tick = 0; tick < 60 * 61; ++tick) {
        world.step();
        flushMinions();
    }
    const std::map<std::string, std::pair<int, int>> windows{
        {"Gem", {18, 22}}, {"GoldCoin", {8, 13}},
        {"SilverCoin", {3, 5}}, {"Sprout", {50, 60}},
    };
    std::map<std::string, std::uint64_t> previous;
    for (const auto& event : world.events()) {
        if (event.at("type") != "rift_battery_charge") continue;
        const auto kind = event.at("details").at("drop").get<std::string>();
        const auto tick = event.at("tick").get<std::uint64_t>();
        const auto [low, high] = windows.at(kind);
        const auto from = previous.contains(kind) ? previous.at(kind) : batteryStart;
        check(tick >= from + 60 * low && tick <= from + 60 * high,
              kind + " must charge in its own source time window");
        previous[kind] = tick;
    }
    check(previous.size() == windows.size(), "all four independent Rift battery channels must charge");

    for (int stage = 0; stage < 5; ++stage) {
        const auto phase = world.bossStates().front();
        check(phase.id == first.id && phase.stageIndex == stage && phase.hp > 0,
              "every Rift phase must have its own health on the same body");
        const auto resolved = [&world, stage] {
            return std::any_of(world.events().rbegin(), world.events().rend(), [stage](const auto& event) {
                return event.at("type") == "boss_skill_resolved" && event.at("details").at("stage") == stage;
            });
        };
        for (int tick = 0; tick < 600 && !resolved(); ++tick) {
            world.step();
            flushMinions();
        }
        check(resolved(), "each reachable Rift stage must resolve an actual board action before it can be cleared");
        world.damageZombie(phase.id, phase.hp + 1);
    }
    for (int tick = 0; tick < 600 && !world.finished(); ++tick) {
        world.step();
        flushMinions();
    }
    check(world.status() == "won" && world.bossStates().empty(),
          "finishing the final Rift phase and its reinforcements must settle the battle");
}

void testBossScheduleUsesSourceRepeatAndIdleRanges(const pvz::Catalog& catalog) {
    auto world = exactBossArena(catalog, "zombossmech_modern1", 65);
    std::vector<std::string> casts;
    std::size_t cursor = 0;
    for (int tick = 0; tick < 3600 && casts.size() < 8; ++tick) {
        world.step();
        for (const auto& zombie : world.zombies())
            if (!zombie.isBoss && zombie.alive && !zombie.airborne(world.tick())) world.removeZombie(zombie.id);
        while (cursor < world.events().size()) {
            const auto& event = world.events()[cursor++];
            if (event.at("type") == "boss_skill")
                casts.push_back(event.at("details").at("actionAlias").get<std::string>());
        }
    }
    const auto firstSummon = std::find(casts.begin(), casts.end(), "ZombossModernSpawn1");
    check(firstSummon != casts.end() && firstSummon + 1 != casts.end() && firstSummon[1] == *firstSummon,
          "the stage's Spawn1 must replay once under its declared RepeatMin/Max 1");
    check(firstSummon + 2 == casts.end() || firstSummon[2] != *firstSummon,
          "the scheduler must end the repeat group and return to weighted selection");
    std::set<int> waits;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        auto sample = exactBossArena(catalog, "zombossmech_modern1", seed);
        sample.step();
        const auto first = sample.bossStates().front();
        sample.damageZombie(first.id, first.hp);
        const int idle = sample.bossStates().front().idleTicks;
        check(idle >= 18 && idle <= 30, "the second stage's pause must fit the 0.3–0.5 s range");
        waits.insert(idle);
    }
    check(waits.size() > 1, "seeded idle sampling must use more than the upper bound");
}

void testShippedRiftCanBeRetriedAndCleared(const pvz::Catalog& catalog) {
    const auto& level = catalog.levels.at("mausoleum_40");
    pvz::engine::WorldOptions options;
    options.elements = true;
    options.laneVariants = true;
    options.plantFoodCapacity = 3;
    constexpr unsigned seed = 71;
    {
        pvz::engine::World loss(catalog, level, seed, options);
        check(loss.startLastStand(), "the shipped Rift has an explicit setup phase");
        check(stepUntil(loss, 18000, [&] { return loss.riftBattery().gems > 0; }) != 0,
              "the first attempt must reach the actual boss and accrue a reward");
        // This profile refills its mowers indefinitely. Force two simultaneous leaks to
        // exercise a loss after accrual without depending on the outcome of an idle run.
        const double beyondMower = pvz::engine::tuning::kLoseX - 0.01;
        check(loss.spawnZombieAt("basic", 0, beyondMower) && loss.spawnZombieAt("basic", 0, beyondMower),
              "the forced leak must place both walkers");
        loss.step();
        check(loss.status() == "lost" && !loss.riftBattery().cleared,
              "the failed attempt must not secure its accrued battery");
    }
    pvz::engine::World retry(catalog, level, seed, options);
    check(!retry.riftBattery().active && retry.riftBattery().gems == 0 && retry.waitingForLastStand(),
          "a retry must start with a fresh setup and no battery from the failed attempt");
    check(!retry.mechanicUnknown().contains("mutators"),
          "the five-stage encounter and its easy battery must satisfy the two declared rules");
    const auto plantRow = [&](int row) {
        for (int col = 0; col < retry.cols() && col < static_cast<int>(level.deck.size()); ++col) {
            if (retry.plantAt(row, col) == nullptr) (void)retry.plant(level.deck[col], row, col);
        }
    };
    for (int row = 0; row < retry.rows(); ++row) plantRow(row);
    check(retry.startLastStand(), "the retry must be playable with the normal deck");
    // Refill open cells in row order so grouped storm arrivals can change which defenses
    // need replacing without relying on one damage pattern or direct engine test attacks.
    for (int turn = 0; turn < 1400 && !retry.finished(); ++turn) {
        while (!retry.suns().empty()) {
            check(retry.collect(retry.suns().front().id), "each available sun must be collectable");
        }
        while (!retry.plantFoodPickups().empty() &&
               retry.collectPlantFood(retry.plantFoodPickups().front().id)) {}
        plantRow(turn % retry.rows());
        retry.advance(.5);
    }
    const auto& battery = retry.riftBattery();
    check(retry.status() == "won" && retry.wave() == level.waves.size() && retry.removedZombies() == 0,
          "the retry must beat every wave and the boss through plant attacks and mowers; status=" +
              retry.status() + ", tick=" + std::to_string(retry.tick()) + ", waves=" +
              std::to_string(retry.wave()) +
              ", last event=" + (retry.events().empty() ? std::string{} : retry.events().back().dump()));
    std::vector<int> stages;
    std::set<int> resolved;
    for (const auto& event : retry.events()) {
        if (event.at("type") == "boss_stage") stages.push_back(event.at("details").at("stage").get<int>());
        if (event.at("type") == "boss_skill_resolved") resolved.insert(event.at("details").at("stage").get<int>());
    }
    check(stages == std::vector{0, 1, 2, 3, 4} && resolved.size() == stages.size(),
          "each phase must enter in sequence and resolve an action during the fight");
    check(battery.cleared && battery.gems > 0 && battery.goldCoins > 0 && battery.silverCoins > 0 &&
          battery.sprouts > 0, "the victory must secure each earned currency");
}

void testDiveGuardsThenChangesLane(const pvz::Catalog& catalog) {
    auto world = exactBossArena(catalog, "zombossmech_added_beach", 21);
    world.step();
    check(world.boss() != nullptr && world.boss()->id == "zombossmech_added_beach",
          "an exact boss marker must instantiate the staged boss");
    const auto cast = waitForCast(world, "ZombossBeachDiveActionDefinition");
    check(cast.targetRow != cast.row && cast.targetColumn >= 0, "the dive must aim at a different lane");
    world.damageZombie(cast.id, 400.0);
    check(world.bossStates().front().hp == cast.hp, "the submerged phase must block damage");
    finishCast(world, cast);
    const auto impact = world.bossStates().front();
    check(impact.row == cast.targetRow, "the boss must surface in its telegraphed lane");
    check(impact.phase == pvz::engine::BossPhase::impact && impact.renderRow == cast.renderRow,
          "the movement must start from the previous rendered lane at impact");
    world.damageZombie(cast.id, 100.0);
    check(world.bossStates().front().hp == cast.hp - 100.0, "the guard must end when the boss surfaces");
    world.step();
    const double rendered = world.bossStates().front().renderRow;
    check(rendered > std::min(cast.row, cast.targetRow) && rendered < std::max(cast.row, cast.targetRow),
          "the next frame must move continuously between the lanes");
    for (std::uint64_t tick = 1; tick < impact.phaseTotalTicks; ++tick) world.step();
    const auto landed = world.bossStates().front();
    check(landed.phase == pvz::engine::BossPhase::recovery && landed.renderRow == cast.targetRow,
          "recovery must hold the landing position");
}

void testSpeakerRayRequiresThePlacedResonator(const pvz::Catalog& catalog) {
    for (const bool remove : {false, true}) {
        auto world = exactBossArena(catalog, "zombossmech_eighties", 26);
        const auto drop = waitForCast(world, "ZombossEightiesDropSpeakerActionDefinition");
        check(drop.targetColumn >= 1 && drop.targetColumn <= 5, "the speaker must use its declared band");
        finishCast(world, drop);
        const auto* speaker = world.gridItemAt(drop.targetRow, drop.targetColumn);
        check(speaker != nullptr && speaker->type == "boss_resonator", "the drop must place a physical resonator");
        const int plantCol = drop.targetColumn - 1;
        check(world.plant("wallnut", drop.targetRow, plantCol).empty(), "the ray target must be plantable");
        const auto ray = waitForCast(world, "ZombossEightiesFireSpeakerRayActionDefinition");
        const auto* before = world.plantAt(drop.targetRow, plantCol);
        const double beforeHp = before != nullptr ? before->hp : 0;
        check(beforeHp > 0 && std::find(ray.targets.begin(), ray.targets.end(),
            std::pair{drop.targetRow, drop.targetColumn}) != ray.targets.end(),
            "the ray must telegraph the original resonator");
        // Weighted casts can place more speakers and summon walkers before the first ray.
        for (const auto& zombie : world.zombies()) if (!zombie.isBoss) world.removeZombie(zombie.id);
        if (remove) {
            for (const auto& [row, col] : ray.targets)
                check(world.shovel(row, col), "digging out every telegraphed resonator should work");
        }
        finishCast(world, ray);
        const auto* target = world.plantAt(drop.targetRow, plantCol);
        check(target != nullptr && (remove ? target->hp == beforeHp : target->hp < beforeHp),
              "removing the resonator during wind-up must prevent the ray's damage, removal " +
                  std::to_string(remove) + ", at windup " + std::to_string(beforeHp) + ", after ray " +
                  std::to_string(target != nullptr ? target->hp : 0) +
                  ", targets " + pvz::Json(ray.targets).dump());
        check(world.gridItemAt(drop.targetRow, drop.targetColumn) == nullptr,
              "a resolved ray must consume the resonator");
    }
}

void testGlacierLaysAColumnAndFreezesOccupants(const pvz::Catalog& catalog) {
    auto world = exactBossArena(catalog, "zombossmech_iceage", 27);
    const auto cast = waitForCast(world, "ZombossSpawnGlacierColumnActionDefinition");
    const int col = cast.targetColumn;
    check(world.plant("wallnut", 0, col).empty(), "the glacier must aim at a legal board column");
    finishCast(world, cast);
    const auto* plant = world.plantAt(0, col);
    check(plant != nullptr && plant->frozenUntil > world.tick(), "an occupied glacier cell must freeze");
    for (int row = 1; row < world.rows(); ++row) {
        const auto* ice = world.gridItemAt(row, col);
        check(ice != nullptr && ice->type == "boss_ice_shard", "empty cells in the glacier column must block planting");
    }
}

void testGustMovesPlantsInsideItsColumnBand(const pvz::Catalog& catalog) {
    auto world = exactBossArena(catalog, "zombossmech_added_market", 32);
    world.step();
    const auto phase = world.bossStates().front();
    world.damageZombie(phase.id, phase.hp + 1.0);
    const auto cast = waitForCast(world, "ZombossGoonBlowActionDefinition");
    for (const auto& zombie : world.zombies()) {
        if (zombie.alive && !zombie.isBoss) world.removeZombie(zombie.id);
    }
    check(world.plant("wallnut", cast.targetRow, 4).empty(), "the gust target must be plantable");
    check(world.plant("sunflower", cast.targetRow, 1).empty(), "the outside-band control must be plantable");
    const auto id = world.plantAt(cast.targetRow, 4)->id;
    finishCast(world, cast);
    check(world.plantAt(cast.targetRow, 3) != nullptr && world.plantAt(cast.targetRow, 3)->id == id,
          "a plant in the gust must be moved horizontally");
    check(world.plantAt(cast.targetRow, 1) != nullptr, "the plant outside the wind band must stay put");
}

void testMausoleumHowlAcceleratesExistingZombies(const pvz::Catalog& catalog) {
    auto world = exactBossArena(catalog, "zombossmech_added_mausoleum", 31);
    check(world.spawnZombie("basic", 0), "the howl needs a zombie to rally");
    const auto id = world.zombies().front().id;
    const auto cast = waitForCast(world, "ZombossMausoleumHowlingActionDefinition");
    finishCast(world, cast);
    const auto* rallied = world.zombieById(id);
    check(rallied != nullptr && rallied->bossRallyUntil == world.tick() + 1200,
          "the original 20-second duration must be applied");
    const double oldX = rallied->x;
    const double unbuffed = rallied->speed * pvz::engine::World::stepSeconds;
    world.step();
    check(oldX - world.zombieById(id)->x > unbuffed * 1.3, "the rally must change actual zombie movement");
}

void testEveryActionResolvesOnADeclaredBoss(const pvz::Catalog& catalog) {
    std::map<std::string, std::pair<std::string, std::size_t>> specimens;
    for (const auto& boss : pvz::engine::BossTable::shared().bosses()) {
        for (std::size_t i = 0; i < boss.stages.size(); ++i) {
            for (const auto& action : boss.stages[i].actions) specimens.try_emplace(action.type, boss.id, i);
        }
    }
    for (const auto& [action, specimen] : specimens) {
        const auto& [bossId, stage] = specimen;
        auto world = exactBossArena(catalog, bossId, 2);
        world.step();
        for (std::size_t i = 0; i < stage; ++i) {
            const auto entry = world.bossStates().front();
            world.damageZombie(entry.id, entry.hp + 1.0);
        }
        std::size_t cursor = 0;
        bool resolved = false;
        std::uint64_t windup = 0;
        for (int tick = 0; tick < 16000 && !resolved && !world.finished(); ++tick) {
            world.step();
            for (const auto& zombie : world.zombies()) {
                if (zombie.alive && !zombie.isBoss && !zombie.airborne(world.tick()))
                    world.damageZombie(zombie.id, 99999.0);
            }
            const auto& events = world.events();
            while (cursor < events.size()) {
                const auto& entry = events[cursor++];
                if (entry.at("type") == "boss_skill" && entry.at("details").at("action") == action) {
                    windup = entry.at("tick").get<std::uint64_t>();
                    check(entry.at("details").at("castTicks").get<std::uint64_t>() >= 12,
                          action + " must give the player at least 12 ticks to see the windup");
                    const auto state = world.bossStates().front();
                    check(state.phase == pvz::engine::BossPhase::windup && state.actionElapsedTicks == 0 &&
                          state.castAction == action,
                          action + " must start its playhead at the beginning of the warning");
                }
                if (entry.at("type") == "boss_skill_resolved" && entry.at("details").at("action") == action) {
                    check(windup != 0 && world.tick() >= windup + 12,
                          action + " must hit after its visible windup");
                    const auto state = world.bossStates().front();
                    check(state.phase == pvz::engine::BossPhase::impact && state.castAction == action &&
                          state.castRemainingTicks == 0 && state.actionElapsedTicks == world.tick() - windup,
                          action + " must keep its action visible on the impact tick");
                    resolved = true;
                    break;
                }
            }
        }
        check(resolved, bossId + " must resolve its declared " + action);
        check(world.bossActionUnwired() == 0, bossId + " must have no unknown runtime actions");
        const auto impact = world.bossStates().front();
        for (std::uint64_t offset = 0; offset < impact.phaseTotalTicks; ++offset) world.step();
        const auto recovered = world.bossStates().front();
        check(recovered.phase == pvz::engine::BossPhase::recovery && recovered.castAction == action &&
              recovered.actionElapsedTicks == impact.actionElapsedTicks + impact.phaseTotalTicks,
              action + " must continue the same playback into recovery");
    }
}

void testBossOffKeepsBaseline(const pvz::Catalog& catalog) {
    // Recorded from the pre-S5.8 binary (C:\pvzbuild\s5a) with exactly this construction and
    // 120 simulated seconds. These references were recorded on the legacy 5×9 board,
    // before the catalog began loading the shipped geometry automatically.
    //
    // Re-pinned in S5.13: `beach_19` opens with three initial plants and `egypt_14` /
    // `mausoleum_40` carry their own field mechanics, so boss-off no longer reproduces the S5.8
    // numbers. What the test still guarantees is that turning the boss off removes every boss
    // contribution and leaves the field mechanics alone.
    //
    // Re-pinned again in T66: `mausoleum_40` also carries five dinosaur sweeps and five storms
    // (`spawners.dino` / `spawners.storm`), which now put zombies on the lawn over the 120 s
    // window. Its pin moved with that wiring; `beach_19` and `egypt_14` carry no special
    // spawners and kept theirs, which is exactly the check that the wiring is level-scoped.
    // Grouped storm arrivals and their column range update the `mausoleum_40` control again.
    // The declared durability of the gravestones also affects this level with the boss disabled.
    struct Baseline {
        const char* level;
        const char* hash;
    };
    const Baseline baselines[] = {{"beach_19", "0xd19e8983839045d1"},
                                  {"egypt_14", "0x59d4f87dd42ec2f4"},
                                  {"mausoleum_40", "0x44361ea1f0667721"}};
    pvz::engine::WorldOptions off;
    off.boss = false;
    for (const auto& baseline : baselines) {
        const auto it = catalog.levels.find(baseline.level);
        check(it != catalog.levels.end(), std::string("missing baseline level ") + baseline.level);
        auto level = it->second;
        level.rows = 5;
        level.cols = 9;
        pvz::engine::World world(catalog, level, 1, off);
        world.advance(120.0);
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "0x%016llx", static_cast<unsigned long long>(world.hash()));
        check(std::string(buffer) == baseline.hash,
              std::string("--boss off must reproduce the pre-boss hash for ") + baseline.level + ", got " + buffer +
                  " want " + baseline.hash);
    }
    // A level without a boss marker hashes identically either way, which is what makes the
    // option safe to default on.
    const auto plain = catalog.levels.at("frontyard_1");
    pvz::engine::World withBoss(catalog, plain, 1);
    pvz::engine::World withoutBoss(catalog, plain, 1, off);
    withBoss.advance(30.0);
    withoutBoss.advance(30.0);
    check(withBoss.hash() == withoutBoss.hash(), "a level without a boss marker must hash the same with the option off");
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    if (argc < 4) {
        std::fprintf(stderr, "usage: s5_boss_test <content> <pack> <temp>\n");
        return 2;
    }
    try {
        const pvz::Catalog catalog = load(argv[1], argv[2]);
        check(catalog.levels.size() == 1809, "the catalog must carry 1809 levels");
        check(catalog.rules != nullptr, "the content pack must load");
        testEveryDeclaredActionClassCanRun();
        testBossSpawnsInBossLevel(catalog);
        testStageProgression(catalog);
        testFireActionHitsColumns(catalog);
        testBossSummonsFromItsStageRoster(catalog);
        testFutureBossFinishesItsOwnReinforcements(catalog);
        testBossRushCanBeInterrupted(catalog);
        testDiveGuardsThenChangesLane(catalog);
        testModernRocketHasALaunchAndSingleContact(catalog);
        testFairyHeadsFollowOnlyTheActiveModule(catalog);
        testVaseThenBoss(catalog);
        testRiftDefaultEncounterAndBatteryClocks(catalog);
        testShippedRiftCanBeRetriedAndCleared(catalog);
        testBossScheduleUsesSourceRepeatAndIdleRanges(catalog);
        testSpeakerRayRequiresThePlacedResonator(catalog);
        testGlacierLaysAColumnAndFreezesOccupants(catalog);
        testGustMovesPlantsInsideItsColumnBand(catalog);
        testMausoleumHowlAcceleratesExistingZombies(catalog);
        testEveryActionResolvesOnADeclaredBoss(catalog);
        testUnavailableBossIsCounted(catalog);
        testBossOffKeepsBaseline(catalog);
        std::printf("PASS s5 boss runtime\n");
    } catch (const std::exception& error) {
        std::printf("s5 boss test failed: %s\n", error.what());
        return 1;
    }
    return 0;
}
