#include "catalog.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

const std::set<std::string> kModuleBlockers{"vasebreaker", "boss", "minecarts", "railcart-layout", "night", "empty-deck", "no-waves"};

bool knownBlocker(const std::string& blocker) {
    if (kModuleBlockers.contains(blocker)) {
        return true;
    }
    return blocker.starts_with("behavior:") || blocker.starts_with("plant:");
}

void run(const std::filesystem::path& content) {
    const auto catalog = shuttle::loadCatalog(content);
    require(catalog.levels.size() == 1809, "Level corpus size changed: " + std::to_string(catalog.levels.size()));

    const auto first = catalog.levels.find("frontyard_1");
    require(first != catalog.levels.end(), "Missing frontyard_1");
    const auto firstSupport = shuttle::inspectLevelSupport(first->second, catalog);
    require(firstSupport.playable, "frontyard_1 must be playable with the current battle engine");
    require(firstSupport.blockers.empty(), "frontyard_1 must not report blockers");

    std::size_t playable = 0;
    std::size_t vasebreaker = 0;
    std::size_t boss = 0;
    std::size_t minecarts = 0;
    std::size_t playableMinecarts = 0;
    std::size_t playableVasebreakers = 0;
    std::size_t playableBosses = 0;
    std::size_t blocked = 0;
    std::size_t synthetic = 0, syntheticPlayable = 0, mechanism = 0, railcart = 0;
    std::size_t railcartDeclared = 0;
    std::set<std::string> vocabulary;
    for (const auto& [id, level] : catalog.levels) {
        const auto support = shuttle::inspectLevelSupport(level, catalog);
        require(support.parsed, "Level failed to parse: " + id);
        require(support.initializable == support.playable,
                "Initializable disagrees with playable: " + id);
        require(!support.compared, "A level claimed a reference comparison: " + id);
        require(support.mechanism == (support.playable && support.unsupported.empty()),
                "Mechanism state does not follow the unsupported modules: " + id);
        synthetic += support.synthetic ? 1 : 0;
        syntheticPlayable += support.synthetic && support.playable ? 1 : 0;
        mechanism += support.mechanism ? 1 : 0;
        if (std::ranges::find(support.modules, "railcart") != support.modules.end()) {
            ++railcart;
            require(std::ranges::find(support.unsupported, "railcart") != support.unsupported.end(),
                    "Railcart is still a straight sweep but is marked implemented: " + id);
        }
        const auto again = shuttle::inspectLevelSupport(level, catalog);
        require(support.blockers == again.blockers, "Level support is not deterministic for " + id);
        require(support.playable == support.blockers.empty(), "Playable flag disagrees with blockers for " + id);
        for (const auto& blocker : support.blockers) {
            require(knownBlocker(blocker), "Unknown blocker '" + blocker + "' for " + id);
            vocabulary.insert(blocker);
        }
        playable += support.playable;
        blocked += !support.playable;
        if (level.vasebreaker) {
            ++vasebreaker;
            // Once the overlay provides a layout the level must start; without
            // one the blocker has to name the missing data.
            const nlohmann::json* layout = nullptr;
            if (level.extra.is_object()) {
                if (const auto found = level.extra.find("vases"); found != level.extra.end()) {
                    layout = &*found;
                }
            }
            const bool hasLayout = layout != nullptr && layout->is_array() && !layout->empty();
            if (hasLayout) {
                require(std::ranges::find(support.blockers, "vasebreaker") == support.blockers.end(),
                        "Vasebreaker level with a layout still carries the blocker: " + id);
                require(support.playable, "Vasebreaker level with a layout is not playable: " + id);
                ++playableVasebreakers;
            } else {
                require(std::ranges::find(support.blockers, "vasebreaker") != support.blockers.end(),
                        "Vasebreaker level without blocker: " + id);
                require(!support.playable, "Vasebreaker level reported as playable: " + id);
            }
        }
        if (level.extra.is_object() && level.extra.contains("boss")) {
            ++boss;
            // A boss level starts once the shipped phases and summons exist.
            if (catalog.bosses.contains(id)) {
                require(std::ranges::find(support.blockers, "boss") == support.blockers.end(),
                        "Boss level with a layout still carries the boss blocker: " + id);
                require(support.playable, "Boss level with a layout is not playable: " + id);
                ++playableBosses;
            } else {
                require(std::ranges::find(support.blockers, "boss") != support.blockers.end(),
                        "Boss level without a layout or blocker: " + id);
                require(!support.playable, "Boss level without a layout reported as playable: " + id);
            }
        }
        if (level.extra.is_object() && level.extra.contains("minecarts")) {
            ++minecarts;
            // A rail row the engine can read must never be the reason a level is blocked;
            // a malformed cart list still may be.
            bool readable = level.extra.at("minecarts").is_array();
            if (readable) {
                for (const auto& row : level.extra.at("minecarts")) {
                    if (!row.is_number_integer() || row.get<int>() < 0 || row.get<int>() >= 5) {
                        readable = false;
                        break;
                    }
                }
            }
            if (readable) {
                require(std::ranges::find(support.blockers, "minecarts") == support.blockers.end(),
                        "Minecart level still carries the minecart blocker: " + id);
                if (support.playable) {
                    ++playableMinecarts;
                }
            } else {
                require(std::ranges::find(support.blockers, "minecarts") != support.blockers.end(),
                        "Malformed minecart list was accepted: " + id);
            }
        }
    }
    require(playable + blocked == catalog.levels.size(), "Playable and blocked totals do not cover the corpus");
    require(playable >= 1, "No level is playable");
    require(blocked >= 1, "No level is blocked, so the audit proves nothing");
    require(vasebreaker > 0 && boss > 0 && minecarts > 0, "Expected vasebreaker, boss and minecart levels in the corpus");
    require(playableMinecarts > 0, "No minecart level can start");
    require(playableVasebreakers > 0, "No vasebreaker level can start");
    require(playableBosses > 0, "No boss level can start");
    require(vocabulary.contains("vasebreaker") && vocabulary.contains("boss"),
            "Module blockers were not reported");
    // Every behavior the corpus still needs must at least be a known registry value,
    // so a typo in a plant table cannot hide behind the audit.
    for (const auto& blocker : vocabulary) {
        if (blocker.starts_with("behavior:")) {
            const auto behavior = blocker.substr(std::string("behavior:").size());
            const bool known = std::ranges::any_of(catalog.plants, [&](const auto& entry) {
                return entry.second.value("behavior", std::string{}) == behavior;
            });
            require(known, "Unknown plant behavior reported by the audit: " + behavior);
        }
    }

    // The corpus is known to contain 163 rebuilt wave sets; anything else means the
    // importer changed shape without the audit noticing.
    require(synthetic == 163, "Synthetic level count changed");
    require(syntheticPlayable > 0, "No synthetic level can start");
    // 196 packages declare a railcart module; only the ten hand-tagged ones used
    // to be visible when the audit read a flag instead of the requirement table.
    require(mechanism <= playable, "Mechanism coverage is inconsistent");
        // The shipped packages are the authority on module requirements: a level may
    // not pass as mechanism-complete while a declared module is unimplemented.
    require(catalog.requirements.size() == catalog.levels.size(), "Not every level kept its requirements");
    std::size_t declared = 0;
    std::size_t gated = 0;
    for (const auto& [id, level] : catalog.levels) {
        const auto requirement = catalog.requirements.find(id);
        require(requirement != catalog.requirements.end(), "A level is missing its requirement record");
        require(!requirement->second.digest.empty(), "A requirement record lost its package digest");
        // D02: the digest has to name the aligned document slot, never the parse
        // window, and the decoded payload keeps its own length and digest.
        require(requirement->second.hashScope == "aligned-slot",
                "A requirement record kept an untrusted hash scope: " + id);
        require(requirement->second.digest.size() == 64, "A requirement digest is not a sha256: " + id);
        require(requirement->second.length > 0 && requirement->second.length <= 0x100000,
                "A requirement slot length is implausible: " + id);
        require(requirement->second.payloadLength > 0 &&
                    requirement->second.payloadLength <= requirement->second.length,
                "A requirement payload length does not fit its slot: " + id);
        require(requirement->second.payloadDigest.size() == 64,
                "A requirement payload digest is not a sha256: " + id);
        if (std::ranges::find(requirement->second.modules, "railcart") != requirement->second.modules.end()) {
            ++railcartDeclared;
        }
        if (requirement->second.modules.empty()) {
            continue;
        }
        ++declared;
        const auto support = shuttle::inspectLevelSupport(level, catalog);
        const bool runsEveryModule = std::ranges::all_of(requirement->second.modules, [&](const std::string& tag) {
            return std::ranges::find(support.unsupported, tag) == support.unsupported.end();
        });
        if (!runsEveryModule) {
            ++gated;
            require(!support.mechanism, "A level with unimplemented modules still reported mechanism complete");
        if (support.mechanism) {
            // Aggregation closure: a level may only look mechanism-complete when nothing it
            // declared is still open, including the sun cadence it did or did not prove.
            require(support.unsupported.empty(),
                    "A level reported mechanism while naming unsupported modules: " + id);
            const auto cadence = catalog.sunCadences.find(id);
            if (cadence != catalog.sunCadences.end()) {
                require(cadence->second.status != "unresolved" && cadence->second.status != "ambiguous",
                        "A level with an unproven sun cadence reported mechanism: " + id);
                require(cadence->second.issue.empty(),
                        "A level with a conflicting sun cadence reported mechanism: " + id);
            }
        }
        }
    }
    require(declared > 0, "No level declared a module");
    require(gated > 0, "Requirement gating never fired");
    // 200 packages declare a railcart module; only the ten hand-tagged levels used
    // to be visible when the audit read an `extra` flag instead of the table.
    require(railcartDeclared == 196,
            "Railcart requirement count changed: " + std::to_string(railcartDeclared));
    require(railcart >= railcartDeclared, "A declared railcart module was dropped from the support list");
    require(railcartDeclared >= minecarts, "Fewer railcart modules than minecart levels");
    std::cout << "requirements=" << catalog.requirements.size() << " declared=" << declared
              << " gated=" << gated << '\n';
std::cout << "levels=" << catalog.levels.size() << " playable=" << playable << " blocked=" << blocked
              << " mechanism=" << mechanism << " synthetic=" << synthetic << " railcart=" << railcart
              << " railcart_declared=" << railcartDeclared << '\n';
    for (const auto& blocker : vocabulary) {
        std::cout << "  " << blocker << '\n';
    }
}

}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: level_support_test <content directory>\n";
        return 2;
    }
    try {
        run(std::filesystem::path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
