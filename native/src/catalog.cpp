#include "catalog.hpp"
#include "canonical_sources.hpp"
#include "sha256.hpp"

#include "module_contracts.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace shuttle {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

json readJson(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open file");
    }
    return json::parse(input);
}

template <typename Decode>
auto readDefinition(const fs::path& path, Decode decode) {
    try {
        return decode(readJson(path));
    } catch (const std::exception& error) {
        throw std::runtime_error(utf8Path(path) + ": " + error.what());
    }
}

const json& nonEmptyArray(const json& value, std::string_view label) {
    if (!value.is_array() || value.empty()) {
        throw std::runtime_error(std::string(label) + " must be a non-empty array");
    }
    return value;
}

std::string readId(const json& value, std::string_view label) {
    auto id = value.get<std::string>();
    if (id.empty()) {
        throw std::runtime_error(std::string(label) + " must not be empty");
    }
    return id;
}

int clampedInt(const json& object, const char* key, int minimum, int maximum) {
    // Shipped boss records carry some out-of-range column hints; clamping keeps
    // the summon playable instead of rejecting the whole level.
    const auto found = object.find(key);
    if (found == object.end()) {
        return minimum;
    }
    long long value = minimum;
    if (found->is_number()) {
        value = static_cast<long long>(found->get<double>());
    } else if (found->is_string()) {
        try {
            value = std::stoll(found->get<std::string>());
        } catch (const std::exception&) {
            value = minimum;
        }
    }
    return static_cast<int>(std::clamp<long long>(value, minimum, maximum));
}

int memberInt(const json& object, const char* key, int minimum, int maximum) {
    const auto found = object.find(key);
    if (found == object.end()) {
        return minimum;
    }
    if (!found->is_number_integer() && !found->is_number_unsigned()) {
        throw std::runtime_error(std::string(key) + " must be an integer");
    }
    const auto value = found->get<long long>();
    if (value < minimum || value > maximum) {
        throw std::runtime_error(std::string(key) + " is outside " + std::to_string(minimum) + ".." +
                                 std::to_string(maximum));
    }
    return static_cast<int>(value);
}

int readInt(const json& value, std::string_view label, int minimum = 0) {
    if (value.is_number_integer()) {
        const auto numeric = value.get<double>();
        if (numeric >= minimum && numeric <= std::numeric_limits<int>::max()) {
            return static_cast<int>(numeric);
        }
    }
    throw std::runtime_error(std::string(label) + " must be an integer in range");
}

Catalog::Registry readRegistry(const fs::path& path) {
    return readDefinition(path, [](json data) {
        nonEmptyArray(data, "registry");
        Catalog::Registry registry;
        for (auto& item : data) {
            auto id = readId(item.at("id"), "registry ID");
            if (!registry.emplace(id, std::move(item)).second) {
                throw std::runtime_error("duplicate registry ID '" + id + "'");
            }
        }
        return registry;
    });
}

void requireReference(const Catalog::Registry& registry, const std::string& id,
                      std::string_view kind) {
    if (!registry.contains(id)) {
        throw std::runtime_error("unknown " + std::string(kind) + " '" + id + "'");
    }
}

void validateWorldUnlocks(const Catalog::Registry& worlds, const fs::path& path) {
    for (const auto& [id, definition] : worlds) {
        const auto after = definition.find("unlock_after");
        if (after == definition.end() || after->is_null()) {
            continue;
        }
        if (!after->is_string() || !worlds.contains(after->get_ref<const std::string&>())) {
            throw std::runtime_error(utf8Path(path) + ": invalid unlock_after for world '" +
                                     id + "': " + after->dump());
        }
    }
}

LevelDefinition decodeLevel(json data, const Catalog& catalog) {
    LevelDefinition level;
    level.id = readId(data.at("id"), "level ID");
    level.world = readId(data.at("world"), "world ID");
    requireReference(catalog.worlds, level.world, "world");
    level.index = readInt(data.at("index"), "index", 1);
    level.title = data.at("title").get<std::string>();
    level.sun = readInt(data.at("sun"), "sun");
    level.flags = readInt(data.at("flags"), "flags");
    level.seedBank = readInt(data.at("seed_bank"), "seed_bank", 1);
    for (const auto& entry : nonEmptyArray(data.at("deck"), "deck")) {
        auto id = readId(entry, "plant ID");
        requireReference(catalog.plants, id, "plant");
        level.deck.push_back(std::move(id));
    }
    for (const auto& entry : nonEmptyArray(data.at("waves"), "waves")) {
        WaveDefinition wave;
        wave.delay = entry.at("delay").get<double>();
        if (!std::isfinite(wave.delay) || wave.delay < 0) {
            throw std::runtime_error("wave delay must be finite and nonnegative");
        }
        wave.flag = entry.at("flag").get<bool>();
        if (const auto amount = entry.find("additional_plantfood"); amount != entry.end()) {
            wave.additionalPlantfood = readInt(*amount, "additional_plantfood");
        }
        const auto& zombies = entry.at("zombies");
        if (!zombies.is_array()) {
            throw std::runtime_error("wave zombies must be an array");
        }
        for (const auto& zombie : zombies) {
            ZombieSpawn spawn;
            spawn.type = readId(zombie.is_string() ? zombie : zombie.at("type"), "zombie ID");
            requireReference(catalog.zombies, spawn.type, "zombie");
            if (zombie.contains("row") && !zombie.at("row").is_null()) {
                spawn.row = readInt(zombie.at("row"), "zombie row");
            }
            if (zombie.contains("rows") && !zombie.at("rows").is_null()) {
                const auto& rows = zombie.at("rows");
                if (!rows.is_array()) {
                    throw std::runtime_error("zombie rows must be an array");
                }
                for (const auto& row : rows) {
                    spawn.rows.push_back(readInt(row, "zombie row"));
                }
            }
            wave.zombies.push_back(std::move(spawn));
        }
        level.waves.push_back(std::move(wave));
    }
    level.extra = std::move(data.at("extra"));
    level.source = readId(level.extra.at("source"), "level source");
    if (level.source != "obb" && level.source != "obb-synth" && level.source != "original") {
        throw std::runtime_error("unknown level source '" + level.source + "'");
    }
    if (level.source == "original") {
        // A level this build designs itself is not imported from a package, so it has no
        // archive identity to name; the file it came from is its identity.
        level.original = true;
        level.package = readId(level.extra.value("package", std::string("local")), "level package");
        level.stage = level.extra.value("stage", std::string("native"));
    } else {
        level.package = readId(level.extra.at("package"), "level package");
        level.stage = level.extra.at("stage").get<std::string>();
    }
    level.vasebreaker = level.extra.value("vasebreaker", false);
    return level;
}

}

bool sameDigest(std::string_view left, std::string_view right) {
    return left.size() == right.size() &&
           std::ranges::equal(left, right, [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
           });
}

std::string utf8Path(const fs::path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}


// Every file the catalog consumes goes through one review, so the shipped bytes
// (not just the sidecar that describes them) have to match the compiled-in
// inventory. A development fixture opts out explicitly; it can never claim a
// mechanism because inspectLevelSupport reports the mode as unsupported.
struct ContentReview {
    fs::path root;
    ContentTrustMode mode;
    std::unordered_map<std::string, std::string> digests;

    ContentReview(fs::path contentRoot, ContentTrustMode trust)
        : root(normalizeRoot(std::move(contentRoot))), mode(trust) {
        const auto inventory = root / "native" / "artifacts.json";
        if (!fs::exists(inventory)) {
            if (mode == ContentTrustMode::reviewed) {
                throw std::runtime_error(utf8Path(inventory) +
                                         ": the reviewed content inventory is missing");
            }
            return;
        }
        // The reviewed digests are compiled into the binary, so editing a table and
        // its manifest together still fails until the header is regenerated. The
        // opt-out skips the anchor (a fixture tree is not the reviewed one) but the
        // role contract below still applies to whatever inventory it does have.
        if (mode == ContentTrustMode::reviewed &&
            !sameDigest(sha256OfFile(inventory), shuttle::canonical::kInventorySha256)) {
            throw std::runtime_error(utf8Path(inventory) +
                                     ": this is not the reviewed artifact inventory");
        }
        const auto pin = [this](const fs::path& path, std::string_view expected,
                                std::string_view message) {
            if (fs::exists(path) && !sameDigest(sha256OfFile(path), expected)) {
                throw std::runtime_error(utf8Path(path) + ": " + std::string(message));
            }
        };
        if (mode == ContentTrustMode::reviewed) {
            pin(root / "native" / "sun_droppers.json", shuttle::canonical::kSunDroppersSha256,
                "this is not the reviewed sun cadence table");
            pin(root / "native" / "source_manifest.json", shuttle::canonical::kSourceManifestSha256,
                "this is not the reviewed source manifest");
        }
        const auto document = json::parse(std::ifstream(inventory, std::ios::binary));
        for (const auto& row : document.at("files")) {
            digests.emplace(row.at("path").get<std::string>(), row.at("sha256").get<std::string>());
        }
        checkRoles(document, inventory);
        if (mode == ContentTrustMode::reviewed) {
            // A listed file is a required file. Waiting until something happens to read
            // it lets a caller delete an optional-looking table (plantfood.json) and still
            // load the rest as "reviewed" (W9-02), so the whole set is checked up front.
            verifyEveryListedFile();
        }
    }

    // The root is used to derive inventory keys, so a bare "content" from the current
    // directory must become a path with a real parent before it is used (W9-01: the old
    // code asked absolute() for the empty parent of a relative root and refused to load).
    static fs::path normalizeRoot(fs::path path) {
        std::error_code error;
        const auto absolute = fs::absolute(path, error);
        if (error) {
            throw std::runtime_error(utf8Path(path) + ": cannot resolve the content root");
        }
        auto normalized = absolute.lexically_normal();
        if (normalized.filename().empty()) {
            normalized = normalized.parent_path();
        }
        return normalized;
    }

    void verifyEveryListedFile() const {
        std::vector<std::string> names;
        names.reserve(digests.size());
        for (const auto& [name, digest] : digests) {
            (void)digest;
            names.push_back(name);
        }
        // Sorted so a broken tree always reports the same file first.
        std::ranges::sort(names);
        for (const auto& name : names) {
            // Only the content tree is required at run time (the decoder row is tooling
            // evidence an installed copy does not carry), and only its tables are checked
            // here: the 1,809 level files are enumerated from disk on every load and their
            // bytes are checked as they are parsed.
            if (!name.starts_with("content/") || name.starts_with("content/levels/")) {
                continue;
            }
            const auto path = root.parent_path() / fs::path(name);
            std::error_code error;
            if (!fs::exists(path, error)) {
                throw std::runtime_error(utf8Path(path) +
                                         ": the reviewed content is missing a listed file");
            }
            // Presence is checked for every listed file; bytes are checked when the file
            // is read, and every table plus every level the session touches is read. Doing
            // the hashes here as well would re-read the whole tree (most of it one table)
            // once per catalog load without catching anything the read path misses.
        }
    }

    // The inventory is also a contract: a role has to name the file it stands for,
    // otherwise swapping two roles would still load as long as every digest is
    // internally consistent (W8-03).
    static void checkRoles(const json& document, const fs::path& inventory) {
        static const std::map<std::string, std::string> required = {
            {"plants", "content/plants.json"},
            {"zombies", "content/zombies.json"},
            {"almanac", "content/almanac.json"},
            {"worlds", "content/worlds.json"},
            {"worldmap", "content/worldmap.json"},
            {"fusions", "content/fusions.json"},
            {"garden", "content/garden.json"},
            {"minigames", "content/minigames.json"},
            {"news", "content/news.json"},
            {"shop", "content/shop.json"},
            {"stars", "content/stars.json"},
            {"curated_level", "content/native/frontyard_1.json"},
            {"plantfood", "content/native/plantfood.json"},
            {"vases", "content/native/vases.json"},
            {"bosses", "content/native/bosses.json"},
            {"railcarts", "content/native/railcarts.json"},
            {"waves", "content/native/waves.json"},
            {"sun_droppers", "content/native/sun_droppers.json"},
            {"source_manifest", "content/native/source_manifest.json"},
            {"level_requirements", "content/native/level_requirements.json"},
            {"entrypoints", "content/native/entrypoints.json"},
            {"capabilities", "content/native/capabilities.json"},
            {"decoder", "docs/evidence/obb/rton_decode.py"},
        };
        std::map<std::string, std::string> seen;
        for (const auto& row : document.at("files")) {
            const auto role = row.at("role").get<std::string>();
            const auto path = row.at("path").get<std::string>();
            if (role == "original_levels") {
                // This build's own levels are shipped as files, so the role has to name a
                // file under content/original/ rather than an archive member.
                if (path.rfind("content/original/", 0) != 0 || path.size() < 5 ||
                    path.substr(path.size() - 5) != ".json") {
                    throw std::runtime_error(utf8Path(inventory) +
                                             ": original level role points at '" + path + "'");
                }
                continue;
            }
            if (role == "levels") {
                if (path.rfind("content/levels/", 0) != 0 || path.size() < 5 ||
                    path.substr(path.size() - 5) != ".json") {
                    throw std::runtime_error(utf8Path(inventory) + ": level role points at '" + path + "'");
                }
                continue;
            }
            const auto expected = required.find(role);
            if (expected == required.end()) {
                throw std::runtime_error(utf8Path(inventory) + ": names an unknown role '" + role + "'");
            }
            if (path != expected->second) {
                throw std::runtime_error(utf8Path(inventory) + ": role '" + role +
                                         "' does not point at " + expected->second);
            }
            if (!seen.emplace(role, path).second) {
                throw std::runtime_error(utf8Path(inventory) + ": role '" + role + "' is listed twice");
            }
        }
        for (const auto& [role, path] : required) {
            if (!seen.contains(role)) {
                throw std::runtime_error(utf8Path(inventory) + ": the inventory does not list role '" +
                                         role + "'");
            }
        }
    }

    [[nodiscard]] std::string key(const fs::path& path) const {
        std::error_code error;
        const auto full = fs::absolute(path, error);
        if (error) {
            throw std::runtime_error(utf8Path(path) + ": cannot resolve the file");
        }
        const auto relative = fs::relative(full, root.parent_path(), error);
        if (error || relative.empty()) {
            throw std::runtime_error(utf8Path(path) + ": cannot relate the file to the content root");
        }
        return relative.generic_string();
    }

    [[nodiscard]] std::string bytesOf(const fs::path& path) const {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            throw std::runtime_error(utf8Path(path) + ": cannot open file");
        }
        std::string bytes((std::istreambuf_iterator<char>(input)),
                          std::istreambuf_iterator<char>());
        if (mode == ContentTrustMode::reviewed) {
            const auto name = key(path);
            const auto found = digests.find(name);
            if (found == digests.end()) {
                throw std::runtime_error(utf8Path(path) +
                                         ": reads a file the reviewed inventory does not list");
            }
            if (!sameDigest(sha256OfBytes(bytes), found->second)) {
                throw std::runtime_error(utf8Path(path) +
                                         ": bytes differ from the reviewed inventory");
            }
        }
        return bytes;
    }

    [[nodiscard]] json read(const fs::path& path) const { return json::parse(bytesOf(path)); }

    void verify(const fs::path& path) const { (void)bytesOf(path); }
};

template <typename Decode>
auto readDefinition(const ContentReview& review, const fs::path& path, Decode decode) {
    try {
        return decode(review.read(path));
    } catch (const std::exception& error) {
        // The review already names the file it refused; repeating it reads as a bug.
        const auto message = std::string(error.what());
        const auto prefix = utf8Path(path);
        if (message.rfind(prefix, 0) == 0) {
            throw;
        }
        throw std::runtime_error(prefix + ": " + message);
    }
}

Catalog::Registry readRegistry(const ContentReview& review, const fs::path& path) {
    return readDefinition(review, path, [](json data) {
        nonEmptyArray(data, "registry");
        Catalog::Registry registry;
        for (auto& item : data) {
            auto id = readId(item.at("id"), "registry ID");
            if (!registry.emplace(id, std::move(item)).second) {
                throw std::runtime_error("duplicate registry ID '" + id + "'");
            }
        }
        return registry;
    });
}

LevelDefinition loadLevelDefinition(const fs::path& path, const Catalog& catalog) {
    return readDefinition(path, [&catalog](json data) { return decodeLevel(std::move(data), catalog); });
}

LevelDefinition loadLevelDefinition(const ContentReview& review, const fs::path& path,
                                   const Catalog& catalog) {
    return readDefinition(review, path,
                          [&catalog](json data) { return decodeLevel(std::move(data), catalog); });
}

const LevelDefinition* Catalog::findLevel(const std::string& id) const {
    if (const auto level = levels.find(id); level != levels.end()) {
        return &level->second;
    }
    if (const auto level = originalLevels.find(id); level != originalLevels.end()) {
        return &level->second;
    }
    return nullptr;
}

const LevelDefinition& Catalog::firstBattleLevel() const {
    if (curatedFirst.has_value()) {
        return *curatedFirst;
    }
    return levels.at("frontyard_1");
}

Catalog loadCatalog(const fs::path& contentRoot, ContentTrustMode mode) {
    Catalog catalog;
    catalog.trust = mode;
    const ContentReview review(contentRoot, mode);
    catalog.plants = readRegistry(review, contentRoot / "plants.json");
    const auto abilitiesPath = contentRoot / "native" / "plantfood.json";
    if (fs::exists(abilitiesPath)) {
        const auto abilities = readRegistry(review, abilitiesPath);
        for (const auto& [id, ability] : abilities) {
            if (!catalog.plants.contains(id)) {
                throw std::runtime_error(utf8Path(abilitiesPath) + ": unknown plant '" + id + "'");
            }
            catalog.plants.at(id)["plantfood_ability"] = ability;
        }
    }
    catalog.zombies = readRegistry(review, contentRoot / "zombies.json");
    const auto worldsPath = contentRoot / "worlds.json";
    catalog.worlds = readRegistry(review, worldsPath);
    validateWorldUnlocks(catalog.worlds, worldsPath);
    const auto levelRoot = contentRoot / "levels";
    if (!fs::is_directory(levelRoot)) {
        throw std::runtime_error(utf8Path(levelRoot) + ": cannot open level directory");
    }

    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(levelRoot)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            paths.push_back(entry.path());
        }
    }
    if (paths.empty()) {
        throw std::runtime_error(utf8Path(levelRoot) + ": no level JSON files");
    }
    std::sort(paths.begin(), paths.end());
    for (const auto& path : paths) {
        auto level = loadLevelDefinition(review, path, catalog);
        const auto id = level.id;
        if (!catalog.levels.emplace(id, std::move(level)).second) {
            throw std::runtime_error(utf8Path(path) + ": duplicate level ID '" + id + "'");
        }
    }
    // Levels this build designs itself live beside the imported corpus, not inside it:
    // keeping them separate is what lets "one entry per level" stay a real invariant.
    const auto originalRoot = contentRoot / "original";
    if (fs::is_directory(originalRoot)) {
        std::vector<fs::path> originals;
        for (const auto& entry : fs::directory_iterator(originalRoot)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                originals.push_back(entry.path());
            }
        }
        std::sort(originals.begin(), originals.end());
        for (const auto& path : originals) {
            auto level = loadLevelDefinition(review, path, catalog);
            const auto id = level.id;
            if (!level.original) {
                throw std::runtime_error(utf8Path(path) +
                                         ": an original level must declare \"source\": \"original\"");
            }
            if (catalog.levels.contains(id) || !catalog.originalLevels.emplace(id, std::move(level)).second) {
                throw std::runtime_error(utf8Path(path) + ": duplicate level ID '" + id + "'");
            }
        }
    }
    // The curated first battle is shipped next to the rest of the native tables. It is
    // kept beside the imported corpus rather than replacing it, and every entry point
    // that opens "the first battle" reads it through firstBattleLevel().
    const auto curatedPath = contentRoot / "native" / "frontyard_1.json";
    if (fs::exists(curatedPath)) {
        catalog.curatedFirst = loadLevelDefinition(review, curatedPath, catalog);
    }
    // Vasebreaker layouts come from the original packages, so they live in a
    // separate overlay instead of being edited into every level file.
    const auto layoutsPath = contentRoot / "native" / "vases.json";
    if (fs::exists(layoutsPath)) {
        const auto layouts = readRegistry(review, layoutsPath);
        for (const auto& [id, entry] : layouts) {
            const auto level = catalog.levels.find(id);
            if (level == catalog.levels.end()) {
                throw std::runtime_error(utf8Path(layoutsPath) + ": unknown level '" + id + "'");
            }
            const auto layout = entry.find("vases");
            if (layout == entry.end() || !layout->is_array()) {
                throw std::runtime_error(utf8Path(layoutsPath) + ": layout for '" + id + "' must be an array");
            }
            level->second.extra["vases"] = *layout;
        }
    }
    // Cart columns and rail spans come from the shipped RailcartProperties,
    // generated into content/native/railcarts.json by tools/generate_railcarts.py.
    const auto railcartsPath = contentRoot / "native" / "railcarts.json";
    if (fs::exists(railcartsPath)) {
        for (const auto& entry : readRegistry(review, railcartsPath)) {
            const auto& id = entry.first;
            if (!catalog.levels.contains(id)) {
                throw std::runtime_error(utf8Path(railcartsPath) + ": unknown level '" + id + "'");
            }
            RailcartLayout layout;
            layout.unsupported = entry.second.value("unsupported", std::vector<std::string>{});
            if (!layout.unsupported.empty()) {
                catalog.railcarts.emplace(id, std::move(layout));
                continue;
            }
            const auto boardInt = [&](const json& value, const char* key, int maximum) {
                const auto field = value.find(key);
                if (field == value.end() || !field->is_number_integer() ||
                    field->get<long long>() < 0 || field->get<long long>() > maximum) {
                    throw std::runtime_error(utf8Path(railcartsPath) + ": invalid rail coordinate for '" + id + "'");
                }
                return field->get<int>();
            };
            for (const auto& cart : entry.second.at("carts")) {
                layout.carts.push_back({boardInt(cart, "col", 8), boardInt(cart, "row", 4)});
            }
            for (const auto& rail : entry.second.at("rails")) {
                auto start = boardInt(rail, "row_start", 4);
                auto end = boardInt(rail, "row_end", 4);
                if (end < start) {
                    std::swap(start, end);
                }
                layout.rails.push_back({boardInt(rail, "col", 8), start, end});
            }
            if (const auto approximate = entry.second.find("approximate");
                approximate != entry.second.end() && approximate->is_array()) {
                for (const auto& reason : *approximate) {
                    if (reason.is_string()) {
                        layout.approximate.push_back(reason.get<std::string>());
                    }
                }
            }
            catalog.railcarts.emplace(id, std::move(layout));
        }
    }

    // Module contracts say what the client does with each shipped tag; the audit
    // reads them instead of a hand-maintained allow list.
    const auto capabilitiesPath = contentRoot / "native" / "capabilities.json";
    if (fs::exists(capabilitiesPath)) {
        // Parse the bytes the review just hashed instead of reading the path again: a
        // second read could see a file the digest never covered (W9-05).
        catalog.capabilities = loadCapabilities(review.read(capabilitiesPath), capabilitiesPath);
    } else {
        catalog.capabilities = loadCapabilities(capabilitiesPath);
    }

    // Per-level module requirements come from the shipped packages, written by
    // tools/obb/level_requirements.py.
    const auto requirementsPath = contentRoot / "native" / "level_requirements.json";
    if (fs::exists(requirementsPath)) {
        const auto records = review.read(requirementsPath);
        if (!records.is_array()) {
            throw std::runtime_error(utf8Path(requirementsPath) + ": expected an array of level requirements");
        }
        for (const auto& record : records) {
            if (!record.is_object() || !record.contains("schema") || !record.at("schema").is_number_integer() ||
                record.at("schema") != 2) {
                throw std::runtime_error(utf8Path(requirementsPath) + ": expected requirement schema 2");
            }
            const auto id = record.at("id").get<std::string>();
            if (!catalog.levels.contains(id)) {
                throw std::runtime_error(utf8Path(requirementsPath) + ": unknown level '" + id + "'");
            }
            LevelRequirement requirement;
            for (const auto* field : {"modules", "declared", "unresolved"}) {
                if (!record.contains(field) || !record.at(field).is_array()) {
                    throw std::runtime_error(utf8Path(requirementsPath) + ": level '" + id +
                                             "' needs array field '" + field + "'");
                }
            }
            requirement.package = record.value("package", std::string{});
            requirement.document = record.value("document", -1);
            // Provenance: the digest must cover the document slot the packager
            // wrote, never the parse window (D02).
            const auto source = record.find("source");
            if (source == record.end() || !source->is_object()) {
                throw std::runtime_error(utf8Path(requirementsPath) + ": level '" + id +
                                         "' has no source block");
            }
            requirement.digest = source->value("sha256", std::string{});
            requirement.hashScope = source->value("hash_scope", std::string{});
            requirement.payloadDigest = source->value("payload_sha256", std::string{});
            const auto file = source->find("file");
            if (file == source->end() || !file->is_object()) {
                requirement.trustedSource = false;
                requirement.sourceIssue = "source-file:missing";
            } else {
                requirement.filePath = file->value("path", std::string{});
                requirement.fileOffset = file->value("offset", std::uint64_t{0});
                requirement.fileLength = file->value("length", std::uint64_t{0});
                requirement.fileDigest = file->value("sha256", std::string{});
                requirement.fileHashScope = file->value("hash_scope", std::string{});
            }
            requirement.offset = source->value("offset", std::uint64_t{0});
            requirement.length = source->value("length", std::uint64_t{0});
            requirement.payloadLength = source->value("payload_length", std::uint64_t{0});
            requirement.unresolvedCount = record.at("unresolved").size();

            // The file block must describe a range that can hold the payload; a
            // truncated or digest-less block is a legacy row, not provenance.
            if (requirement.trustedSource) {
                const auto hexDigest = [](const std::string& value) {
                    return value.size() == 64 &&
                           std::ranges::all_of(value, [](char c) {
                               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                                      (c >= 'A' && c <= 'F');
                           });
                };
                if (requirement.filePath.empty() ||
                    requirement.filePath.find(".RTON") == std::string::npos) {
                    requirement.trustedSource = false;
                    requirement.sourceIssue = "source-file:path";
                } else if (requirement.fileHashScope != "archive-file") {
                    // The outer block is hashed over the aligned slot; the inner block
                    // must say it covers the archive file, or it is not a provenance
                    // for the payload no matter how well the digest is formatted.
                    requirement.trustedSource = false;
                    requirement.sourceIssue = "source-file:scope";
                } else if (!hexDigest(requirement.fileDigest)) {
                    requirement.trustedSource = false;
                    requirement.sourceIssue = "source-file:digest";
                } else if (requirement.fileLength == 0 || requirement.payloadLength == 0 ||
                           requirement.payloadLength > requirement.fileLength ||
                           requirement.offset < requirement.fileOffset ||
                           requirement.offset + requirement.payloadLength >
                               requirement.fileOffset + requirement.fileLength) {
                    requirement.trustedSource = false;
                    requirement.sourceIssue = "source-file:range";
                } else if (requirement.fileOffset != requirement.offset ||
                           requirement.fileLength != requirement.payloadLength ||
                           !sameDigest(requirement.fileDigest, requirement.payloadDigest)) {
                    // A covering range is not an identity: the file block must name the
                    // same bytes the payload digest covers, else a shifted or re-digested
                    // block would still vouch for a document it never described.
                    requirement.trustedSource = false;
                    requirement.sourceIssue = "source-file:identity";
                }
            }
            for (const auto& declaration : record.at("declared")) {
                if (!declaration.is_object() || !declaration.contains("status") ||
                    !declaration.at("status").is_string()) {
                    throw std::runtime_error(utf8Path(requirementsPath) + ": invalid declaration for '" + id + "'");
                }
                if (declaration.at("status") == "resolved") {
                    ++requirement.declaredCount;
                    const auto tag = declaration.find("tag");
                    if (tag == declaration.end() || !tag->is_string() ||
                        std::ranges::find(record.at("modules"), *tag) == record.at("modules").end()) {
                        throw std::runtime_error(utf8Path(requirementsPath) + ": declaration tag missing from modules for '" + id + "'");
                    }
                } else if (declaration.at("status") != "null") {
                    ++requirement.unresolvedCount;
                }
            }
            const auto validDigest = [](const std::string& digest) {
                return digest.size() == 64 && std::ranges::all_of(digest, [](unsigned char c) {
                    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                });
            };
            if (requirement.hashScope != "aligned-slot" || !validDigest(requirement.digest) ||
                !validDigest(requirement.payloadDigest) || requirement.payloadLength == 0 ||
                requirement.payloadLength > requirement.length) {
                throw std::runtime_error(utf8Path(requirementsPath) + ": level '" + id +
                                         "' keeps an untrusted source digest");
            }
            if (const auto modules = record.find("modules"); modules != record.end() && modules->is_array()) {
                for (const auto& module : *modules) {
                    requirement.modules.push_back(module.get<std::string>());
                }
            }
            const auto [slot, inserted] = catalog.requirements.emplace(id, std::move(requirement));
            (void)slot;
            if (!inserted) {
                throw std::runtime_error(utf8Path(requirementsPath) + ": level '" + id +
                                         "' has two requirement records");
            }
        }
    }

    // Entrypoints bind a desktop level id to the archive document it came from.
    // tools/obb/entrypoints.py only joins evidence that already exists; the
    // loader refuses a record whose package, digest or release label disagrees
    // with the requirement table, so a rename cannot silently re-point a level.
    const auto entrypointsPath = contentRoot / "native" / "entrypoints.json";
    if (fs::exists(entrypointsPath)) {
        const auto document = review.read(entrypointsPath);
        if (!document.is_object() || !document.contains("levels") || !document.at("levels").is_array()) {
            throw std::runtime_error(utf8Path(entrypointsPath) + ": expected an object with a levels array");
        }
        const auto validDigest = [](const std::string& digest) {
            return digest.size() == 64 && std::ranges::all_of(digest, [](unsigned char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        };
        for (const auto& record : document.at("levels")) {
            if (!record.is_object()) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": every entrypoint must be an object");
            }
            const auto id = record.value("id", std::string{});
            if (!id.empty() && catalog.entries.contains(id)) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                         "' has two entrypoint records");
            }
            if (id.empty() || !catalog.levels.contains(id)) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": unknown level '" + id + "'");
            }
            LevelEntry entry;
            entry.package = record.value("package", std::string{});
            entry.document = record.value("document", 0);
            entry.archive = record.value("archive", std::string{});
            entry.archivePath = record.value("archive_path", std::string{});
            entry.release = record.value("release", std::string{});
            entry.slotDigest = record.value("slot_sha256", std::string{});
            entry.payloadDigest = record.value("payload_sha256", std::string{});
            entry.hashScope = record.value("hash_scope", std::string{});
            // name_key and stage may be null in a rebuilt record; keep them empty
            // rather than inventing a label.
            const auto textField = [&record](const char* key) {
                const auto found = record.find(key);
                return found != record.end() && found->is_string() ? found->get<std::string>()
                                                                   : std::string{};
            };
            entry.nameKey = textField("name_key");
            entry.stage = textField("stage");
            entry.offset = record.value("offset", std::uint64_t{0});
            entry.slotLength = record.value("slot_length", std::uint64_t{0});
            entry.payloadLength = record.value("payload_length", std::uint64_t{0});
            entry.synthetic = record.value("synthetic", false);
            if (entry.package.empty() || entry.archivePath.empty() || entry.document < 0) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                         "' has an incomplete archive identity");
            }
            if (entry.release != "obb" && entry.release != "obb-synth") {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                         "' has an unknown release '" + entry.release + "'");
            }
            if (entry.synthetic != (entry.release == "obb-synth")) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                         "' disagrees about being synthetic");
            }
            if (entry.hashScope != "aligned-slot" || !validDigest(entry.slotDigest) ||
                !validDigest(entry.payloadDigest) || entry.offset == 0 || entry.slotLength == 0 ||
                entry.payloadLength == 0 || entry.payloadLength > entry.slotLength) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                         "' keeps an untrusted slot digest");
            }
            if (entry.archive.empty() || entry.archivePath.ends_with("/") ||
                !entry.archivePath.ends_with(".RTON")) {
                throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                         "' names '" + entry.archivePath + "', which is not an RTON document");
            }
            if (const auto level = catalog.levels.find(id); level != catalog.levels.end()) {
                const auto shippedSource = level->second.extra.find("source");
                const auto sourceLabel = shippedSource != level->second.extra.end() && shippedSource->is_string()
                                             ? shippedSource->get<std::string>()
                                             : std::string{};
                if (!sourceLabel.empty() && (sourceLabel == "obb-synth") != entry.synthetic) {
                    throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                             "' says source '" + sourceLabel +
                                             "' but its entrypoint claims release '" + entry.release + "'");
                }
                if (const auto shipped = level->second.extra.find("package");
                    shipped != level->second.extra.end()) {
                    const auto label = shipped->is_string() ? shipped->get<std::string>() : std::string{};
                    if (!label.empty() && label != entry.package) {
                        throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                                 "' says package '" + label + "' but its entrypoint says '" +
                                                 entry.package + "'");
                    }
                }
            }
            if (const auto requirement = catalog.requirements.find(id);
                requirement != catalog.requirements.end()) {
                if (requirement->second.package != entry.package ||
                    requirement->second.digest != entry.slotDigest ||
                    requirement->second.offset != entry.offset) {
                    throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                             "' disagrees with its requirement provenance");
                }
                // Lengths, payload digest and archive path come from the same bytes,
                // so a re-export that keeps the slot digest cannot move the document.
                if (requirement->second.length != entry.slotLength ||
                    requirement->second.payloadLength != entry.payloadLength ||
                    requirement->second.payloadDigest != entry.payloadDigest ||
                    (!requirement->second.filePath.empty() &&
                     requirement->second.filePath != entry.archivePath)) {
                    throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                             "' disagrees with its requirement document bounds");
                }
                if (requirement->second.document >= 0 && requirement->second.document != entry.document) {
                    throw std::runtime_error(utf8Path(entrypointsPath) + ": level '" + id +
                                             "' points at document " + std::to_string(entry.document) +
                                             " but its requirements name document " +
                                             std::to_string(requirement->second.document));
                }
            }
            if (const auto modules = record.find("declared_modules");
                modules != record.end() && modules->is_array()) {
                for (const auto& declaration : *modules) {
                    if (declaration.value("tag", std::string{}) != "sun_dropper") {
                        continue;
                    }
                    const auto status = declaration.value("status", std::string{});
                    // Keep the state even when it proves nothing: an unknown
                    // declaration must not read as "this level declares none".
                    entry.sunDeclaration = status.empty() ? "unresolved" : status;
                    if (status != "resolved" || !declaration.contains("targets") ||
                        declaration.at("targets").size() != 1) {
                        continue;
                    }
                    const auto& target = declaration.at("targets").front();
                    entry.sunDropperDocument = target.value("document", -1);
                    entry.sunDropperPointer = target.value("pointer", std::string{});
                }
            }
            catalog.entries.emplace(id, std::move(entry));
        }
        if (catalog.entries.size() != catalog.levels.size()) {
            throw std::runtime_error(utf8Path(entrypointsPath) + ": " +
                                     std::to_string(catalog.levels.size() - catalog.entries.size()) +
                                     " level(s) have no entrypoint");
        }
    }

    // into content/native/bosses.json by tools/generate_boss_configs.py.
    const auto cadencePath = contentRoot / "native" / "sun_droppers.json";
    if (fs::exists(cadencePath)) {
        const auto document = review.read(cadencePath);
        const int schema = memberInt(document, "schema", 2, 2);
        static_cast<void>(schema);
        // A digest is not a pin unless it is the shape of a digest: sixty-four
        // arbitrary characters would otherwise pass as an archive identity.
        const auto isDigest = [](std::string_view value) {
            return value.size() == 64 &&
                   std::ranges::all_of(value, [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
        };
        const std::string digest = document.value("blob_sha256", std::string{});
        if (!isDigest(digest)) {
            throw std::runtime_error(utf8Path(cadencePath) + ": sun cadences are not pinned to the archive stream");
        }
        // The manifest is the second half of the pin: the values as they were read
        // from the archive, next to the locator they were read from. Without it the
        // table is only self-consistent, and an edited number would look shipped.
        const auto manifestPath = contentRoot / "native" / "source_manifest.json";
        if (!fs::exists(manifestPath)) {
            throw std::runtime_error(utf8Path(manifestPath) + ": the sun cadences have no source manifest");
        }
        const auto manifest = review.read(manifestPath);
        if (manifest.value("schema", 0) != 2) {
            throw std::runtime_error(utf8Path(manifestPath) + ": unknown manifest schema");
        }
        if (manifest.value("blob_sha256", std::string{}) != digest) {
            throw std::runtime_error(utf8Path(manifestPath) + ": the manifest names another archive than the cadences");
        }
        const std::string decoder = manifest.value("decoder_sha256", std::string{});
        if (!isDigest(decoder)) {
            throw std::runtime_error(utf8Path(manifestPath) + ": the manifest does not pin its decoder");
        }
        std::map<std::string, nlohmann::json> sources;
        for (const auto& source : manifest.at("entries")) {
            sources.emplace(source.at("id").get<std::string>(), source);
        }
        for (const auto& record : document.at("levels")) {
            const std::string id = record.at("id").get<std::string>();
            if (!catalog.levels.contains(id)) {
                throw std::runtime_error(utf8Path(cadencePath) + ": unknown level '" + id + "'");
            }
            // The row must describe the document the entrypoints ledger pinned,
            // not just any slot with the right digest length.
            const auto entry = catalog.entries.find(id);
            if (entry == catalog.entries.end()) {
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id + "' has no entrypoint");
            }
            if (record.value("document", -1) != entry->second.document) {
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                         "' points at another document than its entrypoint");
            }
            const std::string slot = record.value("slot_sha256", std::string{});
            if (slot != entry->second.slotDigest) {
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                         "' carries a slot digest its entrypoint does not");
            }
            SunCadence cadence;
            cadence.status = record.value("status", std::string{});
            if (cadence.status != "resolved" && cadence.status != "no_dropper_declared" &&
                cadence.status != "ambiguous" && cadence.status != "unresolved") {
                throw std::runtime_error(utf8Path(cadencePath) + ": unknown cadence status for '" + id + "'");
            }
            // Every level is described by the manifest, not only the ones that
            // resolved: "no dropper", "unresolved" and "open choice" are claims
            // about the archive too, and the two halves must agree on which.
            const auto source = sources.find(id);
            if (source == sources.end()) {
                throw std::runtime_error(utf8Path(manifestPath) + ": '" + id +
                                         "' has no source entry");
            }
            if (source->second.value("status", std::string{}) != cadence.status) {
                throw std::runtime_error(utf8Path(manifestPath) + ": '" + id +
                                         "' is described as another state by its source manifest");
            }
            // The status and the candidate list must agree before any locator is
            // compared: a matching pointer cannot excuse a row that says "no
            // dropper" while handing one over. An ambiguous row may carry no
            // candidate at all — the open choice can be elsewhere in its chain,
            // and the source ledger is where that alternative is named.
            const auto& candidates = record.at("droppers");
            if (cadence.status == "resolved" && candidates.size() != 1) {
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id + "' needs exactly one dropper");
            }
            if (cadence.status == "no_dropper_declared" && !candidates.empty()) {
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                         "' hides a dropper behind a no-dropper row");
            }
            if (cadence.status == "unresolved" && !candidates.empty()) {
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                         "' carries a candidate its chain never proved");
            }
            if (cadence.status == "resolved") {
                const auto& fields = candidates.front().at("fields");
                const auto shipped = [&](const char* key, const std::string& name) {
                    const auto& field = fields.at(name);
                    if (field.value("kind", std::string{}) != "number") {
                        throw std::runtime_error(utf8Path(cadencePath) + ": '" + id + "' has a non numeric " + key);
                    }
                    return field.at("value").get<double>();
                };
                cadence.initialDelay = shipped("InitialSunDropDelay", "initial_delay");
                cadence.countdownBase = shipped("SunCountdownBase", "countdown_base");
                cadence.countdownRange = shipped("SunCountdownRange", "countdown_range");
                cadence.increasePerSun = shipped("SunCountdownIncreasePerSun", "increase_per_sun");
                cadence.countdownMax = shipped("SunCountdownMax", "countdown_max");
                const auto& dropper = candidates.front();
                if (dropper.value("document", -1) != entry->second.sunDropperDocument ||
                    dropper.value("pointer", std::string{}) != entry->second.sunDropperPointer) {
                    throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                             "' reads a dropper the archive does not declare");
                }
                if (cadence.countdownMax < cadence.countdownBase) {
                    cadence.issue = "countdown-max-below-base";
                } else if (cadence.countdownBase < 0.0 || cadence.countdownRange < 0.0 || cadence.initialDelay < 0.0) {
                    throw std::runtime_error(utf8Path(cadencePath) + ": '" + id + "' has a negative cadence");
                }
                // Last gate: the values must be the ones the manifest recorded while
                // reading the archive. Without this the table is only self-consistent,
                // and an edited number would look shipped.
                const auto& recorded = source->second;
                const bool same_slot =
                    recorded.value("document", -1) == record.value("document", -1) &&
                    recorded.value("slot_sha256", std::string{}) == slot &&
                    recorded.value("archive", std::string{}) == entry->second.archive &&
                    recorded.value("archive_path", std::string{}) == entry->second.archivePath &&
                    recorded.at("offset").get<std::uint64_t>() == entry->second.offset &&
                    recorded.at("slot_length").get<std::uint64_t>() == entry->second.slotLength &&
                    recorded.at("payload_length").get<std::uint64_t>() == entry->second.payloadLength &&
                    recorded.value("payload_sha256", std::string{}) == entry->second.payloadDigest;
                if (!same_slot) {
                    throw std::runtime_error(utf8Path(manifestPath) + ": '" + id +
                                             "' names another slot than its entrypoint");
                }
                const auto& origins = recorded.at("candidates");
                if (origins.size() != 1) {
                    throw std::runtime_error(utf8Path(manifestPath) + ": '" + id +
                                             "' names another number of candidates than a resolved row has");
                }
                const auto& origin = origins.front();
                if (origin.value("document", -1) != dropper.value("document", -1) ||
                    origin.value("pointer", std::string{}) != dropper.value("pointer", std::string{})) {
                    throw std::runtime_error(utf8Path(manifestPath) + ": '" + id +
                                             "' names another dropper than the archive");
                }
                const auto& values = origin.at("values");
                const bool values_match =
                    values.at("initial_delay").get<double>() == cadence.initialDelay &&
                    values.at("countdown_base").get<double>() == cadence.countdownBase &&
                    values.at("countdown_range").get<double>() == cadence.countdownRange &&
                    values.at("increase_per_sun").get<double>() == cadence.increasePerSun &&
                    values.at("countdown_max").get<double>() == cadence.countdownMax;
                if (!values_match) {
                    throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                             "' carries values the archive does not");
                }
            }
            else if (!candidates.empty()) {
                // Two candidates share the alias. The entrypoints ledger keeps the
                // one it walked to, so it must be among them, not invented.
                const bool amongCandidates =
                    std::ranges::any_of(candidates, [&entry](const nlohmann::json& candidate) {
                        return candidate.value("document", -1) == entry->second.sunDropperDocument &&
                               candidate.value("pointer", std::string{}) == entry->second.sunDropperPointer;
                    });
                if (!amongCandidates) {
                    throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                             "' reads a dropper the archive does not declare");
                }
            }
            else if (cadence.status == "no_dropper_declared" &&
                 entry->second.sunDeclaration == "resolved") {
                // A walked chain with no candidate contradicts a ledger that reached
                // one: the row is not allowed to erase a dropper the archive declares.
                throw std::runtime_error(utf8Path(cadencePath) + ": '" + id +
                                         "' ignores the dropper its archive declares");
            }
            catalog.sunCadences.emplace(id, std::move(cadence));
        }
    }

    // Boss phases and summons come from the shipped Zomboss modules, generated
    // into content/native/bosses.json by tools/generate_boss_configs.py.
    const auto bossesPath = contentRoot / "native" / "bosses.json";
    if (fs::exists(bossesPath)) {
        const auto bosses = readRegistry(review, bossesPath);
        for (const auto& [id, entry] : bosses) {
            if (!catalog.levels.contains(id)) {
                throw std::runtime_error(utf8Path(bossesPath) + ": unknown level '" + id + "'");
            }
            BossDefinition definition;
            definition.id = id;
            definition.mech = entry.value("mech", std::string{});
            definition.spawnRow = clampedInt(entry, "spawn_row", 0, 4);
            definition.spawnColumn = clampedInt(entry, "spawn_column", 0, 8);
            definition.reservedColumns = clampedInt(entry, "reserved_columns", 0, 9);
            definition.deathRow = clampedInt(entry, "death_row", 0, 4);
            definition.deathColumn = clampedInt(entry, "death_column", 0, 8);
            const auto stages = entry.find("stages");
            if (stages == entry.end() || !stages->is_array() || stages->empty()) {
                throw std::runtime_error(utf8Path(bossesPath) + ": boss for '" + id + "' has no stages");
            }
            for (const auto& stage : *stages) {
                BossStage parsed;
                parsed.hitPoints = stage.value("hit_points", 0.0);
                if (!(parsed.hitPoints > 0.0)) {
                    throw std::runtime_error(utf8Path(bossesPath) + ": boss stage for '" + id + "' has no hit points");
                }
                parsed.animRate = stage.value("anim_rate", 1.0);
                parsed.stunTime = stage.value("stun_time", 0.0);
                parsed.idleMin = stage.value("idle_min", 1.0);
                parsed.idleMax = std::max(parsed.idleMin, stage.value("idle_max", parsed.idleMin));
                if (const auto summons = stage.find("summons"); summons != stage.end() && summons->is_array()) {
                    for (const auto& summon : *summons) {
                        BossSummon action;
                        const auto kind = summon.value("kind", std::string("drop"));
                        action.kind = kind == "wave" ? BossSummon::Kind::wave : BossSummon::Kind::drop;
                        action.weight = std::max(0.0, summon.value("weight", 1.0));
                        action.columnStart = clampedInt(summon, "column_start", 0, 8);
                        action.columnEnd = clampedInt(summon, "column_end", 0, 8);
                        if (action.columnEnd < action.columnStart) {
                            std::swap(action.columnStart, action.columnEnd);
                        }
                        action.minCount = std::max(1, memberInt(summon, "min_count", 1, 40));
                        action.maxCount = std::max(action.minCount, memberInt(summon, "max_count", action.minCount, 40));
                        if (const auto names = summon.find("zombies"); names != summon.end() && names->is_array()) {
                            for (const auto& name : *names) {
                                if (name.is_string()) {
                                    action.zombies.push_back(name.get<std::string>());
                                }
                            }
                        }
                        if (const auto weights = summon.find("zombie_weights");
                            weights != summon.end() && weights->is_array()) {
                            for (const auto& weight : *weights) {
                                action.zombieWeights.push_back(weight.is_number() ? weight.get<double>() : 1.0);
                            }
                        }
                        if (action.zombies.empty()) {
                            continue;
                        }
                        action.zombieWeights.resize(action.zombies.size(), 1.0);
                        action.spawnDelay = summon.value("spawn_delay", 0.0);
                        action.fallTime = summon.value("fall_time", 0.0);
                        parsed.summons.push_back(std::move(action));
                    }
                }
                definition.stages.push_back(std::move(parsed));
            }
            catalog.bosses.emplace(id, std::move(definition));
        }
    }
    return catalog;
}

CatalogSummary Catalog::summary() const {
    CatalogSummary result;
    for (const auto& [id, level] : levels) {
        const auto synthesized = level.source == "obb-synth";
        result.synthesized += synthesized;
        result.vasebreaker += level.vasebreaker;
        result.synthesizedVasebreaker += synthesized && level.vasebreaker;
    }
    return result;
}

std::map<std::string, ModuleContract> loadCapabilities(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return {};
    }
    return loadCapabilities(readJson(path), path);
}

std::map<std::string, ModuleContract> loadCapabilities(const json& document,
                                                       const std::filesystem::path& path) {
    std::map<std::string, ModuleContract> capabilities;
    const auto invalid = [&path](const std::string& detail) {
        return std::runtime_error(utf8Path(path) + ": " + detail);
    };
    if (!document.is_object() || document.value("schema", 0) != 1) {
        throw invalid("expected schema 1");
    }
    const auto contracts = document.find("contracts");
    if (contracts == document.end() || !contracts->is_object() || contracts->empty()) {
        throw invalid("expected a contracts object");
    }
    const auto allowed = [](const std::string& status) {
        return status == "implemented" || status == "partial" || status == "data_only" ||
               status == "unimplemented";
    };
    for (const auto& [tag, record] : contracts->items()) {
        if (tag.empty() || !record.is_object()) {
            throw invalid("every contract needs a tag and an object");
        }
        ModuleContract contract;
        contract.status = record.value("status", std::string{});
        // handler/activation/missing may be null when nothing runs.
        const auto text = [&record](const char* key) {
            const auto found = record.find(key);
            return found != record.end() && found->is_string() ? found->get<std::string>()
                                                               : std::string{};
        };
        contract.handler = text("handler");
        contract.activation = text("activation");
        contract.missing = text("missing");
        if (!allowed(contract.status)) {
            throw invalid("module '" + tag + "' has an unknown status '" + contract.status + "'");
        }
        if (contract.status == "implemented" && contract.handler.empty()) {
            throw invalid("module '" + tag + "' claims to be implemented without a handler");
        }
        if (const auto fields = record.find("fields");
            fields != record.end() && fields->is_array()) {
            for (const auto& field : *fields) {
                if (!field.is_string()) {
                    throw invalid("module '" + tag + "' has a non-string field name");
                }
                contract.fields.push_back(field.get<std::string>());
            }
        }
        // The registry is the authority: a declaration may describe a tag, but it
        // cannot invent a handler, a field the handler never reads, or a stronger
        // status than the client earned.
        const auto& registry = contractRules();
        const auto rule = registry.find(tag);
        if (rule == registry.end()) {
            throw invalid("module '" + tag + "' is not in the contract registry");
        }
        const auto status = parseContractStatus(contract.status);
        if (!statusWithin(status, rule->second.ceiling)) {
            throw invalid("module '" + tag + "' claims '" + contract.status +
                          "', stronger than its registry ceiling");
        }
        if (contract.handler != rule->second.handler) {
            throw invalid("module '" + tag + "' names handler '" + contract.handler +
                          "', the registered one is '" + rule->second.handler + "'");
        }
        // Unimplemented tags carry free-form prose; there is nothing to run, so the
        // only promise that matters is that no handler and no field were invented.
        if (rule->second.ceiling == ContractStatus::unimplemented) {
            if (!contract.handler.empty()) {
                throw invalid("module '" + tag + "' is unimplemented but names a handler");
            }
            capabilities.emplace(tag, std::move(contract));
            continue;
        }
        if (rule->second.activations.empty()) {
            if (!contract.activation.empty() && contract.activation != "unknown") {
                throw invalid("module '" + tag + "' has no registered activation but declares '" +
                              contract.activation + "'");
            }
        } else if (std::ranges::find(rule->second.activations, contract.activation) ==
                   rule->second.activations.end()) {
            throw invalid("module '" + tag + "' declares an unregistered activation '" +
                          contract.activation + "'");
        }
        for (const auto& field : contract.fields) {
            if (std::ranges::find(rule->second.fields, field) == rule->second.fields.end()) {
                throw invalid("module '" + tag + "' declares field '" + field +
                              "' that its handler never reads");
            }
        }
        capabilities.emplace(tag, std::move(contract));
    }
    return capabilities;
}

LevelSupport inspectLevelSupport(const LevelDefinition& level, const Catalog& catalog) {
    LevelSupport support;
    const auto block = [&support](std::string reason) { support.blockers.push_back(std::move(reason)); };
    if (catalog.trust == ContentTrustMode::fixture) {
        // A fixture tree has no reviewed inventory, so nothing it declares is
        // evidence that an original module runs.
        support.unsupported.push_back("content:fixture");
    }
    if (level.deck.empty()) {
        block("empty-deck");
    }
    if (level.waves.empty()) {
        block("no-waves");
    }
    if (level.original) {
        // "This build wrote the file" is provenance, not an engine guarantee. The sample
        // still has to fit the one board the battle draws and address every spawn row.
        if (level.extra.is_object()) {
            const auto rows = level.extra.value("board_rows", kEngineBoardRows);
            const auto columns = level.extra.value("board_cols", kEngineBoardColumns);
            if (rows != kEngineBoardRows || columns != kEngineBoardColumns) {
                block("board-grid");
            }
        }
        const auto outside = [](int row) { return row < 0 || row >= kEngineBoardRows; };
        bool badRow = false;
        for (const auto& wave : level.waves) {
            for (const auto& spawn : wave.zombies) {
                if (spawn.row.has_value() && outside(*spawn.row)) {
                    badRow = true;
                }
                for (const int row : spawn.rows) {
                    badRow = badRow || outside(row);
                }
            }
        }
        if (badRow) {
            block("spawn-row");
        }
    }
    if (level.vasebreaker) {
        // Vasebreaker can only start once the vase layout is known, so the
        // blocker names the missing data rather than the mode itself.
        const nlohmann::json* layout = nullptr;
        if (level.extra.is_object()) {
            if (const auto found = level.extra.find("vases"); found != level.extra.end()) {
                layout = &*found;
            }
        }
        if (layout == nullptr || !layout->is_array() || layout->empty()) {
            block("vasebreaker");
        }
    }
    if (level.extra.is_object()) {
        if (level.extra.contains("boss") && !catalog.bosses.contains(level.id)) {
            // The boss entity can only start once its phases and summons are known.
            block("boss");
        }
        if (const auto carts = level.extra.find("minecarts"); carts != level.extra.end()) {
            if (!carts->is_array()) {
                block("minecarts");
            } else {
                for (const auto& row : *carts) {
                    if (!row.is_number_integer() || row.get<int>() < 0 || row.get<int>() >= 5) {
                        block("minecarts");
                        break;
                    }
                }
            }
        }
    }
    for (const auto& id : level.deck) {
        const auto plant = catalog.plants.find(id);
        if (plant == catalog.plants.end()) {
            block("plant:" + id);
            continue;
        }
        const auto behavior = plant->second.value("behavior", std::string{});
        if (behavior != "produce" && behavior != "shoot" && behavior != "wall" && behavior != "mine" &&
            behavior != "lob" && behavior != "spike" && behavior != "boomerang" && behavior != "instant" &&
            behavior != "chomp" && behavior != "fume" && behavior != "support") {
            block("behavior:" + behavior);
        }
    }
    // Modules named by the level data, and the ones still approximated today.
    if (level.extra.is_object()) {
        if (level.extra.contains("boss")) {
            support.modules.push_back("boss");
        }
        if (level.vasebreaker) {
            support.modules.push_back("vasebreaker");
        }
        if (level.extra.contains("minecarts") || level.extra.contains("rail")) {
            support.modules.push_back("railcart");
            // Carts now ride the authored columns and rail rows, but boarding a
            // plant on a cart is still missing, so the module stays approximate.
            support.unsupported.push_back("railcart");
        }
        if (level.extra.value("night", false)) {
            support.modules.push_back("night");
        }
        if (level.extra.contains("special")) {
            support.modules.push_back("special");
            support.unsupported.push_back("special");
        }
    }
    // The shipped package is the authority on what a level needs. Tags the engine
    // does not run stay unsupported even when no flag in `extra` mentions them,
    // so a level cannot pass as complete just because its builder accepted it.
    if (const auto layout = catalog.railcarts.find(level.id); layout != catalog.railcarts.end()) {
        support.modules.push_back("railcart");
        support.unsupported.push_back("railcart");
        if (!layout->second.unsupported.empty()) {
            block("railcart-layout");
        }
    }
    if (level.original) {
        // An original level has no imported requirement row: the file itself is the source,
        // so the archive checks below would only invent an absence.
    } else if (const auto requirement = catalog.requirements.find(level.id); requirement != catalog.requirements.end()) {
        if (requirement->second.unresolvedCount != 0) {
            support.unsupported.push_back("requirements:unresolved");
        }
        if (requirement->second.declaredCount == 0) {
            support.unsupported.push_back("requirements:no-declarations");
        }
            for (const auto& tag : requirement->second.modules) {
            if (std::ranges::find(support.modules, tag) == support.modules.end()) {
                support.modules.push_back(tag);
            }
        }
        // A requirement row only proves that a module was asked for. Claiming the
        // module runs also needs a trusted file block and a matching archive entry.
        if (!requirement->second.trustedSource) {
            support.unsupported.push_back(requirement->second.sourceIssue);
        } else {
            const auto entry = catalog.entries.find(level.id);
            if (entry == catalog.entries.end()) {
                support.unsupported.push_back("source-entry:missing");
            } else if (entry->second.archivePath != requirement->second.filePath) {
                support.unsupported.push_back("source-entry:archive-path");
            } else if (entry->second.offset < requirement->second.fileOffset ||
                       entry->second.offset + entry->second.payloadLength >
                           requirement->second.fileOffset + requirement->second.fileLength) {
                support.unsupported.push_back("source-entry:range");
            }
        }

    } else {
        support.unsupported.push_back("requirements:missing");
    }
    // Every tag is gated the same way, including the ones derived from level fields
    // (night, special). A missing contract counts as unimplemented, so a prefilled
    // auxiliary tag can never raise mechanism on its own.
    for (const auto& tag : support.modules) {
        const auto contract = catalog.capabilities.find(tag);
        const bool implemented = contract != catalog.capabilities.end() &&
                                 contract->second.status == "implemented";
        if (!implemented) {
            support.unsupported.push_back(tag);
        }
    }
    // A declared dropper only proves mechanism once its cadence resolved and its
    // bounds agree. An unwalkable chain, a pair of candidates, or a conflicting
    // pair of bounds must not borrow the module's contract status.
    if (const auto entry = catalog.entries.find(level.id); entry != catalog.entries.end()) {
        // The entrypoint's own walk can stop before the cadence table says anything:
        // "unresolved" or "ambiguous" there is an unknown, never a proof of absence.
        if (entry->second.sunDeclaration == "unresolved" || entry->second.sunDeclaration == "ambiguous") {
            support.unsupported.push_back("sun-declaration:" + entry->second.sunDeclaration);
        }
    }
    const auto cadence = catalog.sunCadences.find(level.id);
    if (cadence == catalog.sunCadences.end()) {
        // Imported levels are expected to have a cadence row; an original sample is
        // authored here and has no imported table to miss.
        if (!level.original) {
            support.unsupported.push_back("sun-cadence:no-row");
        }
    } else {
        if (cadence->second.status == "unresolved" || cadence->second.status == "ambiguous") {
            support.unsupported.push_back("sun-cadence:" + cadence->second.status);
        }
        if (!cadence->second.issue.empty()) {
            support.unsupported.push_back("sun-cadence:" + cadence->second.issue);
        }
    }
    support.synthetic = level.extra.is_object() && level.extra.value("source", std::string{}) == "obb-synth";
    std::sort(support.blockers.begin(), support.blockers.end());
    support.blockers.erase(std::unique(support.blockers.begin(), support.blockers.end()), support.blockers.end());
    std::sort(support.modules.begin(), support.modules.end());
    support.modules.erase(std::unique(support.modules.begin(), support.modules.end()), support.modules.end());
    std::sort(support.unsupported.begin(), support.unsupported.end());
    support.unsupported.erase(std::unique(support.unsupported.begin(), support.unsupported.end()),
                              support.unsupported.end());
    support.playable = support.blockers.empty();
    support.initializable = support.playable;
    // A level with no declared module has no evidence that any original module
    // runs, so it cannot claim mechanism either.
    support.mechanism = support.playable && support.unsupported.empty() &&
                        !support.modules.empty();
    return support;
}

StartDecision decideStart(const Catalog& catalog, const std::string& id) {
    if (const auto original = catalog.originalLevels.find(id); original != catalog.originalLevels.end()) {
        // A first-party level carries its own identity: the file it was loaded from. It has
        // no archive entry and no requirement row, but "we wrote it" is not a reason to skip
        // the engine checks -- an original that the board cannot initialize is refused here,
        // with the same category and reasons an imported one would get.
        StartDecision decision;
        decision.id = id;
        decision.document = -1;
        decision.archivePath = "local:content/original/" + id + ".json";
        const auto support = inspectLevelSupport(original->second, catalog);
        if (!support.playable) {
            decision.category = "unplayable";
            decision.reasons = support.blockers;
            return decision;
        }
        decision.category = "supported";
        decision.allowed = true;
        decision.approximations = support.unsupported;
        return decision;
    }
    StartDecision decision;
    decision.id = id;
    const auto level = catalog.levels.find(id);
    if (level == catalog.levels.end()) {
        decision.category = "missing";
        decision.reasons.push_back("no level with this id in the content tree");
        return decision;
    }
    const auto entry = catalog.entries.find(id);
    if (entry == catalog.entries.end()) {
        decision.category = "missing";
        decision.reasons.push_back("no source entry records where this level came from");
        return decision;
    }
    decision.document = entry->second.document;
    decision.archivePath = entry->second.archivePath;
    decision.payloadDigest = entry->second.payloadDigest;
    const auto requirement = catalog.requirements.find(id);
    if (requirement == catalog.requirements.end()) {
        decision.category = "missing";
        decision.reasons.push_back("no requirement row declares what this level needs");
        return decision;
    }
    // Source evidence first: a slot that does not match the row it was read from
    // says nothing about playability, so it cannot be reported as a board opinion.
    const bool untrustedSource = !requirement->second.trustedSource;
    if (untrustedSource) {
        decision.reasons.push_back(requirement->second.sourceIssue.empty()
                                       ? "the requirement row carries no trusted file block"
                                       : requirement->second.sourceIssue);
    }
    if (entry->second.package != requirement->second.package) {
        decision.reasons.push_back("source-entry:package");
    }
    if (!requirement->second.digest.empty() && entry->second.slotDigest != requirement->second.digest) {
        decision.reasons.push_back("source-entry:slot");
    }
    const auto support = inspectLevelSupport(level->second, catalog);
    if (!decision.reasons.empty()) {
        decision.category = "untrusted";
        return decision;
    }
    if (!support.playable) {
        decision.category = "unplayable";
        decision.reasons = support.blockers;
        return decision;
    }
    decision.category = "supported";
    decision.allowed = true;
    decision.approximations = support.unsupported;
    return decision;
}

}
