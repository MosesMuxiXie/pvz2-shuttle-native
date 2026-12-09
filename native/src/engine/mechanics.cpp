// S5.13: read generated/level_mechanics.json. Every failure is a named throw rather than a
// silent empty table: an empty table would make all 1809 levels look like plain levels, which is
// exactly the bug ("the level finished anyway") this file exists to remove.
#include "mechanics.hpp"
#include "market_crates.hpp"

#include "plantfood.hpp" // generatedDir(): same resolver as the other generated tables

#include <algorithm>
#include <fstream>
#include <iterator> // std::size over the spawner kind tables below
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace pvz::engine {
namespace {

using Json = nlohmann::json;

std::string stringOr(const Json& object, const char* key, const std::string& fallback = {}) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) return fallback;
    return found->get<std::string>();
}

int intOr(const Json& object, const char* key, int fallback = 0) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_integer()) return fallback;
    return found->get<int>();
}

double numberOr(const Json& object, const char* key, double fallback = 0.0) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number()) return fallback;
    return found->get<double>();
}

bool boolOr(const Json& object, const char* key, bool fallback = false) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_boolean()) return fallback;
    return found->get<bool>();
}

/// `RTID(gravestone_tutorial@GridItemTypes)` -> `gravestone_tutorial`. Plant and item names in
/// this sheet are already plain (`lilypad`, `whack_puddle`); only the gravestone pool and a few
/// spawner pools carry the serialised form, and the engine keys on the bare name.
std::string bareName(const std::string& raw) {
    std::string text = raw;
    const std::string prefix = "RTID(";
    if (text.rfind(prefix, 0) == 0) text = text.substr(prefix.size());
    const auto at = text.find('@');
    if (at != std::string::npos) text = text.substr(0, at);
    const auto close = text.find(')');
    if (close != std::string::npos) text = text.substr(0, close);
    return text;
}

void readPlacements(const Json& parent, const char* key, std::vector<InitialPlant>& out) {
    const auto found = parent.find(key);
    if (found == parent.end() || !found->is_object()) return;
    const auto placements = found->find("placements");
    if (placements == found->end() || !placements->is_array()) return;
    for (const auto& entry : *placements) {
        if (!entry.is_object()) continue;
        InitialPlant placement;
        placement.plant = bareName(stringOr(entry, "plant"));
        placement.gridX = intOr(entry, "gridX");
        placement.gridY = intOr(entry, "gridY");
        if (placement.plant.empty()) continue;
        out.push_back(placement);
    }
}

void readGridItems(const Json& parent, std::vector<GridItemPlacement>& out, int& unresolved) {
    const auto found = parent.find("initialGridItems");
    if (found == parent.end() || !found->is_object()) return;
    // Two shapes, and both are used: `placements[]` holds items the sheet names directly
    // (`whack_puddle`), while `gravestones.objects[].forceSpawn[]` holds the ones a level starts
    // with through the gravestone module (`beach_72`'s 20 tombstones, `beach_24`'s puddles).
    // Reading only the first shape left 224 levels with a declared module and an empty lawn.
    if (const auto placements = found->find("placements"); placements != found->end() && placements->is_array()) {
        for (const auto& entry : *placements) {
            if (!entry.is_object()) continue;
            GridItemPlacement placement;
            placement.item = bareName(stringOr(entry, "item"));
            placement.gridX = intOr(entry, "gridX");
            placement.gridY = intOr(entry, "gridY");
            if (placement.item.empty()) continue;
            out.push_back(placement);
        }
    }
    if (const auto gravestones = found->find("gravestones");
        gravestones != found->end() && gravestones->is_object()) {
        // Two shapes again: `gravestones.objects[].forceSpawn[]` on most levels, and
        // `gravestones.forceSpawn[]` with no `objects` wrapper on 46 of them. Reading only the
        // first shape loses a whole level's worth of tombstones each time, which is exactly the
        // kind of silent gap this task exists to remove.
        std::vector<const Json*> blocks;
        if (const auto objects = gravestones->find("objects");
            objects != gravestones->end() && objects->is_array()) {
            for (const auto& block : *objects)
                if (block.is_object()) blocks.push_back(&block);
        } else {
            blocks.push_back(&*gravestones);
        }
        for (const Json* block : blocks) {
            const auto spawn = block->find("forceSpawn");
            if (spawn == block->end() || !spawn->is_array()) continue;
            const std::string defaultType = stringOr(*block, "defaultType");
            for (const auto& entry : *spawn) {
                if (!entry.is_object()) continue;
                GridItemPlacement placement;
                placement.item = bareName(stringOr(entry, "type", defaultType));
                placement.gridX = intOr(entry, "gridX");
                placement.gridY = intOr(entry, "gridY");
                if (placement.item.empty()) {
                    // A placement needs an explicit type or a default from its stage.
                    ++unresolved;
                    continue;
                }
                out.push_back(placement);
            }
        }
    }
}

void readConveyor(const Json& parent, ConveyorSpec& out) {
    const auto found = parent.find("conveyor");
    if (found == parent.end() || !found->is_object()) return;
    out.alias = stringOr(*found, "alias");
    const auto readSlots = [](const Json& entries, std::vector<ConveyorSlotRow>& slots) {
        if (!entries.is_array()) return;
        for (const auto& entry : entries) {
            if (!entry.is_object()) continue;
            ConveyorSlotRow row;
            row.plant = bareName(stringOr(entry, "plant"));
            row.weight = numberOr(entry, "weight", 1.0);
            row.boosted = boolOr(entry, "forceBoosted");
            if (row.plant.empty()) continue;
            if (row.weight <= 0.0) row.weight = 1.0;
            slots.push_back(std::move(row));
        }
    };
    if (const auto slots = found->find("slots"); slots != found->end()) readSlots(*slots, out.slots);
    if (const auto changes = found->find("changes"); changes != found->end() && changes->is_array()) {
        for (const auto& source : *changes) {
            if (!source.is_object()) continue;
            ConveyorChange change;
            change.wave = intOr(source, "wave", -1);
            if (const auto added = source.find("add"); added != source.end()) readSlots(*added, change.add);
            if (const auto removed = source.find("remove"); removed != source.end() && removed->is_array()) {
                for (const auto& entry : *removed) {
                    const auto type = bareName(entry.is_string() ? entry.get<std::string>() :
                                               stringOr(entry, "plant"));
                    if (!type.empty()) change.remove.push_back(type);
                }
            }
            if (!change.add.empty() || !change.remove.empty()) out.changes.push_back(std::move(change));
        }
    }
    if (const auto delays = found->find("dropDelayConditions"); delays != found->end() && delays->is_array()) {
        for (const auto& entry : *delays) {
            if (!entry.is_object()) continue;
            const int delay = intOr(entry, "delay");
            if (delay > 0) out.dropDelays.push_back(delay);
        }
        std::sort(out.dropDelays.begin(), out.dropDelays.end());
        out.dropDelays.erase(std::unique(out.dropDelays.begin(), out.dropDelays.end()), out.dropDelays.end());
    }
}

void readProtect(const Json& parent, ProtectSpec& out) {
    const auto found = parent.find("protectThePlant");
    if (found == parent.end() || !found->is_object()) return;
    out.failWhenProtectedPlantDies = boolOr(*found, "failWhenProtectedPlantDies");
    // `-1` keeps "the sheet did not say" apart from a real zero: `egypt_56` says zero explicitly
    // and listing fifteen plants it does not require must not turn into "all fifteen are required".
    const auto count = found->find("mustProtectCount");
    out.mustProtectCount = (count != found->end() && !count->is_null()) ? intOr(*found, "mustProtectCount") : -1;
    if (const auto plants = found->find("plants"); plants != found->end() && plants->is_array()) {
        for (const auto& entry : *plants) {
            if (!entry.is_object()) continue;
            InitialPlant plant;
            plant.plant = bareName(stringOr(entry, "plant"));
            plant.gridX = intOr(entry, "gridX");
            plant.gridY = intOr(entry, "gridY");
            if (plant.plant.empty()) continue;
            out.plants.push_back(plant);
        }
    }
}

/// The special spawner modules, in the order the report prints them.
constexpr SpawnerKind kSpawnerKinds[] = {SpawnerKind::grid,    SpawnerKind::portal, SpawnerKind::storm,
                                         SpawnerKind::spider,  SpawnerKind::ground, SpawnerKind::dino,
                                         SpawnerKind::beach,   SpawnerKind::fish,  SpawnerKind::distributedZombies};
constexpr const char* kSpawnerKeys[] = {"grid", "portal", "storm", "spider", "ground", "dino", "beach", "fish",
                                        "distributedZombies"};
static_assert(std::size(kSpawnerKinds) == std::size(kSpawnerKeys), "spawner kind/key tables must match");

/// `RTID(carnie@ZombieTypes)` -> `ZombieTypes`; a bare name (no RTID wrapper) counts as a zombie.
std::string rtidCategory(const std::string& raw) {
    const std::string prefix = "RTID(";
    if (raw.rfind(prefix, 0) != 0) return "ZombieTypes";
    const auto at = raw.find('@');
    if (at == std::string::npos) return "ZombieTypes";
    std::string category = raw.substr(at + 1);
    const auto close = category.find(')');
    if (close != std::string::npos) category = category.substr(0, close);
    return category;
}

/// The compiler supplies a canonical type for a local reference whose definition
/// matches a supported global enemy. Keep reporting unresolved references.
void readSpawnerZombies(const Json& entry, std::vector<SpawnerZombie>& out, int& nonZombie) {
    const auto found = entry.find("zombies");
    if (found == entry.end() || !found->is_array()) return;
    for (const auto& row : *found) {
        if (!row.is_object()) continue;
        const std::string raw = stringOr(row, "type");
        if (raw.empty()) continue;
        const std::string category = rtidCategory(raw);
        std::string type;
        if (category == "ZombieTypes") type = bareName(raw);
        else if (category == "." || category == "CurrentLevel") type = stringOr(row, "resolvedZombieType");
        if (type.empty()) {
            ++nonZombie;
            continue;
        }
        // Special wave sheets number lanes from one. Missing or negative rows
        // still leave the choice to the spawner.
        const int lane = intOr(row, "row", -1);
        out.push_back({std::move(type), lane > 0 ? lane - 1 : lane});
    }
}

/// T66: the special spawner modules. Every kind keeps its own column/row meaning, but they all
/// end in the same three questions - which wave, which cells, which zombies - so one reader with
/// a per-kind switch is enough. Rows the kernel cannot place are counted, never dropped:
/// `spawners.<kind>.unscheduled` for a row the sheet never gave a wave, `spawners.fish.creatures`
/// for creature entries and `spawners.spider.notypes` for a positive count without a payload.
void readSpawners(const Json& level, std::vector<SpawnerSpec>& out, std::vector<UnknownMechanic>& unknown) {
    const auto spawners = level.find("spawners");
    if (spawners == level.end() || !spawners->is_object()) return;
    const auto pushUnknown = [&unknown](std::string kind, int count) {
        if (count <= 0) return;
        for (auto& entry : unknown) {
            if (entry.kind != kind) continue;
            entry.count += count;
            return;
        }
        unknown.push_back(UnknownMechanic{std::move(kind), count});
    };
    for (std::size_t index = 0; index < std::size(kSpawnerKeys); ++index) {
        const SpawnerKind kind = kSpawnerKinds[index];
        const auto found = spawners->find(kSpawnerKeys[index]);
        if (found == spawners->end() || !found->is_array()) continue;
        SpawnerSpec spec;
        spec.kind = kind;
        int scheduled = 0;
        int unscheduled = 0;
        int nonZombie = 0;
        for (const auto& entry : *found) {
            if (!entry.is_object()) continue;
            SpawnerRow row;
            row.kind = kind;
            row.alias = stringOr(entry, "alias");
            row.wave = intOr(entry, "wave");
            row.columnStart = intOr(entry, "columnStart", -1);
            row.columnEnd = intOr(entry, "columnEnd", -1);
            row.row = intOr(entry, "dinoRow", -1);
            if (kind == SpawnerKind::distributedZombies) {
                const int lane = intOr(entry, "row", -1);
                row.row = lane > 0 ? lane - 1 : lane;
            }
            if (kind == SpawnerKind::portal) {
                // A portal names a cell, not a band: `portalRow`/`portalColumn` are the only
                // placement facts it carries, so they feed the row/column the kernel reads.
                row.row = intOr(entry, "portalRow", -1);
                row.columnEnd = intOr(entry, "portalColumn", -1);
                row.columnStart = row.columnEnd;
            }
            row.groupSize = intOr(entry, "groupSize");
            row.betweenGroups = numberOr(entry, "timeBetweenGroups");
            row.waitSeconds = numberOr(entry, "zombieSpawnWaitTime");
            row.count = intOr(entry, "spiderCount", intOr(entry, "zombieCount"));
            readSpawnerZombies(entry, row.zombies, nonZombie);
            if (kind == SpawnerKind::grid) {
                row.requiresGridSource = boolOr(entry, "suppressActionIfNoGridItemsFound") ||
                                         intOr(entry, "suppressActionIfNoGridItemsFound") != 0;
                if (const auto types = entry.find("gridTypes"); types != entry.end() && types->is_array()) {
                    for (const auto& type : *types) {
                        if (type.is_string()) row.gridSourceTypes.push_back(bareName(type.get<std::string>()));
                    }
                }
            }
            if (kind == SpawnerKind::spider) {
                row.fallSeconds = numberOr(entry, "zombieFallTime");
                row.waveStartMessage = stringOr(entry, "waveStartMessage");
                if (row.count > 0) {
                    const auto name = bareName(stringOr(entry, "spiderZombieName"));
                    if (name.empty()) pushUnknown("spawners.spider.notypes", 1);
                    else row.zombies.push_back(SpawnerZombie{name, -1});
                }
            }
            if (kind == SpawnerKind::fish) {
                // `fishes[]` are CreatureTypes (hermit crabs), not zombies: the kernel has no
                // creature entity, so they stay counted rather than turned into zombies.
                if (const auto fishes = entry.find("fishes"); fishes != entry.end() && fishes->is_array()) {
                    pushUnknown("spawners.fish.creatures", static_cast<int>(fishes->size()));
                }
            }
            // A portal names no zombies: it redirects the wave's own spawns. A dino names no
            // zombies either: it sweeps a row. Both are still rows the kernel runs, so they are
            // kept even with an empty `zombies` list.
            const bool needsZombies = kind == SpawnerKind::grid || kind == SpawnerKind::storm ||
                                      kind == SpawnerKind::ground || kind == SpawnerKind::beach ||
                                      kind == SpawnerKind::fish || kind == SpawnerKind::distributedZombies;
            if (needsZombies && row.zombies.empty() && kind != SpawnerKind::beach) continue;
            if (row.scheduled()) ++scheduled;
            else ++unscheduled;
            spec.rows.push_back(std::move(row));
        }
        if (unscheduled > 0) pushUnknown(std::string("spawners.") + kSpawnerKeys[index] + ".unscheduled", unscheduled);
        if (nonZombie > 0) pushUnknown(std::string("spawners.") + kSpawnerKeys[index] + ".nonzombie", nonZombie);
        if (scheduled > 0) out.push_back(std::move(spec));
    }
}

bool supportedRegionalGridType(const std::string& type) {
    return type == "gravestone_dark" || type == "gravestone_egypt" || type == "gravestone_tutorial" ||
           type == "gravestoneSunOnDestruction" || type == "gravestonePlantfoodOnDestruction" ||
           type == "volcano_blast" || marketCrateOf(type) != nullptr;
}

void readGravestones(const Json& parent, std::vector<GravestoneWave>& out,
                     std::vector<UnknownMechanic>& unknown) {
    const auto spawners = parent.find("spawners");
    if (spawners == parent.end() || !spawners->is_object()) return;
    const auto found = spawners->find("gravestone");
    if (found == spawners->end() || !found->is_array()) return;
    int unpositioned = 0;
    int unknownDestroyClass = 0;
    int unscheduledDestruction = 0;
    int unscheduledPlacement = 0;
    int unsupportedRegionTypes = 0;
    int volcanoHazards = 0;
    for (const auto& entry : *found) {
        if (!entry.is_object()) continue;
        GravestoneWave wave;
        // Only an explicit zero can occupy the opening slot. A missing schedule is diagnostic.
        wave.wave = intOr(entry, "wave", -1);
        const auto classes = entry.find("gridClassesToDestroy");
        const bool destroys = classes != entry.end() && classes->is_array() && !classes->empty();
        if (destroys) {
            if (wave.wave < 0) {
                ++unscheduledDestruction;
            } else {
                const auto typesByClass = entry.find("gridTypesToDestroy");
                for (const auto& name : *classes) {
                    if (!name.is_string()) continue;
                    if (typesByClass != entry.end() && typesByClass->is_object()) {
                        const auto types = typesByClass->find(name.get_ref<const std::string&>());
                        if (types != typesByClass->end() && types->is_array() && !types->empty()) {
                            for (const auto& type : *types) {
                                if (type.is_string()) wave.destroyTypes.push_back(type.get<std::string>());
                            }
                            continue;
                        }
                    }
                    ++unknownDestroyClass;
                }
            }
        }
        if (const auto positions = entry.find("spawnPositionsPool");
            positions != entry.end() && positions->is_array()) {
            for (const auto& row : *positions) {
                if (!row.is_object()) continue;
                GridItemPlacement placement;
                placement.gridX = intOr(row, "mX", -1);
                placement.gridY = intOr(row, "mY", -1);
                if (placement.gridX < 0 || placement.gridY < 0) continue;
                placement.wave = wave.wave;
                wave.positions.push_back(placement);
            }
        }
        if (wave.positions.empty()) {
            const auto pool = entry.find("gravestonePool");
            const bool spawns = pool != entry.end() && pool->is_array() && !pool->empty();
            const auto rect = entry.find("spawnPositionsRect");
            if (wave.wave >= 0 && spawns && rect != entry.end() && rect->is_object()) {
                GridItemRegion region;
                region.col = intOr(*rect, "mX", -1);
                region.row = intOr(*rect, "mY", -1);
                region.width = intOr(*rect, "mWidth");
                region.height = intOr(*rect, "mHeight");
                if (region.col >= 0 && region.row >= 0 && region.width > 0 && region.height > 0) {
                    bool warnsOfVolcano = false;
                    for (const auto& row : *pool) {
                        if (!row.is_object()) continue;
                        const auto type = bareName(stringOr(row, "type"));
                        const int count = intOr(row, "count");
                        if (count <= 0 || !supportedRegionalGridType(type)) {
                            ++unsupportedRegionTypes;
                            continue;
                        }
                        warnsOfVolcano = warnsOfVolcano || type == "volcano_blast";
                        region.drops.push_back({type, count});
                    }
                    if (warnsOfVolcano) ++volcanoHazards;
                    if (!region.drops.empty()) wave.region = std::move(region);
                }
            }
            if (!wave.region && (!destroys || spawns)) ++unpositioned;
            out.push_back(std::move(wave));
            continue;
        }
        if (wave.wave < 0) ++unscheduledPlacement;
        std::string fallback;
        std::size_t placed = 0;
        if (const auto pool = entry.find("gravestonePool"); pool != entry.end() && pool->is_array()) {
            for (const auto& row : *pool) {
                if (!row.is_object()) continue;
                const auto type = bareName(stringOr(row, "type"));
                if (fallback.empty()) fallback = type;
                const auto requested = static_cast<std::size_t>(std::max(0, intOr(row, "count")));
                const auto count = std::min(requested, wave.positions.size() - placed);
                for (std::size_t i = 0; i < count; ++i) {
                    wave.positions[placed++].item = type.empty() ? "gravestone" : type;
                }
            }
        }
        if (placed > 0) wave.positions.resize(placed);
        else {
            for (auto& placement : wave.positions) placement.item = fallback.empty() ? "gravestone" : fallback;
        }
        out.push_back(std::move(wave));
    }
    if (unpositioned > 0) unknown.push_back({"spawners.gravestone.unpositioned", unpositioned});
    if (unknownDestroyClass > 0) unknown.push_back({"spawners.gravestone.destroy_class", unknownDestroyClass});
    if (unscheduledDestruction > 0) {
        unknown.push_back({"spawners.gravestone.destroy_unscheduled", unscheduledDestruction});
    }
    if (unscheduledPlacement > 0) unknown.push_back({"spawners.gravestone.unscheduled", unscheduledPlacement});
    if (unsupportedRegionTypes > 0) unknown.push_back({"spawners.gravestone.region_type", unsupportedRegionTypes});
    if (volcanoHazards > 0) unknown.push_back({"spawners.gravestone.volcano_hazard", volcanoHazards});
}

/// T88: the Events module. Two kinds carry a meaning the kernel can honour - a tide change names
/// a destination column at a wave (`ChangeType: absolute` in every shipped row) and a frost wind
/// names a wave plus the rows it blows over (`Row: -1` = every row). Anything the sheet left
/// without a wave is counted instead of being run at a guessed wave.
void readEvents(const Json& level, EventsSpec& out, std::vector<UnknownMechanic>& unknown) {
    const auto push = [&unknown](std::string kind, int count) {
        if (count <= 0) return;
        for (auto& entry : unknown) {
            if (entry.kind != kind) continue;
            entry.count += count;
            return;
        }
        unknown.push_back(UnknownMechanic{std::move(kind), count});
    };
    const auto found = level.find("events");
    if (found == level.end() || !found->is_object()) return;

    if (const auto tide = found->find("tide"); tide != found->end() && tide->is_array()) {
        for (const Json& row : *tide) {
            if (!row.is_object()) continue;
            const int wave = intOr(row, "wave", 0);
            const int amount = intOr(row, "changeAmount", 0);
            const std::string type = stringOr(row, "changeType");
            if (wave <= 0) {
                push("events.tide.unscheduled", 1);
                continue;
            }
            // Only an absolute change names a column. A relative one would have to know the
            // waterline it starts from, which no shipped row states, so it is counted.
            if (type != "absolute") {
                push("events.tide.relative", 1);
                continue;
            }
            out.tide.push_back(TideChange{wave, amount, type});
        }
        std::sort(out.tide.begin(), out.tide.end(),
                  [](const TideChange& a, const TideChange& b) {
                      if (a.wave != b.wave) return a.wave < b.wave;
                      return a.column < b.column;
                  });
    }

    if (const auto frost = found->find("frost"); frost != found->end() && frost->is_array()) {
        for (const Json& row : *frost) {
            if (!row.is_object()) continue;
            const int wave = intOr(row, "wave", 0);
            FrostWind wind;
            wind.wave = wave;
            if (const auto winds = row.find("winds"); winds != row.end() && winds->is_array()) {
                for (const Json& entry : *winds) {
                    if (!entry.is_object()) continue;
                    const int windRow = intOr(entry, "row", -1);
                    if (windRow < -1) continue;
                    const std::string direction = stringOr(entry, "direction");
                    if (wind.direction.empty()) wind.direction = direction;
                    if (std::find(wind.rows.begin(), wind.rows.end(), windRow) == wind.rows.end()) {
                        wind.rows.push_back(windRow);
                    }
                }
            }
            if (wave <= 0) {
                push("events.frost.unscheduled", 1);
                continue;
            }
            if (wind.rows.empty()) {
                push("events.frost.empty", 1);
                continue;
            }
            std::sort(wind.rows.begin(), wind.rows.end());
            out.frost.push_back(std::move(wind));
        }
        std::sort(out.frost.begin(), out.frost.end(),
                  [](const FrostWind& a, const FrostWind& b) { return a.wave < b.wave; });
    }
}

/// T88: `BoardGridMapProps.Values`, carried as data. A mask whose shape is not the sheet's 5x9
/// would be a different board than the level's own rows/cols, so it is counted rather than
/// applied.
void readBoardGrid(const Json& level, BoardGridSpec& out, std::vector<UnknownMechanic>& unknown) {
    const auto found = level.find("boardGrid");
    if (found == level.end() || !found->is_object()) return;
    BoardGridSpec spec;
    spec.alias = stringOr(*found, "alias");
    spec.width = intOr(*found, "width", 0);
    spec.height = intOr(*found, "height", 0);
    const auto rows = found->find("rows");
    if (rows == found->end() || !rows->is_array()) {
        unknown.push_back({"boardGrid.malformed", 1});
        return;
    }
    for (const Json& row : *rows) {
        if (!row.is_array()) {
            unknown.push_back({"boardGrid.malformed", 1});
            return;
        }
        std::vector<int> cells;
        cells.reserve(row.size());
        for (const Json& cell : row) {
            cells.push_back(cell.is_number_integer() ? cell.get<int>() : 0);
        }
        spec.cells.push_back(std::move(cells));
    }
    const int height = static_cast<int>(spec.cells.size());
    const int width = spec.cells.empty() ? 0 : static_cast<int>(spec.cells.front().size());
    if (height <= 0 || width <= 0 || (spec.height > 0 && spec.height != height) ||
        (spec.width > 0 && spec.width != width)) {
        unknown.push_back({"boardGrid.malformed", 1});
        return;
    }
    spec.height = height;
    spec.width = width;
    out = std::move(spec);
}

/// T88: the mutators. `LevelMutatorMaxSunProps.maxSunOverride` states a rule - the sun bank may
/// not hold more than N - and is applied. `LevelMutatorModuleProperties` / `...TableProps` rows
/// are mission wrappers (`LevelTimer`, `KillZombies1`, `PlantsLost2`...) with no modifier in
/// them, so they are counted as unknown instead of being read as a multiplier the sheet never
/// gave. There is no speed/health/damage/sun-production multiplier anywhere in the 21 levels.
void readMutators(const Json& level, MutatorSpec& out, std::vector<UnknownMechanic>& unknown) {
    const auto found = level.find("mutators");
    if (found == level.end() || !found->is_array()) return;
    int wrappers = 0;
    for (const Json& row : *found) {
        if (!row.is_object()) continue;
        if (const auto cap = row.find("maxSunOverride"); cap != row.end() && cap->is_number_integer()) {
            const int value = cap->get<int>();
            if (value > 0) out.maxSun = std::max(out.maxSun, value);
            continue;
        }
        ++wrappers;
    }
    out.challengeRows = wrappers;
    if (const auto profile = level.find("mutatorProfile"); profile != level.end() && profile->is_object()) {
        out.withProfile = true;
        if (const auto setup = profile->find("setup"); setup != profile->end() && setup->is_object()) {
            out.startSunDelta = std::clamp(intOr(*setup, "startSunDelta", 0), -10000, 10000);
            out.profileSunCap = std::clamp(intOr(*setup, "maxSun", 0), 0, 100000);
            out.seedSlots = std::clamp(intOr(*setup, "seedSlots", 0), 0, 8);
            out.firstWaveSeconds = std::clamp(intOr(*setup, "firstWaveSeconds", 0), 0, 120);
            out.mowerRefills = std::clamp(intOr(*setup, "mowerRefills", 0), -1, 1);
            if (setup->contains("startingFood"))
                out.startingFood = std::clamp(intOr(*setup, "startingFood", 0), 0, 5);
            if (const auto mold = setup->find("mold"); mold != setup->end() && mold->is_array()) {
                for (const auto& cell : *mold) {
                    if (cell.is_array() && cell.size() == 2 &&
                        cell[0].is_number_integer() && cell[1].is_number_integer())
                        out.moldCells.emplace_back(cell[0].get<int>(), cell[1].get<int>());
                }
            }
            if (const auto grid = setup->find("gridItems"); grid != setup->end() && grid->is_array()) {
                for (const auto& cell : *grid) {
                    if (cell.is_array() && cell.size() == 3 && cell[0].is_number_integer() &&
                        cell[1].is_number_integer() && cell[2].is_string())
                        out.gridItems.push_back({cell[2].get<std::string>(), cell[1].get<int>(), cell[0].get<int>()});
                }
            }
            if (const auto family = setup->find("familyFactors"); family != setup->end() && family->is_array()) {
                for (const auto& factor : *family) {
                    if (!factor.is_object()) continue;
                    auto name = stringOr(factor, "family");
                    if (name.empty()) continue;
                    out.familyFactors.push_back({std::move(name),
                        std::clamp(numberOr(factor, "damage", 1), 0.0, 10.0),
                        std::clamp(numberOr(factor, "condition", 1), 0.0, 10.0)});
                }
            }
            if (const auto sky = setup->find("skySun"); sky != setup->end() && sky->is_object()) {
                out.initialSkySun = std::clamp(numberOr(*sky, "initialSeconds", 0.0), 0.0, 120.0);
                out.skySunInterval = std::clamp(numberOr(*sky, "intervalSeconds", 0.0), 0.0, 120.0);
            }
        }
        if (const auto goals = profile->find("objectives"); goals != profile->end() && goals->is_array()) {
            for (const auto& item : *goals) {
                if (!item.is_object()) continue;
                const auto kind = stringOr(item, "kind");
                static constexpr std::string_view supported[] = {"beatLevel", "plantsLost", "timer", "killsInTime",
                    "conditions", "destroyGridItems", "zombieDistance", "simultaneousPlants", "score", "sunProduced", "protect"};
                if (std::find(std::begin(supported), std::end(supported), kind) == std::end(supported)) continue;
                MutatorObjective goal{kind, intOr(item, "value", 0), intOr(item, "seconds", 0),
                                      stringOr(item, "role") == "mainchallenge", {}};
                if (const auto filters = item.find("filters"); filters != item.end() && filters->is_array()) {
                    for (const auto& filter : *filters)
                        if (filter.is_string()) goal.filters.push_back(filter.get<std::string>());
                }
                out.objectives.push_back(std::move(goal));
            }
        }
        if (const auto unapplied = profile->find("unapplied"); unapplied != profile->end() && unapplied->is_array())
            for (const auto& alias : *unapplied)
                if (alias.is_string()) out.unapplied.push_back(alias.get<std::string>());
    }
    if (wrappers > 0) {
        for (auto& entry : unknown) {
            if (entry.kind != "mutators") continue;
            entry.count += wrappers;
            return;
        }
        unknown.push_back({"mutators", wrappers});
    }
}

/// Present-but-unimplemented modules. `spawners.jittered` is the ordinary wave source and is
/// covered, `spawners.gravestone` has its own reader, and the known special spawner kinds are
/// read by `readSpawners`.
void readUnknowns(const Json& level, std::vector<UnknownMechanic>& out) {
    const auto push = [&out](std::string kind, int count) {
        if (count <= 0) return;
        for (auto& entry : out) {
            if (entry.kind != kind) continue;
            entry.count += count;
            return;
        }
        out.push_back(UnknownMechanic{std::move(kind), count});
    };
    // T88: `events`, `mutators` and `boardGrid` are no longer counted here - `readEvents`,
    // `readMutators` and `readBoardGrid` run them, and each counts only the part of its module
    // that the sheet left without semantics (an untimed row, a challenge wrapper, a malformed
    // mask). What is left in this function is the spawner kinds the kernel cannot place.
    if (const auto spawners = level.find("spawners"); spawners != level.end() && spawners->is_object()) {
        for (auto it = spawners->begin(); it != spawners->end(); ++it) {
            const std::string kind = it.key();
            if (kind == "jittered" || kind == "gravestone") continue;
            if (std::find(std::begin(kSpawnerKeys), std::end(kSpawnerKeys), kind) != std::end(kSpawnerKeys)) continue;
            if (it->is_array()) {
                push("spawners." + kind, static_cast<int>(it->size()));
            } else if (it->is_object()) {
                push("spawners." + kind, 1);
            }
        }
    }
    std::sort(out.begin(), out.end(),
              [](const UnknownMechanic& a, const UnknownMechanic& b) { return a.kind < b.kind; });
}

LevelMechanics parseLevel(const std::string& id, const Json& level) {
    LevelMechanics mechanics;
    mechanics.id = id;
    if (!level.is_object()) return mechanics;
    readPlacements(level, "initialPlants", mechanics.initialPlants);
    int unresolvedGridItems = 0;
    readGridItems(level, mechanics.initialGridItems, unresolvedGridItems);
    if (unresolvedGridItems > 0) {
        mechanics.unknownMechanics.push_back({"initialGridItems.unresolved", unresolvedGridItems});
    }
    readConveyor(level, mechanics.conveyor);
    readProtect(level, mechanics.protect);
    readGravestones(level, mechanics.gravestones, mechanics.unknownMechanics);
    readSpawners(level, mechanics.spawners, mechanics.unknownMechanics);
    readEvents(level, mechanics.events, mechanics.unknownMechanics);
    readBoardGrid(level, mechanics.boardGrid, mechanics.unknownMechanics);
    readMutators(level, mechanics.mutators, mechanics.unknownMechanics);
    readUnknowns(level, mechanics.unknownMechanics);
    std::sort(mechanics.unknownMechanics.begin(), mechanics.unknownMechanics.end(),
              [](const UnknownMechanic& a, const UnknownMechanic& b) { return a.kind < b.kind; });
    return mechanics;
}

} // namespace

bool ConveyorSpec::empty() const {
    return slots.empty() && std::none_of(changes.begin(), changes.end(),
        [](const auto& change) { return !change.add.empty(); });
}

// Resolved outside the anonymous namespace: the helpers above are file-local, this is part of the
// type the rest of the engine sees.
int BoardGridSpec::marked() const {
    int count = 0;
    for (const std::vector<int>& row : cells) {
        for (const int code : row) {
            if (code != 0) ++count;
        }
    }
    return count;
}

int ProtectSpec::requiredSurvivors() const {    if (plants.empty()) return 0;
    // A mission that does not fail on a protected death keeps the plants as set dressing
    // (`failWhenProtectedPlantDies` is the sheet's own switch, and all 286 missions set it).
    if (!failWhenProtectedPlantDies) return 0;
    // `mustProtectCount` is authoritative whenever the sheet gave one - including the explicit
    // zero on `egypt_56`, where fifteen plants are listed and none has to survive.
    if (mustProtectCount >= 0) return mustProtectCount;
    return static_cast<int>(plants.size());
}

MechanicTier mechanicTierFor(const std::string& kind) {
    // Covered: the modules this kernel actually runs. `spawners.jittered` is here because the
    // director already turns that table into the ordinary wave schedule - the rows, counts and
    // per-wave split all reach the lawn, so counting it as a gap would double-report it. The
    // seven spawner kinds T66 wired are here for the same reason: their rows now become zombies
    // (or a portal/dino event) on the wave the sheet names.
    static const char* kCovered[] = {"initialPlants",
                                     "initialGridItems",
                                     "conveyor",
                                     "protectThePlant",
                                     "spawners.gravestone",
                                     "spawners.jittered",
                                     "spawners.grid",
                                     "spawners.portal",
                                     "spawners.storm",
                                     "spawners.spider",
                                     "spawners.ground",
                                     "spawners.dino",
                                     "spawners.beach",
                                     "spawners.fish",
                                     "spawners.distributedZombies",
                                     // T88: the Events module's two documented kinds, the board
                                     // mask (carried as data) and the one mutator that states a
                                     // rule. Everything else in those modules stays unknown.
                                     "events.tide",
                                     "events.frost",
                                     "boardGrid",
                                     "mutators.maxSun"};
    for (const char* name : kCovered) {
        if (kind == name) return MechanicTier::covered;
    }
    return MechanicTier::unknown;
}

const char* spawnerKindName(SpawnerKind kind) {
    switch (kind) {
    case SpawnerKind::grid: return "spawners.grid";
    case SpawnerKind::portal: return "spawners.portal";
    case SpawnerKind::storm: return "spawners.storm";
    case SpawnerKind::spider: return "spawners.spider";
    case SpawnerKind::ground: return "spawners.ground";
    case SpawnerKind::dino: return "spawners.dino";
    case SpawnerKind::beach: return "spawners.beach";
    case SpawnerKind::fish: return "spawners.fish";
    case SpawnerKind::distributedZombies: return "spawners.distributedZombies";
    }
    return "spawners.grid";
}

bool LevelMechanics::hasSpawners() const {
    for (const SpawnerSpec& spec : spawners) {
        if (!spec.empty()) return true;
    }
    return false;
}

const SpawnerSpec* LevelMechanics::spawner(SpawnerKind kind) const {
    for (const SpawnerSpec& spec : spawners) {
        if (spec.kind == kind) return &spec;
    }
    return nullptr;
}

std::size_t LevelMechanicsTable::withSpawners(SpawnerKind kind) const {
    const auto found = spawnerLevels_.find(kind);
    return found == spawnerLevels_.end() ? 0 : found->second;
}

const char* mechanicTierName(MechanicTier tier) {
    switch (tier) {
    case MechanicTier::covered: return "covered";
    case MechanicTier::unknown: return "unknown";
    }
    return "unknown";
}

LevelMechanicsTable LevelMechanicsTable::load(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("mechanics table: " + path.string() + ": cannot open");
    Json document;
    try {
        input >> document;
    } catch (const std::exception& error) {
        throw std::runtime_error("mechanics table: " + path.string() + ": " + error.what());
    }
    if (!document.is_object()) {
        throw std::runtime_error("mechanics table: " + path.string() + ": root is not a JSON object");
    }
    const auto levels = document.find("levels");
    if (levels == document.end() || !levels->is_object()) {
        throw std::runtime_error("mechanics table: " + path.string() + ": no levels object");
    }
    LevelMechanicsTable table;
    for (auto it = levels->begin(); it != levels->end(); ++it) {
        LevelMechanics mechanics = parseLevel(it.key(), it.value());
        if (mechanics.hasConveyor()) ++table.withConveyor_;
        if (!mechanics.initialPlants.empty()) ++table.withInitialPlants_;
        if (!mechanics.initialGridItems.empty()) ++table.withInitialGridItems_;
        if (mechanics.hasProtect()) ++table.withProtect_;
        if (mechanics.hasGravestones()) ++table.withGravestones_;
        if (mechanics.hasEvents()) ++table.withEvents_;
        if (mechanics.hasBoardGrid()) ++table.withBoardGrid_;
        if (mechanics.hasSunCap()) ++table.withSunCap_;
        for (const SpawnerSpec& spec : mechanics.spawners) {
            if (!spec.empty()) ++table.spawnerLevels_[spec.kind];
        }
        if (!mechanics.unknownMechanics.empty()) ++table.withUnknown_;
        table.levels_.emplace(it.key(), std::move(mechanics));
    }
    if (table.levels_.empty()) {
        throw std::runtime_error("mechanics table: " + path.string() + ": the table is empty");
    }
    return table;
}

const LevelMechanicsTable& LevelMechanicsTable::shared() {
    static const LevelMechanicsTable table = [] {
        const std::filesystem::path dir = generatedDir();
        if (dir.empty()) {
            throw std::runtime_error("mechanics table: the generated directory is unknown; set "
                                     "PVZ_GENERATED_DIR or run from the repository root");
        }
        return load(dir / kFileName);
    }();
    return table;
}

const LevelMechanics* LevelMechanicsTable::find(std::string_view id) const {
    const auto it = levels_.find(id);
    return it == levels_.end() ? nullptr : &it->second;
}

} // namespace pvz::engine
