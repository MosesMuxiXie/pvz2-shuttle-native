#include "battle_setup.hpp"
#include "bloom_circuit.hpp"
#include "engine/plant_family.hpp"
#include "engine/replay.hpp"
#include "game_loop.hpp"
#include "standalone_arcade.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>

namespace {
namespace fs = std::filesystem;
using namespace pvz;
using engine::World;

void place(World& world, const std::string& type, int row, int col) {
    if (world.plantAt(row, col) == nullptr) (void)world.plant(type, row, col);
}

void driveCourier(World& world, const BattleLoadout& loadout) {
    const auto challenge = world.challengeProgress();
    if (challenge.mode != engine::ChallengeMode::courier || challenge.current >= challenge.target) return;
    const auto cards = world.conveyorLevel() ? world.conveyorCards() : loadout.selected;
    for (const auto& cart : world.railCarts()) {
        if (!cart.alive || cart.derailed || cart.plant != 0) continue;
        for (const auto& card : cards) {
            if (world.plantOnCart(card, cart.row, cart.col).empty()) return;
        }
    }
}

void driveLane(World& world, const BattleLoadout& loadout, int turn, bool driveObjectives) {
    while (!world.suns().empty() && world.collect(world.suns().front().id)) {}
    while (!world.plantFoodPickups().empty() &&
           world.collectPlantFood(world.plantFoodPickups().front().id)) {}
    if (driveObjectives) driveCourier(world, loadout);
    if (world.vasebreaker()) {
        if (!world.vases().empty()) {
            const auto& vase = world.vases().back();
            (void)world.breakVase(vase.row, vase.col);
        }
        if (!world.vaseCards().empty()) {
            const auto& card = world.vaseCards().back();
            (void)world.plantVaseCard(world.vaseCards().size() - 1, card.row, card.col);
            return;
        }
        if (!world.vaseBossWithSeedBank()) return;
    }
    if (world.conveyorLevel()) {
        if (!world.conveyorCards().empty()) {
            const std::string card = world.conveyorCards().front();
            place(world, card, turn % world.rows(), (turn / world.rows()) % world.cols());
        }
        return;
    }
    if (world.sunGoal() > 0 || loadout.selected.empty()) return;
    const int row = turn % world.rows();
    for (std::size_t index = 0; index < loadout.selected.size(); ++index)
        place(world, loadout.selected[index], row, static_cast<int>(index) % world.cols());
}

struct LanePressure {
    double nearest = 20.0;
    double health = 0.0;
    double incoming = 0.0;
    int protectedFront = -1;
    int attackers = 0;
    int producers = 0;
    int defenders = 0;
    int traps = 0;
    bool usedMower = false;
};

enum class SearchStyle { basic, reinforce, field, siege };

struct Tactics {
    int farms;
    int openingFarms;
    double forecastWeight;
    double wallWeight;
    double mineLead;
    int pace;
    std::uint32_t seed;
    SearchStyle style = SearchStyle::basic;
};

constexpr std::array kTactics{
    Tactics{8, 3, 15, 50, 4.0, 15, 1},
    Tactics{10, 5, 25, 32, 4.6, 15, 71},
    Tactics{6, 1, 52, 80, 3.6, 15, 7},
    Tactics{12, 6, 10, 55, 4.8, 30, 29},
    Tactics{4, 1, 48, 98, 3.8, 15, 23},
    Tactics{8, 4, 32, 0, 5.0, 30, 83},
    Tactics{10, 2, 38, 67, 4.5, 15, 11},
    Tactics{7, 2, 26, 112, 3.4, 30, 42},
};

constexpr std::array kReinforceTactics{
    Tactics{16, 5, 26, 80, 3.2, 15, 1, SearchStyle::reinforce},
    Tactics{18, 7, 20, 70, 2.4, 15, 71, SearchStyle::reinforce},
    Tactics{13, 4, 52, 90, 2.1, 15, 7, SearchStyle::reinforce},
    Tactics{21, 7, 24, 60, 3.1, 30, 29, SearchStyle::reinforce},
    Tactics{9, 3, 48, 100, 2.4, 15, 23, SearchStyle::reinforce},
    Tactics{15, 5, 44, 60, 4.3, 15, 83, SearchStyle::reinforce},
    Tactics{16, 3, 45, 89, 3.0, 15, 11, SearchStyle::reinforce},
    Tactics{11, 3, 53, 110, 4.1, 15, 42, SearchStyle::reinforce},
};

constexpr auto kFieldTactics = [] {
    auto tactics = kReinforceTactics;
    for (auto& plan : tactics) plan.style = SearchStyle::field;
    return tactics;
}();

bool isProducer(std::string_view family) {
    return family == "produce";
}

bool isDefender(std::string_view family) {
    return family == "wall" || family == "support";
}

bool isConsumable(std::string_view family) {
    return family == "instant" || family == "mine";
}

std::string_view cardFamily(const Catalog& catalog, const std::string& type) {
    if (const auto found = catalog.plants.find(type); found != catalog.plants.end()) {
        if (!found->second.behavior.empty()) return found->second.behavior;
        return found->second.damage > 0 ? "shoot" : "wall";
    }
    return engine::plantFamilyFor(type);
}

void playAvailableVaseCard(World& world) {
    constexpr std::array offsets{std::pair{0, -1}, std::pair{0, 0}, std::pair{-1, 0},
                                 std::pair{1, 0}, std::pair{0, 1}};
    for (std::size_t i = world.vaseCards().size(); i > 0; --i) {
        const auto card = world.vaseCards()[i - 1];
        for (const auto& [dr, dc] : offsets) {
            if (world.plantVaseCard(i - 1, card.row + dr, card.col + dc).empty()) break;
        }
    }
}

struct Planting {
    std::string_view card;
    int row = -1;
    int column = -1;
    double score = 0.0;
};

double positionScore(std::string_view family, const LanePressure& pressure, int producers,
                     int row, int column, int columns, int cost, bool belt, bool clearing) {
    const bool threatened = pressure.health > 0.0;
    // A late attacker needs time to shoot. Place it behind the approaching enemy whenever possible.
    const double distance = pressure.nearest - static_cast<double>(column);
    const double danger = threatened ? std::clamp(8.5 - pressure.nearest, 0.0, 8.0) : 0.0;
    if (isProducer(family)) {
        if (pressure.producers >= 2 || (producers >= 8 && !belt)) return 0.0;
        return (producers < 3 ? 188.0 : 130.0) - 13.0 * pressure.producers - 9.0 * danger -
               8.0 * column - (pressure.attackers == 0 && threatened ? 48.0 : 0.0);
    }
    if (isConsumable(family)) {
        if (!threatened) return 0.0;
        const double desired = family == "mine" ? 2.8 : 0.25;
        return (family == "mine" ? 119.0 : 210.0) - 42.0 * std::abs(distance - desired);
    }
    if (isDefender(family)) {
        if (!threatened || distance < 0.35 || (pressure.attackers == 0 && !belt) || distance > 3.0) return 0.0;
        return (pressure.nearest < 3.5 ? 150.0 : 80.0) - 30.0 * std::abs(distance - 1.0);
    }
    const bool closeRange = family == "chomp" || family == "fume";
    if (distance < 0.65 && family != "lob") return 0.0;
    if (clearing && !threatened) return 0.0;
    double score = 53.0 + danger * 19.0 + std::min(pressure.health / 22.0, 125.0);
    if (!threatened && pressure.attackers == 0) score += 18.0;
    score /= 1.0 + (threatened ? 0.28 : 0.65) * pressure.attackers;
    score -= static_cast<double>(cost) * (belt ? 0.0 : 0.11);
    if (closeRange) {
        const double preferred = threatened ? pressure.nearest - 1.0 : columns * 0.6;
        score -= 14.0 * std::abs(column - preferred);
    } else {
        score -= 2.6 * column;
    }
    return score - row * 0.001;
}

double tacticalScore(std::string_view family, const LanePressure& lane, const Tactics& tactics,
                     int farms, int column, int cost, bool belt, double ordinary) {
    const double gap = lane.nearest - column - 0.5;
    const double danger = lane.health > 0.0 ? std::clamp(8.5 - lane.nearest, 0.0, 8.0) : 0.0;
    const bool covered = lane.attackers > 0 || lane.traps > 0;
    const bool vital = lane.usedMower || lane.protectedFront >= 0;
    if (isProducer(family)) {
        if (tactics.style != SearchStyle::basic) {
            if ((!belt && farms >= tactics.farms) || lane.producers >= 4 || gap < 1.5) return 0.0;
            return 168.0 - 4.9 * farms - 12.0 * danger - 9.0 * lane.producers - 9.0 * column +
                   (farms < tactics.openingFarms ? 123.0 : -36.0) - (!covered ? 15.0 * lane.incoming : 0.0);
        }
        if ((!belt && farms >= tactics.farms) || lane.producers >= 3 || gap < 1.5) return 0.0;
        return 168.0 - 1.8 * farms * farms - 12.0 * danger - 15.0 * lane.producers - 6.0 * column +
               (farms < tactics.openingFarms ? 105.0 : 0.0) - (!covered ? 15.0 * lane.incoming : 0.0);
    }
    if (family == "mine") {
        if (lane.health <= 0.0 || lane.traps > 0 || gap < tactics.mineLead - 0.75 || gap > tactics.mineLead + 1.75)
            return 0.0;
        return 147.0 + std::min(lane.health / 28.0, 90.0) + (vital ? 30.0 : 0.0) -
               35.0 * std::abs(gap - tactics.mineLead);
    }
    if (family == "wall") {
        if (lane.health <= 0.0 || lane.defenders > 0 || gap < 0.2 || gap > 2.5 || lane.health < 250.0)
            return 0.0;
        return tactics.wallWeight + 10.0 * danger + (vital ? 35.0 : 0.0) -
               (!covered ? 55.0 : 0.0) - 37.0 * std::abs(gap - 0.9);
    }
    if (isDefender(family) || isConsumable(family)) return ordinary;
    if (gap < 0.2 || lane.attackers >= (tactics.style != SearchStyle::basic ? 7 : 6)) return 0.0;
    if (!belt && lane.health == 0.0 && lane.incoming == 0.0 && farms < tactics.openingFarms) return 0.0;
    double score = 62.0 + 22.0 * danger + std::min(lane.health / 22.0, 135.0) +
                   tactics.forecastWeight * lane.incoming + (vital ? 22.0 + danger * 5.0 : 0.0);
    score /= 1.0 + 0.34 * lane.attackers;
    if (!belt) score -= cost * 0.12;
    if (family == "chomp" || family == "fume" || family == "spike") {
        const double desired = lane.health > 0.0 ? lane.nearest - 1.4 : 4.0;
        score -= 19.0 * std::abs(column - desired);
    } else {
        score -= 4.0 * column;
    }
    if (family == "boomerang" && lane.health > 550.0) score += 12.0;
    if (lane.traps > 0) score -= 30.0;
    return score;
}

void driveAdaptive(World& world, const Catalog& catalog, const BattleLoadout& loadout, int turn, bool defendPlots,
                   const Tactics* tactics = nullptr) {
    while (!world.suns().empty() && world.collect(world.suns().front().id)) {}
    while (!world.plantFoodPickups().empty() &&
           world.collectPlantFood(world.plantFoodPickups().front().id)) {}
    driveCourier(world, loadout);
    if (world.sunGoal() > 0) return;

    std::vector<LanePressure> lanes(static_cast<std::size_t>(world.rows()));
    if (tactics) {
        for (const auto& mower : world.mowers()) lanes[static_cast<std::size_t>(mower.row)].usedMower = mower.state != 0;
        const auto& waves = world.level().waves;
        const auto next = static_cast<std::size_t>(world.wave());
        for (std::size_t index = next; index < std::min(waves.size(), next + 2); ++index) {
            for (const auto& spawn : waves[index].zombies) {
                if (spawn.row && *spawn.row >= 0 && *spawn.row < world.rows())
                    lanes[static_cast<std::size_t>(*spawn.row)].incoming += index == next ? 1.0 : 0.35;
            }
        }
    }
    int activeZombies = 0;
    for (const auto& zombie : world.zombies()) {
        if (!zombie.alive || zombie.row < 0 || zombie.row >= world.rows()) continue;
        auto& lane = lanes[static_cast<std::size_t>(zombie.row)];
        lane.nearest = std::min(lane.nearest, zombie.x);
        lane.health += zombie.hp + zombie.armorHp;
        if (!zombie.isBoss) ++activeZombies;
    }
    int producers = 0;
    const bool reinforce = tactics && tactics->style != SearchStyle::basic;
    const bool siege = tactics && tactics->style == SearchStyle::siege;
    const bool fieldTools = tactics && (tactics->style == SearchStyle::field || siege);
    engine::EntityId producerForFood = 0;
    for (const auto& plant : world.plants()) {
        if (!plant.alive || plant.row < 0 || plant.row >= world.rows()) continue;
        auto& lane = lanes[static_cast<std::size_t>(plant.row)];
        if (plant.protectedPlant) lane.protectedFront = std::max(lane.protectedFront, plant.col);
        if (static_cast<double>(plant.col) < lane.nearest) {
            if (plant.family == "wall") ++lane.defenders;
            if (plant.family == "mine") ++lane.traps;
        }
        if (isProducer(plant.family)) {
            ++lane.producers;
            ++producers;
            if (reinforce && world.canFeed(plant.type) && plant.plantFoodTicks == 0 && lane.nearest > 3.0)
                producerForFood = plant.id;
        } else if (!isDefender(plant.family) && !isConsumable(plant.family)) {
            if (static_cast<double>(plant.col) + 0.65 < lane.nearest) ++lane.attackers;
            if (world.plantFoodCharges() > 0 && lane.health > 400.0 && lane.nearest < 6.0 &&
                plant.plantFoodTicks == 0 && static_cast<double>(plant.col) + 0.65 < lane.nearest)
                (void)world.usePlantFood(plant.id);
        }
    }
    if (fieldTools && world.tideMode()) {
        for (int column = 0; column < world.cols(); ++column) {
            const auto planted = std::count_if(world.plants().begin(), world.plants().end(),
                [column](const auto& plant) { return plant.alive && plant.col == column; });
            if (planted >= 2 && world.pumpTideColumn(column)) break;
        }
    }
    if (reinforce && world.sun() < 125 && producers < 9 && producerForFood != 0 && world.tick() < 6600 &&
        world.plantFoodCharges() > 0)
        (void)world.usePlantFood(producerForFood);
    if (world.vasebreaker()) {
        playAvailableVaseCard(world);
        const int waitTurns = tactics && tactics->pace == 15 ? 4 : 2;
        const bool narrow = tactics && tactics->wallWeight > 75;
        const int maxActive = fieldTools ? (narrow ? 1 : 2) : (narrow ? 2 : 4);
        const int retryTurns = fieldTools ? 75 : 6;
        if (turn % waitTurns == 0 && (activeZombies < maxActive || turn % (waitTurns * retryTurns) == 0)) {
            const engine::VaseEntity* best = nullptr;
            double highest = -100.0;
            for (const auto& vase : world.vases()) {
                if (!vase.alive) continue;
                const auto& lane = lanes[static_cast<std::size_t>(vase.row)];
                // A planned replay can use its fixed seed to choose the opening order.
                const double seedCard = fieldTools && vase.content == engine::VaseContent::plant ? 100.0 : 0.0;
                const double score = seedCard + vase.col + 2.0 * lane.attackers - lane.health / 120.0 +
                                     (tactics && lane.usedMower ? -3.0 : 0.0);
                if (score > highest) { highest = score; best = &vase; }
            }
            if (best) (void)world.breakVase(best->row, best->col);
        }
        if (!world.vaseBossWithSeedBank()) return;
    }

    const bool belt = world.conveyorLevel();
    const auto cards = belt ? world.conveyorCards() : loadout.selected;
    if (siege && !belt && world.tick() > 5400 && world.sun() > 220) {
        const engine::PlantEntity* spare = nullptr;
        double priority = 0.0;
        for (const auto& plant : world.plants()) {
            if (!plant.alive || plant.protectedPlant || !isProducer(plant.family)) continue;
            const auto& lane = lanes[static_cast<std::size_t>(plant.row)];
            const auto open = std::count_if(world.plants().begin(), world.plants().end(), [&](const auto& ally) {
                return ally.alive && ally.row == plant.row && ally.col + 0.65 < lane.nearest;
            });
            if (plant.col + 0.85 >= lane.nearest || (lane.attackers >= 2 && lane.producers < 4) || open < 2) continue;
            const double score = 25.0 * (3 - lane.attackers) + 8.0 * lane.producers +
                                 4.0 * plant.col + 8.0 * lane.incoming +
                                 std::min(75.0, lane.health / 50.0);
            if (score > priority) { priority = score; spare = &plant; }
        }
        if (spare) (void)world.shovel(spare->row, spare->col);
    }
    for (const auto& card : cards) {
        if (!world.isConveyorTool(card)) continue;
        if (card.starts_with("tool_powertile_")) {
            for (const auto& plant : world.plants()) {
                if (!plant.alive || isProducer(plant.family) || isDefender(plant.family) ||
                    world.relayTileGroup(plant.row, plant.col) != 0) continue;
                if (world.plant(card, plant.row, plant.col).empty()) return;
            }
        } else {
            std::vector<Planting> launches;
            for (int row = 0; row < world.rows(); ++row) {
                const auto& pressure = lanes[static_cast<std::size_t>(row)];
                if (pressure.health <= 0.0) continue;
                for (int col = 0; col < world.cols() && col + 0.5 <= pressure.nearest; ++col) {
                    if (!world.canUseConveyorTool(card, row, col)) continue;
                    launches.push_back({card, row, col, pressure.health / 100.0 - pressure.nearest * 2.0 + col * 0.2});
                }
            }
            if (!launches.empty()) {
                const auto best = std::max_element(launches.begin(), launches.end(),
                    [](const auto& a, const auto& b) { return a.score < b.score; });
                if (world.plant(card, best->row, best->column).empty()) return;
            }
        }
    }
    if (fieldTools && (belt || world.sun() >= 180)) {
        for (const auto& cart : world.railCarts()) {
            if (!cart.alive || cart.derailed || cart.plant != 0 || cart.col >= world.cols() - 3) continue;
            for (const auto& card : cards) {
                const auto family = cardFamily(catalog, card);
                if (isProducer(family) || isDefender(family) || isConsumable(family)) continue;
                if (world.plantOnCart(card, cart.row, cart.col).empty()) return;
            }
        }
    }
    const auto challenge = world.challengeProgress();
    const bool plots = challenge.mode == engine::ChallengeMode::constellation ||
                       challenge.mode == engine::ChallengeMode::nursery;
    // Clearing an ordinary grave is a legal shovel action at the player's battle entrance.
    if (turn % 4 == 0) {
        for (const auto& item : world.gridItems()) {
            if (item.alive && item.type.starts_with("gravestone")) {
                (void)world.shovel(item.row, item.col);
                break;
            }
        }
    }
    for (const auto& card : cards) {
        if (isConsumable(cardFamily(catalog, card))) continue;
        for (const auto& [row, column] : world.challengeCells()) {
            if (plots && !world.plantAt(row, column) && world.plant(card, row, column).empty()) return;
        }
    }
    std::vector<Planting> choices;
    for (const auto& card : cards) {
        if (world.isConveyorTool(card)) continue;
        const int cost = belt ? 0 : world.plantSunCost(card);
        if (world.sun() < cost || (!belt && !world.waitingForLastStand() && world.cooldown(card) > world.tick())) continue;
        const auto family = cardFamily(catalog, card);
        for (int row = 0; row < world.rows(); ++row) {
            for (int col = 0; col < world.cols(); ++col) {
                if (world.plantAt(row, col) || world.vaseAt(row, col) || world.gridItemAt(row, col) ||
                    world.cartAt(row, col)) continue;
                const auto& pressure = lanes[static_cast<std::size_t>(row)];
                const bool protectedRow = defendPlots && pressure.protectedFront >= 0;
                if (!tactics && !belt && !world.waitingForLastStand() && world.sun() < 175 && pressure.health == 0.0 &&
                    world.columnGoal() == 0 && !isProducer(family) && !protectedRow) continue;
                double score = positionScore(family, pressure, producers, row, col, world.cols(), cost, belt,
                                             world.zombies().empty() && world.spawnedZombies() > 0);
                if (tactics) score = tacticalScore(family, pressure, *tactics, producers, col, cost, belt, score);
                if (reinforce) {
                    if (score > 0.0 && !isProducer(family) && !isDefender(family) && !isConsumable(family)) {
                        if (card == "lightningreed" || card == "primalpeashooter" || card == "buttercup")
                            score += std::min(64.0, 22.0 + 0.045 * pressure.health);
                        if (fieldTools && card == "vamporcini" && pressure.attackers < 4) score += 46.0;
                        if (card == "snowpea" && pressure.attackers <= 2 && pressure.health > 0.0) score += 34.0;
                        if (card == "bonkchoy" && pressure.nearest - col > 2.0) score -= 55.0;
                        if (pressure.attackers == 0 && pressure.incoming > 0.0) score += siege ? 38.0 : 32.0;
                        if (siege && (card == "bowlingbulb" || card == "dazeychain" ||
                            card == "nightcap" || card == "missiletoast" || card == "applemortar"))
                            score += pressure.attackers < 4 ? 45.0 + std::min(50.0, pressure.health / 100.0) : 5.0;
                        if (siege && col <= 1 && producers > 3) score -= 14.0;
                    }
                    if (isDefender(family) && protectedRow && col == pressure.protectedFront + 1 &&
                        pressure.nearest > col + 0.55 && pressure.incoming > 0.0)
                        score += 130.0;
                }
                if (protectedRow && !isProducer(family)) {
                    if (isDefender(family)) {
                        if (col == pressure.protectedFront + 1 && pressure.nearest > col + 0.65) score += 105.0;
                    } else if (score > 0.0 && pressure.nearest > col + 0.65) {
                        const double distance = pressure.nearest - pressure.protectedFront;
                        score += 95.0 / (1 + pressure.attackers) + 18.0 * std::clamp(4.0 - distance, 0.0, 4.0);
                    }
                }
                if (world.columnRelays() < world.columnGoal() && col < 2 && !isConsumable(family)) score += 70.0;
                if (world.waterlogged(col)) score -= 45.0;
                if (score > 0.0) choices.push_back({card, row, col, score});
            }
        }
    }
    std::stable_sort(choices.begin(), choices.end(), [](const Planting& a, const Planting& b) {
        return a.score > b.score;
    });
    for (const auto& choice : choices) {
        if (world.plant(std::string(choice.card), choice.row, choice.column).empty()) break;
    }
}

constexpr std::array<std::array<std::string_view, 7>, 4> kDecks{{
    {"sunflower", "peashooter", "potatomine", "primalwallnut", "bloomerang", "cabbagepult", "snowpea"},
    {"sunflower", "lightningreed", "potatomine", "wallnut", "cabbagepult", "bowlingbulb", "primalsunflower"},
    {"primalsunflower", "cabbagepult", "potatochip", "wallnut", "peashooter", "applemortar", "bloomerang"},
    {"sunflower", "primalpeashooter", "potatomine", "tallnut", "lightningreed", "snowpea", "cabbagepult"},
}};

constexpr std::array<std::array<std::string_view, 7>, 4> kReinforceDecks{{
    {"primalsunflower", "buttercup", "primalpeashooter", "primalwallnut", "lightningreed", "iceburg", "potatomine"},
    {"primalsunflower", "lightningreed", "vamporcini", "primalpeashooter", "iceburg", "wallnut", "potatochip"},
    {"sunflower", "buttercup", "primalpeashooter", "iceburg", "snowpea", "wallnut", "potatomine"},
    {"primalsunflower", "lightningreed", "buttercup", "tallnut", "potatochip", "bloomerang", "potatomine"},
}};

constexpr std::array<std::array<std::string_view, 7>, 4> kFieldDecks{{
    {"primalsunflower", "vamporcini", "potatochip", "primalwallnut", "lightningreed", "iceburg", "potatomine"},
    {"primalsunflower", "vamporcini", "potatochip", "primalpeashooter", "iceburg", "wallnut", "lightningreed"},
    {"primalsunflower", "vamporcini", "buttercup", "primalpeashooter", "iceburg", "potatomine", "wallnut"},
    {"sunflower", "vamporcini", "peapod", "iceburg", "wallnut", "lightningreed", "potatomine"},
}};

constexpr std::array<std::array<std::string_view, 7>, 4> kSiegeDecks{{
    {"primalsunflower", "bowlingbulb", "vamporcini", "potatochip", "primalwallnut", "iceburg", "powerlily"},
    {"primalsunflower", "caulipower", "dazeychain", "lightningreed", "primalwallnut", "potatochip", "iceburg"},
    {"primalsunflower", "missiletoast", "primalpeashooter", "nightcap", "potatochip", "iceburg", "tallnut"},
    {"primalsunflower", "applemortar", "hollyknight", "bowlingbulb", "powerlily", "potatochip", "iceburg"},
}};

Json laneAudit(const Catalog& catalog, const LevelDefinition& definition, double seconds, std::uint32_t seed,
               std::string_view strategy, const Progress& progress = {}, const Tactics* tactics = nullptr,
               const std::array<std::string_view, 7>* preferredDeck = nullptr) {
    auto level = definition;
    const auto options = playerBattleOptions(progress, !tactics);
    if (preferredDeck && !level.deck.empty()) {
        World board(catalog, level, seed, options);
        if (board.seedSlotsOverride() > 0) level.seedBank = board.seedSlotsOverride();
        if (!board.conveyorLevel() && (!board.vasebreaker() || board.vaseBossWithSeedBank())) {
            auto owned = progress.unlockedPlants;
            owned.insert(owned.end(), progress.seeds.begin(), progress.seeds.end());
            auto loadout = battleLoadout(catalog, level, definition.deck, owned);
            loadout.selected.clear();
            for (const auto name : *preferredDeck) loadout.toggle(std::string(name));
            for (const auto& id : definition.deck) {
                if (std::find(loadout.selected.begin(), loadout.selected.end(), id) == loadout.selected.end())
                    loadout.toggle(id);
            }
            if (!loadout.selected.empty()) level.deck = std::move(loadout.selected);
        }
    }
    World world(catalog, level, seed, options);
    const auto openingSun = world.sun();
    const auto openingGridItems = world.gridItemsSpawned();
    const auto openingPlants = world.plants().size();
    const bool lastStand = world.waitingForLastStand();
    auto loadoutLevel = level;
    if (world.seedSlotsOverride() > 0) loadoutLevel.seedBank = world.seedSlotsOverride();
    const auto loadout = battleLoadout(catalog, loadoutLevel, level.deck, {});
    const bool adaptive = tactics || strategy == "adaptive" || strategy == "defend";
    const auto drive = [&](int turn) {
        if (adaptive) driveAdaptive(world, catalog, loadout, turn, tactics || strategy == "defend", tactics);
        else driveLane(world, loadout, turn, strategy == "courier");
    };
    if (lastStand) {
        for (int turn = 0; turn < (adaptive ? world.rows() * world.cols() : world.rows()); ++turn) drive(turn);
        if (!world.startLastStand()) throw std::runtime_error("could not enter combat after deployment");
    }
    const auto limit = static_cast<std::uint64_t>(seconds / World::stepSeconds + 0.5);
    for (int turn = 0; !world.finished() && world.tick() < limit; world.step()) {
        if (world.tick() % static_cast<unsigned>(tactics ? tactics->pace : 30) == 0) drive(turn++);
    }
    auto result = engine::summarize(world);
    result["route"] = world.vasebreaker() ? "vasebreaker" : world.conveyorLevel() ? "conveyor" : "lane";
    result["openingSun"] = openingSun;
    result["openingGridItems"] = openingGridItems;
    result["openingPlants"] = openingPlants;
    result["chosenCards"] = loadout.selected;
    if (tactics) result["seed"] = seed;
    result["lastStand"] = lastStand;
    result["listedWaves"] = level.waves.size();
    result["boss"] = world.boss() == nullptr ? std::string{} : world.boss()->id;
    result["bossStages"] = world.bossStageCount();
    result["bossSpawned"] = world.bossSpawned();
    result["bossUnavailable"] = world.bossUnavailable();
    result["bossActionUnwired"] = world.bossActionUnwired();
    result["vasesUnplaced"] = world.vasesUnplaced();
    result["mechanicUnknown"] = world.mechanicUnknown();
    result["remainingZombies"] = world.zombies().size();
    const auto challenge = world.challengeProgress();
    result["challenge"] = {{"mode", static_cast<int>(challenge.mode)}, {"current", challenge.current},
                           {"target", challenge.target}};
    result["columnRelay"] = {{"current", world.columnRelays()}, {"target", world.columnGoal()}};
    result["firstWaveSpawnTick"] = nullptr;
    std::map<std::string, std::size_t> events;
    std::map<std::string, std::size_t> plantBlasts;
    std::map<std::string, std::size_t> deployedCards;
    std::size_t gridProjectileHits = 0;
    int gridItemsClearedByWave = 0;
    result["lossReason"] = nullptr;
    result["lossDetails"] = nullptr;
    for (const auto& event : world.events()) {
        const auto& kind = event.at("type").get_ref<const std::string&>();
        ++events[kind];
        if (kind == "wave_spawn" && result["firstWaveSpawnTick"].is_null())
            result["firstWaveSpawnTick"] = event.at("tick");
        if (kind == "plant_blast") ++plantBlasts[event.at("details").value("type", std::string{})];
        if (kind == "planted") ++deployedCards[event.at("details").value("type", std::string{})];
        if (kind == "level_lost") {
            result["lossDetails"] = event.at("details");
            result["lossReason"] = event.at("details").value("reason", std::string("breach"));
        }
        if (kind == "shot_hit" && event.at("details").contains("gridItem")) ++gridProjectileHits;
        if (kind == "grid_item_wave_clear") gridItemsClearedByWave += event.at("details").at("removed").get<int>();
    }
    result["events"] = std::move(events);
    result["plantBlasts"] = std::move(plantBlasts);
    result["deployedCards"] = std::move(deployedCards);
    result["gridProjectileHits"] = gridProjectileHits;
    result["gridItemsClearedByWave"] = gridItemsClearedByWave;
    Json remaining = Json::object();
    for (const auto& zombie : world.zombies()) {
        if (!zombie.alive) continue;
        auto& row = remaining[zombie.type];
        if (row.is_null()) row = {{"count", 0}, {"nearestColumn", zombie.x}, {"farColumn", zombie.x}};
        row["count"] = row.at("count").get<int>() + 1;
        row["nearestColumn"] = std::min(row.at("nearestColumn").get<double>(), zombie.x);
        row["farColumn"] = std::max(row.at("farColumn").get<double>(), zombie.x);
    }
    result["remainingByZombie"] = std::move(remaining);
    return result;
}

Json searchLevel(const Catalog& catalog, const LevelDefinition& level, double seconds, const Progress* profile,
                 SearchStyle style) {
    Json best;
    Json attempts = Json::array();
    const Progress fresh;
    const bool siege = style == SearchStyle::siege;
    const auto& candidates = style == SearchStyle::field || siege ? kFieldTactics :
                             style == SearchStyle::reinforce ? kReinforceTactics : kTactics;
    const auto& decks = siege ? kSiegeDecks : style == SearchStyle::field ? kFieldDecks :
                        style == SearchStyle::reinforce ? kReinforceDecks : kDecks;
    const auto attemptsLimit = siege ? 28u : candidates.size();
    for (std::size_t i = 0; i < attemptsLimit; ++i) {
        auto tactics = candidates[i % candidates.size()];
        if (siege) {
            tactics.style = style;
            if (i >= candidates.size()) tactics.seed = static_cast<std::uint32_t>(37 * i + 1);
            constexpr std::array farmLimits{10, 14, 6};
            constexpr std::array openingFarms{4, 6, 2};
            tactics.farms = farmLimits[i % farmLimits.size()];
            tactics.openingFarms = openingFarms[i % openingFarms.size()];
        }
        const auto* deck = profile ? &decks[(i + i / candidates.size()) % decks.size()] : nullptr;
        auto result = laneAudit(catalog, level, seconds, tactics.seed, "search", profile ? *profile : fresh,
                                &tactics, deck);
        const bool won = result.at("status") == "won";
        attempts.push_back({{"seed", tactics.seed}, {"status", result.at("status")},
                            {"wave", result.at("waves")}, {"tick", result.at("tick")}});
        const auto quality = [](const Json& row) {
            return std::tuple(row.at("waves").get<int>(), row.at("killed").get<int>(), row.at("tick").get<int>());
        };
        if (best.is_null() || won || quality(result) > quality(best)) {
            best = std::move(result);
            best["candidate"] = i;
        }
        if (won) break;
    }
    best["attempts"] = std::move(attempts);
    best["profileKind"] = profile ? "owned-deck" : "starter-deck";
    return best;
}

Json auditLevel(const Catalog& catalog, const LevelDefinition& level, double seconds, std::uint32_t seed,
                std::string_view strategy, const Progress* profile) {
    const auto arcade = standaloneArcadeRoute(level.id);
    if (!arcade && !isBloomCircuitLevel(level.id)) {
        if (strategy == "siege") return searchLevel(catalog, level, seconds, profile, SearchStyle::siege);
        if (strategy == "field") return searchLevel(catalog, level, seconds, profile, SearchStyle::field);
        if (strategy == "reinforce") return searchLevel(catalog, level, seconds, profile, SearchStyle::reinforce);
        if (strategy == "search") return searchLevel(catalog, level, seconds, profile, SearchStyle::basic);
        return laneAudit(catalog, level, seconds, seed, strategy);
    }

    std::string status;
    const auto outcome = autoPlayLevel(catalog, level.id, seconds, seed, &status);
    Json result{{"level", level.id}, {"route", arcade ? arcadeModeName(arcade->mode) : "bloom_circuit"},
                {"status", status}, {"tick", outcome.tick}};
    if (outcome.mode) {
        result["remaining"] = outcome.mode->remaining;
        result["frostedCells"] = outcome.mode->frostedCells;
    }
    if (arcade) {
        const auto board = ArcadeRound(arcade->mode, standaloneLevelSeed(seed, level.id),
                                      level.index, arcade->modifiers).snapshot();
        const auto& mods = arcade->modifiers;
        result["rows"] = board.rows;
        result["cols"] = board.columns;
        result["target"] = board.target;
        result["modifiers"] = {{"rail", mods.rail}, {"conveyor", mods.conveyor}, {"tide", mods.tide},
                               {"protect", mods.protect}, {"deathExplosion", mods.deathExplosion}};
    } else {
        result["rows"] = BloomCircuit::side;
        result["cols"] = BloomCircuit::side;
        result["frostGoal"] = bloomFrostGoal(level.id);
    }
    return result;
}

int run(const fs::path& content, const fs::path& report, const std::string& time,
        const std::string& rules, const std::set<std::string>& selected, const fs::path& profilePath) {
    std::size_t used = 0;
    const double seconds = std::stod(time, &used);
    if (used != time.size() || !std::isfinite(seconds) || seconds <= 0 || seconds > 3600)
        throw std::runtime_error("seconds must be in (0, 3600]");
    if (rules != "campaign" && rules != "json" && rules != "courier" && rules != "adaptive" && rules != "defend" &&
        rules != "search" && rules != "reinforce" && rules != "field" && rules != "siege")
        throw std::runtime_error("unknown rules mode");
    std::optional<Progress> profile;
    if (!profilePath.empty()) {
        if ((rules != "search" && rules != "reinforce" && rules != "field" && rules != "siege") || !fs::is_regular_file(profilePath))
            throw std::runtime_error("invalid search profile");
        profile = loadProgress(profilePath);
    }
    constexpr std::uint32_t seed = 71;
    const auto catalog = rules == "json" ? loadCatalog(content) : loadCampaignCatalog(content);
    for (const auto& id : selected) {
        if (!catalog.levels.contains(id)) throw std::runtime_error("unknown campaign level: " + id);
    }
    Json rows = Json::array();
    std::map<std::string, std::size_t> totals;
    for (const auto& [id, level] : catalog.levels) {
        if (!selected.empty() && !selected.contains(id)) continue;
        Json row;
        try {
            row = auditLevel(catalog, level, seconds, seed, rules, profile ? &*profile : nullptr);
        } catch (const std::exception& error) {
            row = {{"level", id}, {"status", "error"}, {"error", error.what()}};
        }
        ++totals[row.at("status").get<std::string>()];
        row["world"] = level.world;
        row["index"] = level.index;
        rows.push_back(std::move(row));
    }
    const auto levels = rows.size();
    std::ofstream out(report, std::ios::binary);
    out << Json{{"format", "pvz2-shuttle/campaign-probe@1"}, {"seed", seed}, {"seconds", seconds},
                {"rules", catalog.rules ? "pack" : "json"},
                {"strategy", rules == "json" || rules == "campaign" ? "default" : rules}, {"statusCounts", totals},
                {"levels", std::move(rows)}}.dump(1) << '\n';
    if (!out) throw std::runtime_error("cannot write campaign audit report");
    std::cout << levels << " levels audited, " << Json(totals).dump() << '\n';
    return totals.contains("error") ? 1 : 0;
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    try {
        if (argc < 3)
            throw std::runtime_error("usage: campaign_audit <content> <report.json> [seconds] "
                                     "[campaign|json|courier|adaptive|defend|search|reinforce|field] [--profile file] [level ...]");
        std::set<std::string> selected;
        fs::path profile;
        for (int i = 5; i < argc; ++i) {
            const auto argument = pvz::pathUtf8(argv[i]);
            if (argument == "--profile") {
                if (++i >= argc || !profile.empty()) throw std::runtime_error("--profile needs one file");
                profile = argv[i];
            } else {
                selected.insert(argument);
            }
        }
        return run(argv[1], argv[2], argc >= 4 ? pvz::pathUtf8(argv[3]) : "240",
                   argc >= 5 ? pvz::pathUtf8(argv[4]) : "campaign", selected, profile);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
