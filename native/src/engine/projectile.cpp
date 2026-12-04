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

} // namespace

void stepShots(World& world) {
    const double dt = tuning::kStepSeconds;
    const double maxX = static_cast<double>(world.cols()) + 1.5;
    std::vector<ZombieEntity*> targets;
    for (auto& shot : world.mutableShots()) {
        if (!shot.alive) continue;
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
            if (!zombie.alive || zombie.bossOwner != 0 || zombie.airborne(world.tick()) || zombie.row != shot.row)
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
        for (auto* zombie : targets) {
            if (!shot.alive) break;
            if (!zombie->alive) continue;
            const double impactX = std::clamp(shot.x, std::max(low, zombie->x - shot.hitRadius),
                                             std::min(high, zombie->x + shot.hitRadius));
            world.strikeZombie(zombie->id, shot.damage, shot.element);
            // Presentation-only hook (T38 audio): name the hit so a sound can follow it.
            world.emitEffect("shot_hit",
                                 Json{{"shot", shot.id}, {"zombie", zombie->id},
                                      {"row", shot.row}, {"x", impactX},
                                      {"damage", shot.damage}, {"element", shot.element}});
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
                        world.strikeZombie(other.id, damage, shot.element);
                    }
                }
            }
            if (shot.slow > 0) {
                // `shot.slow` is in *seconds* (chill/freeze durations come from the
                // property sheet); `slowUntilTick` is a tick. Adding the seconds as if
                // they were ticks made a 3s chill last 50ms.
                world.applyZombieCondition(*zombie, "chill", shot.slow);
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
