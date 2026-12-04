#pragma once

// The garden screen: the drop table and the Zen garden sheets out of `native/generated/metagame.json`.
//
// It is the almanac screen's sibling and follows the same shape on purpose: `loadGarden()` reads,
// `gardenPage()` pages, `runGarden()` draws, and `renderGardenHeadless()` is the single call the CLI
// dispatcher needs. Nothing here knows about `--garden`; the captain wires the flag.
//
// What the table does and does not carry, because both show up on screen:
//
//  * The 65 collectables are `CollectableType` rows: `typeName`, its class, an image, a pop anim, a
//    reward-dialog title key, and — for 2 of the 65 — a store price. The other 63 have no price in
//    the OBB at all; the panel says "原版无标价" instead of inventing one.
//  * `dropSources` is not "which levels drop this". The original stores reward-table references
//    (`QuestRewardTablesProps`, difficulty buckets like `difficulty=5`) and store SKUs, never level
//    ids, so the screen shows the reference count and names the table it came from. The report
//    records that gap as an unknown rather than calling it a level count.
//  * The Zen garden is four property sheets (`props`, `slotProps`, `bee`, `floatingText`) plus 12
//    pots and 3 plant-reward tables. "Zen 4/4" is the four sheets; the pots are counted separately.

#include "catalog.hpp"
#include "menu_view.hpp"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pvz {

/// Rows per page in the drop list. Twelve keeps the list clear of the Zen summary above it.
inline constexpr int kGardenPageSize = 12;

/// One reward-table reference (`table`) with the rows that named this collectable (`examples`, e.g.
/// `difficulty=5`). Kept verbatim: the strings are the original's own bucket labels.
struct GardenDropSource {
    std::string table;
    std::vector<std::string> examples;
};

/// The store row a collectable matched, when it matched one. `matchKind` is `item` (the collectable
/// names the SKU's object directly) or `sku` (every token of the collectable appears in the SKU);
/// `priced` is false for a matched row whose price fields are all empty, which is 1 of the 2.
struct GardenSale {
    bool matched = false;
    bool priced = false;
    std::string matchKind;
    std::string sku;
    std::string objectItem;
    std::string priceKind;
    std::string amount;
};

struct GardenItem {
    std::string typeName;
    std::string collectableClass;
    std::string image;
    std::string popAnim;
    std::string titleKey;
    /// `content/` has no prose for collectables, so this stays empty and the panel shows the key.
    std::string title;
    /// The `ObjectType` category this collectable's name coincides with (`pinata`), when it does.
    std::string storeCategory;
    GardenSale sale;
    std::vector<GardenDropSource> sources;
};

/// One scalar from `zenGarden.props`, already printable.
struct ZenValue {
    std::string name;
    std::string text;
};

struct ZenPot {
    std::string positionKey;
    std::string position;
    std::string unlockIndex;
};

struct GardenZen {
    /// The four property sheets found, by name: `props`, `slotProps`, `bee`, `floatingText`.
    std::vector<std::string> tables;
    std::vector<ZenValue> values;
    std::vector<ZenPot> pots;
    /// Plant-reward tables (`ZenGardenMarigoldFinalRewards` and friends).
    int plantRewards = 0;
};

/// One pot: the slot the sheet describes plus what the optional save planted in it.
struct GardenPot {
    int index = 0;
    std::string positionKey;
    /// `mX, mY` as the sheet spells it, for the detail panel.
    std::string position;
    std::string unlockIndex;
    bool locked = false;
    /// Content plant id from the save; empty when the pot is empty.
    std::string plant;
    /// Localised plant name when `content/plants.json` carries the id.
    std::string plantName;
    bool harvestable = false;
};

struct GardenData {
    std::vector<GardenItem> drops;
    GardenZen zen;
    /// The pots the screen draws, in sheet order. `plant` stays empty until a save says otherwise.
    std::vector<GardenPot> pots;
    std::filesystem::path source;
    /// What could not be read. Empty when everything was; never an exception for a missing input.
    std::string note;
};

/// Reads `metagame.json` (loudly when it is missing) and the `garden` block out of it.
GardenData loadGarden(const std::filesystem::path& contentRoot);

// ---- the words the garden paints (second pass: no internal vocabulary) -----------------------
//
// The first pass drew the sheet's own keys: `collectable_ba…`, `· props · slotProps`, `键 0`,
// `位置 -201,-61`, `立绘：db/plants/PeashooterPLANT`. Same defect as a template brace — it is the
// data structure talking. Exposed so a test asserts the strings, not a screenshot.

/// The name a player reads for a collectable: the LawnStrings title (41 of 65 have one), then the
/// built-in glossary for the ids that have no row, then the id itself so a row is never blank.
/// `worlds` maps a world id to its Chinese name for the `pinata_<world>` family when available.
std::string gardenDropName(const GardenItem& item, const std::map<std::string, std::string>& worlds = {});

/// Everything the pot panel says, one field per line, so a test can assert the words.
struct GardenPotWords {
    /// 豌豆射手 / `?peashooter` when nothing translated it / 空盆.
    std::string name;
    /// 解锁：初始 — the sheet ships no star gate for a pot, so this is what the data supports.
    std::string unlock;
    /// 状态：已解锁 / 状态：锁定.
    std::string state;
    /// 可收获：是 / 可收获：否.
    std::string harvest;
};
GardenPotWords gardenPotWords(const GardenPot& pot,
                              const std::map<std::string, std::string>& plants);

/// `数据：本地花园表` — the metagame path is for the log, not the footer.
std::string gardenDataLabel();

/// `存档：zen-garden-demo.json` — file name only, never a directory or a drive letter.
std::string gardenSaveLabel(const std::filesystem::path& saveFile);

/// Applies the optional planting state out of a save file. The shape it looks for is
/// `{"zenGarden":{"pots":[{"slot":0,"plant":"peashooter","harvestable":true}, ...]}}`;
/// the original keeps this on the account, so a shipped save has no such block and every pot
/// stays empty. Never throws: an unreadable save leaves the pots as they are and appends a note.
void applyGardenPlantings(GardenData& data, const std::filesystem::path& saveFile);

/// One page of the drop list; `index` clamped into `[0, total-1]`, an empty table yields `total == 0`.
struct GardenPage {
    int total = 0;
    int index = 0;
    int page = 0;
    int pages = 0;
    int first = 0;
    int last = 0;
    std::vector<int> visible;
};

GardenPage gardenPage(const std::vector<GardenItem>& drops, int index,
                      int pageSize = kGardenPageSize);

struct GardenOptions {
    std::filesystem::path contentRoot;
    /// Holds `ui/font_zh.ttc`.
    std::filesystem::path assetRoot;
    /// Optional save with the planting state; `main.cpp` has no flag for it, so the headless
    /// entry point reads `PVZ_PROGRESS` instead.
    std::filesystem::path progressFile;
    Progress* session = nullptr;
    /// Optional frame capture; `.png` writes PNG, anything else BMP.
    std::filesystem::path snapshot;
    /// >0 renders this many frames headlessly and returns; 0 runs the interactive window.
    int frames = 0;
};

struct GardenResult {
    int drops = 0;
    /// The four Zen property sheets, i.e. the first half of "Zen 4/4".
    int zen = 0;
    int zenTables = 0;
    int zenPots = 0;
    /// How many pots the save filled in.
    int planted = 0;
    /// The collectable the cursor sat on. Empty when the table had no rows.
    std::string selectedTypeName;
    /// The pot the cursor sat on, `"<index>:<plant-or-empty>"`. Empty when there are no pots.
    std::string selectedPot;
    /// Which pane the cursor is in: `"pots"` or `"drops"`.
    std::string focus = "pots";
    /// Where the selected row was drawn, for the render test.
    ScreenRect selectedRect;
    /// Exactly the four keys the CLI prints: `screen`, `drops`, `zen`, `pots`; the pot and focus
    /// facts ride along as extra keys so the shipped four keep their meaning.
    Json json;
};

/// `{"screen":"garden","drops":drops,"zen":zen,"pots":pots}` — one place so CLI and tests agree.
Json gardenJson(int drops, int zen, int pots);

/// Draws the screen; `index` is the initial cursor, clamped.
GardenResult runGarden(GardenData data, int index, const GardenOptions& options);

/// The one call `main.cpp` needs: load, draw `frames` frames into `snapshot`, return the CLI JSON.
Json renderGardenHeadless(const std::filesystem::path& contentRoot, int frames,
                          const std::filesystem::path& snapshot,
                          const std::filesystem::path& assetRoot = {});

/// Same screen with an explicit save instead of the `PVZ_PROGRESS` environment variable; the
/// `--garden --progress <file>` call site uses this one so the CLI flag means what it says.
Json renderGardenHeadless(const std::filesystem::path& contentRoot,
                          const std::filesystem::path& progressFile, int frames,
                          const std::filesystem::path& snapshot,
                          const std::filesystem::path& assetRoot = {});

}  // namespace pvz
