#pragma once
#include <string_view>

namespace pvz::engine {
class World;
bool hasGraveTarget(const World& world, int row, double launchX, std::string_view projectile,
                    int pierce, double splash);
/// Integrates every live shot by one fixed step and applies hits.
void stepShots(World& world);
} // namespace pvz::engine
