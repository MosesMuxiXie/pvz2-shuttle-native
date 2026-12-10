// Confirms that the reviewed content inventory gates the bytes the catalog
// actually reads, not just the sidecars that describe them (W8-01/W8-02).
#include "catalog.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using shuttle::ContentTrustMode;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string readAll(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

void writeAll(const fs::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output << text;
}

[[nodiscard]] std::string failure(const fs::path& content, ContentTrustMode mode) {
    try {
        (void)shuttle::loadCatalog(content, mode);
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

void expectFailure(const fs::path& content, std::string_view detail) {
    const auto message = failure(content, ContentTrustMode::reviewed);
    require(!message.empty(), "The reviewed load accepted edited content");
    require(message.find(detail) != std::string::npos,
            "Unexpected diagnostic: " + message);
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            std::cerr << "usage: content_trust_test <content> <fixtures>\n";
            return 2;
        }
        const fs::path content(argv[1]);
        const fs::path fixtures(argv[2]);
        std::error_code cleanup;
        fs::remove_all(fixtures, cleanup);
        fs::create_directories(fixtures);

        const auto shipped = shuttle::loadCatalog(content);
        require(shipped.trust == ContentTrustMode::reviewed,
                "The shipped content must load through the reviewed inventory");

        const auto copy = fixtures / "content";
        fs::copy(content, copy, fs::copy_options::recursive);

        const auto pristine = shuttle::loadCatalog(copy);
        require(pristine.levels.size() == shipped.levels.size(),
                "A byte-identical copy must load the same levels");

        // A relative root has to behave like the absolute one: the old key() asked
        // absolute() for the empty parent of "content" and refused to load (W9-01).
        const auto previous = fs::current_path();
        fs::current_path(copy.parent_path());
        try {
            const auto relative = shuttle::loadCatalog("content");
            require(relative.levels.size() == shipped.levels.size(),
                    "The relative content root loaded a different level set");
            const auto dotted = shuttle::loadCatalog("./content");
            require(dotted.levels.size() == shipped.levels.size(),
                    "The dotted relative root loaded a different level set");
            const auto absolute = shuttle::loadCatalog(fs::absolute("content"));
            require(absolute.levels.size() == shipped.levels.size(),
                    "The absolute content root loaded a different level set");
        } catch (...) {
            fs::current_path(previous);
            throw;
        }
        fs::current_path(previous);

        // Every listed file is required. Deleting one that happens to be read behind an
        // exists() branch must not shrink the reviewed set (W9-02).
        const auto plantfood = copy / "native" / "plantfood.json";
        const auto plantfoodText = readAll(plantfood);
        fs::remove(plantfood);
        expectFailure(copy, "is missing a listed file");
        writeAll(plantfood, plantfoodText);
        require(failure(copy, ContentTrustMode::reviewed).empty(),
                "Restoring the deleted table did not restore the reviewed load");

        // An edited level file is caught even though every sidecar still agrees.
        const auto level = copy / "levels" / "frontyard_1.json";
        auto text = readAll(level);
        const auto sun = text.find("\"sun\":");
        require(sun != std::string::npos, "The level no longer carries its starting sun");
        text.insert(sun + 6, " ");
        writeAll(level, text);
        expectFailure(copy, "bytes differ from the reviewed inventory");
        writeAll(level, readAll(content / "levels" / "frontyard_1.json"));

        // A file the inventory never listed cannot be opened either.
        const auto extra = copy / "levels" / "extra_level.json";
        fs::copy_file(copy / "levels" / "frontyard_1.json", extra);
        expectFailure(copy, "reads a file the reviewed inventory does not list");
        fs::remove(extra);

        // Editing the inventory itself breaks the compiled-in anchor.
        const auto inventory = copy / "native" / "artifacts.json";
        writeAll(inventory, readAll(inventory) + "\n");
        expectFailure(copy, "this is not the reviewed artifact inventory");

        // A role has to name the file it stands for: swapping two roles keeps every
        // digest self-consistent but changes what each role claims to be (W8-03).
        writeAll(inventory, readAll(content / "native" / "artifacts.json"));
        auto swapped = readAll(inventory);
        const auto swapRole = [&swapped](const std::string& path, const std::string& from,
                                         const std::string& to) {
            const auto pathAt = swapped.find("\"path\": \"" + path + "\"");
            require(pathAt != std::string::npos,
                    "The inventory no longer carries the path this test swaps");
            const auto roleText = "\"role\": \"" + from + "\"";
            const auto roleAt = swapped.find(roleText, pathAt);
            require(roleAt != std::string::npos && roleAt - pathAt < 160,
                    "The inventory no longer carries the role this test swaps");
            swapped.replace(roleAt, roleText.size(), "\"role\": \"" + to + "\"");
        };
        swapRole("content/plants.json", "plants", "zombies");
        swapRole("content/zombies.json", "zombies", "plants");
        writeAll(inventory, swapped);
        // The whole-file anchor refuses an edited inventory first, so the role
        // contract is exercised through the development opt-out, where the anchor
        // is deliberately not applied.
        const auto swappedMessage = failure(copy, ContentTrustMode::fixture);
        require(swappedMessage.find("does not point at content/zombies.json") != std::string::npos,
                "Unexpected diagnostic: " + swappedMessage);

        // Without an inventory the reviewed mode has nothing to compare against.
        fs::remove(inventory);
        expectFailure(copy, "the reviewed content inventory is missing");

        // The development opt-out keeps loading, but never claims a mechanism.
        const auto fixture = shuttle::loadCatalog(copy, ContentTrustMode::fixture);
        require(fixture.trust == ContentTrustMode::fixture, "The opt-out did not apply");
        const auto support = shuttle::inspectLevelSupport(fixture.levels.at("frontyard_1"), fixture);
        require(!support.mechanism, "A fixture tree must never claim a mechanism");
        require(std::ranges::find(support.unsupported, std::string("content:fixture")) !=
                    support.unsupported.end(),
                "The fixture opt-out was not reported");

        std::cout << "content trust: shipped copy verified, edited bytes refused\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
