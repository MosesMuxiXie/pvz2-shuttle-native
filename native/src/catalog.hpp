#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace shuttle {

// Official content is only read after its bytes match the reviewed inventory; a
// development fixture opts out explicitly and can never claim a mechanism. The
// mode is a parameter, not something inferred from which files happen to exist,
// because a missing inventory must fail rather than silently downgrade the game.
enum class ContentTrustMode { reviewed, fixture };



struct ZombieSpawn {
    std::string type;
    std::optional<int> row;
    std::vector<int> rows;
};

struct WaveDefinition {
    double delay{};
    bool flag{};
    std::vector<ZombieSpawn> zombies;
    int additionalPlantfood{};
};

// The battle engine has one board. A level that declares another grid, or places a
// zombie outside it, cannot be initialized whoever authored it, so these are engine
// facts rather than content opinions.
inline constexpr int kEngineBoardRows = 5;
inline constexpr int kEngineBoardColumns = 9;

struct LevelDefinition {
    std::string id;
    std::string world;
    int index{};
    std::string title;
    int sun{};
    int flags{};
    int seedBank{};
    std::vector<std::string> deck;
    std::vector<WaveDefinition> waves;
    std::string source;
    std::string package;
    std::string stage;
    bool vasebreaker{};
    // True when the file is this build's own level rather than one imported from the
    // original packages. Such a level has no archive entry and no requirement row.
    bool original{};
    nlohmann::json extra;
};

struct CatalogSummary {
    std::size_t synthesized{};
    std::size_t vasebreaker{};
    std::size_t synthesizedVasebreaker{};
};

// One summoning action of a Boss phase.  Drop actions name explicit columns and
// counts; wave actions carry wave points, which the generator converts into a
// zombie count with a documented approximation.
struct BossSummon {
    enum class Kind { drop, wave } kind{Kind::drop};
    double weight{1.0};
    int columnStart{};
    int columnEnd{};
    int minCount{1};
    int maxCount{1};
    std::vector<std::string> zombies;
    std::vector<double> zombieWeights;
    double spawnDelay{};   // seconds between the boss action and the drop
    double fallTime{};     // seconds a dropped zombie spends in the air
};

struct BossStage {
    double hitPoints{};
    double animRate{1.0};
    double stunTime{};
    double idleMin{1.0};
    double idleMax{1.0};
    std::vector<BossSummon> summons;
};

struct BossDefinition {
    std::string id;
    std::string mech;
    int spawnRow{};
    int spawnColumn{8};
    int reservedColumns{};
    int deathRow{};
    int deathColumn{};
    std::vector<BossStage> stages;
};

// What the native battle can start today for one level, and why not.
//
// The four states stay separate on purpose: a level JSON that decodes is only
// What the original package asks for. The engine may only claim a module as
// implemented when its tag maps to something it actually runs.
struct LevelRequirement {
    std::string package;
    int document{-1};            // RTON document index inside the archive
    std::string digest;          // sha256 of the aligned document slot
    std::string hashScope;       // "aligned-slot": never a parse window
    std::string payloadDigest;   // sha256 of the decoded bytes only
    std::uint64_t offset{};      // byte offset of the slot in the OBB
    std::uint64_t length{};      // slot length in bytes
    std::uint64_t payloadLength{};
    std::string filePath;        // archive-relative path of the decoded document
    std::uint64_t fileOffset{};  // byte offset of the document inside the archive
    std::uint64_t fileLength{};  // bytes of the decoded document itself
    std::string fileDigest;      // sha256 of those bytes
    std::string fileHashScope;  // must be archive-file; aligned-slot is the slot block
    // Provenance only counts when the requirement carries a complete file block:
    // a legacy row without one still loads, but cannot raise mechanism.
    bool trustedSource{true};
    std::string sourceIssue;
    std::vector<std::string> modules;
    std::size_t declaredCount{};
    std::size_t unresolvedCount{};
};

// Four separate states: decoding a level makes it "parsed"; starting a battle
// makes it "initializable"; every declared module behaving as in the reference
// makes it "mechanism"; and only a recorded side-by-side comparison makes it
// "compared".
struct LevelSupport {
    bool playable{};
    std::vector<std::string> blockers;
    std::vector<std::string> modules;      // Modules the level declares.
    std::vector<std::string> unsupported;  // Declared modules still approximated.
    bool synthetic{};                      // Waves rebuilt rather than imported.
    bool parsed{true};
    bool initializable{};
    bool mechanism{};
    bool compared{};                       // No reference recordings are wired in yet.
};

// Where a desktop level came from: the archive document slot it was decoded
// from, the release label that document carries, and whether the desktop JSON is
// an import or a rebuild. A title such as "Chapter 5" is a display label and
// never decides which entrypoint a scene runs.
// What the native client actually does with one shipped module tag. Claiming a
// module in the package is not the same as running it, so the audit reads these
// contracts instead of a short allow list.
struct ModuleContract {
    std::string status;      // implemented / partial / data_only / unimplemented
    std::string handler;     // empty when nothing runs
    std::vector<std::string> fields;
    std::string activation;
    std::string missing;
};

struct LevelEntry {
    std::string package;
    int document{};
    std::string archive;
    std::string archivePath;
    std::string release;       // "obb" or "obb-synth"
    std::string slotDigest;    // sha256 of the aligned document slot
    std::string payloadDigest;
    std::string hashScope;
    std::string nameKey;
    std::string stage;
    std::uint64_t offset{};
    std::uint64_t slotLength{};
    std::uint64_t payloadLength{};
    bool synthetic{};
    // The dropper the archive declares for this level, when the module chain
    // reached one. The sun cadence table must agree with it in both directions.
    int sunDropperDocument{-1};
    std::string sunDropperPointer;
    // "absent", "resolved", "unresolved" or "ambiguous". A declaration that was
    // never walked is not proof that the archive declares no dropper, so the
    // unknown states stay distinct from "this level has no sun tag at all".
    std::string sunDeclaration{"absent"};
};

struct RailcartLayout {
    struct Cart { int col{}, row{}; };
    struct Rail { int col{}, rowStart{}, rowEnd{}; };
    std::vector<Cart> carts;
    std::vector<Rail> rails;
    std::vector<std::string> approximate;  // Reasons this layout is not the authored one.
    std::vector<std::string> unsupported;  // Authored data the current board cannot safely project.
};

struct SunCadence {
    double initialDelay{};      // seconds before the first sky sun
    double countdownBase{};     // seconds between drops before increases
    double countdownRange{};    // random seconds added to each gap
    double increasePerSun{};    // seconds added after every drop
    double countdownMax{};      // ceiling for the gap in seconds
    std::string status;         // resolved, no_dropper_declared, ambiguous
    std::string issue;          // shipped values that contradict each other
};

struct Catalog {
    using Registry = std::map<std::string, nlohmann::json>;

    Registry plants;
    Registry zombies;
    Registry worlds;
    std::map<std::string, LevelDefinition> levels;
    // Levels this build designs itself, loaded from content/original/. They are kept
    // apart so the imported corpus keeps meaning exactly "one entry per level".
    std::map<std::string, LevelDefinition> originalLevels;
    std::map<std::string, BossDefinition> bosses;
    std::map<std::string, RailcartLayout> railcarts;
    std::map<std::string, LevelRequirement> requirements;
    std::map<std::string, LevelEntry> entries;
    std::map<std::string, ModuleContract> capabilities;
    std::map<std::string, SunCadence> sunCadences;
    // The curated first battle, when the build ships one; the imported level of the
    // same id is replaced by it so every entry point reads one definition.
    std::optional<LevelDefinition> curatedFirst;
    [[nodiscard]] const LevelDefinition& firstBattleLevel() const;
    // Looks in the imported corpus first, then in the original levels.
    [[nodiscard]] const LevelDefinition* findLevel(const std::string& id) const;
    ContentTrustMode trust{ContentTrustMode::reviewed};

    [[nodiscard]] CatalogSummary summary() const;
};

[[nodiscard]] Catalog loadCatalog(const std::filesystem::path& contentRoot,
                                 ContentTrustMode mode = ContentTrustMode::reviewed);
[[nodiscard]] LevelDefinition loadLevelDefinition(const std::filesystem::path& path, const Catalog& catalog);
[[nodiscard]] std::map<std::string, ModuleContract> loadCapabilities(const std::filesystem::path& path);
// Parse already-reviewed bytes; the reviewed path must not be read twice (W9-05).
[[nodiscard]] std::map<std::string, ModuleContract> loadCapabilities(const nlohmann::json& document,
                                                                    const std::filesystem::path& path);
[[nodiscard]] LevelSupport inspectLevelSupport(const LevelDefinition& level, const Catalog& catalog);

// What a start request does with one entry id. The request names one entry and is
// answered by name: nothing falls back to the curated first battle, and the answer
// separates "the source evidence does not line up" from "the board cannot project
// this level". A supported entry still lists every approximated module, because a
// start that hides them is not a comparison.
struct StartDecision {
    std::string id;
    std::string category;  // missing / untrusted / unplayable / supported
    std::vector<std::string> reasons;
    std::vector<std::string> approximations;
    int document{-1};
    std::string archivePath;
    std::string payloadDigest;
    bool allowed{};
};
[[nodiscard]] StartDecision decideStart(const Catalog& catalog, const std::string& id);
[[nodiscard]] std::string utf8Path(const std::filesystem::path& path);

}
