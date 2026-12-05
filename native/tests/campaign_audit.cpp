#include "battle_setup.hpp"
#include "bloom_circuit.hpp"
#include "engine/replay.hpp"
#include "game_loop.hpp"
#include "standalone_arcade.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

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

Json laneAudit(const Catalog& catalog, const LevelDefinition& level, double seconds, std::uint32_t seed,
               bool driveObjectives) {
    // A fresh profile and the normal battle options, with the stage's default seed selection.
    Progress progress;
    World world(catalog, level, seed, playerBattleOptions(progress, true));
    const auto openingSun = world.sun();
    const auto openingGridItems = world.gridItemsSpawned();
    const auto openingPlants = world.plants().size();
    const bool lastStand = world.waitingForLastStand();
    auto loadoutLevel = level;
    if (world.seedSlotsOverride() > 0) loadoutLevel.seedBank = world.seedSlotsOverride();
    const auto loadout = battleLoadout(catalog, loadoutLevel, level.deck, {});
    if (lastStand) {
        for (int row = 0; row < world.rows(); ++row) driveLane(world, loadout, row, driveObjectives);
        if (!world.startLastStand()) throw std::runtime_error("could not enter combat after deployment");
    }
    const auto limit = static_cast<std::uint64_t>(seconds / World::stepSeconds + 0.5);
    for (int turn = 0; !world.finished() && world.tick() < limit; world.step()) {
        if (world.tick() % 30 == 0) driveLane(world, loadout, turn++, driveObjectives);
    }
    auto result = engine::summarize(world);
    result["route"] = world.vasebreaker() ? "vasebreaker" : world.conveyorLevel() ? "conveyor" : "lane";
    result["openingSun"] = openingSun;
    result["openingGridItems"] = openingGridItems;
    result["openingPlants"] = openingPlants;
    result["chosenCards"] = loadout.selected;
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
    std::size_t gridProjectileHits = 0;
    int gridItemsClearedByWave = 0;
    for (const auto& event : world.events()) {
        const auto& kind = event.at("type").get_ref<const std::string&>();
        ++events[kind];
        if (kind == "wave_spawn" && result["firstWaveSpawnTick"].is_null())
            result["firstWaveSpawnTick"] = event.at("tick");
        if (kind == "plant_blast") ++plantBlasts[event.at("details").value("type", std::string{})];
        if (kind == "shot_hit" && event.at("details").contains("gridItem")) ++gridProjectileHits;
        if (kind == "grid_item_wave_clear") gridItemsClearedByWave += event.at("details").at("removed").get<int>();
    }
    result["events"] = std::move(events);
    result["plantBlasts"] = std::move(plantBlasts);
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

Json auditLevel(const Catalog& catalog, const LevelDefinition& level, double seconds, std::uint32_t seed,
                bool driveObjectives) {
    const auto arcade = standaloneArcadeRoute(level.id);
    if (!arcade && !isBloomCircuitLevel(level.id)) return laneAudit(catalog, level, seconds, seed, driveObjectives);

    std::string status;
    const auto outcome = autoPlayLevel(catalog, level.id, seconds, seed, &status);
    Json result{{"level", level.id}, {"route", arcade ? arcadeModeName(arcade->mode) : "bloom_circuit"},
                {"status", status}, {"tick", outcome.tick}};
    if (arcade) {
        const auto board = ArcadeRound(arcade->mode, seed, level.index, arcade->modifiers).snapshot();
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
        const std::string& rules, const std::set<std::string>& selected) {
    std::size_t used = 0;
    const double seconds = std::stod(time, &used);
    if (used != time.size() || !std::isfinite(seconds) || seconds <= 0 || seconds > 3600)
        throw std::runtime_error("seconds must be in (0, 3600]");
    if (rules != "campaign" && rules != "json" && rules != "courier") throw std::runtime_error("unknown rules mode");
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
            row = auditLevel(catalog, level, seconds, seed, rules == "courier");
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
                {"strategy", rules == "courier" ? "courier" : "default"}, {"statusCounts", totals},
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
            throw std::runtime_error("usage: campaign_audit <content> <report.json> [seconds] [campaign|json|courier] [level ...]");
        std::set<std::string> selected;
        for (int i = 5; i < argc; ++i) selected.insert(pvz::pathUtf8(argv[i]));
        return run(argv[1], argv[2], argc >= 4 ? pvz::pathUtf8(argv[3]) : "240",
                   argc >= 5 ? pvz::pathUtf8(argv[4]) : "campaign", selected);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
