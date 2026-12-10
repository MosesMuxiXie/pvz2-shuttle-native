// A level, its required modules and its archive entry are three separate tables
// produced by three separate passes. When they disagree the loader must stop and
// name the level and the field: silently trusting one of them is how a rename or a
// re-export re-points a level without anyone noticing.

#include "catalog.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

json readJson(const fs::path& path) {
    std::ifstream input(path);
    require(static_cast<bool>(input), "Cannot read " + path.string());
    json document;
    input >> document;
    return document;
}

void writeJson(const fs::path& path, const json& document) {
    std::ofstream output(path);
    output << document.dump();
}

json only(const json& rows, const std::string& id) {
    const auto row = std::ranges::find_if(rows, [&id](const auto& value) {
        return value.is_object() && value.value("id", std::string{}) == id;
    });
    require(row != rows.end(), "Fixture row is missing: " + id);
    return *row;
}

std::string rejected(const fs::path& workspace) {
    try {
        (void)shuttle::loadCatalog(workspace, shuttle::ContentTrustMode::fixture);
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "Expected content and fixture directories");
        const auto content = fs::path(argv[1]);
        const auto fixture = fs::path(argv[2]);
        std::error_code ignored;
        fs::remove_all(fixture, ignored);
        fs::create_directories(fixture / "levels");
        fs::create_directories(fixture / "native");
        for (const auto* name : {"worlds.json", "plants.json", "zombies.json"}) {
            fs::copy_file(content / name, fixture / name, fs::copy_options::overwrite_existing);
        }
        const auto levelPath = fixture / "levels" / "frontyard_1.json";
        fs::copy_file(content / "levels" / "frontyard_1.json", levelPath, fs::copy_options::overwrite_existing);
        const auto levelJson = readJson(levelPath);

        const auto entries = readJson(content / "native" / "entrypoints.json");
        const auto requirements = readJson(content / "native" / "level_requirements.json");
        const auto entry = only(entries.at("levels"), "frontyard_1");
        const auto requirement = only(requirements, "frontyard_1");

        const auto writeTables = [&](const json& entryRow, const json& requirementRow) {
            auto levelTable = entries;
            levelTable["levels"] = json::array({entryRow});
            writeJson(fixture / "native" / "entrypoints.json", levelTable);
            writeJson(fixture / "native" / "level_requirements.json", json::array({requirementRow}));
        };
        const auto expect = [&](const json& entryRow, const json& requirementRow, const json& level,
                                const std::string& what) {
            writeJson(levelPath, level);
            writeTables(entryRow, requirementRow);
            const auto message = rejected(fixture);
            require(!message.empty(), "A contradictory fixture was accepted: " + what);
            require(message.find("frontyard_1") != std::string::npos,
                    "The refusal for " + what + " does not name the level: " + message);
            return message;
        };

        // Baseline: the same rows, unchanged, must load.
        writeJson(levelPath, levelJson);
        writeTables(entry, requirement);
        require(shuttle::loadCatalog(fixture, shuttle::ContentTrustMode::fixture).entries.size() == 1, "The honest fixture was rejected");

        auto duplicate = entries;
        duplicate["levels"] = json::array({entry, entry});
        writeJson(fixture / "native" / "entrypoints.json", duplicate);
        writeJson(fixture / "native" / "level_requirements.json", json::array({requirement}));
        writeJson(levelPath, levelJson);
        require(!rejected(fixture).empty(), "Two entrypoint records for one level were accepted");

        {
            auto bad = entry;
            bad["package"] = "pkg_0001";
            const auto message = expect(bad, requirement, levelJson, "a renamed package");
            require(message.find("pkg_0001") != std::string::npos,
                    "The refusal does not quote the contradicting package: " + message);
        }
        {
            auto bad = entry;
            bad["document"] = 17;
            (void)expect(bad, requirement, levelJson, "a different document index");
        }
        {
            auto bad = entry;
            bad["slot_sha256"] = std::string(64, 'z');
            (void)expect(bad, requirement, levelJson, "a non-hex slot digest");
        }
        {
            auto bad = entry;
            bad["payload_length"] = bad.at("slot_length").get<std::uint64_t>() + 1;
            (void)expect(bad, requirement, levelJson, "a payload longer than its slot");
        }
        {
            auto bad = entry;
            bad["release"] = "obb-synth";
            bad["synthetic"] = true;
            (void)expect(bad, requirement, levelJson, "a release label that contradicts the level");
        }
        {
            auto bad = entry;
            bad["archive_path"] = "PACKAGES/LEVELS/YOURHOUSE1.BIN";
            (void)expect(bad, requirement, levelJson, "an entry that is not an RTON document");
        }
        {
            auto badLevel = levelJson;
            badLevel["extra"]["package"] = "pkg_0002";
            const auto message = expect(entry, requirement, badLevel, "a level that left its package");
            require(message.find("pkg_0002") != std::string::npos,
                    "The refusal does not quote the level's package: " + message);
        }
        // Same slot digest, different bytes: the payload digest and the document
        // bounds must still be compared, or a re-export can swap the document body
        // while keeping the slot checksum.
        {
            auto bad = entry;
            bad["payload_sha256"] = std::string(64, 'a');
            const auto message = expect(bad, requirement, levelJson, "a payload digest that moved");
            require(message.find("document bounds") != std::string::npos,
                    "The refusal does not name the document bounds: " + message);
        }
        {
            auto bad = entry;
            bad["payload_length"] = 1;
            (void)expect(bad, requirement, levelJson, "a truncated payload length");
        }
        {
            auto bad = entry;
            bad["slot_length"] = bad.at("slot_length").get<std::uint64_t>() + 4096;
            (void)expect(bad, requirement, levelJson, "a slot longer than the requirement slot");
        }
        {
            auto bad = entry;
            bad["archive_path"] = "PACKAGES/LEVELS/YOURHOUSE2.RTON";
            (void)expect(bad, requirement, levelJson, "another RTON document in the same archive");
        }
        {
            const auto message = [&] {
                writeJson(levelPath, levelJson);
                writeTables(entry, requirement);
                writeJson(fixture / "native" / "level_requirements.json", json::array({requirement, requirement}));
                return rejected(fixture);
            }();
            require(!message.empty(), "Two requirement records for one level were accepted");
            require(message.find("two requirement records") != std::string::npos,
                    "The refusal does not name the duplicate requirement: " + message);
        }

        {
            auto bad = requirement;
            bad["document"] = 4;
            (void)expect(entry, bad, levelJson, "requirements pointing at another document");
        }

        // No entrypoint table at all: loading still works, but no level can claim a
        // verified source, so mechanism stays false and the table stays empty.
        writeJson(levelPath, levelJson);
        fs::remove(fixture / "native" / "entrypoints.json");
        writeJson(fixture / "native" / "level_requirements.json", json::array({requirement}));
        const auto degraded = shuttle::loadCatalog(fixture, shuttle::ContentTrustMode::fixture);
        require(degraded.entries.empty(), "A missing entrypoint table invented entries");
        const auto support = shuttle::inspectLevelSupport(degraded.levels.at("frontyard_1"), degraded);
        require(!support.mechanism, "A level without a source entry claimed mechanism");

        // A requirement that only asks for an implemented module still cannot claim
        // the module runs without a verified entry behind it.
        {
            auto minimal = requirement;
            minimal["modules"] = json::array({"seed_bank"});
            minimal["declared"] =
                json::array({json{{"status", "resolved"}, {"tag", "seed_bank"}, {"alias", "SeedBank"}}});
            minimal["unresolved"] = json::array();
            writeJson(levelPath, levelJson);
            writeTables(entry, minimal);
            fs::remove(fixture / "native" / "entrypoints.json");
            writeJson(fixture / "native" / "level_requirements.json", json::array({minimal}));
            const auto catalog = shuttle::loadCatalog(fixture, shuttle::ContentTrustMode::fixture);
            const auto support = shuttle::inspectLevelSupport(catalog.levels.at("frontyard_1"), catalog);
            require(!support.mechanism, "An implemented-only requirement claimed mechanism without an entry");
            require(std::ranges::find(support.unsupported, std::string("source-entry:missing")) !=
                        support.unsupported.end(),
                    "The missing entry did not appear as an unsupported reason");
        }

        // The file block is provenance: a truncated range, a malformed digest or a
        // missing block degrades the level instead of silently trusting it.
        {
            writeJson(levelPath, levelJson);
            writeTables(entry, requirement);
            const auto checkIssue = [&](json requirementRow, const std::string& issue, const std::string& what) {
                writeTables(entry, requirementRow);
                writeJson(fixture / "native" / "level_requirements.json", json::array({requirementRow}));
                const auto catalog = shuttle::loadCatalog(fixture, shuttle::ContentTrustMode::fixture);
                const auto support = shuttle::inspectLevelSupport(catalog.levels.at("frontyard_1"), catalog);
                require(!support.mechanism, "A " + what + " still claimed mechanism");
                require(std::ranges::find(support.unsupported, issue) != support.unsupported.end(),
                        "The " + what + " did not name '" + issue + "'");
            };
            auto truncated = requirement;
            truncated["source"]["file"]["length"] = 1;
            checkIssue(truncated, "source-file:range", "truncated file range");

            auto badDigest = requirement;
            badDigest["source"]["file"]["sha256"] = std::string(64, 'z');
            checkIssue(badDigest, "source-file:digest", "malformed file digest");

            auto noFile = requirement;
            noFile["source"].erase("file");
            checkIssue(noFile, "source-file:missing", "missing file block");

            // A well-formed digest that covers different bytes is still a different
            // document: the file block has to name the payload it vouches for.
            auto wrongDigest = requirement;
            auto swapped = wrongDigest["source"]["payload_sha256"].get<std::string>();
            swapped[0] = swapped[0] == '0' ? '1' : '0';
            wrongDigest["source"]["file"]["sha256"] = swapped;
            checkIssue(wrongDigest, "source-file:identity", "file digest that moved");

            // A shifted range can still cover the payload; covering is not identity.
            // The outer block is hashed over the aligned slot; the inner block must
            // still declare archive-file, or it is not provenance for the payload.
            auto wrongScope = requirement;
            wrongScope["source"]["file"]["hash_scope"] = "aligned-slot";
            checkIssue(wrongScope, "source-file:scope", "file scope that names the slot");

            auto shifted = requirement;
            shifted["source"]["file"]["offset"] =
                shifted["source"]["file"]["offset"].get<std::uint64_t>() - 1;
            shifted["source"]["file"]["length"] =
                shifted["source"]["file"]["length"].get<std::uint64_t>() + 2;
            checkIssue(shifted, "source-file:identity", "shifted file range");
        }

        std::cout << "entrypoints=duplicate,package,document,digest,length,payload,slot,archive,requirement,release,path,missing\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
