#pragma once
#include "challenge_rules.hpp"
#include "plantfood.hpp"
#include "../catalog.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace pvz::engine {

struct LaneVariant {
    bool lastStand = false;
    std::optional<int> startingSun;
    int startingPlantFood = 0;
    bool skySun = false;
    bool invisible = false;
    bool tide = false;
    std::optional<int> initialTideColumn;
    bool columnRelay = false;
    ChallengeMode challenge = ChallengeMode::none;
    double timeLimit = 180;
    double outsizeScale = 1;
    bool deathExplosion = false;
    double explosionZombieDamage = 0.0;
    double explosionPlantDamage = 0.0;
    double explosionGridDamage = 0.0;
};

inline const LaneVariant* laneVariantFor(const std::string& levelId) {
    static const auto levels = [] {
        const auto file = generatedDir() / "minigames.json";
        std::ifstream input(file);
        if (!input) throw std::runtime_error("lane variants: " + pathUtf8(file) + ": cannot open");
        const auto document = Json::parse(input);
        std::map<std::string, LaneVariant> variants;
        for (const auto& [id, level] : document.at("levels").items()) {
            const auto& kinds = level.at("kinds");
            const auto has = [&](const char* kind) {
                return std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
            };
            LaneVariant variant;
            variant.lastStand = has("laststand");
            variant.invisible = has("invisighoul");
            variant.deathExplosion = has("deathexplosion");
            variant.tide = has("tide");
            variant.columnRelay = has("column");
            if (has("cowboy")) variant.challenge = ChallengeMode::courier;
            else if (has("joust")) variant.challenge = ChallengeMode::duel;
            else if (has("bonuschallenge")) variant.challenge = ChallengeMode::guard;
            else if (has("bigtrouble")) variant.challenge = ChallengeMode::outsize;
            else if (has("seeingstars")) variant.challenge = ChallengeMode::constellation;
            else if (has("sproutplanting")) variant.challenge = ChallengeMode::nursery;
            if (!variant.lastStand && !variant.invisible && !variant.deathExplosion &&
                !variant.tide && !variant.columnRelay && variant.challenge == ChallengeMode::none) continue;
            const auto& parameters = level.at("params");
            if (variant.challenge == ChallengeMode::duel) {
                const auto settings = parameters.value("joust", Json::object()).value("JoustGameModuleProperties", Json::array());
                if (!settings.empty() && settings.front().is_object())
                    variant.timeLimit = std::clamp(settings.front().value("TimeLimit", 180.0), 30.0, 240.0);
            }
            if (variant.challenge == ChallengeMode::outsize) {
                const auto settings = parameters.value("bigtrouble", Json::object())
                    .value("BigTroubleLittleZombieMinigameProperties", Json::array());
                if (!settings.empty() && settings.front().is_object())
                    variant.outsizeScale = std::clamp(settings.front().value("ZombieScale", 1.0), .55, 1.4);
            }
            if (variant.tide) {
                const auto settings = parameters.value("tide", Json::object()).value("TideProperties", Json::array());
                if (!settings.empty() && settings.front().is_object()) {
                    const auto found = settings.front().find("StartingWaveLocation");
                    if (found != settings.front().end() && found->is_number()) {
                        variant.initialTideColumn = static_cast<int>(std::clamp(found->get<double>(), 0.0, 1000.0));
                    } else if (found != settings.front().end() && found->is_string()) {
                        const auto& raw = found->get_ref<const std::string&>();
                        int value = 0;
                        const auto last = raw.data() + raw.size();
                        const auto read = std::from_chars(raw.data(), last, value);
                        if (read.ec == std::errc{} && read.ptr == last) variant.initialTideColumn = value;
                    }
                }
            }
            if (variant.lastStand) {
                const auto setup = parameters.value("laststand", Json::object()).value("LastStandMinigameProperties", Json::array());
                if (!setup.empty() && setup.front().is_object()) {
                    const auto& values = setup.front();
                    if (values.contains("StartingSun") && values.at("StartingSun").is_number()) {
                        variant.startingSun = std::max(0, values.at("StartingSun").get<int>());
                    }
                    variant.startingPlantFood = std::max(0, values.value("StartingPlantfood", 0));
                }
                const auto& modules = level.at("modules");
                variant.skySun = std::find(modules.begin(), modules.end(), "DefaultSunDropper") != modules.end();
            }
            if (variant.deathExplosion) {
                const auto& profile = parameters.at("deathexplosion").at("DeathExplosionMiniGameModuleProperties").front();
                const auto damage = [&](const char* enabled, const char* amount) {
                    return profile.value(enabled, false) ? std::max(0.0, profile.value(amount, 0.0)) : 0.0;
                };
                variant.explosionZombieDamage = damage("HurtZombies", "ExplodeDamageForZombies");
                variant.explosionPlantDamage = damage("HurtPlants", "ExplodeDamageForPlants");
                variant.explosionGridDamage = damage("HurtGridItems", "ExplodeDamageForGridItems");
            }
            variants.emplace(id, variant);
        }
        return variants;
    }();
    const auto found = levels.find(levelId);
    return found == levels.end() ? nullptr : &found->second;
}

} // namespace pvz::engine
