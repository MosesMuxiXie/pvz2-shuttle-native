#pragma once

#include <array>
#include <string_view>

namespace pvz::engine {

struct RangedZombieRule {
    std::string_view id;
    const char* action;
    double damage;
    double interval;
    double flight;
    double range;
};

inline const RangedZombieRule* rangedZombieRule(std::string_view id) {
    // Identity and cadence join pkg_2115 ZombieType to pkg_2112 properties. Damage comes
    // from the named pkg_2082 projectile or the reed's own Damage field. The PC uses
    // fixed flight times and firing ranges so its lane telegraphs are predictable.
    static constexpr std::array rules{
        RangedZombieRule{"zombotany_wintermelon", "frost_lob", 80, 2.925, 1.2, 7.5},
        RangedZombieRule{"zombotany_reed", "reed_chain", 15, 1.425, .25, 4.5},
        RangedZombieRule{"zombotany_draftodil", "draft_gust", 20, 1.425, .6, 6.0},
        RangedZombieRule{"zombotany_lotusshooter", "lotus_drop", 20, 1.425, .48, 6.5},
    };
    for (const auto& rule : rules)
        if (rule.id == id) return &rule;
    return nullptr;
}

} // namespace pvz::engine
