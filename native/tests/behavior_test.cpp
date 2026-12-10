#include "battle.hpp"
#include "catalog.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

const shuttle::LevelDefinition* levelOf(const shuttle::Catalog& catalog, const std::string& id) {
    const auto level = catalog.levels.find(id);
    return level == catalog.levels.end() ? nullptr : &level->second;
}

shuttle::LevelDefinition customLevel(const shuttle::LevelDefinition& base, std::vector<std::string> deck,
                                     std::vector<shuttle::WaveDefinition> waves) {
    auto level = base;
    level.deck = std::move(deck);
    level.waves = std::move(waves);
    level.sun = 10000;
    level.extra.erase("wave_timing");
    return level;
}

void runLobber(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level, std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 7, [&](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.toggleCard(1);
    battle.start();
    require(battle.plant(0, 2, 1), "Could not plant the lobber");
    require(battle.plant(1, 2, 5), "Could not plant the wall in front of the lobber");
    for (int i = 0; i < 900; ++i) {
        battle.step();
    }

    std::vector<int> launchTicks;
    std::vector<int> landingTicks;
    double lobDamage = 0;
    int lobHits = 0;
    for (const auto& event : events) {
        if (event.at("event") == "lob_launched") {
            launchTicks.push_back(event.at("tick").get<int>());
        } else if (event.at("event") == "lob_landed") {
            landingTicks.push_back(event.at("tick").get<int>());
        } else if (event.at("event") == "zombie_damaged" && event.at("source") == "lob") {
            lobDamage = event.at("damage").get<double>();
            ++lobHits;
        }
    }
    require(!launchTicks.empty(), "The lobber never threw anything");
    require(launchTicks.size() == landingTicks.size(), "Every lob must land exactly once");
    for (std::size_t i = 0; i < launchTicks.size(); ++i) {
        require(landingTicks[i] - launchTicks[i] == 54, "A lob did not arc for the fixed flight time");
    }
    require(lobHits > 0, "A lob never damaged its target");
    require(lobDamage == 40.0, "Lob damage differs from the seed definition: " + std::to_string(lobDamage));

    const auto wall = std::ranges::find_if(battle.plants(), [](const auto& plant) { return plant.card == 1; });
    require(wall != battle.plants().end() && wall->hp == 4000.0, "The wall in the lane must stand untouched");
}

void runSpike(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level, std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 11, [&](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.start();
    require(battle.plant(0, 0, 7), "Could not plant the spikeweed");
    for (int i = 0; i < 1200; ++i) {
        battle.step();
    }

    std::vector<int> spikeTicks;
    double spikeDamage = 0;
    for (const auto& event : events) {
        if (event.at("event") == "zombie_damaged" && event.at("source") == "spike") {
            spikeTicks.push_back(event.at("tick").get<int>());
            spikeDamage = event.at("damage").get<double>();
        }
    }
    require(spikeTicks.size() >= 3, "The spikeweed did not keep damaging the walking zombie");
    require(spikeDamage == 10.0, "Spike damage differs from the seed definition: " + std::to_string(spikeDamage));
    for (std::size_t i = 1; i < spikeTicks.size(); ++i) {
        require(spikeTicks[i] - spikeTicks[i - 1] >= 30, "Spike damage repeated faster than its interval");
    }
    const auto spike = std::ranges::find_if(battle.plants(), [](const auto& plant) { return plant.card == 0; });
    require(spike != battle.plants().end(), "The spikeweed disappeared");
    require(spike->hp == 300.0, "Zombies must walk over the spikeweed instead of eating it");
}

void runBoomerang(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
                  std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 13, [&](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.start();
    require(battle.plant(0, 0, 1), "Could not plant the boomerang thrower");
    for (int i = 0; i < 900; ++i) {
        battle.step();
    }

    int launches = 0;
    std::map<int, int> hitsPerZombie;
    double boomerangDamage = 0;
    for (const auto& event : events) {
        if (event.at("event") == "boomerang_launched") {
            ++launches;
        } else if (event.at("event") == "zombie_damaged" && event.at("source") == "boomerang") {
            ++hitsPerZombie[event.at("id").get<int>()];
            boomerangDamage = event.at("damage").get<double>();
        }
    }
    require(launches > 0, "The boomerang thrower never threw");
    require(boomerangDamage == 40.0, "Boomerang damage differs from the seed definition: " + std::to_string(boomerangDamage));
    const bool struckTwice = std::ranges::any_of(hitsPerZombie, [](const auto& entry) { return entry.second >= 2; });
    require(struckTwice, "A boomerang must strike the same zombie on the way out and on the way back");
}

void runInstant(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
                std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 17, [&](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.start();
    for (int i = 0; i < 1200; ++i) {
        battle.step();
    }
    require(battle.plant(0, 2, 4), "Could not plant the instant seed");
    for (int i = 0; i < 120; ++i) {
        battle.step();
    }

    int blasts = 0;
    std::map<int, double> damagePerZombie;
    for (const auto& event : events) {
        if (event.at("event") == "instant_blast") {
            ++blasts;
        } else if (event.at("event") == "zombie_damaged" && event.at("source") == "instant") {
            damagePerZombie[event.at("id").get<int>()] = event.at("damage").get<double>();
        }
    }
    require(blasts == 1, "The instant seed must detonate exactly once");
    require(damagePerZombie.size() == 3, "The blast must reach the planted row and the rows beside it");
    for (const auto& [id, damage] : damagePerZombie) {
        require(damage == 1800.0, "Instant damage differs from the seed definition: " + std::to_string(damage));
    }
    require(battle.plants().empty(), "The instant seed must be consumed by its own blast");
}

void runChomp(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
              std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 19, [&](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.start();
    require(battle.plant(0, 0, 6), "Could not plant the chomper");
    for (int i = 0; i < 1500; ++i) {
        battle.step();
    }

    int bites = 0;
    double chompDamage = 0;
    for (const auto& event : events) {
        if (event.at("event") == "chomp_bite") {
            ++bites;
        } else if (event.at("event") == "zombie_damaged" && event.at("source") == "chomp") {
            chompDamage = event.at("damage").get<double>();
        }
    }
    require(bites >= 1, "The chomper never bit a zombie in reach");
    require(chompDamage == 1800.0, "Chomp damage differs from the seed definition: " + std::to_string(chompDamage));
}

void runFume(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
             std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 23, [&](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.start();
    require(battle.plant(0, 0, 1), "Could not plant the fume seed");
    for (int i = 0; i < 1800; ++i) {
        battle.step();
    }

    int puffs = 0;
    double fumeDamage = 0;
    for (const auto& event : events) {
        if (event.at("event") == "fume_puff") {
            ++puffs;
        } else if (event.at("event") == "zombie_damaged" && event.at("source") == "fume") {
            fumeDamage = event.at("damage").get<double>();
        }
    }
    require(puffs >= 2, "The fume seed did not damage the lane on its interval");
    require(fumeDamage == 40.0, "Fume damage differs from the seed definition: " + std::to_string(fumeDamage));
}

void runSkyValue(shuttle::Catalog catalog, shuttle::LevelDefinition level) {
    // The sky pays what SunProducer50 ships, and the level's own extra no longer
    // carries an invented value: a probe that sets nothing must still see 50.
    auto probe = customLevel(level, {"sunflower"}, {{600.0, false, {}, 0}});
    probe.extra["first_sun"] = 0.0;
    shuttle::Battle battle(catalog, probe, 29);
    require(battle.toggleCard(0), "Could not select the probe card");
    battle.start();
    for (int i = 0; i < 120 && battle.suns().empty(); ++i) {
        battle.step();
    }
    require(!battle.suns().empty(), "The dropper never produced a sun");
    require(battle.suns().front().value == shuttle::shippedSkySunValue,
            "The dropper ignored SunProducer50: " + std::to_string(battle.suns().front().value));
}

void runNight(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level) {
    shuttle::Battle battle(catalog, level, 29);
    battle.toggleCard(0);
    battle.start();
    const int startSun = battle.sun();
    for (int i = 0; i < 600; ++i) {
        battle.step();
    }
    require(battle.suns().empty(), "A night level must not drop sun from the sky");
    require(battle.sun() == startSun, "A night level must not change the bank on its own");
}

void runSunCadence(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& frontyard) {
    const auto& cadence = catalog.sunCadences.at("frontyard_1");
    require(cadence.status == "resolved", "frontyard_1 lost its declared dropper");
    require(cadence.initialDelay == 2.0 && cadence.countdownBase == 6.0 && cadence.countdownRange == 3.0 &&
                cadence.increasePerSun == 0.1 && cadence.countdownMax == 12.0,
            "frontyard_1 cadence does not match SunDropperProperties");
    // beach_21 leaves a reference the graph cannot follow, so its chain is
    // unproven. It must never be recorded as a level that declares no dropper.
    require(catalog.sunCadences.at("beach_21").status == "unresolved",
            "An unwalkable chain must stay unresolved");
    require(catalog.sunCadences.at("beach_12").status == "no_dropper_declared",
            "A chain that ends without a dropper is not unresolved");
    require(catalog.sunCadences.at("beach_69").status == "no_dropper_declared",
            "A fully walked conveyor level declares no dropper");
    require(catalog.sunCadences.at("lunarrainbowmarket_31").status == "ambiguous",
            "Two dropper candidates must stay ambiguous");
    require(catalog.sunCadences.at("lunarrainbowmarket_75").issue == "countdown-max-below-base",
            "The conflicting cadence must be reported");

    // The shipped cadence outranks the legacy extra export: 2 s to the first
    // sun, regardless of what the fixture used to carry.
    auto probe = customLevel(frontyard, {"sunflower"}, {{600.0, false, {}, 0}});
    probe.extra["first_sun"] = 0.0;
    probe.extra["sky_sun_interval"] = 12.0;
    shuttle::Battle battle(catalog, probe, 31);
    require(battle.toggleCard(0), "Could not select the probe card");
    battle.start();
    int firstSunTick = -1;
    for (int i = 0; i < 200; ++i) {
        battle.step();
        if (firstSunTick < 0 && !battle.suns().empty()) {
            firstSunTick = battle.tick();
        }
    }
    require(firstSunTick == 120, "The shipped delay did not produce the first sun at 2 s: " +
                                     std::to_string(firstSunTick));

    auto silent = customLevel(frontyard, {"sunflower"}, {{600.0, false, {}, 0}});
    silent.id = "beach_12";
    silent.extra["first_sun"] = 0.0;
    shuttle::Battle none(catalog, silent, 37);
    require(none.toggleCard(0), "Could not select the silent card");
    none.start();
    for (int i = 0; i < 600; ++i) {
        none.step();
    }
    require(none.suns().empty(), "A level without a dropper must not receive sky sun");

    // A row whose own bounds disagree is not evidence of a working dropper: the
    // shipped pair (base 5 s, max 3 s) must stay unclamped and produce no sky sun.
    auto conflict = customLevel(frontyard, {"sunflower"}, {{600.0, false, {}, 0}});
    conflict.id = "lunarrainbowmarket_75";
    conflict.extra["first_sun"] = 0.0;
    shuttle::Battle broken(catalog, conflict, 41);
    require(broken.toggleCard(0), "Could not select the conflicting card");
    broken.start();
    for (int i = 0; i < 600; ++i) {
        broken.step();
    }
    require(broken.suns().empty(), "A conflicting cadence must not be clamped into a dropper");
}

void runMinecart(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
                 std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 31,
                           [&events](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.start();
    require(battle.minecarts().size() == 1, "The rail row did not get a minecart");
    require(battle.minecarts().front().col == 0, "The minecart sits on the wrong column");
    require(battle.minecarts().front().railStart == 0 && battle.minecarts().front().railEnd == 4,
            "The minecart does not span the whole rail column");
    for (int i = 0; i < 3600; ++i) {
        battle.step();
    }
    const auto launches = std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.at("event") == "minecart_launched";
    });
    require(launches >= 1, "The minecart never ran down its rail");
    require(battle.zombies().empty(), "The minecart did not clear its lane");
    require(battle.minecarts().front().readyAt > 0, "The minecart did not return to the start of the rail");
    require(battle.minecarts().front().row == battle.minecarts().front().railStart,
            "The minecart did not park at the top of its rail");
}

void runRailLayout(const shuttle::Catalog& catalog) {
    const auto& level = catalog.levels.at("cowboy_6");
    shuttle::Battle battle(catalog, level, 43);
    require(battle.minecarts().size() == 1, "cowboy_6 should ship exactly one railcart");
    const auto& cart = battle.minecarts().front();
    require(cart.col == 2, "cowboy_6 cart should ride column 2");
    require(cart.railStart == 0 && cart.railEnd == 4, "cowboy_6 cart should span the whole column");
}

void runSupport(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
                std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 37,
                           [&events](const nlohmann::json& event) { events.push_back(event); });
    battle.toggleCard(0);
    battle.toggleCard(1);
    battle.start();
    require(battle.plant(0, 0, 0), "Could not plant the peashooter");
    require(battle.plant(1, 0, 3), "Could not plant the support plant");
    for (int i = 0; i < 900; ++i) {
        battle.step();
    }
    const auto ignited = std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.at("event") == "pea_ignited";
    });
    require(ignited >= 1, "Peas never crossed the support plant");
    double strongest = 0;
    for (const auto& event : events) {
        if (event.at("event") == "zombie_damaged" && event.at("source") == "pea") {
            strongest = std::max(strongest, event.at("damage").get<double>());
        }
    }
    const double pea = catalog.plants.at("peashooter").at("damage").get<double>();
    const double torch = catalog.plants.at("torchwood").at("extra").at("fire_multiplier").get<double>();
    require(strongest == pea * torch, "An ignited pea did not double its damage: " + std::to_string(strongest));
}

}
void runVasebreaker(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level,
                    std::vector<nlohmann::json>& events) {
    shuttle::Battle battle(catalog, level, 41,
                           [&events](const nlohmann::json& event) { events.push_back(event); });
    require(battle.vases().size() == 2, "Vasebreaker level did not load its vase layout");
    require(battle.start(), "Vasebreaker did not start without a seed selection");
    require(!battle.breakVase(0, 0), "Breaking an empty cell succeeded");
    require(battle.sun() == 0, "Vasebreaker fixture should start without sun");

    require(battle.breakVase(2, 3), "A seed vase did not break");
    require(!battle.breakVase(2, 3), "A broken vase broke twice");
    require(battle.plant(0, 2, 3), "The seed from a vase could not be planted for free");
    require(battle.sun() == 0, "A free seed consumed sun");

    require(battle.breakVase(1, 4), "A zombie vase did not break");
    require(battle.zombies().size() == 1, "A zombie vase did not release its zombie");
    require(battle.zombies().front().type == "basic", "The wrong zombie left the vase");
    require(battle.zombies().front().hp > 0, "The vase zombie spawned without health");

    const auto broken = std::count_if(events.begin(), events.end(),
                                      [](const auto& event) { return event.at("event") == "vase_broken"; });
    require(broken == 2, "Vase events did not match the two breaks");
}

void runBoss(shuttle::Catalog catalog, shuttle::LevelDefinition level) {
    // A real boss level carries the shipped Zomboss module; shrink its phases so
    // the test can drive all three transitions without a long battle.
    auto& definition = catalog.bosses.at(level.id);
    for (std::size_t index = 0; index < definition.stages.size(); ++index) {
        definition.stages[index].hitPoints = 60.0 + static_cast<double>(index) * 20.0;
        definition.stages[index].summons.clear();
    }
    level.sun = 10000;
    level.waves = {{{600, false, {}, 0}}};
    level.extra.erase("wave_timing");
    std::vector<nlohmann::json> events;
    shuttle::Battle battle(catalog, level, 41, [&](const nlohmann::json& event) { events.push_back(event); });
    for (int card = 0; card < 3; ++card) {
        battle.toggleCard(card);
    }
    battle.start();
    require(battle.hasBoss(), "Boss level did not create a boss");
    require(battle.boss().active, "Boss was not active after start");
    require(battle.boss().hp == 60.0, "Boss did not take its first phase hit points");
    const auto row = battle.boss().row;
    require(battle.plant(1, row, 0), "Could not plant a shooter on the boss row");
    for (int i = 0; i < 9000 && battle.phase() == shuttle::Battle::Phase::playing; ++i) {
        battle.step();
    }
    const auto spawned = std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.at("event") == "boss_spawned";
    });
    const auto staged = std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.at("event") == "boss_stage";
    });
    const auto defeated = std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.at("event") == "boss_defeated";
    });
    require(spawned == 1, "Boss was spawned more than once");
    require(staged >= 1, "Boss never advanced a phase");
    require(defeated == 1, "Boss was never defeated");
    require(battle.phase() == shuttle::Battle::Phase::won, "Boss level did not end in a win");
}

void runShooterKit(shuttle::Catalog catalog, const shuttle::LevelDefinition& frontyard) {
    using Phase = shuttle::Battle::Phase;
    const auto count = [](const std::vector<nlohmann::json>& events, const char* name, const char* source) {
        std::size_t total = 0;
        for (const auto& event : events) {
            if (event.at("event") == name && (!source || event.value("source", std::string{}) == source)) {
                ++total;
            }
        }
        return total;
    };

    {   // A repeater fires two peas in every volley.
        auto level = customLevel(frontyard, {"repeater"}, {{0, false, {{"basic", 2, {}}}, 0}});
        catalog.zombies["basic"]["hp"] = 5000;
        catalog.zombies["basic"]["speed"] = 0;
        std::vector<nlohmann::json> events;
        shuttle::Battle battle(catalog, level, 13, [&](const nlohmann::json& event) {
            events.push_back(event);
        });
        battle.toggleCard(0);
        battle.start();
        require(battle.plant(0, 2, 0), "Repeater could not be planted");
        for (int i = 0; i < 120; ++i) {
            battle.step();
        }
        const auto hits = count(events, "zombie_damaged", "pea");
        require(hits >= 2 && hits % 2 == 0, "Repeater did not fire a pair of peas: " + std::to_string(hits));
    }

    {   // A threepeater covers the rows above, below and its own.
        auto level = customLevel(frontyard, {"threepeater"},
                                 {{0, false, {{"basic", 1, {}}, {"basic", 2, {}}, {"basic", 3, {}}}, 0}});
        catalog.zombies["basic"]["hp"] = 5000;
        catalog.zombies["basic"]["speed"] = 0;
        std::vector<nlohmann::json> events;
        shuttle::Battle battle(catalog, level, 17, [&](const nlohmann::json& event) {
            events.push_back(event);
        });
        battle.toggleCard(0);
        battle.start();
        require(battle.plant(0, 2, 0), "Threepeater could not be planted");
        for (int i = 0; i < 150; ++i) {
            battle.step();
        }
        std::map<int, int> rowOf;
        for (const auto& zombie : battle.zombies()) {
            rowOf[zombie.id] = zombie.row;
        }
        std::set<int> rowsHit;
        for (const auto& event : events) {
            if (event.at("event") == "zombie_damaged" && event.value("source", std::string{}) == "pea") {
                const auto where = rowOf.find(event.at("id").get<int>());
                require(where != rowOf.end(), "Damage event named an unknown zombie");
                rowsHit.insert(where->second);
            }
        }
        require(rowsHit.size() == 3, "Threepeater did not reach all three rows");
    }

    {   // A snow pea chills its target.
        auto level = customLevel(frontyard, {"snowpea"}, {{0, false, {{"basic", 2, {}}}, 0}});
        catalog.zombies["basic"]["hp"] = 5000;
        std::vector<nlohmann::json> events;
        shuttle::Battle battle(catalog, level, 19, [&](const nlohmann::json& event) {
            events.push_back(event);
        });
        battle.toggleCard(0);
        battle.start();
        require(battle.plant(0, 2, 0), "Snow pea could not be planted");
        for (int i = 0; i < 200; ++i) {
            battle.step();
        }
        require(count(events, "zombie_slowed", nullptr) >= 1, "Snow pea did not chill its target");
    }

    {   // A friendly cabbage is not an attack: the umbrella must let it through.
        auto level = customLevel(frontyard, {"cabbagepult", "umbrellaleaf"}, {{0, false, {{"basic", 2, {}}}, 0}});
        catalog.zombies["basic"]["hp"] = 5000;
        catalog.zombies["basic"]["speed"] = 0;
        std::vector<nlohmann::json> events;
        shuttle::Battle battle(catalog, level, 23, [&](const nlohmann::json& event) {
            events.push_back(event);
        });
        battle.toggleCard(0);
        battle.toggleCard(1);
        battle.start();
        require(battle.plant(0, 2, 0), "Cabbage-pult could not be planted");
        require(battle.plant(1, 2, 8), "Umbrella leaf could not be planted");
        for (int i = 0; i < 300; ++i) {
            battle.step();
        }
        require(count(events, "lob_blocked", nullptr) == 0, "A friendly lob was blocked by the umbrella");
        require(count(events, "zombie_damaged", "lob") >= 1, "A friendly lob never reached its target");
    }

    {   // A gatling spaces the four peas of one volley by burst_interval.
        auto level = customLevel(frontyard, {"gatling"}, {{0, false, {{"basic", 2, {}}}, 0}});
        catalog.zombies["basic"]["hp"] = 5000;
        catalog.zombies["basic"]["speed"] = 0;
        std::vector<nlohmann::json> events;
        shuttle::Battle battle(catalog, level, 31, [&](const nlohmann::json& event) {
            events.push_back(event);
        });
        battle.toggleCard(0);
        battle.start();
        require(battle.plant(0, 2, 0), "Gatling pea could not be planted");
        // One volley spans 0/6/12/18; stop before the next volley begins.
        for (int i = 0; i < 24; ++i) {
            battle.step();
        }
        std::vector<int> spawnTicks;
        for (const auto& event : events) {
            if (event.at("event") == "projectile_spawned") {
                spawnTicks.push_back(event.at("tick").get<int>());
            }
        }
        require(spawnTicks.size() == 4, "A gatling volley did not spawn four peas");
        for (std::size_t i = 1; i < spawnTicks.size(); ++i) {
            require(spawnTicks[i] - spawnTicks[i - 1] == 6, "Gatling peas were not spaced by burst_interval");
        }
    }
}

void runVaseCollect(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level) {
    auto custom = customLevel(level, {"sunflower"}, {{60, false, {}, 0}});
    custom.sun = 0;
    custom.vasebreaker = true;
    custom.extra["vases"] = nlohmann::json::array({
        {{"row", 1}, {"col", 2}, {"collect", "plantfood"}},
        {{"row", 3}, {"col", 4}, {"collect", "sun"}},
        {{"row", 0}, {"col", 6}, {"plant", "peashooter"}, {"origin", "RepeaterShip"}},
    });
    std::vector<nlohmann::json> events;
    shuttle::Battle battle(catalog, custom, 29, [&](const nlohmann::json& event) {
        events.push_back(event);
    });
    require(battle.start(), "Vasebreaker level did not start");
    const auto before = battle.sun();
    require(battle.breakVase(1, 2), "Plant-food vase did not break");
    require(battle.plantfood() == 1, "Plant-food vase did not grant its item");
    require(battle.breakVase(3, 4), "Sun vase did not break");
    require(battle.suns().size() == 1, "Sun vase did not drop a collectable sun");
    battle.collectSun(3, 4);
    require(battle.sun() == before + 25, "Sun vase dropped the wrong amount");
    require(battle.breakVase(0, 6), "Stand-in plant vase did not break");
    std::size_t collects = 0;
    for (const auto& event : events) {
        if (event.at("event") == "vase_broken" && event.contains("collect")) {
            ++collects;
        }
    }
    require(collects == 2, "Collectable vases did not report their kind");
}

// R07: clones must obey the same board rules as a seed: no planting on an
// unopened vase, and the Zomboss's reserved columns stay clear.
void runCloneOccupancy(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& frontyard) {
    // A rush of vases leaves exactly two free right-hand cells for two clones.
    auto vased = customLevel(frontyard, {"potatomine"}, {});
    vased.vasebreaker = true;
    nlohmann::json vases = nlohmann::json::array();
    vases.push_back({{"row", 0}, {"col", 0}, {"collect", "plantfood"}, {"origin", "PlantFood"}});
    for (int row = 0; row < shuttle::Battle::rows; ++row) {
        for (int col = 6; col < shuttle::Battle::columns; ++col) {
            if ((row == 0 && col == 6) || (row == 1 && col == 6)) {
                continue;
            }
            vases.push_back({{"row", row}, {"col", col}, {"plant", "sunflower"}, {"origin", "Sunflower"}});
        }
    }
    vased.extra["vases"] = vases;

    shuttle::Battle battle(catalog, vased, 29);
    require(battle.toggleCard(0), "Could not pick the mine for the vased board");
    require(battle.start(), "The vased board refused to start");
    require(battle.breakVase(0, 0), "The plant food vase did not break");
    require(battle.plantfood() == 1, "The plant food vase did not pay out");
    require(battle.plant(0, 2, 1), "Could not plant the mine next to the vases");
    require(battle.usePlantfood(2, 1), "The mine refused its plant food");
    for (int i = 0; i < 43; ++i) {
        battle.step();
    }
    int clones = 0;
    for (const auto& plant : battle.plants()) {
        if (plant.card != 0 || plant.landingAt == 0) {
            continue;
        }
        ++clones;
        for (const auto& vase : battle.vases()) {
            require(vase.broken || vase.row != plant.row || vase.col != plant.col,
                    "A clone landed on an unopened vase");
        }
    }
    require(clones == 2, "The mine did not duplicate beside the vases");

    // The Zomboss reserves its right-hand columns: clones must not land there.
    auto bossCatalog = catalog;
    bossCatalog.zombies.at("basic")["hp"] = 1;
    auto bossLevel = customLevel(bossCatalog.levels.at("beach_19"), {"potatomine", "peashooter"},
                                 {{0, false, {{"basic", 2, {}}}, 1}});
    auto& stages = bossCatalog.bosses.at("beach_19").stages;
    for (auto& stage : stages) {
        stage.summons.clear();
    }
    shuttle::Battle guarded(bossCatalog, bossLevel, 37);
    guarded.toggleCard(0);
    guarded.toggleCard(1);
    require(guarded.start(), "The boss board refused to start");
    require(guarded.plant(1, 2, 0), "Could not plant the pea beside the boss");
    require(guarded.plant(0, 2, 1), "Could not plant the mine beside the boss");
    for (int i = 0; i < 600 && guarded.plantfoodDrops().empty(); ++i) {
        guarded.step();
    }
    require(!guarded.plantfoodDrops().empty(), "The wave never dropped plant food");
    const auto drop = guarded.plantfoodDrops().front();
    require(guarded.collectPlantfood(drop.row, drop.col), "Could not collect the plant food");
    require(guarded.usePlantfood(2, 1), "The mine refused food beside the boss");
    for (int i = 0; i < 43; ++i) {
        guarded.step();
    }
    int reservedClones = 0;
    const int firstReserved = shuttle::Battle::columns - bossCatalog.bosses.at("beach_19").reservedColumns;
    for (const auto& plant : guarded.plants()) {
        if (plant.card != 0 || plant.landingAt == 0) {
            continue;
        }
        ++reservedClones;
        require(plant.col < firstReserved, "A clone landed in the reserved columns");
    }
    require(reservedClones > 0, "The mine did not duplicate beside the boss");
    // R06: a column with two spans must keep both carts on their own floor.
    shuttle::Battle stacked(catalog, catalog.levels.at("cowboy_12"), 47);
    const auto& carts = stacked.minecarts();
    int onUpper = 0;
    int onLower = 0;
    for (const auto& cart : carts) {
        if (cart.col != 5) {
            continue;
        }
        if (cart.row == 0) {
            require(cart.railStart == 0 && cart.railEnd == 1, "The upper cowboy_12 cart lost its span");
            ++onUpper;
        } else if (cart.row == 3) {
            require(cart.railStart == 3 && cart.railEnd == 4, "The lower cowboy_12 cart was moved upstairs");
            ++onLower;
        }
    }
    require(onUpper == 1 && onLower == 1, "cowboy_12 column 5 did not keep both carts");
    std::cout << "clone_occupancy=vases:" << clones << " reserved:" << reservedClones
              << " stacked:" << onUpper << "/" << onLower << '\n';
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: behavior_test <content directory>\n";
        return 2;
    }
    try {
        const std::filesystem::path content(argv[1]);
        const auto catalog = shuttle::loadCatalog(content);
        const auto* frontyard = levelOf(catalog, "frontyard_1");
        require(frontyard != nullptr, "Missing frontyard_1");

        std::vector<nlohmann::json> lobEvents;
        const auto lobLevel = customLevel(*frontyard, {"cabbagepult", "wallnut"},
                                          {{0, false, {{"basic", 2, {}}}, 0}});
        runLobber(catalog, lobLevel, lobEvents);

        std::vector<nlohmann::json> spikeEvents;
        const auto spikeLevel = customLevel(*frontyard, {"spikeweed"}, {{1, false, {{"basic", 0, {}}}, 0}});
        runSpike(catalog, spikeLevel, spikeEvents);

        std::vector<nlohmann::json> boomerangEvents;
        const auto boomerangLevel = customLevel(*frontyard, {"bloomerang"}, {{1, false, {{"basic", 0, {}}}, 0}});
        runBoomerang(catalog, boomerangLevel, boomerangEvents);

        std::vector<nlohmann::json> instantEvents;
        const auto instantLevel = customLevel(*frontyard, {"cherry_bomb"},
                                             {{0, false, {{"basic", 1, {}}, {"basic", 2, {}}, {"basic", 3, {}}}, 0}});
        runInstant(catalog, instantLevel, instantEvents);

        std::vector<nlohmann::json> chompEvents;
        const auto chompLevel = customLevel(*frontyard, {"chomper"}, {{0, false, {{"basic", 0, {}}}, 0}});
        runChomp(catalog, chompLevel, chompEvents);

        std::vector<nlohmann::json> fumeEvents;
        const auto fumeLevel = customLevel(*frontyard, {"fumeshroom"}, {{0, false, {{"basic", 0, {}}}, 0}});
        runFume(catalog, fumeLevel, fumeEvents);

        auto nightLevel = customLevel(*frontyard, {"sunflower"}, {{10, false, {{"basic", 0, {}}}, 0}});
        nightLevel.extra["night"] = true;
        nightLevel.sun = 550;
        runNight(catalog, nightLevel);
    runSkyValue(catalog, *frontyard);
        runSunCadence(catalog, *frontyard);
        runShooterKit(catalog, *frontyard);
        runVaseCollect(catalog, *frontyard);

        auto minecartLevel = customLevel(*frontyard, {"sunflower"},
                                       {{10, false, {{"basic", 0, {}}}, 0}, {60, false, {{"basic", 0, {}}}, 0}});
        minecartLevel.extra["minecarts"] = nlohmann::json::array({0});
        minecartLevel.extra["rail"] = true;
        std::vector<nlohmann::json> minecartEvents;
        runMinecart(catalog, minecartLevel, minecartEvents);
        runRailLayout(catalog);
        runCloneOccupancy(catalog, *frontyard);

        auto supportLevel = customLevel(*frontyard, {"peashooter", "torchwood"},
                                        {{2, false, {{"basic", 0, {}}}, 0}});
        std::vector<nlohmann::json> supportEvents;
        runSupport(catalog, supportLevel, supportEvents);

        auto vaseLevel = customLevel(*frontyard, {"peashooter", "wallnut"}, {{60, false, {}, 0}});
        vaseLevel.vasebreaker = true;
        vaseLevel.sun = 0;
        vaseLevel.extra["vases"] = nlohmann::json::array({
            {{"row", 2}, {"col", 3}, {"plant", "peashooter"}},
            {{"row", 1}, {"col", 4}, {"zombie", "basic"}},
        });
        std::vector<nlohmann::json> vaseEvents;
        runVasebreaker(catalog, vaseLevel, vaseEvents);

        const auto bossLevel = catalog.levels.at("beach_19");
        runBoss(catalog, bossLevel);

        std::cout << "lob_launches=" << std::count_if(lobEvents.begin(), lobEvents.end(), [](const auto& event) {
            return event.at("event") == "lob_launched";
        }) << " spike_hits=" << spikeEvents.size() << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}





