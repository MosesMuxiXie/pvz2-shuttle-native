#include "catalog.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>

namespace {

void require(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

std::size_t countStatus(const std::map<std::string, shuttle::ModuleContract>& contracts,
                        const std::string& status) {
    return static_cast<std::size_t>(std::ranges::count_if(
        contracts, [&status](const auto& item) { return item.second.status == status; }));
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "Expected the content directory and a fixtures directory");
        const auto content = std::filesystem::path(argv[1]);
        const auto fixtures = std::filesystem::path(argv[2]);
        std::error_code cleanup;
        std::filesystem::remove_all(fixtures, cleanup);
        std::filesystem::create_directories(fixtures);

        const auto catalog = shuttle::loadCatalog(content);

        // Every shipped tag needs a contract, and the split is a measurement, not
        // an aspiration: claiming a module in the package cannot make it run.
        require(!catalog.capabilities.empty(), "No module contracts were loaded");
        require(catalog.capabilities.size() == 115,
                "Module contract count changed: " + std::to_string(catalog.capabilities.size()));
        const auto implemented = countStatus(catalog.capabilities, "implemented");
        const auto partial = countStatus(catalog.capabilities, "partial");
        const auto dataOnly = countStatus(catalog.capabilities, "data_only");
        const auto unimplemented = countStatus(catalog.capabilities, "unimplemented");
        require(implemented + partial + dataOnly + unimplemented == catalog.capabilities.size(),
                "A contract carries an unknown status");
        require(implemented == 5, "Implemented module count changed: " + std::to_string(implemented));
        require(partial == 4, "Partial module count changed: " + std::to_string(partial));
        require(dataOnly == 1, "Data-only module count changed: " + std::to_string(dataOnly));

        for (const auto& [tag, contract] : catalog.capabilities) {
            if (contract.status == "implemented") {
                require(!contract.handler.empty(),
                        "Module '" + tag + "' claims to be implemented without a handler");
            }
        }

        std::size_t declaredTags = 0;
        for (const auto& [id, requirement] : catalog.requirements) {
            for (const auto& tag : requirement.modules) {
                require(catalog.capabilities.contains(tag),
                        "Level '" + id + "' declares module '" + tag + "' with no contract");
                ++declaredTags;
            }
        }

        // mechanism may only be true when the level declares modules and every one
        // of them is implemented by contract.
        std::size_t mechanisms = 0;
        for (const auto& [id, level] : catalog.levels) {
            const auto support = shuttle::inspectLevelSupport(level, catalog);
            if (!support.mechanism) {
                continue;
            }
            ++mechanisms;
            require(!support.modules.empty(), "Level '" + id + "' claims mechanism with no modules");
            for (const auto& module : support.modules) {
                require(catalog.capabilities.at(module).status == "implemented",
                        "Level '" + id + "' claims mechanism while '" + module + "' is not implemented");
            }
        }
        require(mechanisms == 0,
                "Some level claims mechanism before its modules are implemented: " +
                    std::to_string(mechanisms));

        // A prefilled auxiliary tag (night comes straight from the level fields) must
        // not raise mechanism when it has no contract at all.
        {
            auto probe = catalog;
            probe.capabilities.erase("night");
            auto level = probe.levels.at("frontyard_1");
            level.extra["night"] = true;
            probe.levels["night-probe"] = level;
            shuttle::LevelRequirement requirement;
            requirement.package = "pkg_probe";
            requirement.digest = std::string(64, '0');
            for (const auto& tag : {"night"}) {
                requirement.modules.push_back(tag);
            }
            probe.requirements["night-probe"] = requirement;
            const auto support = shuttle::inspectLevelSupport(probe.levels.at("night-probe"), probe);
            require(!support.mechanism,
                    "A declared night tag without a contract still claimed mechanism");
            require(std::ranges::find(support.unsupported, "night") != support.unsupported.end(),
                    "A declared night tag without a contract was not reported as unsupported");
        }

        // The entrypoint's own walk has four states. An unknown declaration is not
        // "this level declares no dropper", so it cannot stand in for evidence even
        // when the cadence row itself looks settled.
        {
            for (const auto* state : {"unresolved", "ambiguous"}) {
                auto probe = catalog;
                probe.entries.at("frontyard_1").sunDeclaration = state;
                const auto support = shuttle::inspectLevelSupport(probe.levels.at("frontyard_1"), probe);
                const std::string wanted = std::string("sun-declaration:") + state;
                require(!support.mechanism,
                        "An unknown entrypoint sun declaration still claimed mechanism");
                require(std::ranges::find(support.unsupported, wanted) != support.unsupported.end(),
                        "An unknown entrypoint sun declaration was not reported: " + wanted);
            }
            auto probe = catalog;
            probe.entries.at("frontyard_1").sunDeclaration = "absent";
            const auto support = shuttle::inspectLevelSupport(probe.levels.at("frontyard_1"), probe);
            require(std::ranges::find(support.unsupported, "sun-declaration:absent") ==
                        support.unsupported.end(),
                    "A level without a sun tag was reported as an unknown declaration");
        }

        // An unproven or conflicting sun cadence must not borrow the implemented
        // dropper module: only a resolved, self-consistent row counts as evidence.
        {
            for (const auto& [status, issue, wanted] :
                 {std::tuple{"unresolved", "", "sun-cadence:unresolved"},
                  std::tuple{"ambiguous", "", "sun-cadence:ambiguous"},
                  std::tuple{"resolved", "countdown-max-below-base",
                             "sun-cadence:countdown-max-below-base"}}) {
                auto probe = catalog;
                const auto existing = probe.sunCadences.find("frontyard_1");
                require(existing != probe.sunCadences.end(), "frontyard_1 has no cadence row");
                existing->second.status = status;
                existing->second.issue = issue;
                const auto support = shuttle::inspectLevelSupport(probe.levels.at("frontyard_1"), probe);
                require(!support.mechanism,
                        "A " + std::string(status) + " cadence still claimed mechanism");
                require(std::ranges::find(support.unsupported, std::string(wanted)) !=
                            support.unsupported.end(),
                        "A " + std::string(status) + " cadence was not reported as unsupported");
            }
        }

        // A contract file that lies must be rejected rather than silently trusted.
        const auto rejected = [&](const std::string& name, const std::string& body) {
            const auto path = fixtures / name;
            writeFile(path, body);
            try {
                (void)shuttle::loadCapabilities(path);
            } catch (const std::exception&) {
                return true;
            }
            return false;
        };
        require(rejected("bad-status.json",
                         R"({"schema":1,"contracts":{"wave_manager":{"status":"broken"}}})"),
                "An unknown status was accepted");
        require(rejected("no-handler.json",
                         R"({"schema":1,"contracts":{"wave_manager":{"status":"implemented"}}})"),
                "An implemented module without a handler was accepted");
        require(rejected("no-contracts.json", R"({"schema":1,"contracts":{}})"),
                "An empty contract table was accepted");
        require(rejected("wrong-schema.json", R"({"schema":2,"contracts":{"x":{"status":"partial"}}})"),
                "A foreign schema version was accepted");
        // The registry is the ceiling: a declaration cannot promote a tag, rename a
        // handler, invent a field, or name a tag the client never registered.
        require(rejected("unknown-tag.json",
                         R"json({"schema":1,"contracts":{"mystery_module":{"status":"unimplemented"}}})json"),
                "A tag outside the registry was accepted");
        require(rejected("promoted.json",
                         R"json({"schema":1,"contracts":{"wave_manager":{"status":"implemented","handler":"Battle::step (sky sun)"}}})json"),
                "wave_manager was promoted above its registry ceiling");
        require(rejected("renamed-handler.json",
                         R"json({"schema":1,"contracts":{"sun_dropper":{"status":"implemented","handler":"Battle::nope"}}})json"),
                "A handler that is not registered was accepted");
        require(rejected("unread-field.json",
                         R"json({"schema":1,"contracts":{"sun_dropper":{"status":"implemented","handler":"Battle::step (sky sun)","activation":"day levels; night levels disable the dropper","fields":["NotAField"]}}})json"),
                "A field the handler never reads was accepted");
        require(rejected("wrong-activation.json",
                         R"json({"schema":1,"contracts":{"sun_dropper":{"status":"implemented","handler":"Battle::step (sky sun)","activation":"whenever"}}})json"),
                "An unregistered activation was accepted");
        writeFile(fixtures / "good.json",
                  R"json({"schema":1,"contracts":{"seed_bank":{"status":"implemented","handler":"Battle::makeCard/plant","activation":"always, during choosing and planting","fields":["SeedPackets"]}}})json");
        const auto good = shuttle::loadCapabilities(fixtures / "good.json");
        require(good.size() == 1 && good.at("seed_bank").status == "implemented",
                "A valid contract table was not loaded");

        std::cout << "contracts=" << catalog.capabilities.size() << " implemented=" << implemented
                  << " partial=" << partial << " data_only=" << dataOnly
                  << " unimplemented=" << unimplemented
                  << " declared=" << declaredTags << " mechanisms=" << mechanisms << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
