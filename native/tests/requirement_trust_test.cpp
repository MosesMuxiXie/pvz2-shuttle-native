#include "catalog.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "Expected content and fixture directories");
        const auto content = std::filesystem::path(argv[1]);
        auto catalog = shuttle::loadCatalog(content);
        const auto& level = catalog.levels.at("frontyard_1");
        auto original = catalog.requirements.at(level.id);
        catalog.requirements.erase(level.id);
        require(!shuttle::inspectLevelSupport(level, catalog).mechanism,
                "A missing requirement record must not imply complete mechanics");
        original.modules.clear();
        original.declaredCount = 1;
        original.unresolvedCount = 1;
        catalog.requirements[level.id] = original;
        require(!shuttle::inspectLevelSupport(level, catalog).mechanism,
                "Unresolved active dependencies must not imply complete mechanics");
        catalog.requirements[level.id].unresolvedCount = 0;
        catalog.requirements[level.id].declaredCount = 0;
        require(!shuttle::inspectLevelSupport(level, catalog).mechanism,
                "No rule declarations must remain unverified");
        const auto fixture = std::filesystem::path(argv[2]);
        std::filesystem::create_directories(fixture / "levels");
        std::filesystem::create_directories(fixture / "native");
        for (const auto* name : {"worlds.json", "plants.json", "zombies.json"}) {
            std::filesystem::copy_file(content / name, fixture / name, std::filesystem::copy_options::overwrite_existing);
        }
        std::filesystem::copy_file(content / "levels/frontyard_1.json", fixture / "levels/frontyard_1.json",
                                   std::filesystem::copy_options::overwrite_existing);
        std::ifstream input(content / "native/level_requirements.json");
        const auto rows = nlohmann::json::parse(input);
        const auto valid = *std::ranges::find_if(rows, [](const auto& row) { return row.at("id") == "frontyard_1"; });
        for (const auto* field : {"unresolved", "modules", "declared", "schema"}) {
            auto corrupt = valid;
            corrupt.erase(field);
            { std::ofstream output(fixture / "native/level_requirements.json");
              output << nlohmann::json::array({corrupt}).dump(); }
            bool rejected = false;
            try { (void)shuttle::loadCatalog(fixture, shuttle::ContentTrustMode::fixture); }
            catch (const std::exception&) { rejected = true; }
            if (!rejected) throw std::runtime_error(std::string("Missing requirement field was accepted: ") + field);
        }
        { std::ofstream output(fixture / "native/level_requirements.json");
          output << nlohmann::json::array({valid}).dump(); }
        require(shuttle::loadCatalog(fixture, shuttle::ContentTrustMode::fixture).requirements.size() == 1, "Valid schema2 fixture was rejected");
        std::cout << "missing/unresolved/undeclared requirements stay unverified\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
