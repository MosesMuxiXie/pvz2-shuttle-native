#pragma once

// The almanac screen: the two-column browser over `native/generated/metagame.json`.
//
// It sits beside `runLevelSelect()` and `runGarden()` on purpose: one screen, one `run*()`
// function, one CLI flag (wired by the captain, not here), one test. Everything below is a pure
// function of the compiled table plus an optional save, so the whole screen is checkable without
// a window: `loadAlmanac()` reads, `almanacPage()` pages, `renderAlmanacHeadless()` draws two
// frames and returns the same JSON the CLI prints.
//
// Two facts about the source table shape this file, and both are in the report:
//
//  * `metagame.json` ships *localization keys* and a `resolved` map of booleans, never the prose
//    itself. A name is therefore only printable when `content/plants.json` (or `content/zombies.json`)
//    carries that id; otherwise the row shows the id and the detail panel says so. Nothing here
//    pretends a key is a translation.
//  * `levels` is "how many level packages reference this id", not "the first level it appears in".
//    The table has no first-appearance id, so the detail panel prints the count and labels it.
//
// Grayscale ("seen") is derived, not shipped: an entry is revealed once the save has cleared a
// level in the entry's world. A missing or empty save reveals everything, which is what the task
// asks for ("没有 progress 时全部可见"), and an entry whose world token has no content world behind
// it stays visible instead of being greyed out forever.

#include "catalog.hpp"
#include "loc.hpp"
#include "menu_view.hpp"
#include "progress.hpp"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pvz {

/// Rows per page in the middle column. Twelve fits between the 96-pixel header and the footer with
/// 30-pixel rows, and it is the number the task fixed.
inline constexpr int kAlmanacPageSize = 12;

/// One `AlmanacDataEntries` row: `statType` is the sheet's own lowercase kind (`suncost`, `armor`,
/// `family`), `valueKey` the localization key it resolves through.
struct AlmanacStat {
    std::string type;
    std::string name;
    std::string typeKey;
    std::string valueKey;
};

struct AlmanacEntry {
    std::string id;
    /// `plant` or `zombie`; also the left column's key.
    std::string kind;
    std::string nameKey;
    std::string descKey;
    /// Printable name: `content/plants.json`'s `name_zh` when the id is there, else the id.
    std::string name;
    /// Whether `content/` supplied `name`. When false the row shows its id, and that is the only
    /// honest thing to show: `metagame.json` carries `nameKey`, never the translated string.
    bool nameFromContent = false;
    /// Printable description: the content prose when it exists, else empty. Never a bare key.
    std::string description;
    /// Plant family token trimmed from `STAT_FAMILY_*`; for a zombie this is its `ZombieClass`.
    std::string family;
    /// Internal `HomeWorld` token. Empty when the sheet never set one (51 of the 167 plants).
    std::string world;
    /// Numeric cost/hp when `content/` ships them, else -1.
    int cost = -1;
    int hp = -1;
    /// The tier key the almanac sheet carries when there is no number (`STAT_TOUGHNESS_ARMOR0`).
    std::string costKey;
    std::string hpKey;
    /// Level packages that reference this id. See the header comment: a count, not a first level.
    int levels = 0;
    /// Whether the save has revealed it. See `almanacWithProgress()`.
    bool seen = true;
    std::vector<AlmanacStat> stats;
};

struct AlmanacData {
    std::vector<AlmanacEntry> plants;
    std::vector<AlmanacEntry> zombies;
    /// Catalog identities outside the imported plant almanac.
    std::vector<AlmanacEntry> localPlants;
    /// The `metagame.json` that was read, so a screenshot can be traced to a table.
    std::filesystem::path source;
    /// What could not be read (empty when everything was). Never an exception for a missing
    /// optional input: a content tree without `plants.json` still shows the almanac.
    std::string note;

    /// Template tokens (`{TOTAL}`, `{NUMBER}` …) that no save value could fill. The sentence carrying
    /// one was dropped from the prose; the token is kept here so the screen and the report can say how
    /// much of the original text could not be restored. Empty when every marker was a layout cue.
    std::vector<std::string> textUnknowns;

    /// `kind == "localplant"` selects the additional local catalog identities.
    const std::vector<AlmanacEntry>& entries(const std::string& kind) const;
};

/// `metagame.json` next to `contentRoot`, or the source-tree location when it is not installed.
/// Mirrors `generatedTable()` in main.cpp without sharing it: this file is linked into tests that
/// never build the CLI.
std::filesystem::path metagameTablePath(const std::filesystem::path& contentRoot);

/// Reads `metagame.json` (loudly fails when it is missing) and the display text `content/` may have.
AlmanacData loadAlmanac(const std::filesystem::path& contentRoot);

/// Copies `data` with `seen` recomputed from the save. A null/empty progress reveals everything.
AlmanacData almanacWithProgress(AlmanacData data, const Progress* progress);

/// Worlds the save has cleared at least one level in, derived from level ids (`beach_1` -> `beach`).
/// `ALIASES` folds the two almanac tokens that name a content world differently (`tutorial` is the
/// frontyard intro, `skycity` is `sky`); every other token is compared verbatim.
std::vector<std::string> almanacClearedWorlds(const Progress& progress);

/// One page of the middle column. `index` is clamped into `[0, total-1]`; an empty table yields
/// `total == 0` and `first == last == 0`.
struct AlmanacPage {
    int total = 0;
    int index = 0;
    int page = 0;
    int pages = 0;
    int first = 0;
    int last = 0;
    std::vector<int> visible;
};

AlmanacPage almanacPage(const std::vector<AlmanacEntry>& entries, int index,
                        int pageSize = kAlmanacPageSize);

struct AlmanacOptions {
    std::filesystem::path contentRoot;
    /// Holds `ui/font_zh.ttc`.
    std::filesystem::path assetRoot;
    /// Which save reveals entries. Empty reads the built-in default: nothing is revealed.
    std::filesystem::path progressFile;
    Progress* session = nullptr;
    /// Optional frame capture; `.png` writes PNG, anything else BMP.
    std::filesystem::path snapshot;
    /// >0 renders this many frames headlessly and returns; 0 runs the interactive window.
    int frames = 0;
};

struct AlmanacResult {
    std::string kind;
    int index = 0;
    int total = 0;
    int page = 0;
    int pages = 0;
    /// The id the cursor sat on. Empty when the table had no rows for `kind`.
    std::string selectedId;
    /// Where the selected row was drawn, for the render test.
    ScreenRect selectedRect;
    /// Exactly the four keys the CLI prints: `screen`, `kind`, `index`, `total`.
    Json json;
};

/// `{"screen":"almanac","kind":kind,"index":index,"total":total}` — the wire shape, built in one
/// place so the CLI and the tests cannot drift apart.
Json almanacJson(const std::string& kind, int index, int total);

/// Draws the screen. `index` is the initial cursor, clamped to `plant`, `zombie`, or `localplant`.
AlmanacResult runAlmanac(const AlmanacData& data, const std::string& kind, int index,
                         const AlmanacOptions& options);

/// The one call `main.cpp` needs: load, apply `progressFile`, draw `frames` frames into
/// `snapshot`, return the CLI JSON. `assetRoot` defaults to the artwork tree next to the content
/// directory (`PVZ_ASSET_ROOT` wins when set), which is how a packaged build finds the font.
Json renderAlmanacHeadless(const std::filesystem::path& contentRoot, const std::string& kind,
                           int index, int frames, const std::filesystem::path& snapshot,
                           const std::filesystem::path& progressFile = {},
                           const std::filesystem::path& assetRoot = {}, Progress* session = nullptr);

/// Font/artwork root used when a caller does not pass one: `PVZ_ASSET_ROOT`, then `assets/` next to
/// the content directory, then `<workspace>/PvZ2SHUTTLE/assets`.
std::filesystem::path defaultAssetRoot(const std::filesystem::path& contentRoot);

// ---------------------------------------------------------------------------------------------
// S8.2 bits the almanac and the garden both need: the first frame of a portrait, and the text the
// original ships with inline template markers in it.
// ---------------------------------------------------------------------------------------------

/// Where a plant's or a zombie's first animation frame lives, per id.
///
/// The chain is the same one the battle view uses, widened by what the compiled tables carry:
///   1. `db/<art>` — the legacy web export, art key from `content/` then `plants_from_pack.json`;
///   2. the SHUTTLE index joined on the pack `popAnim` (`packFacts.popAnim`, `zombie_roster`);
///   3. a normalized name match against the SHUTTLE index (`AKEE` -> `POPANIM_PLANT_AKEE*`), which
///      is what lifts zombie coverage from 36 to 174 rows; `fuzzy` counts those so the report can
///      say how many portraits are a family match rather than the exact row.
///
/// `missing` is "the assets have nothing under any step", i.e. the row that gets the placeholder
/// box. Nothing here throws; a missing asset tree simply yields an empty table.
struct PortraitTable {
    std::filesystem::path assetRoot;
    bool present = false;
    /// Asset-relative model directory per `<kind>:<id>`.
    std::map<std::string, std::string> models;
    /// Which step answered for that key: `art`, `popAnim` or `fuzzy`. Missing keys have no row.
    std::map<std::string, std::string> sources;
    /// Empty when the assets have nothing for that id — the row that gets the placeholder box.
    std::string model(const std::string& kind, const std::string& id) const;
    std::string source(const std::string& kind, const std::string& id) const;
    bool fuzzy(const std::string& kind, const std::string& id) const;
};

/// Reads `content/plants.json`, `content/zombies.json`, `plants_from_pack.json`, `zombie_roster.json`
/// and `db/shuttle/index.json`. `contentRoot` is what the almanac already loads; `assetRoot` the
/// artwork tree. A missing input yields `present == false` and empty lookups.
PortraitTable loadPortraits(const std::filesystem::path& contentRoot,
                            const std::filesystem::path& assetRoot);

/// The original writes prose with inline markers: `{KEYWORD}范围：{STAT}任何地方`, `{FLAVOR}…`, and
/// voice cues (`{SAY:winnie}`). The markers are not words, so they are deleted; a token the caller
/// can fill from data (`{PLANT_NAME}`, `{WORLD}`, `{COST}` …) is substituted; a token nobody can
/// fill drops its whole sentence, and every dropped token is reported back so the caller can print
/// a count instead of a brace.
struct TemplateText {
    std::string text;
    std::vector<std::string> unknowns;
};
TemplateText cleanTemplateText(const std::string& raw,
                               const std::map<std::string, std::string>& values = {});

/// Last-resort guard for the screen: nothing containing `{` or `}` reaches the renderer. Exposed so
/// the test can assert the invariant over every shipped row rather than over a screenshot.
std::string stripTemplateBraces(const std::string& value);

// ---- the words the detail panel paints (second pass: no internal vocabulary) ------------------
//
// Removing the template braces left the sheet's own vocabulary on screen: `suncost · MISSING INFO`,
// `peashooter · plant`, `native\generated\metagame.json`. Those are data structures, not a player's
// language. The mapping lives here rather than inline in the renderer so a test can assert the very
// strings the panel draws instead of trusting a screenshot.

/// One row of the fact sheet: a grey label and a value in body ink.
struct FactLine {
    std::string label;
    std::string value;
};

/// `suncost` → 阳光, `plantfoodpower` → 大招 … Empty for a type the sheet itself spells
/// `MISSING INFO` (100 rows ship that way), which the panel drops instead of printing.
std::string statLabelZh(const std::string& statType);

/// The fact rows of the detail panel, in draw order: `{生命, 300}`, `{阳光, 100}`, `{冷却, 快}`,
/// `{护甲, 普通}`, `{伤害, 正常}`, `{射程, 直线}`, `{大招, 持续时间}`. A value the table cannot
/// answer becomes an em dash — never the key, never `MISSING INFO`. At most six rows fit the panel.
std::vector<FactLine> almanacFacts(const AlmanacEntry& entry, const loc::Strings& strings);

/// What the list row and the panel title show: the translated name, or `?<id>` when nothing named
/// this row. The question mark is a display marker — the model keeps the bare id, so JSON and the
/// existing assertions are untouched.
std::string almanacNameText(const AlmanacEntry& entry);

/// `数据：本地图鉴表` — the table's path belongs in the log, not in the footer.
std::string almanacDataLabel();

}  // namespace pvz
