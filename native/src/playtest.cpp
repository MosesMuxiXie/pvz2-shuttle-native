#include "playtest.hpp"

#include "battle_setup.hpp"
#include "bloom_circuit.hpp"
#include "offline_trials.hpp"
#include "standalone_arcade.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>

namespace pvz {
namespace {

int number(const Json& request, const char* key, int upper = std::numeric_limits<int>::max(), int lower = 0) {
    const auto& value = request.at(key);
    if (!value.is_number_integer()) throw std::runtime_error(std::string(key) + " must be an integer");
    const auto n = value.get<std::int64_t>();
    if (n < lower || n > upper) throw std::runtime_error(std::string(key) + " out of range");
    return static_cast<int>(n);
}

std::string accepted(bool result) { return result ? "" : "action refused"; }

template <typename Observe, typename Act>
void serve(std::istream& input, std::ostream& output, Observe observe, Act act) {
    output << Json{{"protocol", 1}, {"state", observe()}}.dump() << std::endl;
    for (std::string line; std::getline(input, line);) {
        std::string error;
        try {
            const auto request = Json::parse(line);
            const auto op = request.at("op").get<std::string>();
            if (op == "quit") return;
            if (op != "observe") error = act(op, request);
        } catch (const Json::exception&) {
            error = "invalid command fields";
        } catch (const std::runtime_error& failure) {
            error = failure.what();
        }
        Json reply{{"ok", error.empty()}, {"state", observe()}};
        if (!error.empty()) reply["error"] = error;
        output << reply.dump() << std::endl;
    }
}

Json observeLawn(const engine::World& world) {
    const auto view = world.snapshot();
    Json state{{"mode", "lawn"}, {"level", view.level}, {"status", view.status}, {"tick", view.tick},
               {"wave", view.wave}, {"waves", view.waves}, {"rows", view.rows}, {"columns", view.cols},
               {"sun", view.sun}, {"sunSpent", world.sunSpent()}, {"plantFood", world.plantFoodCharges()},
               {"lastStand", world.waitingForLastStand()}, {"requiredProtected", world.requiredProtectedPlants()},
               {"aliveProtected", world.aliveProtectedPlants()}, {"conveyor", world.conveyorCards()}};
    for (const char* name : {"plants", "zombies", "suns", "mowers", "obstacles", "vases",
                             "vaseCards", "carts", "plantFoodPickups", "seedBank"})
        state[name] = Json::array();
    for (const auto& plant : world.plants()) {
        if (plant.alive)
            state["plants"].push_back({{"id", plant.id}, {"type", plant.type}, {"row", plant.row},
                                       {"col", plant.col}, {"hp", plant.hp}, {"protected", plant.protectedPlant}});
    }
    for (const auto& zombie : view.zombies) {
        if (zombie.visible && zombie.deathTick == 0)
            state["zombies"].push_back({{"id", zombie.id}, {"type", zombie.type}, {"row", zombie.row},
                                        {"x", zombie.x}, {"hp", zombie.hp}, {"armor", zombie.armor},
                                        {"frozen", zombie.frozen}, {"eating", zombie.eating},
                                        {"smash", zombie.windingUpSmash}});
    }
    for (const auto& sun : view.suns)
        state["suns"].push_back({{"id", sun.id}, {"row", sun.row}, {"x", sun.x}, {"value", sun.value}});
    for (const auto& mower : view.mowers)
        state["mowers"].push_back({{"row", mower.row}, {"x", mower.x}, {"state", mower.state}});
    for (const auto& item : world.gridItems())
        if (item.alive)
            state["obstacles"].push_back({{"type", item.type}, {"row", item.row}, {"col", item.col}});
    for (const auto& vase : view.vases)
        state["vases"].push_back({{"row", vase.row}, {"col", vase.col}});
    for (const auto& card : world.vaseCards())
        state["vaseCards"].push_back({{"type", card.plant}, {"row", card.row}, {"col", card.col}});
    for (const auto& cart : view.carts)
        state["carts"].push_back({{"row", cart.row}, {"col", cart.col}, {"derailed", cart.derailed}});
    for (const auto& food : world.plantFoodPickups())
        state["plantFoodPickups"].push_back({{"id", food.id}, {"row", food.row}, {"x", food.x}});
    if (!world.conveyorLevel() && (!world.vasebreaker() || world.vaseBossWithSeedBank())) {
        for (const auto& card : world.level().deck) {
            const auto until = world.cooldown(card);
            state["seedBank"].push_back({{"type", card}, {"cost", world.plantSunCost(card)},
                                         {"cooldownTicks", until > view.tick ? until - view.tick : 0}});
        }
    }
    return state;
}

std::string lawnAction(engine::World& world, std::map<std::string, int>& items,
                       const std::string& op, const Json& request) {
    if (world.finished()) return "level finished";
    if (op == "step") {
        if (world.waitingForLastStand()) return "start the defense before stepping";
        for (int i = 0, ticks = number(request, "ticks", 120, 1); i < ticks && !world.finished(); ++i)
            world.step();
        return {};
    }
    if (op == "start_defense") return accepted(world.startLastStand());
    if (op == "collect") return accepted(world.collect(number(request, "id")));
    if (op == "collect_food") return accepted(world.collectPlantFood(number(request, "id")));
    if (op == "feed") return accepted(world.usePlantFood(number(request, "id")));
    if (op == "fuse")
        return accepted(world.tryFuse(number(request, "id"), number(request, "second"), true));
    if (op == "pump") return accepted(world.pumpTideColumn(number(request, "col", world.cols() - 1)));
    if (op == "use_item") {
        const auto item = items.find(request.at("item").get<std::string>());
        const auto id = static_cast<engine::EntityId>(number(request, "id"));
        if (item == items.end() || item->second <= 0) return "out of stock";
        const auto view = world.snapshot();
        if (std::none_of(view.zombies.begin(), view.zombies.end(), [id](const auto& zombie) {
                return zombie.id == id && zombie.visible && zombie.deathTick == 0;
            }) || !world.useBattleItem(item->first, id))
            return "action refused";
        --item->second;
        return {};
    }
    const int row = number(request, "row", world.rows() - 1);
    const int col = number(request, "col", world.cols() - 1);
    if (op == "plant") {
        const auto type = request.at("type").get<std::string>();
        if (!world.conveyorLevel() && std::find(world.level().deck.begin(), world.level().deck.end(), type) ==
                                        world.level().deck.end())
            return "not-in-deck";
        return world.cartAt(row, col) ? world.plantOnCart(type, row, col) : world.plant(type, row, col);
    }
    if (op == "shovel") return accepted(world.shovel(row, col));
    if (op == "activate") return world.activatePlant(row, col);
    if (op == "open_crate") return world.openMarketCrate(row, col);
    if (op == "break_vase") return accepted(world.breakVase(row, col).ok);
    if (op == "plant_vase_card") return world.plantVaseCard(number(request, "index"), row, col);
    return "unknown lawn action";
}

void lawn(const Catalog& catalog, LevelDefinition level, const Progress& progress,
          std::istream& input, std::ostream& output) {
    const auto options = playerBattleOptions(progress, true);
    auto world = std::make_unique<engine::World>(catalog, level, 1, options);
    if (world->seedSlotsOverride() > 0) level.seedBank = world->seedSlotsOverride();
    auto owned = progress.unlockedPlants;
    owned.insert(owned.end(), progress.seeds.begin(), progress.seeds.end());
    auto loadout = battleLoadout(catalog, level, level.deck, owned);
    auto items = progress.battleItems;
    bool started = level.deck.empty() || world->conveyorLevel() ||
                   (world->vasebreaker() && !world->vaseBossWithSeedBank()) || findOfflineTrial(level.id);
    serve(input, output, [&] {
        auto state = observeLawn(*world);
        state["items"] = items;
        state["started"] = started;
        if (!started) {
            state["offered"] = loadout.offered;
            state["selected"] = loadout.selected;
            state["capacity"] = loadout.capacity;
        }
        return state;
    }, [&](const std::string& op, const Json& request) -> std::string {
        if (started) return lawnAction(*world, items, op, request);
        if (op == "toggle_card") {
            const auto before = loadout.selected.size();
            loadout.toggle(request.at("type").get<std::string>());
            return accepted(loadout.selected.size() != before);
        }
        if (op != "start") return "start battle first";
        if (loadout.selected.empty()) return "choose at least one seed";
        level.deck = loadout.selected;
        world = std::make_unique<engine::World>(catalog, level, 1, options);
        started = true;
        return {};
    });
}

void arcade(const LevelDefinition& level, const ArcadeRoute& route, std::istream& input, std::ostream& output) {
    ArcadeRound round(route.mode, standaloneLevelSeed(1, level.id), level.index, route.modifiers);
    bool started = false;
    static constexpr const char* faces[] = {"empty", "threat", "beacon", "hidden", "revealed",
        "secured", "choice", "pin", "armored", "target", "protectedPlant"};
    serve(input, output, [&] {
        const auto view = round.snapshot();
        Json cells = Json::array();
        for (int i = 0; i < view.rows * view.columns; ++i) {
            const auto cell = view.cells[i];
            Json item{{"face", faces[static_cast<int>(cell.face)]}, {"input", view.inputs[i]}};
            if (cell.face != ArcadeFace::hidden) item["glyph"] = cell.glyph;
            cells.push_back(std::move(item));
        }
        return Json{{"level", level.id}, {"mode", arcadeModeName(route.mode)}, {"tick", round.tick()},
            {"status", arcadeStatusName(round.status())}, {"started", started}, {"rows", view.rows},
            {"columns", view.columns}, {"cells", cells}, {"score", view.score}, {"target", view.target},
            {"remaining", view.remaining}, {"busy", view.busy}, {"pulseTicks", view.pulseTicks},
            {"bankColumn", view.bankColumn}, {"wind", view.wind}, {"railRow", view.railRow},
            {"conveyorDirection", view.conveyorDirection}, {"tideColumn", view.tideColumn},
            {"tideDrift", view.tideDrift}, {"protection", view.protection}};
    }, [&](const std::string& op, const Json& request) -> std::string {
        if (op == "start" && !started) { started = true; return {}; }
        if (!started) return "start round first";
        if (round.status() != ArcadeStatus::playing) return "round finished";
        if (op == "choose") return accepted(round.choose(number(request, "slot", 26)));
        if (op != "step") return "unknown arcade action";
        for (int i = 0, ticks = number(request, "ticks", 120, 1);
             i < ticks && round.status() == ArcadeStatus::playing; ++i)
            round.step();
        return {};
    });
}

void bloom(const LevelDefinition& level, std::istream& input, std::ostream& output) {
    BloomCircuit board(standaloneLevelSeed(1, level.id), level.index, bloomFrostGoal(level.id));
    bool started = false;
    serve(input, output, [&] {
        return Json{{"level", level.id}, {"mode", "bloom_circuit"}, {"status", bloomStatusName(board.status())},
            {"started", started}, {"rows", BloomCircuit::side}, {"columns", BloomCircuit::side},
            {"tiles", board.board()}, {"score", board.points()}, {"target", board.target()},
            {"featured", board.featured()}, {"remaining", board.movesLeft()}, {"frostGoal", board.frostGoal()},
            {"frostedCells", board.frostedCells()}, {"canFinish", board.canFinish()}};
    }, [&](const std::string& op, const Json& request) -> std::string {
        if (op == "start" && !started) { started = true; return {}; }
        if (!started) return "start round first";
        if (op == "finish") return accepted(board.finish());
        if (op == "swap") {
            constexpr int last = BloomCircuit::side * BloomCircuit::side - 1;
            return accepted(board.play({number(request, "first", last),
                                        number(request, "second", last)}).has_value());
        }
        return "unknown bloom action";
    });
}

} // namespace

void runPlaytest(const Catalog& catalog, const std::string& levelId, const Progress& progress,
                 std::istream& input, std::ostream& output) {
    const auto level = catalog.levels.find(levelId);
    if (level == catalog.levels.end()) throw std::runtime_error("unknown level: " + levelId);
    if (const auto route = standaloneArcadeRoute(levelId)) {
        arcade(level->second, *route, input, output);
    } else if (isBloomCircuitLevel(levelId)) {
        bloom(level->second, input, output);
    } else {
        lawn(catalog, level->second, progress, input, output);
    }
}

} // namespace pvz
