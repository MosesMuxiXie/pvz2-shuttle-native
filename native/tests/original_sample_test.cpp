// The sample level this build designs itself has to be loadable, startable and
// deterministic, and it must not disturb the imported corpus it sits beside.

#include "battle.hpp"
#include "catalog.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <algorithm>
#include <numeric>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct Frame {
    int tick{};
    int sun{};
    std::string phase;
    std::size_t plants{};
    std::size_t zombies{};
    std::size_t events{};
    std::size_t waves{};
    std::size_t finishes{};
    std::string digest;
};

std::string digestOf(const std::vector<nlohmann::json>& events) {
    std::string joined;
    for (const auto& event : events) {
        joined += event.dump();
        joined.push_back('\n');
    }
    return joined;
}

// Runs the same scripted opening under one host cadence. `stepsPerFrame` models a host
// that calls step() a fixed number of times per frame: 2 for 30 Hz, 1 for 60 Hz, and a
// 0/1 alternation for 120 Hz, which is what a fixed-step engine sees.
Frame play(const shuttle::Catalog& catalog, const shuttle::LevelDefinition& level, int stepsPerFrame,
           int frames, bool alternate, const std::vector<int>& pattern = {}) {
    std::vector<nlohmann::json> events;
    shuttle::Battle battle(catalog, level, 7, [&](const nlohmann::json& event) { events.push_back(event); });
    // A card has to be in hand before the battle opens, which is also the order the
    // replay action list uses.
    require(battle.toggleCard(0), "the first card cannot be selected");
    require(battle.start(), "the battle cannot be started");
    require(battle.plant(0, 2, 0), "the sunflower cannot be planted");
    for (int frame = 0; frame < frames; ++frame) {
        const int steps = !pattern.empty() ? pattern[frame % pattern.size()]
                          : alternate ? (frame % 2)
                                      : stepsPerFrame;
        for (int step = 0; step < steps; ++step) {
            battle.step();
        }
    }
    Frame result;
    result.tick = battle.tick();
    result.sun = battle.sun();
    result.phase = battle.phase() == shuttle::Battle::Phase::won       ? "won"
                   : battle.phase() == shuttle::Battle::Phase::lost    ? "lost"
                   : battle.phase() == shuttle::Battle::Phase::playing ? "playing"
                                                                      : "choosing";
    result.plants = battle.plants().size();
    result.zombies = battle.zombies().size();
    result.events = events.size();
    for (const auto& event : events) {
        const auto name = event.value("event", std::string{});
        if (name == "wave_started") { ++result.waves; }
        if (name == "battle_finished") { ++result.finishes; }
    }
    result.digest = digestOf(events);
    return result;
}

void run(const fs::path& content) {
    const auto catalog = shuttle::loadCatalog(content);

    // The imported corpus keeps its meaning: one entry, one requirement, 1,809 levels.
    require(catalog.levels.size() == 1809,
            "the imported corpus changed size: " + std::to_string(catalog.levels.size()));
    require(!catalog.originalLevels.empty(), "the build ships no original level");

    const auto* level = catalog.findLevel("original_yard_1");
    require(level != nullptr, "the original sample level is not loadable");
    require(level->original, "the sample level is not marked as this build's own");
    require(level->source == "original", "the sample level does not declare its source");
    require(level->deck.size() == 4, "the sample level's deck changed");
    require(level->waves.size() == 3, "the sample level's wave count changed");
    require(level->sun == 400, "the sample level's opening bank changed");
    require(level->extra.value("board_rows", 0) == 5, "the sample level's board height changed");

    const auto decision = shuttle::decideStart(catalog, "original_yard_1");
    require(decision.allowed, "the original sample level is refused at start");
    require(decision.category == "supported", "the original sample level is not supported");
    require(decision.document == -1, "an original level must not claim an archive document");
    require(decision.archivePath == "local:content/original/original_yard_1.json",
            "the start decision does not name the file: " + decision.archivePath);
    require(decision.reasons.empty(), "a supported start decision carries reasons");
    require(decision.approximations.empty(), "an original level has nothing to approximate");

    // Three host cadences, one fixed-step engine: the same script must land on the same
    // tick, the same economy and the same event stream. Ninety seconds crosses the first
    // wave (22 s) and reaches the settlement; the earlier twenty second run stopped short
    // of both.
    const auto fast = play(catalog, *level, 2, 5400, false);    // 30 Hz host, 180 s
    const auto exact = play(catalog, *level, 1, 10800, false);   // 60 Hz host, 180 s
    const auto slow = play(catalog, *level, 1, 21600, true);    // 120 Hz host, 180 s
    // A host that alternates 0/2/1 steps still owes the same 10,800 ticks; the
    // accumulator in the window loop has to absorb that jitter without drift.
    const auto jittered = play(catalog, *level, 0, 10800, false, {0, 2, 1});
    require(fast.tick == exact.tick && exact.tick == slow.tick,
            "the cadences disagree on the tick count: " + std::to_string(fast.tick) + "/" +
                std::to_string(exact.tick) + "/" + std::to_string(slow.tick));
    require(fast.sun == exact.sun && exact.sun == slow.sun,
            "the cadences disagree on sun: " + std::to_string(fast.sun) + "/" +
                std::to_string(exact.sun) + "/" + std::to_string(slow.sun));
    require(fast.phase == exact.phase && exact.phase == slow.phase,
            "the cadences disagree on the phase");
    require(fast.plants == exact.plants && exact.plants == slow.plants,
            "the cadences disagree on the plants");
    require(fast.events == exact.events && exact.events == slow.events,
            "the cadences disagree on the event count");
    require(fast.digest == exact.digest && exact.digest == slow.digest,
            "the cadences disagree on the event stream");
    require(fast.waves >= 1 && fast.waves == exact.waves && exact.waves == slow.waves,
            "the cadences disagree on the waves reached: " + std::to_string(fast.waves) + "/" +
                std::to_string(exact.waves) + "/" + std::to_string(slow.waves));
    require(fast.finishes == 1 && exact.finishes == 1 && slow.finishes == 1,
            "the three minute run does not reach one settlement");
    require(jittered.tick == exact.tick && jittered.sun == exact.sun &&
                jittered.phase == exact.phase && jittered.plants == exact.plants &&
                jittered.events == exact.events && jittered.digest == exact.digest &&
                jittered.waves == exact.waves && jittered.finishes == exact.finishes,
            "an irregular 0/2/1 host cadence drifts from the fixed 60 Hz run");
    require(fast.phase != "playing" && fast.phase != "choosing",
            "the three minute run is still open: " + fast.phase);

    // The same authored file with one field changed has to be refused by the shared
    // start decision, not only when a Battle happens to be constructed.
    auto outside = catalog;
    outside.originalLevels.at("original_yard_1").waves.front().zombies.front().row = shuttle::kEngineBoardRows;
    const auto outsideDecision = shuttle::decideStart(outside, "original_yard_1");
    require(!outsideDecision.allowed && outsideDecision.category == "unplayable",
            "an original spawn outside the board is still allowed: " + outsideDecision.category);
    require(std::find(outsideDecision.reasons.begin(), outsideDecision.reasons.end(), "spawn-row") !=
                outsideDecision.reasons.end(),
            "the refusal does not name the spawn row");
    auto grid = catalog;
    grid.originalLevels.at("original_yard_1").extra["board_rows"] = shuttle::kEngineBoardRows - 1;
    const auto gridDecision = shuttle::decideStart(grid, "original_yard_1");
    require(!gridDecision.allowed && gridDecision.category == "unplayable",
            "an original board of the wrong height is still allowed: " + gridDecision.category);
    require(std::find(gridDecision.reasons.begin(), gridDecision.reasons.end(), "board-grid") !=
                gridDecision.reasons.end(),
            "the refusal does not name the board grid");

    std::cout << "original_sample level=" << level->id << " waves=" << level->waves.size()
              << " reached=" << exact.waves << " phase=" << exact.phase << " tick=" << exact.tick
              << " events=" << exact.events
              << " corpus=" << catalog.levels.size() << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: original_sample_test <content directory>");
        run(fs::path(argv[1]));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
