#pragma once
#include "../catalog.hpp"
#include "world.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace pvz::engine {

/// One player action scheduled at a tick, as written in a replay script.
struct ScriptInput {
    std::uint64_t tick = 0;
    std::string op; // plant | activate | open_crate | shovel | collect | spawn | feed | fuse
    std::string type;
    int row = 0, col = 0;
    EntityId id = 0;
    /// Second plant for `fuse`; the first one is `id`.
    EntityId id2 = 0;
};

struct Script {
    std::string level;
    std::uint32_t seed = 1;
    std::vector<ScriptInput> inputs;
};

Script parseScript(const Json& json);
Script loadScript(const std::filesystem::path& path);

struct ReplayStats {
    std::size_t planted = 0, collected = 0, shoveled = 0, rejected = 0;
};

/// Steps the world until it finishes or `seconds` of simulated time elapse.
ReplayStats runScript(World& world, const Script& script, double seconds);

/// `{"level":..,"status":..,"tick":..,"hash":"0x..."}` plus counters.
Json summarize(const World& world);

} // namespace pvz::engine
