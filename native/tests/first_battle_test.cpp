#include "battle.hpp"
#include "save.hpp"

#include <algorithm>
#include <barrier>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;
using shuttle::Battle;
using nlohmann::json;

void require(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

void selectAll(Battle& battle, json& actions) {
    for (int card = 0; card < static_cast<int>(battle.cards().size()); ++card) {
        require(battle.toggleCard(card), "Card selection failed");
        actions.push_back({{"tick", 0}, {"action", "select"}, {"card", card}});
    }
    require(battle.start(), "Could not begin the battle");
    actions.push_back({{"tick", 0}, {"action", "start"}});
}

void writeReplay(const fs::path& root, const char* name, const Battle& battle,
                 const json& actions, const std::vector<json>& events) {
    fs::create_directories(root);
    const auto file = root / name;
    auto scriptPath = file;
    scriptPath += ".json";
    std::ofstream script(scriptPath, std::ios::binary);
    script.exceptions(std::ios::failbit | std::ios::badbit);
    script << json{{"seed", 1}, {"ticks", battle.tick()}, {"actions", actions}}.dump(2) << '\n';
    script.close();
    auto tracePath = file;
    tracePath += ".jsonl";
    std::ofstream trace(tracePath, std::ios::binary);
    trace.exceptions(std::ios::failbit | std::ios::badbit);
    trace << json{{"event", "replay_header"}, {"schema", 1}, {"seed", 1}, {"level", "frontyard_1"},
                   {"tick_rate", Battle::ticksPerSecond}}.dump() << '\n';
    for (const auto& event : events) {
        trace << event.dump() << '\n';
    }
    trace.close();
}

// The canonical defence, shared by the settlement and victory fixtures: two columns of sunflowers
// for the first twenty-four seconds, then peashooters ordered by the danger of each lane while
// potato mines buy time in front of the walking zombies. Every accepted action is recorded, so the
// trace can be replayed byte for byte by recorded_battle_replay.
void drive(Battle& battle, json& actions) {
    const auto planted = [&](int card, int row, int col) {
        const bool accepted = battle.plant(card, row, col);
        if (accepted) {
            actions.push_back({{"tick", battle.tick()}, {"action", "plant"},
                               {"card", card}, {"row", row}, {"col", col}});
        }
        return accepted;
    };
    for (int i = 0; i < 36000 && battle.phase() == Battle::Phase::playing; ++i) {
        if (i % Battle::ticksPerSecond == 0) {
            while (!battle.suns().empty()) {
                const auto sun = battle.suns().front();
                require(battle.collectSun(sun.row, sun.col), "Sun could not be collected");
                actions.push_back({{"tick", battle.tick()}, {"action", "collect_sun"},
                                   {"row", sun.row}, {"col", sun.col}});
            }
            while (!battle.plantfoodDrops().empty()) {
                const auto drop = battle.plantfoodDrops().front();
                require(battle.collectPlantfood(drop.row, drop.col),
                        "Could not collect the additional plant food");
                actions.push_back({{"tick", battle.tick()}, {"action", "collect_plantfood"},
                                   {"row", drop.row}, {"col", drop.col}});
            }
            if (battle.plantfood() > 0) {
                const auto target = std::ranges::find_if(battle.plants(), [&](const auto& plant) {
                    return battle.cards()[plant.card].kind == Battle::PlantKind::producer;
                });
                if (target != battle.plants().end() && battle.usePlantfood(target->row, target->col)) {
                    actions.push_back({{"tick", battle.tick()}, {"action", "apply_plantfood"},
                                       {"row", target->row}, {"col", target->col}});
                }
            }
            if (i < 24 * Battle::ticksPerSecond) {
                for (const int col : {0, 1}) {
                    for (int row = 0; row < Battle::rows; ++row) {
                        planted(0, row, col);
                    }
                }
            } else {
                std::array<double, Battle::rows> priority{};
                for (const auto& plant : battle.plants()) {
                    if (plant.card == 1) {
                        priority[plant.row] -= 5.0;
                    }
                }
                for (const auto& zombie : battle.zombies()) {
                    priority[zombie.row] += zombie.hp / 190.0 * (10 - std::min(zombie.x, 9.0)) / 3.0;
                    if (zombie.x > 3.5 && zombie.x < 8.5) {
                        planted(3, zombie.row, static_cast<int>(zombie.x - 3.3));
                    }
                }
                std::array<int, Battle::rows> order{3, 4, 0, 1, 2};
                std::ranges::stable_sort(order, [&](int a, int b) { return priority[a] > priority[b]; });
                for (const int row : order) {
                    for (const int col : {1, 2, 3, 4, 5, 0}) {
                        planted(1, row, col);
                    }
                }
            }
        }
        battle.step();
    }
}

void checkBattle(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level, const fs::path& output) {
    json lostActions = json::array();
    std::vector<json> lostEvents;
    Battle lost(catalog, level, 1, [&](const json& event) { lostEvents.push_back(event); });
    require(!lost.start(), "Started without a selected seed");
    require(!lost.plant(0, 0, 0), "Planted in the chooser");
    selectAll(lost, lostActions);
    for (int tick = 0; tick < 2 * Battle::ticksPerSecond - 1; ++tick) {
        lost.step();
    }
    require(lost.suns().empty(), "Initial sun appeared early");
    lost.step();
    require(lost.suns().size() == 1, "Initial sun did not appear after two seconds");
    while (lost.tick() < 12 * Battle::ticksPerSecond - 1) {
        lost.step();
    }
    require(lost.wavesStarted() == 0, "First wave started early");
    lost.step();
    require(lost.wavesStarted() == 1 && lost.zombies().size() == 2, "First wave mismatch");
    for (int i = 0; i < 36000 && lost.phase() == Battle::Phase::playing; ++i) {
        lost.step();
    }
    require(lost.phase() == Battle::Phase::lost, "An undefended lawn should lose");
    require(lostEvents.back().at("event") == "battle_finished", "Events followed the losing settlement");
    writeReplay(output, "lost", lost, lostActions, lostEvents);

    json battleActions = json::array();
    std::vector<json> battleEvents;
    Battle battle(catalog, level, 1, [&](const json& event) { battleEvents.push_back(event); });
    selectAll(battle, battleActions);
    require(battle.sun() == 50, "Starting sun mismatch");
    require(battle.plant(0, 0, 0) && battle.sun() == 0, "Starting sun or cost mismatch");
    battleActions.push_back({{"tick", battle.tick()}, {"action", "plant"}, {"card", 0}, {"row", 0}, {"col", 0}});
    require(!battle.plant(0, 1, 0), "Cooldown did not prevent planting");
    require(!battle.plant(1, 0, 0), "Planted on an occupied square");
    drive(battle, battleActions);
    require(battle.phase() != Battle::Phase::playing, "The scripted first battle never settled");
    require(battle.wavesStarted() == level.waves.size(), "The battle settled before the final wave");
    require(battle.plantfood() == 0 && std::ranges::count_if(battleEvents, [](const json& event) {
                return event.at("event") == "plantfood_used";
            }) == 1, "The fifth-wave food was not picked up and applied exactly once");
    require(std::ranges::count_if(battleEvents, [](const json& event) {
                return event.at("event") == "sun_dropped" && event.at("source") == "plantfood";
            }) == 3, "Full-battle replay did not include the sunflower burst");
    writeReplay(output, "battle", battle, battleActions, battleEvents);

    // The shipped level starts with fifty sun, which this script cannot turn into a winning
    // economy. A copy with a richer starting bank covers the victory settlement; it is not
    // recorded as a replay fixture because replayFirst only loads the shipped level.
    auto reinforced = level;
    reinforced.sun = 250;
    json winActions = json::array();
    Battle win(catalog, reinforced, 1);
    selectAll(win, winActions);
    require(win.plant(0, 0, 0), "The reinforced fixture could not plant");
    winActions.push_back({{"tick", win.tick()}, {"action", "plant"}, {"card", 0}, {"row", 0}, {"col", 0}});
    drive(win, winActions);
    require(win.phase() == Battle::Phase::won, "The reinforced fixture did not win");
}

json read(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return json::parse(stream);
}

std::vector<std::string> stagedDirectories(const fs::path& dir) {
    std::vector<std::string> names;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(dir, error)) {
        const auto name = entry.path().filename().string();
        if (name.rfind(".shuttle-save-", 0) == 0) names.push_back(name);
    }
    std::ranges::sort(names);
    return names;
}

void checkSave(const fs::path& root) {
    const auto dir = root / u8"\u5b58\u6863";
    std::error_code cleanup;
    fs::remove_all(dir, cleanup);  // A previous run may have left fixtures it owned.
    fs::create_directories(dir);
    const auto input = dir / "python.json";
    const auto output = dir / "native.json";
    const auto invalid = dir / "invalid.json";
    const auto unused = dir / "unused.json";
    fs::remove(output);
    fs::remove(unused);
    const json expected = {{"version", 2}, {"completed", {"egypt:0"}}, {"coins", 999},
                           {"garden", {{"slots", json::array()}}}, {"extra", "preserved"}};
    std::ofstream(input) << expected.dump();
    std::ofstream(invalid) << R"({"version":99})";
    shuttle::importPythonSave(input, output);
    require(read(input) == expected && read(output) == expected, "Import changed legacy fields");
    shuttle::recordFirstBattleWin(output);
    shuttle::recordFirstBattleWin(output);
    auto won = expected;
    won["completed"].push_back("frontyard:0");
    require(read(output) == won && read(input) == expected, "Win was not idempotent");
    bool rejected = false;
    try { shuttle::importPythonSave(input, output); } catch (const std::exception&) { rejected = true; }
    require(rejected && read(output) == won, "Import must reject an existing save");

    // A refused import must leave both files exactly as they were, so running it twice is
    // safe and the source stays the authority.
    const auto destinationBefore = read(output);
    const auto sourceBefore = read(input);
    rejected = false;
    try { shuttle::importPythonSave(input, output); } catch (const std::exception&) { rejected = true; }
    require(rejected, "A second import over an existing save must be refused");
    require(read(output) == destinationBefore && read(input) == sourceBefore,
            "A refused import changed one of the two files");
    rejected = false;
    try { shuttle::importPythonSave(invalid, unused); } catch (const std::exception&) { rejected = true; }
    require(rejected && !fs::exists(unused), "Import must reject an unsupported save");

    // Version contract: an imported save keeps the version it arrived with; only a save
    // this client creates starts at 3. A v2 file is not silently rewritten, because the
    // Python client may still own it.
    require(read(output).at("version") == 2, "An imported v2 save must stay version 2");
    const auto v3input = dir / "python-v3.json";
    const auto v3output = dir / "native-v3.json";
    fs::remove(v3output);
    std::ofstream(v3input) << json{{"version", 3}, {"completed", json::array()}, {"coins", 42}}.dump();
    shuttle::importPythonSave(v3input, v3output);
    require(read(v3output).at("version") == 3, "A v3 save must stay version 3");
    require(read(v3output).at("coins") == 42, "A v3 import dropped a field it did not own");
    shuttle::recordFirstBattleWin(unused);
    require(read(unused).at("completed") == json::array({"frontyard:0"}), "Fresh win was not saved");

    const auto concurrent = dir / "concurrent.json";
    // One row per round: the staged directory, the target and the raw system error of
    // each publishing path. A failed round writes the trace next to the save before it
    // fails, so a Win32 code can be tied to the interleaving that produced it instead
    // of only to the final exception message.
    json rounds = json::array();
    for (int attempt = 0; attempt < 32; ++attempt) {
        fs::remove(concurrent);
        const bool existedBefore = fs::exists(concurrent);
        const auto stagedBefore = stagedDirectories(dir);
        std::barrier start(2);
        bool imported = false;
        std::string importerError;
        std::string winnerError;
        std::jthread importer([&] {
            start.arrive_and_wait();
            try {
                shuttle::importPythonSave(input, concurrent);
                imported = true;
            } catch (const std::exception& error) {
                // A win that publishes first takes ownership of the empty slot.
                importerError = error.what();
            }
        });
        start.arrive_and_wait();
        try {
            shuttle::recordFirstBattleWin(concurrent);
        } catch (const std::exception& error) {
            winnerError = error.what();
        }
        importer.join();
        rounds.push_back({{"round", attempt + 1},
                          {"target_existed_before", existedBefore},
                          {"staged_before", stagedBefore},
                          {"imported", imported},
                          {"importer_error", importerError},
                          {"winner_error", winnerError},
                          {"target_exists_after", fs::exists(concurrent)},
                          {"staged_after", stagedDirectories(dir)}});
        const auto trace = [&rounds, &dir] {
            std::ofstream out(dir / "concurrent-trace.json", std::ios::binary);
            out << rounds.dump(2) << '\n';
        };
        const auto round = std::to_string(attempt + 1);
        if (!winnerError.empty()) {
            trace();
            throw std::runtime_error("round " + round + " could not publish the win: " + winnerError);
        }
        if (!importerError.empty() &&
            importerError.find("destination save already exists") == std::string::npos) {
            trace();
            throw std::runtime_error("round " + round + " failed to import: " + importerError);
        }
        json result;
        try {
            result = read(concurrent);
        } catch (const std::exception& error) {
            trace();
            throw std::runtime_error("round " + round + " left an unreadable save: " + error.what());
        }
        try {
            require(std::ranges::find(result.at("completed"), "frontyard:0") !=
                        result.at("completed").end(),
                    "Concurrent save lost the win");
            require(!imported || result == won, "A successful concurrent import lost its fields");
        } catch (...) {
            trace();
            throw;
        }
    }
    // Keep the successful rounds as evidence too: which path published, and what the
    // staging area looked like, for every interleaving the scheduler produced.
    {
        std::ofstream out(dir / "concurrent-trace.json", std::ios::binary);
        out << rounds.dump(2) << '\n';
    }

    // Fixed order: the import publishes first, then the win runs immediately against the
    // file it just created. Each round gets its own destination, so a failure names one
    // target and one raw error; nothing is deleted on the way out.
    const auto ordered = dir / "ordered";
    fs::remove_all(ordered, cleanup);
    fs::create_directories(ordered);
    for (int attempt = 0; attempt < 200; ++attempt) {
        const auto target = ordered / ("save-" + std::to_string(attempt + 1) + ".json");
        try {
            shuttle::importPythonSave(input, target);
            shuttle::recordFirstBattleWin(target);
            const auto result = read(target);
            require(std::ranges::find(result.at("completed"), "frontyard:0") !=
                        result.at("completed").end(),
                    "fixed-order save lost the win");
            require(result == won, "fixed-order save lost the imported fields");
        } catch (const std::exception& error) {
            throw std::runtime_error("fixed-order round " + std::to_string(attempt + 1) + " failed: " +
                                     error.what());
        }
    }

    // The in-place fallback normally starts only after a rename window. Force it on the
    // first publish so its backup, field merge and cleanup stay covered on hosts where
    // renames never block.
    const auto forced = dir / "forced-inplace.json";
    fs::remove(forced);
    const auto setForce = [](const std::string& value) {
#ifdef _WIN32
        _putenv_s("PVZ_SAVE_FORCE_INPLACE", value.c_str());
#else
        if (value.empty()) {
            unsetenv("PVZ_SAVE_FORCE_INPLACE");
        } else {
            setenv("PVZ_SAVE_FORCE_INPLACE", value.c_str(), 1);
        }
#endif
    };
    const char* previous = std::getenv("PVZ_SAVE_FORCE_INPLACE");
    const std::string kept = previous == nullptr ? std::string() : std::string(previous);
    setForce("1");
    try {
        shuttle::importPythonSave(input, forced);
        shuttle::recordFirstBattleWin(forced);
        require(read(forced) == won, "Forced in-place publish lost imported fields");
        require(!fs::exists(dir / "forced-inplace.json.bak"),
                "Forced in-place left its backup behind");
    } catch (...) {
        setForce(kept);
        throw;
    }
    setForce(kept);
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "Expected content and test output directories");
        const fs::path content(argv[1]);
        const auto catalog = shuttle::loadCatalog(content);
        // The catalog already carries the curated first battle (W9-05 keeps every entry
    // point on one reviewed definition), so the recorder and the replay cannot drift.
    const auto level = catalog.firstBattleLevel();
        require(level.waves.size() == 6, "Expected six defined source waves");
        checkBattle(catalog, level, fs::path(argv[2]) / "replays");
        checkSave(argv[2]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
