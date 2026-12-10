#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace pvz::engine {

enum class MarketEffect {
    damageUp, slowEnemies, weakBites, slowPlants, damageDown, hasteEnemies,
    strongBites, allies, hastePlants, craters, barrage, sun, mystery, count
};

struct MarketCrate {
    std::string_view type;
    std::string_view label;
    MarketEffect effect;
    bool favorable;
};

inline constexpr std::array kMarketCrates{
    MarketCrate{"marketcardbox_speedracermower", "火力加强", MarketEffect::damageUp, true},
    MarketCrate{"marketcardbox_iceburgfrenzy", "寒流", MarketEffect::slowEnemies, true},
    MarketCrate{"marketcardbox_gumexplosion", "迟钝撕咬", MarketEffect::weakBites, true},
    MarketCrate{"marketcardbox_yetihaunted", "迟缓射击", MarketEffect::slowPlants, false},
    MarketCrate{"marketcardbox_greedymarket", "火力削弱", MarketEffect::damageDown, false},
    MarketCrate{"marketcardbox_popsmart", "敌军加速", MarketEffect::hasteEnemies, false},
    MarketCrate{"marketcardbox_highvoltagepoles", "强化撕咬", MarketEffect::strongBites, false},
    MarketCrate{"marketcardbox_undeaddefense", "策反", MarketEffect::allies, true},
    MarketCrate{"marketcardbox_peashootervacation", "疾速射击", MarketEffect::hastePlants, true},
    MarketCrate{"marketcardbox_destructionaesthetics", "塌陷", MarketEffect::craters, false},
    MarketCrate{"marketcardbox_buildaline", "全场打击", MarketEffect::barrage, true},
    MarketCrate{"marketcardbox_sunflourshing", "阳光补给", MarketEffect::sun, true},
    MarketCrate{"marketcardbox_randomtype", "随机效果", MarketEffect::mystery, false},
};

inline constexpr const MarketCrate* marketCrateOf(std::string_view type) {
    for (const auto& crate : kMarketCrates) {
        if (crate.type == type) return &crate;
    }
    return nullptr;
}

inline constexpr int kMarketCrateOpenSun = 75;
inline constexpr int kMarketCrateSunReward = 350;
inline constexpr double kMarketCrateHp = 720.0;
inline constexpr double kMarketCrateLifetime = 22.0;
inline constexpr double kMarketEffectSeconds = 12.0;

} // namespace pvz::engine
