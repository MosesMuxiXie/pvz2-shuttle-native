#include "catalog.hpp"
#include "replay.hpp"
#include "save.hpp"
#include "rton.hpp"
#ifdef PVZ_ENABLE_DESKTOP
#include "battle.hpp"
#include "battle_screen.hpp"
#include "launcher.hpp"
#endif

#include <cstdlib>
#include <iostream>
#include <map>
#include <utility>

namespace {

void auditAndroidSave(const std::filesystem::path& path) {
    const auto decoded = shuttle::readRtonFile(path);
    const auto objects = decoded.value.find("objects");
    if (objects == decoded.value.end() || !objects->is_array()) {
        throw std::runtime_error("Android save must contain an objects array");
    }
    auto classes = nlohmann::json::array();
    std::size_t players = 0;
    for (const auto& object : *objects) {
        if (!object.is_object() || !object.contains("objclass") || !object.at("objclass").is_string()) {
            throw std::runtime_error("Android save contains an invalid class declaration");
        }
        classes.push_back(object.at("objclass"));
        if (object.at("objclass") == "PlayerInfo") ++players;
    }
    const nlohmann::json summary{{"rton_version", decoded.version}, {"file_bytes", decoded.fileBytes},
                                 {"payload_bytes", decoded.used}, {"object_classes", classes},
                                 {"player_info_objects", players}, {"migration_verified", false}};
    std::cout << summary.dump() << '\n';
}

void auditContent(const std::filesystem::path& path,
                  shuttle::ContentTrustMode mode = shuttle::ContentTrustMode::reviewed) {
    const auto catalog = shuttle::loadCatalog(path, mode);
    const auto summary = catalog.summary();
    std::cout << "worlds=" << catalog.worlds.size()
              << " plants=" << catalog.plants.size()
              << " zombies=" << catalog.zombies.size()
              << " levels=" << catalog.levels.size()
              << " synthesized=" << summary.synthesized
              << " vasebreaker=" << summary.vasebreaker
              << " synthesized_vasebreaker=" << summary.synthesizedVasebreaker << '\n';
}


void auditLevel(const std::filesystem::path& path, const std::string& id) {
    const auto catalog = shuttle::loadCatalog(path);
    const auto* level = catalog.findLevel(id);
    if (level == nullptr) {
        throw std::runtime_error("unknown level: " + id);
    }
    const auto support = shuttle::inspectLevelSupport(*level, catalog);
    nlohmann::json report{
        {"id", id},
        {"world", level->world},
        {"index", level->index},
        {"title", level->title},
        {"playable", support.playable},
        {"capabilities", catalog.capabilities.size()},
        {"blockers", support.blockers},
        {"modules", support.modules},
        {"unsupported", support.unsupported},
        {"synthetic", support.synthetic},
        {"states", {{"parsed", support.parsed},
                    {"initializable", support.initializable},
                    {"mechanism", support.mechanism},
                    {"compared", support.compared}}}};
    if (const auto entry = catalog.entries.find(id); entry != catalog.entries.end()) {
        report["entry"] = {{"package", entry->second.package},
                           {"document", entry->second.document},
                           {"release", entry->second.release},
                           {"archive_path", entry->second.archivePath},
                           {"slot_sha256", entry->second.slotDigest}};
    }
    if (const auto requirement = catalog.requirements.find(id); requirement != catalog.requirements.end()) {
        report["requirement"] = {{"package", requirement->second.package},
                                 {"digest", requirement->second.digest},
                                 {"declared", requirement->second.declaredCount},
                                 {"unresolved", requirement->second.unresolvedCount},
                                 {"modules", requirement->second.modules}};
    }
    std::cout << report.dump(2) << '\n';
}

void auditStart(const std::filesystem::path& path, const std::string& id) {
    const auto catalog = shuttle::loadCatalog(path);
    const auto decision = shuttle::decideStart(catalog, id);
    nlohmann::json report{
        {"id", decision.id},
        {"category", decision.category},
        {"allowed", decision.allowed},
        {"reasons", decision.reasons},
        {"approximations", decision.approximations},
        {"document", decision.document},
        {"archive_path", decision.archivePath},
        {"payload_sha256", decision.payloadDigest}};
    std::cout << report.dump(2) << '\n';
    if (!decision.allowed) {
        std::exit(1);
    }
}

#ifdef PVZ_ENABLE_DESKTOP
// The facts a comparison needs before a single frame is drawn: which entry was
// started, what the board it projects into is, and what the player is handed.
// Nothing here is inferred from a screenshot, so a comparison can cite it.
void battleFacts(const std::filesystem::path& path, const std::string& id) {
    const auto catalog = shuttle::loadCatalog(path);
    const auto decision = shuttle::decideStart(catalog, id);
    nlohmann::json report{{"id", id},
                          {"category", decision.category},
                          {"allowed", decision.allowed},
                          {"reasons", decision.reasons},
                          {"approximations", decision.approximations},
                          {"document", decision.document},
                          {"archive_path", decision.archivePath},
                          {"payload_sha256", decision.payloadDigest}};
    if (!decision.allowed) {
        std::cout << report.dump(2) << '\n';
        std::exit(1);
    }
    const auto* found = catalog.findLevel(id);
    if (found == nullptr) {
        throw std::runtime_error("unknown level: " + id);
    }
    const auto& level = *found;
    shuttle::Battle battle(catalog, level);
    nlohmann::json cards = nlohmann::json::array();
    for (const auto& card : battle.cards()) {
        cards.push_back({{"id", card.id}, {"name", card.name}, {"cost", card.cost}});
    }
    report["title"] = level.title;
    report["world"] = level.world;
    report["index"] = level.index;
    report["board_rows"] = level.extra.value("board_rows", 5);
    report["board_cols"] = level.extra.value("board_cols", 9);
    report["initial_sun"] = battle.sun();
    report["seed_bank"] = level.seedBank;
    report["flags"] = level.flags;
    report["deck"] = level.deck;
    report["cards"] = cards;
    report["mowers"] = battle.mowers().size();
    report["waves"] = battle.waveCount();
    report["minecarts"] = battle.minecarts().size();
    report["vases"] = battle.vases().size();
    report["has_boss"] = battle.hasBoss();
    std::cout << report.dump(2) << '\n';
}

#endif

void auditLevels(const std::filesystem::path& path,
                 shuttle::ContentTrustMode mode = shuttle::ContentTrustMode::reviewed) {
    const auto catalog = shuttle::loadCatalog(path, mode);
    std::map<std::string, std::pair<std::size_t, std::size_t>> worlds;  // playable, total
    std::map<std::string, std::size_t> blockers;
    std::size_t playable = 0;
    std::size_t parsed = 0, initializable = 0, mechanism = 0, compared = 0;
    std::size_t synthetic = 0, syntheticPlayable = 0;
    std::map<std::string, std::pair<std::size_t, std::size_t>> modules;  // declared, mechanism
    for (const auto& [id, level] : catalog.levels) {
        const auto support = shuttle::inspectLevelSupport(level, catalog);
        parsed += support.parsed ? 1 : 0;
        initializable += support.initializable ? 1 : 0;
        mechanism += support.mechanism ? 1 : 0;
        compared += support.compared ? 1 : 0;
        synthetic += support.synthetic ? 1 : 0;
        syntheticPlayable += support.synthetic && support.playable ? 1 : 0;
        for (const auto& module : support.modules) {
            auto& [declared, covered] = modules[module];
            ++declared;
            covered += support.mechanism ? 1 : 0;
        }
        auto& [worldPlayable, worldTotal] = worlds[level.world];
        ++worldTotal;
        if (support.playable) {
            ++playable;
            ++worldPlayable;
        }
        for (const auto& blocker : support.blockers) {
            ++blockers[blocker];
        }
    }
    // data_only is counted on its own: a tag whose data is extracted but whose
    // behaviour is not implemented is neither partial nor absent.
    std::size_t modulesImplemented = 0, modulesPartial = 0, modulesDataOnly = 0, modulesUnimplemented = 0;
    for (const auto& [tag, contract] : catalog.capabilities) {
        if (contract.status == "implemented") {
            ++modulesImplemented;
        } else if (contract.status == "partial") {
            ++modulesPartial;
        } else if (contract.status == "data_only") {
            ++modulesDataOnly;
        } else {
            ++modulesUnimplemented;
        }
    }
    std::map<std::string, std::size_t> worstByLevel;
    for (const auto& [id, level] : catalog.levels) {
        const auto support = shuttle::inspectLevelSupport(level, catalog);
        std::string worst = support.modules.empty() ? "no_modules" : "implemented";
        for (const auto& module : support.modules) {
            const auto contract = catalog.capabilities.find(module);
            const auto status = contract == catalog.capabilities.end() ? "unimplemented"
                                                                      : contract->second.status;
            if (status == "unimplemented") {
                worst = "unimplemented";
            } else if (status == "partial" && worst != "unimplemented") {
                worst = "partial";
            } else if (status == "data_only" && worst == "implemented") {
                worst = "data_only";
            }
        }
        ++worstByLevel[worst];
    }
    std::size_t importedEntries = 0, rebuiltEntries = 0;
    for (const auto& [id, entry] : catalog.entries) {
        entry.synthetic ? ++rebuiltEntries : ++importedEntries;
    }
    nlohmann::json report{{"levels", catalog.levels.size()},
                          {"capabilities", {{"tags", catalog.capabilities.size()},
                                           {"implemented", modulesImplemented},
                                           {"partial", modulesPartial},
                                           {"data_only", modulesDataOnly},
                                           {"unimplemented", modulesUnimplemented}}},
                          {"levels_by_worst_module", worstByLevel},
                          {"entrypoints", {{"total", catalog.entries.size()},
                                           {"imported", importedEntries},
                                           {"rebuilt", rebuiltEntries}}},
                          {"playable", playable},
                          {"states", {{"parsed", parsed},
                                      {"initializable", initializable},
                                      {"mechanism", mechanism},
                                      {"compared", compared}}},
                          {"synthetic", {{"levels", synthetic}, {"playable", syntheticPlayable}}},
                          {"worlds", nlohmann::json::object()},
                          {"modules", nlohmann::json::object()},
                          {"blockers", nlohmann::json::object()}};
    for (const auto& [module, counts] : modules) {
        report["modules"][module] = {{"levels", counts.first}, {"mechanism", counts.second}};
    }
    for (const auto& [world, counts] : worlds) {
        report["worlds"][world] = {{"playable", counts.first}, {"total", counts.second}};
    }
    for (const auto& [blocker, count] : blockers) {
        report["blockers"][blocker] = count;
    }
    std::cout << report.dump(2) << '\n';
}

int usage() {
    std::cerr << "Usage: PvZ2SHUTTLE --audit-content <content directory>\n"
              << "       PvZ2SHUTTLE --audit-content-fixture <content directory>\n"
              << "       PvZ2SHUTTLE --audit-levels <content directory>\n"
        << "       PvZ2SHUTTLE --start-contract <content directory> <level id>\n"
              << "       PvZ2SHUTTLE --audit-android-save <pp.dat>\n"
              << "       PvZ2SHUTTLE --replay-first <content directory> <scenario.json>\n"
              << "       PvZ2SHUTTLE --import-save <Python save.json> <native save.json>\n";
#ifdef PVZ_ENABLE_DESKTOP
    std::cerr << "       PvZ2SHUTTLE --battle-facts <content directory> <level id>\n"
              << "       PvZ2SHUTTLE --play-first <content directory> [native save.json]\n"
              << "       PvZ2SHUTTLE --play-level <content directory> <level id> [native save.json]\n"
              << "       PvZ2SHUTTLE --play-level-smoke <content directory> <level id>\n"
              << "       PvZ2SHUTTLE --reward-smoke <content directory>\n"
              << "       PvZ2SHUTTLE --plant-smoke <content directory>\n"
              << "       PvZ2SHUTTLE --import-save <Python save.json>\n"
              << "       PvZ2SHUTTLE --launcher <asset directory>\n"
              << "       PvZ2SHUTTLE --launcher-smoke <asset directory>\n";
#endif
    return 2;
}

}

#ifdef _WIN32
namespace {

// Tests start the packaged binary without arguments; PVZ_SMOKE=1 keeps that route
// headless by capturing one frame, exactly like the explicit smoke commands.
bool smokeRequested() {
#ifdef _WIN32
    wchar_t* value = nullptr;
    std::size_t length = 0;
    if (_wdupenv_s(&value, &length, L"PVZ_SMOKE") != 0 || value == nullptr) {
        return false;
    }
    const bool requested = std::wstring(value) == L"1";
    std::free(value);
    return requested;
#else
    const char* value = std::getenv("PVZ_SMOKE");
    return value != nullptr && std::string(value) == "1";
#endif
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
#if defined(PVZ_ENABLE_DESKTOP)
        if (argc == 1) {
            // Double-clicking the executable passes no arguments. Route it to the
            // native battle screen with the packaged data and the normal user save,
            // and keep every explicit CLI path unchanged.
            const bool smoke = smokeRequested();
            shuttle::runFirstBattle(shuttle::bundledContentPath(), shuttle::defaultSavePath(), smoke,
                                    shuttle::kDesktopEntry);
            return 0;
        }
#endif
        if (argc < 3 || argc > 5) {
            return usage();
        }
        const std::filesystem::path command(argv[1]);
        const std::filesystem::path path(argv[2]);
        if (command == "--audit-content" && argc == 3) {
            auditContent(path);
            return 0;
        }
        // Diagnostics may read a development tree that has no reviewed inventory.
        // The opt-out is a separate command, never a flag on the playable entry
        // points, so tampered content cannot be opened by accident.
        if (command == "--audit-content-fixture" && argc == 3) {
            std::cerr << "fixture content: mechanism reports are empty by construction\n";
            auditContent(path, shuttle::ContentTrustMode::fixture);
            return 0;
        }
        if (command == "--audit-android-save" && argc == 3) {
            auditAndroidSave(path);
            return 0;
        }
        if (command == "--audit-levels" && argc == 3) {
            auditLevels(path);
            return 0;
        }
        if (command == "--audit-level" && argc == 4) {
            auditLevel(path, std::filesystem::path(argv[3]).string());
            return 0;
        }
    #ifdef PVZ_ENABLE_DESKTOP
    if (command == "--battle-facts" && argc == 4) {
        battleFacts(path, std::filesystem::path(argv[3]).string());
        return 0;
    }
#endif
    if (command == "--start-contract" && argc == 4) {
        auditStart(path, std::filesystem::path(argv[3]).string());
        return 0;
    }
    if (command == "--replay-first" && argc == 4) {
            shuttle::replayFirst(path, std::filesystem::path(argv[3]), std::cout);
            return 0;
        }
        if (command == "--import-save" && argc == 4) {
            shuttle::importPythonSave(path, std::filesystem::path(argv[3]));
            return 0;
        }
#ifdef PVZ_ENABLE_DESKTOP
        if (command == "--import-save" && argc == 3) {
            shuttle::importPythonSave(path, shuttle::defaultSavePath());
            return 0;
        }
        if (command == "--play-first" || (command == "--play-first-smoke" && argc == 3)) {
            const auto save = argc == 4 ? std::filesystem::path(argv[3]) : std::filesystem::path{};
            shuttle::runFirstBattle(path, save, command == "--play-first-smoke");
            return 0;
        }
        if (command == "--play-level" && (argc == 4 || argc == 5)) {
            const auto levelId = std::filesystem::path(argv[3]).string();
            const auto save = argc == 5 ? std::filesystem::path(argv[4]) : std::filesystem::path{};
            shuttle::runFirstBattle(path, save, false, levelId);
            return 0;
        }
        if (command == "--reward-smoke" && argc == 3) {
            shuttle::runRewardCardSmoke(std::filesystem::path(argv[2]));
            return 0;
        }
        if (command == "--plant-smoke" && argc == 3) {
            shuttle::runPlantRenderSmoke(path);
            return 0;
        }
        if (command == "--play-level-smoke" && argc == 4) {
            shuttle::runFirstBattle(path, {}, true, std::filesystem::path(argv[3]).string());
            return 0;
        }
        if ((command == "--launcher" || command == "--launcher-smoke") && argc == 3) {
            shuttle::runLauncher(path, command == "--launcher-smoke");
            return 0;
        }
#endif
        return usage();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
