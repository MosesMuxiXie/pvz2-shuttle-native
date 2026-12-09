#include "projectile.hpp"
#include "tuning.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>

namespace pvz::engine {
namespace {

double splashDamageOf(const ShotEntity& shot) {
    // The sheet declares an absolute splash damage for most lobbed/fat shots; when it does not, the
    // legacy rule (a fraction of the direct hit) stays in charge.
    if (shot.splashDamage > 0.0) return shot.splashDamage;
    return shot.damage * tuning::kSplashNeighbourFactor;
}

bool hitsGraves(Trajectory trajectory, int pierce, double splash) {
    return trajectory == Trajectory::straight && pierce <= 0 && splash <= 0;
}

struct GraveContact {
    const GridItemEntity* item = nullptr;
    double x = 0;
};

GraveContact firstGraveContact(const World& world, int row, double low, double high, bool forward) {
    // The Standard Gravestone sheet narrows the cell-wide hit rectangle by 30 px.
    constexpr double halfWidth = .35;
    GraveContact first;
    for (const auto& item : world.gridItems()) {
        const bool collides = item.type.starts_with("gravestone") ||
            (item.expires > world.tick() && marketCrateOf(item.type));
        if (!item.alive || item.row != row || !collides) continue;
        const double center = world.centerOf(item.col);
        if (center + halfWidth < low || center - halfWidth > high) continue;
        const double edge = forward ? std::max(low, center - halfWidth) : std::min(high, center + halfWidth);
        if (first.item == nullptr || (forward ? edge < first.x : edge > first.x)) first = {&item, edge};
    }
    return first;
}

void emitImpact(World& world, const ShotEntity& shot, const char* target, EntityId id, double x) {
    // The shot can be reaped this tick. Preserve its flight and appearance for the impact cue.
    world.emitEffect("shot_hit", Json{{"shot", shot.id}, {target, id}, {"row", shot.row}, {"x", x},
                                     {"projectile", shot.projectileType}, {"trajectory", shot.trajectory},
                                     {"launchX", shot.launchX}, {"launchYRows", shot.launchYRows},
                                     {"landX", shot.landX}, {"damage", shot.damage}, {"element", shot.element}});
}

} // namespace

bool hasGraveTarget(const World& world, int row, double launchX, std::string_view projectile,
                    int pierce, double splash) {
    if (world.gridItems().empty()) return false;
    const auto* spec = world.options().projectiles ? ProjectileTable::shared().find(projectile) : nullptr;
    if (spec != nullptr && (spec->hasSplash || (spec->hasPierce && spec->pierceHits > 1))) return false;
    if (!hitsGraves(spec ? spec->trajectory : Trajectory::straight, pierce, splash)) return false;
    return firstGraveContact(world, row, launchX, static_cast<double>(world.cols()), true).item != nullptr;
}

void stepShots(World& world) {
    const double dt = tuning::kStepSeconds;
    const double maxX = static_cast<double>(world.cols()) + 1.5;
    std::vector<ZombieEntity*> targets;
    for (auto& shot : world.mutableShots()) {
        if (!shot.alive) continue;
        if (shot.expires != 0 && world.tick() >= shot.expires) {
            shot.alive = false;
            continue;
        }
        const double previousX = shot.x;
        if (shot.trajectory != Trajectory::stationary) shot.x += shot.speed * dt;
        double low = std::min(previousX, shot.x);
        double high = std::min(maxX, std::max(previousX, shot.x));
        double endX = maxX;
        // Clip the swept path to the landing zone for shots that fly over the lawn.
        if (shot.lobbed) {
            low = std::max(low, shot.landX - shot.hitRadius);
            endX = std::min(maxX, shot.landX + shot.hitRadius);
            high = std::min(high, endX);
        }
        if (low > high) {
            if (shot.x > endX) shot.alive = false;
            continue;
        }
        targets.clear();
        for (auto& zombie : world.mutableZombies()) {
            if (!zombie.alive || zombie.supportSpirit || zombie.marketAllyUntil != 0 || zombie.bossOwner != 0 ||
                zombie.airborne(world.tick()) || zombie.row != shot.row)
                continue;
            if (zombie.x + shot.hitRadius < low || zombie.x - shot.hitRadius > high) continue;
            if (std::ranges::find(shot.hitZombies, zombie.id) != shot.hitZombies.end()) continue;
            targets.push_back(&zombie);
        }
        const auto distance = [&](const ZombieEntity* zombie) {
            if (shot.x == previousX) return std::abs(zombie->x - shot.x);
            return shot.x > previousX ? zombie->x - previousX : previousX - zombie->x;
        };
        std::ranges::sort(targets, [&](const ZombieEntity* a, const ZombieEntity* b) {
            const double first = distance(a);
            const double second = distance(b);
            return first == second ? a->id < b->id : first < second;
        });
        if (hitsGraves(shot.trajectory, shot.pierce, shot.splash) && shot.hitZombies.empty()) {
            const bool forward = shot.x >= previousX;
            const auto grave = firstGraveContact(world, shot.row, low, high, forward);
            const bool graveFirst = targets.empty() || (forward
                ? grave.x <= std::max(low, targets.front()->x - shot.hitRadius)
                : grave.x >= std::min(high, targets.front()->x + shot.hitRadius));
            if (grave.item != nullptr && graveFirst) {
                auto* item = world.gridItemAt(grave.item->row, grave.item->col);
                world.damageGridItem(*item, shot.damage);
                emitImpact(world, shot, "gridItem", item->id, grave.x);
                shot.alive = false;
                continue;
            }
        }
        for (auto* zombie : targets) {
            if (!shot.alive) break;
            if (!zombie->alive) continue;
            const double impactX = std::clamp(shot.x, std::max(low, zombie->x - shot.hitRadius),
                                             std::min(high, zombie->x + shot.hitRadius));
            world.strikeZombie(zombie->id, shot.damage, shot.element, shot.lobbed);
            world.applyZombieConditions(*zombie, shot.conditions);
            emitImpact(world, shot, "zombie", zombie->id, impactX);
            if (shot.splash > 0) {
                const int rows = world.rows();
                const int splashRow = shot.row;
                const double centre = impactX;
                const double reach = shot.splashRadius;
                const double damage = splashDamageOf(shot);
                for (int row = 0; row < rows; ++row) {
                    if (std::abs(row - splashRow) != 1) continue;
                    for (auto& other : world.mutableZombies()) {
                        if (!other.alive || other.airborne(world.tick()) || other.row != row) continue;
                        if (std::abs(other.x - centre) > reach) continue;
                        world.strikeZombie(other.id, damage, shot.element, shot.lobbed);
                        world.applyZombieConditions(other, shot.conditions);
                    }
                }
            }
            if (shot.pierce > 0) {
                --shot.pierce;
                shot.hitZombies.push_back(zombie->id);
            } else {
                shot.alive = false;
            }
        }
        if (shot.x > endX) shot.alive = false;
    }
}

} // namespace pvz::engine
