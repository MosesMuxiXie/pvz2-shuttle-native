#include "catalog.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

namespace {

constexpr std::string_view validLevel = R"({
  "id":"yard_1","world":"yard","index":1,"title":"Day 1","sun":150,
  "flags":0,"seed_bank":1,"deck":["sunflower"],
  "waves":[{"delay":1,"flag":false,"zombies":[{"type":"basic","row":0}]}],
  "extra":{"source":"obb","package":"pkg_0001","stage":"DayStage"}
})";

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void write(const fs::path& path, std::string_view text) {
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << text;
}

// Fixture trees have no reviewed inventory, so they load through the explicit
// opt-out that keeps their mechanism report empty.
shuttle::Catalog loadFixture(const fs::path& content) {
    return shuttle::loadCatalog(content, shuttle::ContentTrustMode::fixture);
}

void expectFailure(const fs::path& content, std::string_view filename, std::string_view detail) {
    try {
        (void)loadFixture(content);
    } catch (const std::exception& error) {
        const std::string_view message(error.what());
        if (message.find(filename) == std::string_view::npos ||
            message.find(detail) == std::string_view::npos) {
            throw std::runtime_error("Unexpected diagnostic: " + std::string(message));
        }
        return;
    }
    throw std::runtime_error("An invalid catalog was accepted");
}

std::string sunEntrypoint(const char* id, const char* package, int document, const std::string& slot,
                          const std::string& pointer) {
    return std::string(R"({"id":")") + id + R"(","package":")" + package + R"(","document":)" +
           std::to_string(document) + R"(,"archive":"main.obb","archive_path":"PACKAGES/LEVELS/)" + id +
           R"(.RTON","offset":4096,"slot_length":4096,"payload_length":2048,"release":"obb")" +
           R"(,"synthetic":false,"hash_scope":"aligned-slot","slot_sha256":")" + slot +
           R"(","payload_sha256":")" + std::string(64, 'c') + R"(","declared_modules":[)" +
           R"({"tag":"sun_dropper","status":")" + (pointer.empty() ? "missing" : "resolved") +
           R"(","targets":)" +
           (pointer.empty() ? std::string("[]")
                            : std::string(R"([{"document":234,"pointer":")") + pointer + R"("}])") +
           "}]}";
}

std::string sunFields(const char* kind = "number", double base = 6, double delay = 2) {
    const auto field = [&kind](const char* name, double value) {
        return std::string(R"(")") + name + R"(":{"value":)" + std::to_string(value) + R"(,"kind":")" +
               kind + R"("})";
    };
    return std::string("{") + field("initial_delay", delay) + "," + field("countdown_base", base) + "," +
           field("countdown_range", 3) + "," + field("increase_per_sun", 0.1) + "," +
           field("countdown_max", 12) + "}";
}

std::string sunTable(const std::string& document, const std::string& rowSlot, const char* status,
                     const std::string& droppers) {
    return std::string(R"({"schema":2,"blob_sha256":")") + std::string(64, 'a') +
           R"(","decoder":"docs/evidence/obb/rton_decode.py","levels":[)" +
           R"({"id":"yard_1","package":"pkg_0001","document":)" + document + R"(,"slot_sha256":")" +
           rowSlot + R"(","status":")" + status + R"(","droppers":)" + droppers + "}]}";
}

std::string sunDropper(const std::string& pointer, const char* kind = "number", double base = 6,
                       double delay = 2) {
    return std::string(R"([{"document":234,"object":7,"pointer":")") + pointer + R"(","fields":)" +
           sunFields(kind, base, delay) + R"(,"unexpected_fields":[]}])";
}

// The manifest is what the client compares a row against: the locator it was read
// from, the state the chain reached, every candidate it found and the chain digest.
std::string sunCandidate(const char* pointer = "/objects/7") {
    return std::string(R"({"document":234,"pointer":")") + pointer +
           R"(","object":7,"values":{"initial_delay":2,"countdown_base":6,"countdown_range":3,)" +
           R"("increase_per_sun":0.1,"countdown_max":12},"kinds":{"initial_delay":"number",)" +
           R"("countdown_base":"number","countdown_range":"number","increase_per_sun":"number",)" +
           R"("countdown_max":"number"}})";
}

std::string sunManifest(const std::string& document, const std::string& rowSlot,
                        const char* status = "resolved", const std::string& candidates = std::string()) {
    const std::string listed = candidates.empty() ? "[" + sunCandidate() + "]" : candidates;
    return std::string(R"({"schema":2,"blob_sha256":")") + std::string(64, 'a') +
           R"(","decoder":"docs/evidence/obb/rton_decode.py","decoder_sha256":")" + std::string(64, 'c') +
           R"(","entries":[{"id":"yard_1","archive":"main.obb","archive_path":"PACKAGES/LEVELS/yard_1.RTON","document":)" +
           document + R"(,"offset":4096,"slot_length":4096,"slot_sha256":")" + rowSlot +
           R"(","payload_length":2048,"payload_sha256":")" + std::string(64, 'c') +
           R"(","status":")" + status + R"(","candidates":)" + listed +
           R"(,"activation_sha256":")" + std::string(64, 'e') + R"("}]})";
}

void checkRealCatalog(const fs::path& content) {
    const auto catalog = shuttle::loadCatalog(content);
    require(catalog.trust == shuttle::ContentTrustMode::reviewed,
            "The shipped content must load through the reviewed inventory");
    require(catalog.worlds.size() == 26, "Expected 26 worlds");
    require(catalog.plants.size() == 147, "Expected 147 plants");
    require(catalog.zombies.size() == 55, "Expected 55 zombies");
    require(catalog.levels.size() == 1809, "Expected 1809 levels");
    const auto summary = catalog.summary();
    require(summary.synthesized == 163, "Expected 163 synthesized levels");
    require(summary.vasebreaker == 45, "Expected 45 vasebreaker records");
    require(summary.synthesizedVasebreaker == 42, "Expected 42 synthesized vasebreaker records");
    const auto& first = catalog.levels.at("frontyard_1");
    require(first.sun == 150 && first.deck.at(0) == "sunflower", "First level content differs");
    require(first.waves.at(0).zombies.at(0).row == 0, "First wave spawn row differs");
}

void checkSunSources(const fs::path& content) {
    const auto native = content / "native";
    fs::create_directories(native);
    const std::string slot(64, 'b');
    write(native / "level_requirements.json", "[]");
    write(native / "entrypoints.json",
          std::string(R"json({"schema":1,"archive":"main.obb","summary":{},"levels":[)json") +
              sunEntrypoint("yard_1", "pkg_0001", 12, slot, "/objects/7") + "]}");

    const auto expectSunFailure = [&content](std::string_view detail) {
        expectFailure(content, "sun_droppers.json", detail);
    };

    const auto goodTable = sunTable("12", slot, "resolved", sunDropper("/objects/7"));
    write(native / "sun_droppers.json", goodTable);
    write(native / "source_manifest.json", sunManifest("12", slot));
    const auto good = loadFixture(content);
    const auto& cadence = good.sunCadences.at("yard_1");
    require(cadence.status == "resolved" && cadence.initialDelay == 2.0 && cadence.countdownMax == 12.0,
            "The shipped cadence was not read");
    require(good.entries.at("yard_1").sunDropperPointer == "/objects/7",
            "The entrypoint lost the dropper it declares");
    // An edited number cannot hide behind a self-consistent table: the manifest
    // keeps the value that was actually decoded from the archive.
    write(native / "sun_droppers.json", sunTable("12", slot, "resolved", sunDropper("/objects/7", "number", 6, 0.25)));
    expectSunFailure("carries values the archive does not");
    fs::remove(native / "source_manifest.json");
    expectFailure(content, "source_manifest.json", "no source manifest");
    // A digest made of the right number of arbitrary characters is not a pin.
    auto notHex = goodTable;
    notHex.replace(notHex.find(std::string(64, 'a')), 64, std::string(64, 'z'));
    write(native / "sun_droppers.json", notHex);
    expectSunFailure("not pinned");
    write(native / "sun_droppers.json", goodTable);
    auto wrongDecoder = sunManifest("12", slot);
    const auto decoderTag = std::string(R"("decoder_sha256":")") + std::string(64, 'c');
    const auto decoderAt = wrongDecoder.find(decoderTag);
    require(decoderAt != std::string::npos, "The fixture manifest lost its decoder pin");
    wrongDecoder.replace(decoderAt, decoderTag.size(),
                         std::string(R"("decoder_sha256":")") + std::string(64, 'z'));
    write(native / "source_manifest.json", wrongDecoder);
    expectFailure(content, "source_manifest.json", "does not pin its decoder");
    auto wrongArchive = sunManifest("12", slot);
    const auto archiveAt = wrongArchive.find(R"("archive":"main.obb")");
    require(archiveAt != std::string::npos, "The fixture manifest lost its archive name");
    wrongArchive.replace(archiveAt, std::string(R"("archive":"main.obb")").size(),
                         R"("archive":"other.obb")");
    write(native / "source_manifest.json", wrongArchive);
    expectFailure(content, "source_manifest.json", "names another slot");
    write(native / "source_manifest.json", sunManifest("12", slot));
    write(native / "source_manifest.json", sunManifest("12", slot));
    write(native / "sun_droppers.json", goodTable);

    write(native / "sun_droppers.json", sunTable("13", slot, "resolved", sunDropper("/objects/7")));
    expectSunFailure("another document");
    write(native / "sun_droppers.json",
          sunTable("12", std::string(64, 'd'), "resolved", sunDropper("/objects/7")));
    expectSunFailure("slot digest");
    write(native / "sun_droppers.json", sunTable("12", slot, "resolved", sunDropper("/objects/9")));
    expectSunFailure("does not declare");
    write(native / "sun_droppers.json", sunTable("12", slot, "resolved", "[]"));
    expectSunFailure("needs exactly one dropper");
    write(native / "sun_droppers.json", sunTable("12", slot, "no_dropper_declared", "[]"));
    write(native / "source_manifest.json", sunManifest("12", slot, "no_dropper_declared", "[]"));
    expectSunFailure("ignores the dropper");
    // Status and candidates must agree before any locator is compared: a row that
    // hands over the declared dropper while saying "none" is self-contradictory,
    // not a matching pointer.
    write(native / "sun_droppers.json",
          sunTable("12", slot, "no_dropper_declared", sunDropper("/objects/7")));
    expectSunFailure("hides a dropper behind a no-dropper row");
    write(native / "sun_droppers.json", sunTable("12", slot, "unresolved", sunDropper("/objects/7")));
    write(native / "source_manifest.json", sunManifest("12", slot, "unresolved", "[]"));
    expectSunFailure("carries a candidate its chain never proved");
    write(native / "sun_droppers.json", sunTable("12", slot, "unresolved", "[]"));
    require(loadFixture(content).sunCadences.at("yard_1").status == "unresolved",
            "An unproven chain must stay loadable and unproven");
    // An ambiguous row can name no candidate: the open choice may sit elsewhere in
    // its chain, and the source ledger is what names it.
    write(native / "sun_droppers.json", sunTable("12", slot, "ambiguous", "[]"));
    write(native / "source_manifest.json", sunManifest("12", slot, "ambiguous", "[]"));
    require(loadFixture(content).sunCadences.at("yard_1").status == "ambiguous",
            "An open choice without a local candidate must stay loadable");
    // The two halves must agree on the state: a table that resolves a level the
    // manifest calls unresolved is edited, not read.
    write(native / "sun_droppers.json", goodTable);
    expectFailure(content, "source_manifest.json", "described as another state");
    write(native / "source_manifest.json", sunManifest("12", slot));
    write(native / "sun_droppers.json", sunTable("12", slot, "nearby", sunDropper("/objects/7")));
    expectSunFailure("unknown cadence status");
    write(native / "sun_droppers.json", sunTable("12", slot, "resolved", sunDropper("/objects/7", "number", -6)));
    expectSunFailure("negative cadence");
    write(native / "sun_droppers.json", sunTable("12", slot, "resolved", sunDropper("/objects/7", "string")));
    expectSunFailure("non numeric");
    auto unpinned = sunTable("12", slot, "resolved", sunDropper("/objects/7"));
    unpinned.replace(unpinned.find(std::string(64, 'a')), 64, std::string(8, 'a'));
    write(native / "sun_droppers.json", unpinned);
    expectSunFailure("not pinned");

    fs::remove_all(native);
}

void checkFixtures(const fs::path& fixtures) {
    fs::remove_all(fixtures);
    const auto content = fixtures / u8"\u5173\u5361";
    const auto level = content / "levels" / "yard_1.json";
    const auto duplicate = content / "levels" / "duplicate.json";
    fs::create_directories(level.parent_path());
    fs::remove(duplicate);
    write(content / "worlds.json", R"([{"id":"yard"}])");
    write(content / "plants.json", R"([{"id":"sunflower"}])");
    write(content / "zombies.json", R"([{"id":"basic"}])");
    write(level, validLevel);
    require(loadFixture(content).levels.size() == 1, "Fixture could not be read");

    fs::remove(content / "plants.json");
    expectFailure(content, "plants.json", "open");
    write(content / "plants.json", R"([{"id":"sunflower"}])");

    write(content / "worlds.json", R"([{"id":"other"}])");
    expectFailure(content, "yard_1.json", "world");
    write(content / "worlds.json", R"([{"id":"yard","unlock_after":"missing"}])");
    expectFailure(content, "worlds.json", "unlock_after");
    write(content / "worlds.json", R"([{"id":"yard"}])");

    write(content / "zombies.json", R"([{"id":"other"}])");
    expectFailure(content, "yard_1.json", "basic");
    write(content / "zombies.json", R"([{"id":"basic"}])");

    write(duplicate, validLevel);
    expectFailure(content, ".json", "duplicate level ID");
    fs::remove(duplicate);

    write(level, "{");
    expectFailure(content, "yard_1.json", "parse");

    std::string unknownSource(validLevel);
    unknownSource.replace(unknownSource.find("\"obb\""), 5, "\"obb-sytnh\"");
    write(level, unknownSource);
    expectFailure(content, "yard_1.json", "unknown level source 'obb-sytnh'");

    std::string multiRowLevel(validLevel);
    constexpr std::string_view singleSpawn = R"({"type":"basic","row":0})";
    multiRowLevel.replace(multiRowLevel.find(singleSpawn), singleSpawn.size(),
                          R"({"type":"basic","rows":[0,1]},"basic")");
    write(level, multiRowLevel);
    const auto multiRowCatalog = loadFixture(content);
    const auto& spawns = multiRowCatalog.levels.at("yard_1").waves.at(0).zombies;
    require(spawns.at(0).rows == std::vector<int>{0, 1}, "Explicit lanes were lost");
    require(spawns.at(1).type == "basic" && !spawns.at(1).row, "Short spawn format was lost");
    write(level, validLevel);

    checkSunSources(content);
}

}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "Expected real content and fixture directories");
        checkRealCatalog(fs::path(argv[1]));
        checkFixtures(fs::path(argv[2]));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
