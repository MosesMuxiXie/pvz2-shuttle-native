#include "catalog.hpp"
#include "support/thread_group.hpp"
#include "save.hpp"

#include <condition_variable>
#include <chrono>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <atomic>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

json read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return json::parse(input);
}

void write(const fs::path& path, const json& data) {
    std::ofstream output(path, std::ios::binary);
    output << data.dump(2) << '\n';
}

std::vector<std::string> completed(const json& data) {
    const auto entry = data.find("completed");
    if (entry == data.end() || !entry->is_array()) {
        return {};
    }
    std::vector<std::string> levels;
    for (const auto& level : *entry) {
        levels.push_back(level.get<std::string>());
    }
    return levels;
}

bool contains(const std::vector<std::string>& values, const std::string& value) {
    for (const auto& candidate : values) {
        if (candidate == value) {
            return true;
        }
    }
    return false;
}

}

int main(int argc, char** argv) {
    try {
        require(argc == 3, "usage: progress_test <content> <fixtures>");
        const auto catalog = shuttle::loadCatalog(argv[1]);
        const auto fixtures = fs::path(argv[2]);
        std::error_code cleanup;
        fs::remove_all(fixtures, cleanup);  // A previous run may have left fixtures it owned.
        fs::create_directories(fixtures);

        const auto& frontyard = catalog.levels.at("frontyard_1");
        const auto& cowboy = catalog.levels.at("cowboy_6");
        const auto& boss = catalog.levels.at("beach_19");
        require(frontyard.world == "frontyard" && frontyard.index == 1, "frontyard_1 lost its identity");
        require(cowboy.world == "cowboy" && cowboy.index == 6, "cowboy_6 lost its identity");
        require(boss.world == "beach" && boss.index == 19, "beach_19 lost its identity");

        // The wins a player earns in distinct worlds must land on distinct keys,
        // otherwise every completion would collapse onto the first level again.
        const auto progress = fixtures / "progress.json";
        shuttle::recordBattleWin(progress, frontyard.world, frontyard.index);
        shuttle::recordBattleWin(progress, cowboy.world, cowboy.index);
        shuttle::recordBattleWin(progress, boss.world, boss.index);
        auto data = read(progress);
        auto levels = completed(data);
        require(levels.size() == 3, "Three wins did not produce three completed entries");
        require(contains(levels, "frontyard:0"), "Frontyard win was not keyed at zero");
        require(contains(levels, "cowboy:5"), "Cowboy win did not use its own zero-based index");
        require(contains(levels, "beach:18"), "Boss win did not use its own zero-based index");

        // Replaying a level must not duplicate its entry, and the first-level
        // wrapper has to keep writing the same key the old client produced.
        shuttle::recordBattleWin(progress, boss.world, boss.index);
        shuttle::recordFirstBattleWin(progress);
        data = read(progress);
        levels = completed(data);
        require(levels.size() == 3, "Wins were not idempotent");
        require(contains(levels, "frontyard:0"), "First-level wrapper changed its key");

        // Importing a shipped save keeps fields this client does not model, and
        // recording a win afterwards must not drop them either.
        const auto shipped = fixtures / "shipped.json";
        const auto imported = fixtures / "imported.json";
        const json pythonSave = {
            {"version", 3},
            {"completed", json::array({"egypt:1", "pirate:3"})},
            {"coins", 1200},
            {"gems", 7},
            {"profile", {{"alias", "sunny"}, {"unknown", json::array({1, 2, 3})}}},
        };
        write(shipped, pythonSave);
        shuttle::importPythonSave(shipped, imported);
        shuttle::recordBattleWin(imported, cowboy.world, cowboy.index);
        const auto importedData = read(imported);
        require(importedData.at("coins") == 1200 && importedData.at("gems") == 7,
                "Recording a win dropped shipped currency");
        require(importedData.at("profile").at("alias") == "sunny", "Recording a win dropped the profile");
        require(importedData.at("profile").at("unknown") == json::array({1, 2, 3}),
                "Recording a win dropped unmodelled fields");
        const auto merged = completed(importedData);
        require(contains(merged, "egypt:1") && contains(merged, "pirate:3"),
                "Recording a win dropped imported completions");
        require(contains(merged, "cowboy:5"), "Recording a win did not append the new level");
        require(read(shipped) == pythonSave, "Recording a win modified the shipped save");

        // A destination the client cannot publish to must fail loudly and leave
        // nothing behind, so the UI can offer a retry instead of a silent no-op.
        const auto blocked = fixtures / "blocked";
        fs::create_directories(blocked);
        bool rejected = false;
        try {
            shuttle::recordBattleWin(blocked, "frontyard", 1);
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected, "Publishing onto a directory must fail");
        require(fs::is_directory(blocked), "A failed publish must not consume the destination");

        rejected = false;
        try {
            shuttle::recordBattleWin(fixtures / "empty.json", "", 1);
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected, "A win without a world must be rejected");

        rejected = false;
        try {
            shuttle::recordBattleWin(fixtures / "zero.json", "frontyard", 0);
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected && !fs::exists(fixtures / "zero.json"), "A zero level index must be rejected");

        // Two levels can finish at the same instant; both wins have to survive.
        // The gate times out instead of blocking forever, so a worker that never
        // starts cannot strand its partner on a barrier.
        const auto shared = fixtures / "concurrent.json";
        for (int attempt = 0; attempt < 16; ++attempt) {
            fs::remove(shared);
            std::string failure;
            std::mutex failureGuard;
            // The shared protocol cancels and joins on a failed start, so a worker
            // that never gets created cannot strand the one that did.
            std::vector<shuttle::test::ConcurrentTask> tasks = {
                [&](const std::atomic<bool>& cancelled) {
                    if (cancelled.load()) return;
                    try {
                        shuttle::recordBattleWin(shared, "frontyard", 1);
                    } catch (const std::exception& error) {
                        const std::lock_guard lock(failureGuard);
                        failure = error.what();
                    }
                },
                [&](const std::atomic<bool>& cancelled) {
                    if (cancelled.load()) return;
                    try {
                        shuttle::recordBattleWin(shared, "cowboy", 6);
                    } catch (const std::exception& error) {
                        const std::lock_guard lock(failureGuard);
                        failure = error.what();
                    }
                },
            };
            // Both writers wait on one start line owned by the protocol, so they
            // really enter together instead of merely being created together.
            shuttle::test::StartGate startGate(tasks.size());
            const auto result = shuttle::test::runConcurrent(tasks, shuttle::test::defaultThreadFactory, &startGate);
            require(result.ok, "Concurrent start failed: " + result.diagnostic);
            require(failure.empty(), "Concurrent win write failed: " + failure);
            const auto mergedLevels = completed(read(shared));
            require(contains(mergedLevels, "frontyard:0") && contains(mergedLevels, "cowboy:5"),
                    "Concurrent wins dropped one of the levels");
        }

        std::cout << "levels=3 concurrency=16\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
