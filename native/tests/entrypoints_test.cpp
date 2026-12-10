#include "catalog.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace {

void require(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

bool isDigest(const std::string& text) {
    return text.size() == 64 && std::ranges::all_of(text, [](unsigned char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 2, "Expected the content directory");
        const auto content = std::filesystem::path(argv[1]);
        const auto catalog = shuttle::loadCatalog(content);

        // Every level the player can pick must resolve to exactly one archive
        // document; a level without provenance cannot claim an original entry.
        require(catalog.entries.size() == catalog.levels.size(),
                "Entrypoints do not cover every level");
        std::size_t imported = 0;
        std::size_t rebuilt = 0;
        std::map<std::string, std::size_t> byWorld;
        for (const auto& [id, level] : catalog.levels) {
            const auto found = catalog.entries.find(id);
            require(found != catalog.entries.end(), "Level '" + id + "' has no entrypoint");
            const auto& entry = found->second;
            require(isDigest(entry.slotDigest), "Level '" + id + "' has a malformed slot digest");
            require(isDigest(entry.payloadDigest), "Level '" + id + "' has a malformed payload digest");
            require(entry.hashScope == "aligned-slot", "Level '" + id + "' digests a parse window");
            require(entry.payloadLength > 0 && entry.payloadLength <= entry.slotLength,
                    "Level '" + id + "' payload does not fit its slot");
            require(entry.release == "obb" || entry.release == "obb-synth",
                    "Level '" + id + "' has an unknown release label");
            require(!entry.archivePath.empty(), "Level '" + id + "' lost its archive path");
            const auto source = level.extra.value("source", std::string{});
            require(source == entry.release,
                    "Level '" + id + "' disagrees with its recorded release");
            require(level.extra.value("package", std::string{}) == entry.package,
                    "Level '" + id + "' disagrees with its package");
            if (entry.synthetic) {
                ++rebuilt;
            } else {
                ++imported;
            }
            ++byWorld[level.world];
        }
        require(imported == 1646, "Expected 1646 imported levels, saw " + std::to_string(imported));
        require(rebuilt == 163, "Expected 163 rebuilt levels, saw " + std::to_string(rebuilt));

        // A display title never decides which entry a scene runs. The table has to
        // keep saying which Chapter 5 labels are imports and which are rebuilds,
        // because frontyard_67 carries that label on a rebuilt record.
        std::size_t chapterFive = 0;
        std::size_t chapterFiveImported = 0;
        std::size_t chapterFiveRebuilt = 0;
        for (const auto& [id, level] : catalog.levels) {
            if (level.title.find("Chapter 5") == std::string::npos) {
                continue;
            }
            const auto& entry = catalog.entries.at(id);
            ++chapterFive;
            entry.synthetic ? ++chapterFiveRebuilt : ++chapterFiveImported;
            require(entry.package != "pkg_1996" || id == "frontyard_1",
                    "Chapter 5 level '" + id + "' points at the first-level package");
        }
        require(chapterFive == 10, "Chapter 5 labels changed: " + std::to_string(chapterFive));
        require(chapterFiveImported == 9 && chapterFiveRebuilt == 1,
                "Chapter 5 import/rebuild split changed");

        // frontyard_1 is the first front yard entry, and the table must agree.
        const auto first = catalog.entries.at("frontyard_1");
        require(!first.synthetic && first.package == "pkg_1996",
                "frontyard_1 no longer points at its imported package");
        // The first playable level ships as YOURHOUSE1.RTON, not FRONTYARD1.
        require(first.archivePath == "PACKAGES/LEVELS/YOURHOUSE1.RTON",
                "frontyard_1 no longer points at its archive path");

        std::cout << "entries=" << catalog.entries.size() << " imported=" << imported
                  << " rebuilt=" << rebuilt << " chapter5=" << chapterFive
                  << " chapter5_imported=" << chapterFiveImported
                  << " chapter5_rebuilt=" << chapterFiveRebuilt
                  << " worlds=" << byWorld.size() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
