#include "almanac_view.hpp"
#include "env_path.hpp"

#include "actor_view.hpp"
#include "art_index.hpp"
#include "assets.hpp"
#include "loc.hpp"
#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <set>
#include <stdexcept>
#include <utility>

namespace pvz {
namespace {

constexpr float kWidth = 1280.0f;
constexpr float kHeight = 720.0f;

SDL_Color rgb(int r, int g, int b, int a = 255) {
    return SDL_Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                     static_cast<Uint8>(a)};
}

struct Palette {
    SDL_Color page = rgb(14, 20, 26);
    SDL_Color panel = rgb(24, 34, 42);
    SDL_Color row = rgb(32, 45, 54);
    SDL_Color rowSelected = rgb(50, 84, 68);
    SDL_Color rowLocked = rgb(26, 31, 36);
    SDL_Color ink = rgb(238, 238, 226);
    SDL_Color muted = rgb(146, 160, 166);
    SDL_Color dim = rgb(92, 104, 110);
    SDL_Color accent = rgb(150, 216, 96);
    SDL_Color warn = rgb(226, 168, 96);
};

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a),
                 "set draw color");
    sdl::require(SDL_RenderFillRect(renderer, &rect), "fill rectangle");
}

void border(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a),
                 "set draw color");
    sdl::require(SDL_RenderRect(renderer, &rect), "draw rectangle");
}

std::string lower(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

// `zombies` and `Zombie` both mean the right column; anything else is a plant. Kept here so
// `entries()` and `runAlmanac()` cannot disagree about what "plant" means.
std::string normalizeKind(const std::string& raw) {
    const std::string text = lower(raw);
    return (text == "zombie" || text == "zombies") ? "zombie" : "plant";
}

const char* kindLabel(const std::string& kind) { return kind == "zombie" ? "僵尸" : "植物"; }

std::size_t utf8Step(const std::string& text, std::size_t pos) {
    if (pos >= text.size()) return text.size();
    const unsigned char lead = static_cast<unsigned char>(text[pos]);
    std::size_t length = 1;
    if ((lead & 0xE0) == 0xC0) length = 2;
    else if ((lead & 0xF0) == 0xE0) length = 3;
    else if ((lead & 0xF8) == 0xF0) length = 4;
    return std::min(text.size(), pos + length);
}

// Cuts a string at the last codepoint that still fits, so a long id cannot run into the next
// column. Appends an ellipsis when anything was dropped.
std::string clipToWidth(TextRenderer& text, const std::string& value, int size, float maxWidth) {
    if (text.width(value, size) <= maxWidth) return value;
    std::string out;
    std::size_t at = 0;
    while (at < value.size()) {
        const std::size_t next = utf8Step(value, at);
        const std::string candidate = value.substr(0, next);
        if (text.width(candidate + "…", size) > maxWidth) break;
        out = candidate;
        at = next;
    }
    if (out.empty()) return std::string("…");
    return out + "…";
}

// Wraps by codepoint, not by space: the descriptions are Chinese and contain no spaces at all, so
// a word wrapper would emit one over-long line and then clip it.
std::vector<std::string> wrapText(TextRenderer& text, const std::string& value, int size,
                                  float maxWidth, std::size_t maxLines) {
    std::vector<std::string> lines;
    if (value.empty() || maxLines == 0) return lines;
    std::size_t start = 0;
    while (start < value.size() && lines.size() < maxLines) {
        std::size_t end = start;
        std::size_t lastFit = start;
        while (end < value.size()) {
            const std::size_t next = utf8Step(value, end);
            if (text.width(value.substr(start, next - start), size) > maxWidth) break;
            lastFit = next;
            end = next;
        }
        if (lastFit == start) lastFit = utf8Step(value, start);  // one glyph wider than the panel
        lines.push_back(value.substr(start, lastFit - start));
        start = lastFit;
    }
    if (start < value.size() && !lines.empty()) {
        std::string& last = lines.back();
        while (!last.empty() && text.width(last + "…", size) > maxWidth) {
            std::size_t cut = last.size();
            // Step back one codepoint: `cut` may sit inside a multi-byte sequence.
            while (cut > 0 && (static_cast<unsigned char>(last[cut - 1]) & 0xC0) == 0x80) --cut;
            if (cut > 0) --cut;
            while (cut > 0 && (static_cast<unsigned char>(last[cut]) & 0xC0) == 0x80) --cut;
            last = last.substr(0, cut);
        }
        last += "…";
    }
    return lines;
}

Json readJsonOrNull(const std::filesystem::path& file, std::string& note) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (!note.empty()) note += "; ";
        note += pathUtf8(file) + ": not found";
        return Json();
    }
    try {
        return Json::parse(in);
    } catch (const Json::exception& error) {
        if (!note.empty()) note += "; ";
        note += pathUtf8(file) + ": invalid JSON (" + error.what() + ")";
        return Json();
    }
}

std::string textField(const Json& object, const char* key) {
    if (!object.is_object()) return {};
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) return {};
    return found->get<std::string>();
}

int intField(const Json& object, const char* key, int fallback) {
    if (!object.is_object()) return fallback;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_integer()) return fallback;
    return found->get<int>();
}

/// Display text the compiled table does not carry: `content/*.json` keeps the prose for the ids it
/// knows, and `content/almanac.json` keeps the almanac blurb keyed by plant id.
struct DisplayText {
    std::string name;
    std::string description;
    int cost = -1;
    int hp = -1;
};

struct DisplayTables {
    std::map<std::string, DisplayText> plants;
    std::map<std::string, DisplayText> zombies;
    std::string note;
};

DisplayText readDisplayEntry(const Json& object) {
    DisplayText out;
    out.name = textField(object, "name_zh");
    if (out.name.empty()) out.name = textField(object, "name_en");
    out.description = textField(object, "desc_zh");
    out.cost = intField(object, "cost", -1);
    out.hp = intField(object, "hp", -1);
    return out;
}

DisplayTables loadDisplayTables(const std::filesystem::path& contentRoot) {
    DisplayTables tables;
    const Json plants = readJsonOrNull(contentRoot / "plants.json", tables.note);
    if (plants.is_array()) {
        for (const Json& row : plants) {
            const std::string id = textField(row, "id");
            if (!id.empty()) tables.plants[id] = readDisplayEntry(row);
        }
    }
    const Json zombies = readJsonOrNull(contentRoot / "zombies.json", tables.note);
    if (zombies.is_array()) {
        for (const Json& row : zombies) {
            const std::string id = textField(row, "id");
            if (!id.empty()) tables.zombies[id] = readDisplayEntry(row);
        }
    }
    // `almanac.json` is the one file with a real blurb; it only covers the plants the client
    // itself ships, which is 27 of the 167 almanac rows.
    const Json almanac = readJsonOrNull(contentRoot / "almanac.json", tables.note);
    const auto list = almanac.is_object() ? almanac.find("plants") : almanac.end();
    if (almanac.is_object() && list != almanac.end() && list->is_object()) {
        for (auto entry = list->begin(); entry != list->end(); ++entry) {
            const Json& row = entry.value();
            const std::string desc = textField(row, "desc");
            auto found = tables.plants.find(entry.key());
            if (found == tables.plants.end()) {
                DisplayText created;
                created.description = desc;
                tables.plants[entry.key()] = created;
            } else if (!desc.empty()) {
                found->second.description = desc;
            }
        }
    }
    return tables;
}

std::string familyToken(const Json& stats) {
    if (!stats.is_array()) return {};
    for (const Json& stat : stats) {
        if (textField(stat, "statType") != "family") continue;
        std::string key = textField(stat, "valueKey");
        const std::string prefix = "STAT_FAMILY_";
        if (key.rfind(prefix, 0) == 0) key = key.substr(prefix.size());
        return lower(key);
    }
    return {};
}

std::string statValueKey(const Json& stats, const char* type) {
    if (!stats.is_array()) return {};
    for (const Json& stat : stats) {
        if (textField(stat, "statType") == type) return textField(stat, "valueKey");
    }
    return {};
}

std::vector<AlmanacStat> readStats(const Json& stats) {
    std::vector<AlmanacStat> out;
    if (!stats.is_array()) return out;
    for (const Json& stat : stats) {
        AlmanacStat row;
        row.type = textField(stat, "statType");
        row.name = textField(stat, "statName");
        row.typeKey = textField(stat, "typeKey");
        row.valueKey = textField(stat, "valueKey");
        out.push_back(std::move(row));
    }
    return out;
}

std::vector<AlmanacEntry> readEntries(const Json& rows, const std::string& kind,
                                      const std::map<std::string, DisplayText>& display,
                                      const loc::Strings& strings,
                                      std::vector<std::string>* unknowns = nullptr) {
    std::vector<AlmanacEntry> entries;
    if (!rows.is_array()) return entries;
    for (const Json& row : rows) {
        AlmanacEntry entry;
        entry.id = textField(row, "id");
        if (entry.id.empty()) continue;
        entry.kind = kind;
        entry.nameKey = textField(row, "nameKey");
        entry.descKey = textField(row, "descKey");
        entry.world = textField(row, "world");
        entry.levels = intField(row, "levels", 0);
        // `row["stats"]` on a const json goes through `at()` and throws for a row without the key,
        // so the array is looked up once and an absent one is an empty one.
        static const Json kNoStats = Json::array();
        const auto statsIt = row.find("stats");
        const Json& stats = statsIt == row.end() ? kNoStats : *statsIt;
        entry.stats = readStats(stats);
        entry.family = kind == "zombie" ? textField(row, "zombieClass") : familyToken(stats);
        entry.costKey = statValueKey(stats, "suncost");
        entry.hpKey = statValueKey(stats, "armor");
        std::string contentName;
        const auto found = display.find(entry.id);
        if (found != display.end()) {
            contentName = found->second.name;
            entry.description = found->second.description;
            entry.cost = found->second.cost;
            entry.hp = found->second.hp;
        }
        // B6b -> S8.3: the display name is Chinese or nothing. Order is LawnStrings`zh` -> the
        // hand-written `name_zh` of the content tables -> the id (drawn with a `?` prefix, see
        // `almanacNameText`). English is deliberately not a source: a handful of content rows carry
        // only `name_en` (`MoonFlower`, `Nightcap`, `OlivePit`), and printing those on a Chinese
        // screen was the same defect as printing the id. `nameFromContent` still means "a content
        // table named this", so the existing counts and the three cases stay distinguishable.
        entry.nameFromContent = !contentName.empty();
        if (!entry.nameKey.empty()) {
            // `stringRow`, not `row`: the loop variable above is the table row, and shadowing it
            // here read as the same object in review (MSVC C4456).
            const loc::Entry* stringRow = strings.find(entry.nameKey);
            if (stringRow != nullptr && !stringRow->zh.empty()) entry.name = stringRow->zh;
        }
        if (entry.name.empty() && !contentName.empty()) entry.name = contentName;
        if (entry.description.empty() && !entry.descKey.empty())
            entry.description = loc::resolve(strings, entry.descKey, std::string());
        if (entry.name.empty()) entry.name = entry.id;
        // S8.2: the shipped prose is a template (`{KEYWORD}范围：{STAT}…`). It is cleaned here, at the
        // one place the row is built, so every consumer (panel, JSON, a later report) sees the same
        // text and no brace can reach the screen. The tokens that could not be filled are collected
        // instead of printed.
        std::map<std::string, std::string> replaces;
        replaces["PLANT_NAME"] = entry.name;
        replaces["PLANT"] = entry.name;
        replaces["ZOMBIE_NAME"] = entry.name;
        replaces["NAME"] = entry.name;
        if (!entry.world.empty()) replaces["WORLD"] = entry.world;
        if (entry.cost >= 0) replaces["COST"] = std::to_string(entry.cost);
        if (entry.hp >= 0) replaces["HP"] = std::to_string(entry.hp);
        if (!entry.family.empty()) replaces["FAMILY"] = entry.family;
        const TemplateText cleaned = cleanTemplateText(entry.description, replaces);
        entry.description = cleaned.text;
        if (unknowns != nullptr)
            for (const std::string& token : cleaned.unknowns)
                if (std::find(unknowns->begin(), unknowns->end(), token) == unknowns->end())
                    unknowns->push_back(token);
        entries.push_back(std::move(entry));
    }
    // Sorted by id here rather than trusting the file's order: the table is written with
    // `sort_keys`, the arrays are not, and a re-generated table must not reshuffle the screen.
    std::sort(entries.begin(), entries.end(),
              [](const AlmanacEntry& a, const AlmanacEntry& b) { return a.id < b.id; });
    return entries;
}

/// Almanac `HomeWorld` tokens that name a content world by another spelling. `tutorial` is the
/// frontyard intro and `skycity` ships as `sky`; every other token is compared verbatim so a
/// missing mapping can only make an entry *visible*, never invisible.
const std::pair<const char*, const char*> kWorldAliases[] = {
    {"tutorial", "frontyard"},
    {"skycity", "sky"},
};

std::string worldPrefix(const std::string& levelId) {
    std::size_t cut = 0;
    while (cut < levelId.size()) {
        const unsigned char c = static_cast<unsigned char>(levelId[cut]);
        if (std::isdigit(c) || c == '_' || c == '/') break;
        ++cut;
    }
    return lower(levelId.substr(0, cut));
}

/// The localisation table that lives beside the metagame table (B6b).
///
/// `metagameFile` is `<repo>/native/generated/metagame.json`, so its grandparent is the repository
/// root and `loc::load()` probes `<root>/native/generated/lawn_strings.json` from there. Passing the
/// metagame path instead of a content root keeps the two tables from drifting apart: whoever moves
/// one has to move the other. A missing table is not an error - `loc::resolve` then returns the
/// caller's fallback, which is the old behaviour.
loc::Strings loadStrings(const std::filesystem::path& metagameFile) {
    if (metagameFile.empty()) return loc::load(std::string());
    const std::filesystem::path root = metagameFile.parent_path().parent_path();
    return loc::load(root.string());
}

/// A key rendered as itself when the table cannot answer, which is what this screen did before the
/// table existed. `humanizeGameKey` is deliberately not used here: the almanac never had it, so
/// wiring the table must not change the shape of the output when the table is absent.
std::string resolveKey(const loc::Strings& strings, const std::string& key) {
    if (key.empty()) return std::string();
    return loc::resolve(strings, key, key);
}

}  // namespace

const std::vector<AlmanacEntry>& AlmanacData::entries(const std::string& kind) const {
    return kind == "zombie" ? zombies : plants;
}

std::filesystem::path metagameTablePath(const std::filesystem::path& contentRoot) {
    const std::filesystem::path root = contentRoot.parent_path();
    for (const auto& directory : {root / "generated", root / "native" / "generated"}) {
        std::error_code error;
        if (std::filesystem::is_regular_file(directory / "metagame.json", error))
            return directory / "metagame.json";
    }
    if (const std::filesystem::path configured = pvz::envPath("PVZ_GENERATED_DIR");
        !configured.empty()) {
        std::error_code error;
        const std::filesystem::path candidate = configured / "metagame.json";
        if (std::filesystem::is_regular_file(candidate, error)) return candidate;
    }
    return root / "native" / "generated" / "metagame.json";
}

AlmanacData loadAlmanac(const std::filesystem::path& contentRoot) {
    AlmanacData data;
    data.source = metagameTablePath(contentRoot);
    std::string note;
    const Json document = readJsonOrNull(data.source, note);
    if (!document.is_object()) {
        throw std::runtime_error(pathUtf8(data.source) +
                                 ": cannot read metagame.json (regenerate it with "
                                 "tools/contentc/metagame.py)");
    }
    const DisplayTables display = loadDisplayTables(contentRoot);
    const loc::Strings strings = loadStrings(data.source);
    note = note.empty() ? display.note : (display.note.empty() ? note : note + "; " + display.note);
    data.note = note;

    const auto almanac = document.find("almanac");
    if (almanac == document.end() || !almanac->is_object())
        throw std::runtime_error(pathUtf8(data.source) + ": metagame.json has no almanac block");
    const auto plants = almanac->find("plants");
    const auto zombies = almanac->find("zombies");
    if (plants != almanac->end())
        data.plants = readEntries(*plants, "plant", display.plants, strings, &data.textUnknowns);
    if (zombies != almanac->end())
        data.zombies = readEntries(*zombies, "zombie", display.zombies, strings, &data.textUnknowns);
    return data;
}

std::vector<std::string> almanacClearedWorlds(const Progress& progress) {
    std::vector<std::string> worlds;
    for (const auto& entry : progress.levels) {
        if (!entry.second.cleared) continue;
        const std::string prefix = worldPrefix(entry.first);
        if (prefix.empty()) continue;
        if (std::find(worlds.begin(), worlds.end(), prefix) == worlds.end()) worlds.push_back(prefix);
    }
    std::sort(worlds.begin(), worlds.end());
    return worlds;
}

AlmanacData almanacWithProgress(AlmanacData data, const Progress* progress) {
    // No save at all, or a save that has not beaten anything: everything is visible. A wall of
    // grey on a fresh install would say "you know nothing" when the point is "there is a shelf".
    if (progress == nullptr || progress->clearedLevels() == 0) return data;
    const std::vector<std::string> cleared = almanacClearedWorlds(*progress);
    const auto revealed = [&cleared](const std::string& world) {
        if (world.empty()) return true;  // no world token: nothing can gate it
        const std::string token = lower(world);
        if (std::find(cleared.begin(), cleared.end(), token) != cleared.end()) return true;
        for (const auto& alias : kWorldAliases) {
            if (token == alias.first &&
                std::find(cleared.begin(), cleared.end(), alias.second) != cleared.end())
                return true;
        }
        return false;
    };
    for (auto* list : {&data.plants, &data.zombies}) {
        for (AlmanacEntry& entry : *list) entry.seen = revealed(entry.world);
    }
    return data;
}

AlmanacPage almanacPage(const std::vector<AlmanacEntry>& entries, int index, int pageSize) {
    AlmanacPage page;
    page.total = static_cast<int>(entries.size());
    if (page.total == 0 || pageSize <= 0) return page;
    page.index = std::clamp(index, 0, page.total - 1);
    page.pages = (page.total + pageSize - 1) / pageSize;
    page.page = page.index / pageSize;
    page.first = page.page * pageSize;
    page.last = std::min(page.total, page.first + pageSize);
    for (int i = page.first; i < page.last; ++i) page.visible.push_back(i);
    return page;
}

Json almanacJson(const std::string& kind, int index, int total) {
    return Json{{"screen", "almanac"}, {"kind", kind}, {"index", index}, {"total", total}};
}

std::filesystem::path defaultAssetRoot(const std::filesystem::path& contentRoot) {
    if (const std::filesystem::path configured = pvz::envPath("PVZ_ASSET_ROOT");
        !configured.empty()) {
        return configured;
    }
    const std::filesystem::path root = contentRoot.parent_path();
    std::error_code error;
    if (std::filesystem::is_regular_file(root / "assets" / "ui" / "font_zh.ttc", error))
        return root / "assets";
    const std::filesystem::path workspace = root.parent_path();
    if (std::filesystem::is_regular_file(workspace / "PvZ2SHUTTLE" / "assets" / "ui" / "font_zh.ttc",
                                         error))
        return workspace / "PvZ2SHUTTLE" / "assets";
    return root / "assets";
}

// ---------------------------------------------------------------------------------------------
// S8.2: the first-frame portrait lookup and the original's inline text templates.
// ---------------------------------------------------------------------------------------------
namespace {

/// `POPANIM_PLANT_AKEE` and `akee` have to compare equal for the third portrait step, so every
/// prefix word and every separator is dropped first.
std::string normalisedName(const std::string& value) {
    std::string out;
    for (char c : value) {
        const auto raw = static_cast<unsigned char>(c);
        if (std::isalnum(raw) != 0) out.push_back(static_cast<char>(std::tolower(raw)));
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (const char* prefix : {"popanim", "zombie", "plant"}) {
            const std::string head(prefix);
            if (out.size() > head.size() && out.compare(0, head.size(), head) == 0) {
                out.erase(0, head.size());
                changed = true;
            }
        }
    }
    return out;
}

/// Markers the original uses for layout and voice cues. They are not words: deleting them leaves
/// the sentence intact (`{KEYWORD}范围：{STAT}任何地方` -> `范围：任何地方`).
bool markerToken(const std::string& token) {
    static const std::set<std::string> kMarkers{"KEYWORD", "STAT", "FLAVOR", "ICON", "SOUND"};
    if (kMarkers.count(token) != 0) return true;
    const std::string head = token.substr(0, token.find(':'));
    return head == "SAY" || head == "NPC_ENTER" || head == "EXCITED" || head == "PLAYFUL" ||
           head == "SFX" || head == "VOICE";
}

/// Length in bytes of the sentence ender at `at`, 0 when there is none.
std::size_t enderLength(const std::string& raw, std::size_t at) {
    static const char* kEnder[] = {"\xE3\x80\x82", "\xEF\xBC\x81", "\xEF\xBC\x9F", "\xEF\xBC\x9B"};
    for (const char* ender : kEnder)
        if (raw.compare(at, 3, ender) == 0) return 3;
    const char c = raw[at];
    if (c == '\n' || c == '.' || c == '!' || c == '?') return 1;
    return 0;
}

/// Every line trimmed, blank lines dropped: the markers sit at line starts, so removing them leaves
/// indentation behind.
std::string tidyLines(const std::string& value) {
    std::string out;
    std::size_t at = 0;
    while (at <= value.size()) {
        const std::size_t end = value.find('\n', at);
        std::string line = value.substr(at, end == std::string::npos ? std::string::npos : end - at);
        const auto first = line.find_first_not_of(" \t\r");
        const auto last = line.find_last_not_of(" \t\r");
        line = first == std::string::npos ? std::string() : line.substr(first, last - first + 1);
        if (!line.empty()) {
            if (!out.empty()) out += '\n';
            out += line;
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return out;
}

/// The first frame of `model` fitted into `box`, anchored at the model origin (feet centre, the
/// same convention the battle view uses). False when the assets cannot answer.
bool drawPortrait(SDL_Renderer* renderer, AssetCache& cache, const std::string& model,
                  const SDL_FRect& box) {
    if (model.empty()) return false;
    const AssetCache::ModelAsset asset = cache.tryModel(model);
    if (asset.model == nullptr || asset.texture == nullptr) return false;
    const db::Bounds& bounds = asset.model->armature.bounds;
    // Every rig is measured: web exports already carry the drawn extent, but SHUTTLE atlases declare
    // the page size (512 … 4096) with sprites at pivots spread over it, and no arithmetic on that
    // extent lands the character in the box. One offscreen draw gives the used pixels for both.
    const bool atlasExtent = true;
    (void)bounds;
    // Web exports (`db/plants/…`) carry the drawn extent, so one scale fills the box. SHUTTLE atlases
    // declare the page size instead (512, 1024, 2048, 4096), and their sprites sit at pivots spread
    // over that page: no scale derived from it puts the character in the box, which is why a plant
    // came out as a sliver. Those rigs are measured instead - drawn once into an offscreen target at
    // scale 1, the used pixels give the real extent, and the second pass fits that extent.
    SDL_Rect previous{};
    SDL_GetRenderClipRect(renderer, &previous);
    const SDL_Rect clip{static_cast<int>(box.x), static_cast<int>(box.y),
                        static_cast<int>(box.w), static_cast<int>(box.h)};

    float scale = 0.62f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    if (!atlasExtent) {
        if (bounds.height > 0.0f) scale = std::min(scale, box.h * 0.85f / bounds.height);
        if (bounds.width > 0.0f) scale = std::min(scale, box.w * 0.85f / bounds.width);
        if (bounds.height > 0.0f && bounds.width > 0.0f && bounds.height < box.h)
            scale = std::max(0.62f, box.h * 0.8f / bounds.height);
        if (scale < 0.18f) scale = 0.18f;
        offsetY = -scale * bounds.height * 0.5f;
    } else {
        // Measure at scale 1 with the origin in the middle of the target, then fit the used pixels.
        SDL_Texture* target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                                SDL_TEXTUREACCESS_TARGET, clip.w, clip.h);
        if (target == nullptr) return false;
        const SDL_Texture* oldTarget = SDL_GetRenderTarget(renderer);
        if (!SDL_SetRenderTarget(renderer, target)) {
            SDL_DestroyTexture(target);
            return false;
        }
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        ActorPose probe;
        probe.model = model;
        probe.scale = 1.0f;
        probe.x = static_cast<float>(clip.w) * 0.5f;
        probe.y = static_cast<float>(clip.h) * 0.5f;
        const int probed = drawActor(renderer, cache, probe);
        int minX = clip.w, minY = clip.h, maxX = -1, maxY = -1;
        if (probed > 0) {
            SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr);
            if (shot != nullptr) {
                for (int y = 0; y < shot->h; ++y)
                    for (int x = 0; x < shot->w; ++x) {
                        Uint8 r = 0, g = 0, b = 0, a = 0;
                        if (!SDL_ReadSurfacePixel(shot, x, y, &r, &g, &b, &a)) continue;
                        if (a < 24) continue;
                        if (x < minX) minX = x;
                        if (y < minY) minY = y;
                        if (x > maxX) maxX = x;
                        if (y > maxY) maxY = y;
                    }
                SDL_DestroySurface(shot);
            }
        }
        SDL_SetRenderTarget(renderer, const_cast<SDL_Texture*>(oldTarget));
        SDL_DestroyTexture(target);
        if (maxX <= minX || maxY <= minY) return false;
        const float usedW = static_cast<float>(maxX - minX + 1);
        const float usedH = static_cast<float>(maxY - minY + 1);
        scale = std::min(box.w * 0.9f / usedW, box.h * 0.9f / usedH);
        if (!(scale > 0.0f)) return false;
        const float centreX = static_cast<float>(minX) + usedW * 0.5f;
        const float centreY = static_cast<float>(minY) + usedH * 0.5f;
        offsetX = -scale * (centreX - static_cast<float>(clip.w) * 0.5f);
        offsetY = -scale * (centreY - static_cast<float>(clip.h) * 0.5f);
    }

    ActorPose pose;
    pose.model = model;
    pose.scale = scale;
    pose.x = box.x + box.w * 0.5f + offsetX;
    pose.y = box.y + box.h * 0.5f + offsetY;
    SDL_SetRenderClipRect(renderer, &clip);
    const int drawn = drawActor(renderer, cache, pose);
    // SDL reports "no clip" as an empty rect; handing that back would clip the rest of the frame.
    SDL_SetRenderClipRect(renderer, previous.w > 0 && previous.h > 0 ? &previous : nullptr);
    return drawn > 0;
}

}  // namespace

std::string PortraitTable::model(const std::string& kind, const std::string& id) const {
    const auto found = models.find(kind + ":" + id);
    return found == models.end() ? std::string() : found->second;
}

std::string PortraitTable::source(const std::string& kind, const std::string& id) const {
    const auto found = sources.find(kind + ":" + id);
    return found == sources.end() ? std::string() : found->second;
}

bool PortraitTable::fuzzy(const std::string& kind, const std::string& id) const {
    return source(kind, id) == "fuzzy";
}

PortraitTable loadPortraits(const std::filesystem::path& contentRoot,
                            const std::filesystem::path& assetRoot) {
    PortraitTable table;
    table.assetRoot = assetRoot;
    if (assetRoot.empty()) return table;

    std::string note;
    const Json plants = readJsonOrNull(contentRoot / "plants.json", note);
    const Json zombies = readJsonOrNull(contentRoot / "zombies.json", note);
    const std::filesystem::path metagame = metagameTablePath(contentRoot);
    const std::filesystem::path generated =
        metagame.empty() ? std::filesystem::path() : metagame.parent_path();
    const Json packPlants =
        generated.empty() ? Json() : readJsonOrNull(generated / "plants_from_pack.json", note);
    const Json roster =
        generated.empty() ? Json() : readJsonOrNull(generated / "zombie_roster.json", note);
    const ShuttleArtIndex index = loadShuttleIndex(assetRoot);
    table.present = index.present || !plants.is_null() || !zombies.is_null();
    if (!table.present) return table;

    std::map<std::string, std::string> plantArt, zombieArt, plantPop, zombiePop;
    const auto readRow = [](const Json& row, const char* key) {
        const auto found = row.find(key);
        return found == row.end() || !found->is_string() ? std::string() : found->get<std::string>();
    };
    if (plants.is_array())
        for (const Json& row : plants) {
            const std::string id = readRow(row, "id");
            const std::string art = readRow(row, "art");
            if (!id.empty() && !art.empty()) plantArt.emplace(id, art);
        }
    if (zombies.is_array())
        for (const Json& row : zombies) {
            const std::string id = readRow(row, "id");
            const std::string art = readRow(row, "art");
            if (!id.empty() && !art.empty()) zombieArt.emplace(id, art);
        }
    if (packPlants.is_object()) {
        const auto rows = packPlants.find("plants");
        if (rows != packPlants.end() && rows->is_array())
            for (const Json& row : *rows) {
                const std::string id = readRow(row, "id");
                if (id.empty()) continue;
                const std::string art = readRow(row, "art");
                if (!art.empty()) plantArt.emplace(id, art);
                const auto facts = row.find("packFacts");
                if (facts != row.end() && facts->is_object()) {
                    const std::string popAnim = readRow(*facts, "popAnim");
                    if (!popAnim.empty()) plantPop.emplace(id, popAnim);
                }
            }
    }
    if (roster.is_object()) {
        const auto rows = roster.find("added");
        if (rows != roster.end() && rows->is_array())
            for (const Json& row : *rows) {
                const std::string id = readRow(row, "id");
                const std::string popAnim = readRow(row, "popAnim");
                if (!id.empty() && !popAnim.empty()) zombiePop.emplace(id, popAnim);
            }
    }

    std::map<std::string, std::string> byPopAnim, byNormalised;
    for (const ShuttleArt& art : index.items) {
        if (!art.usable()) continue;
        if (!art.popAnim.empty()) byPopAnim.emplace(art.popAnim, art.dir);
        const std::string norm = normalisedName(art.popAnim.empty() ? art.base : art.popAnim);
        if (!norm.empty()) byNormalised.emplace(norm, art.dir);
    }

    const auto remember = [&table](const std::string& kind, const std::string& id,
                                   const std::string& dir, const char* source) {
        if (dir.empty()) return;
        const std::string key = kind + ":" + id;
        if (table.models.count(key) != 0) return;
        table.models.emplace(key, dir);
        table.sources.emplace(key, source);
    };
    const auto lookup = [](const std::map<std::string, std::string>& table, const std::string& id) {
        const auto found = table.find(id);
        return found == table.end() ? std::string() : found->second;
    };
    const auto resolve = [&](const std::string& kind, const std::string& id,
                             const std::string& art, const std::string& popAnim) {
        if (id.empty()) return;
        if (!art.empty() || !popAnim.empty()) {
            const ArtResolution hit = resolveArt(assetRoot, index, art, popAnim);
            if (hit.hit()) {
                remember(kind, id, hit.dir, "art");
                return;
            }
        }
        if (!popAnim.empty()) {
            const auto found = byPopAnim.find(popAnim);
            if (found != byPopAnim.end()) {
                remember(kind, id, found->second, "popAnim");
                return;
            }
        }
        // Step three: the same actor under a different suffix (`_BASIC`, `_DEFAULT`, `1`). Bounded
        // to a twelve-character tail so `atlantis` cannot grab an unrelated long name.
        const std::string norm = normalisedName(id);
        if (norm.empty()) return;
        for (const std::string& candidate : {norm, norm + "basic", norm + "default", norm + "idle"}) {
            const auto found = byNormalised.find(candidate);
            if (found != byNormalised.end()) {
                remember(kind, id, found->second, "fuzzy");
                return;
            }
        }
        // Step four: the same family under a longer or shorter name (`atlantis_armor1` against the
        // `AtlantisArmor` rig, `barrelroller` against `BarrelRollerGargantuar`). Substring either way,
        // bounded on both sides so a short id cannot grab an unrelated long rig; the longest candidate
        // wins so `atlantisarmor1` prefers `atlantisarmor` over `atlantis`.
        const std::string* best = nullptr;
        for (const auto& row : byNormalised) {
            const std::string& name = row.first;
            if (name.size() > norm.size() + 12 && norm.size() > name.size() + 12) continue;
            if (name.find(norm) == std::string::npos && norm.find(name) == std::string::npos) continue;
            if (best == nullptr || name.size() > best->size()) best = &name;
        }
        if (best != nullptr) {
            remember(kind, id, byNormalised.at(*best), "fuzzy");
            return;
        }
    };

    std::set<std::string> plantIds, zombieIds;
    for (const auto& row : plantArt) plantIds.insert(row.first);
    for (const auto& row : plantPop) plantIds.insert(row.first);
    for (const auto& row : zombieArt) zombieIds.insert(row.first);
    for (const auto& row : zombiePop) zombieIds.insert(row.first);
    // The screen shows the almanac roster, and most of those ids have neither a `content` row nor a
    // roster popAnim. Resolving only the ids the tables know about left 46 of 428 zombies with a rig;
    // walking the metagame roster is what lets the fuzzy step (below) reach the rest.
    const Json almanacDoc = metagame.empty() ? Json() : readJsonOrNull(metagame, note);
    const auto collectAlmanac = [&almanacDoc](const char* block, std::set<std::string>& out) {
        if (!almanacDoc.is_object()) return;
        const auto almanac = almanacDoc.find("almanac");
        if (almanac == almanacDoc.end() || !almanac->is_object()) return;
        const auto rows = almanac->find(block);
        if (rows == almanac->end() || !rows->is_array()) return;
        for (const Json& row : *rows) {
            if (!row.is_object()) continue;
            const auto id = row.find("id");
            if (id == row.end() || !id->is_string()) continue;
            out.insert(id->get<std::string>());
        }
    };
    collectAlmanac("plants", plantIds);
    collectAlmanac("zombies", zombieIds);
    for (const std::string& id : plantIds)
        resolve("plant", id, lookup(plantArt, id), lookup(plantPop, id));
    for (const std::string& id : zombieIds)
        resolve("zombie", id, lookup(zombieArt, id), lookup(zombiePop, id));
    return table;
}

TemplateText cleanTemplateText(const std::string& raw,
                               const std::map<std::string, std::string>& values) {
    TemplateText out;
    std::string text;
    std::size_t sentenceStart = 0;
    bool dropped = false;
    const auto closeSentence = [&](bool keepEnder, const std::string& ender) {
        if (dropped)
            text.erase(sentenceStart);
        else if (keepEnder)
            text += ender;
        sentenceStart = text.size();
        dropped = false;
    };
    std::size_t at = 0;
    while (at < raw.size()) {
        if (raw[at] == '{') {
            const std::size_t close = raw.find('}', at + 1);
            if (close == std::string::npos) break;  // unterminated: nothing behind it is trustable
            const std::string token = raw.substr(at + 1, close - at - 1);
            at = close + 1;
            if (markerToken(token)) continue;
            const auto found = values.find(token);
            if (found != values.end()) {
                text += found->second;
                continue;
            }
            dropped = true;
            if (std::find(out.unknowns.begin(), out.unknowns.end(), token) == out.unknowns.end())
                out.unknowns.push_back(token);
            continue;
        }
        const std::size_t length = enderLength(raw, at);
        if (length != 0) {
            closeSentence(true, raw.substr(at, length));
            at += length;
            continue;
        }
        text.push_back(raw[at]);
        ++at;
    }
    closeSentence(false, {});
    out.text = tidyLines(stripTemplateBraces(text));
    return out;
}

std::string stripTemplateBraces(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (c == '{' || c == '}') continue;
        out.push_back(c);
    }
    return out;
}

namespace {

/// The sheet spells its fact types in its own vocabulary (`suncost`, `plantfoodpower`, `special2`)
/// and, for 100 rows, literally `MISSING INFO`. This is the only place that vocabulary is turned
/// into words a player reads; a type with no entry here is dropped from the panel instead of shown.
const std::map<std::string, std::string>& statLabels() {
    static const std::map<std::string, std::string> kLabels{
        {"suncost", "阳光"},         {"recharge", "冷却"},    {"armor", "护甲"},
        {"damage", "伤害"},          {"range", "射程"},       {"plantfoodpower", "大招"},
        {"family", "家族"},          {"area", "范围"},        {"sunprod", "阳光产量"},
        {"firerate", "射速"},        {"recovery", "恢复"},    {"armingtime", "准备时间"},
        {"duration", "持续时间"},    {"special", "特殊"},     {"special1", "特殊 1"},
        {"special2", "特殊 2"},      {"special3", "特殊 3"},  {"special4", "特殊 4"},
    };
    return kLabels;
}

/// A resolved value is usable only when it is a word: an empty string, the key echoed back and the
/// sheet's own `MISSING INFO` placeholder all mean "the table has nothing here".
bool readableValue(const std::string& value, const std::string& key) {
    return !value.empty() && value != key && value.rfind("MISSING", 0) != 0;
}

}  // namespace

std::string statLabelZh(const std::string& statType) {
    const auto& labels = statLabels();
    const auto found = labels.find(statType);
    return found == labels.end() ? std::string() : found->second;
}

std::vector<FactLine> almanacFacts(const AlmanacEntry& entry, const loc::Strings& strings) {
    std::vector<FactLine> facts;
    std::set<std::string> used;
    const auto push = [&facts, &used](const std::string& label, const std::string& value) {
        if (label.empty() || value.empty() || used.count(label) != 0) return;
        used.insert(label);
        facts.push_back(FactLine{label, value});
    };
    for (const AlmanacStat& stat : entry.stats) {
        const std::string label = statLabelZh(stat.type);
        if (label.empty()) continue;
        std::string value;
        if (stat.type == "suncost") {
            value = entry.cost >= 0 ? std::to_string(entry.cost) : std::string("—");
        } else {
            const std::string resolved = resolveKey(strings, stat.valueKey);
            value = readableValue(resolved, stat.valueKey) ? resolved : std::string("—");
        }
        push(label, value);
    }
    if (used.count("阳光") == 0 && entry.cost >= 0) push("阳光", std::to_string(entry.cost));
    // Hit points last: `content/` counts them where the sheet only grades them (`普通`, `沙包`), so
    // the panel shows the six sheet facts first and the count only when a row has room left.
    if (entry.hp >= 0) push("生命", std::to_string(entry.hp));
    if (facts.size() > 6) facts.resize(6);
    return facts;
}

std::string almanacNameText(const AlmanacEntry& entry) {
    if (entry.name.empty()) return "?" + entry.id;
    if (entry.name == entry.id) return "?" + entry.name;
    return entry.name;
}

std::string almanacDataLabel() { return "数据：本地图鉴表"; }

namespace {

/// `content/worlds.json` is the only table that spells a world in Chinese (`egypt` → 上古埃及). The
/// sheet's own id (`skycity`, `rift1a`, `tutorial`) has no string anywhere, so a row whose world is
/// not in this map simply prints no world — a data token is not a name.
std::map<std::string, std::string> readWorldNames(const std::filesystem::path& contentRoot) {
    std::map<std::string, std::string> names;
    std::string note;
    const Json table = readJsonOrNull(contentRoot / "worlds.json", note);
    if (!table.is_array()) return names;
    for (const Json& row : table) {
        const std::string id = textField(row, "id");
        const std::string nameZh = textField(row, "name_zh");
        if (!id.empty() && !nameZh.empty()) names[id] = nameZh;
    }
    return names;
}

}  // namespace

AlmanacResult runAlmanac(const AlmanacData& data, const std::string& kind, int index,
                         const AlmanacOptions& options) {
    const auto fontFile = options.assetRoot / "ui" / "font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile))
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");

    std::string currentKind = normalizeKind(kind);
    int selected = index;

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Almanac");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    // The table itself so the detail panel can resolve the fact labels it only knows as keys
    // (`STAT_TOUGHNESS_ARMOR0` -> 普通). Loaded once per run, never per frame.
    const loc::Strings strings = loadStrings(data.source);
    // S8.2: the portrait tree, plus the counts the report and the header need. The lookup is pure
    // string work over <=1134 index rows and never loads a texture, so it stays off the frame path.
    const std::map<std::string, std::string> worldNames = readWorldNames(options.contentRoot);
    const PortraitTable portraits = loadPortraits(options.contentRoot, options.assetRoot);
    AssetCache artwork(renderer, options.assetRoot);
    int plantHave = 0;
    int zombieHave = 0;
    int fuzzyPortraits = 0;
    std::vector<std::string> textUnknowns = data.textUnknowns;
    for (const AlmanacEntry& entry : data.entries("plant")) {
        if (portraits.model("plant", entry.id).empty()) continue;
        ++plantHave;
        if (portraits.fuzzy("plant", entry.id)) ++fuzzyPortraits;
    }
    for (const AlmanacEntry& entry : data.entries("zombie")) {
        if (portraits.model("zombie", entry.id).empty()) continue;
        ++zombieHave;
        if (portraits.fuzzy("zombie", entry.id)) ++fuzzyPortraits;
    }

    constexpr float kListX = 248.0f;
    constexpr float kListW = 520.0f;
    constexpr float kRowH = 28.0f;
    constexpr float kRowStep = 30.0f;
    constexpr float kFirstRowY = 96.0f;
    constexpr float kDetailX = 792.0f;
    constexpr float kDetailW = 456.0f;

    AlmanacResult result;
    bool running = true;
    int frame = 0;
    while (running) {
        const AlmanacPage page = almanacPage(data.entries(currentKind), selected);
        selected = page.index;

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                switch (event.key.key) {
                    case SDLK_ESCAPE:
                        running = false;
                        break;
                    case SDLK_DOWN:
                        selected = std::min(page.total - 1, selected + 1);
                        break;
                    case SDLK_UP:
                        selected = std::max(0, selected - 1);
                        break;
                    case SDLK_PAGEDOWN:
                        selected = std::min(page.total - 1, selected + kAlmanacPageSize);
                        break;
                    case SDLK_PAGEUP:
                        selected = std::max(0, selected - kAlmanacPageSize);
                        break;
                    case SDLK_LEFT:
                    case SDLK_RIGHT:
                    case SDLK_TAB:
                        currentKind = currentKind == "plant" ? "zombie" : "plant";
                        selected = 0;
                        break;
                    default:
                        break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                // A click on a category row switches columns; a click inside the list selects the
                // row it landed on. Both are mapped back through the same window the drawing uses.
                for (int category = 0; category < 2; ++category) {
                    const SDL_FRect rect{32.0f, 96.0f + static_cast<float>(category) * 40.0f, 200.0f,
                                         34.0f};
                    if (event.button.x >= rect.x && event.button.x <= rect.x + rect.w &&
                        event.button.y >= rect.y && event.button.y <= rect.y + rect.h) {
                        const std::string wanted = category == 0 ? "plant" : "zombie";
                        if (wanted != currentKind) {
                            currentKind = wanted;
                            selected = 0;
                        }
                    }
                }
                for (int i = 0; i < static_cast<int>(page.visible.size()); ++i) {
                    const SDL_FRect rect{kListX, kFirstRowY + static_cast<float>(i) * kRowStep, kListW,
                                         kRowH};
                    if (event.button.x >= rect.x && event.button.x <= rect.x + rect.w &&
                        event.button.y >= rect.y && event.button.y <= rect.y + rect.h)
                        selected = page.visible[static_cast<std::size_t>(i)];
                }
            }
        }

        const AlmanacPage shown = almanacPage(data.entries(currentKind), selected);
        const auto& list = data.entries(currentKind);
        const AlmanacEntry* current =
            list.empty() ? nullptr : &list[static_cast<std::size_t>(shown.index)];

        fill(renderer, SDL_FRect{0, 0, kWidth, kHeight}, palette.page);
        fill(renderer, SDL_FRect{0, 0, kWidth, 76}, palette.panel);
        text.draw(40, 14, 30, palette.ink, "图鉴");
        text.draw(128, 22, 20, palette.muted, std::string("分类 ") + kindLabel(currentKind) + " · " +
                                                       std::to_string(shown.total) + " 条");
        int unlocked = 0;
        for (const AlmanacEntry& entry : list)
            if (entry.seen) ++unlocked;
        const std::string counters = "已解锁 " + std::to_string(unlocked) + " / " +
                                     std::to_string(shown.total);
        text.draw(kWidth - 40 - text.width(counters, 20), 24, 20, palette.accent, counters);

        // ---- left column: the two categories ------------------------------------------------
        for (int category = 0; category < 2; ++category) {
            const std::string name = category == 0 ? "plant" : "zombie";
            const SDL_FRect rect{32.0f, 96.0f + static_cast<float>(category) * 40.0f, 200.0f, 34.0f};
            const bool active = name == currentKind;
            fill(renderer, rect, active ? palette.rowSelected : palette.panel);
            if (active) border(renderer, rect, palette.accent);
            const int count = static_cast<int>(data.entries(name).size());
            text.draw(rect.x + 14, rect.y + 6, 20, active ? palette.ink : palette.muted,
                      std::string(kindLabel(name)) + " " + std::to_string(count));
            if (active) result.selectedRect = ScreenRect{rect.x, rect.y, rect.w, rect.h};
        }

        // ---- left column below the categories: the selected portrait --------------------------
        // The original shows the actor itself here; the assets decide whether this build can. A
        // row whose artwork is missing keeps the same frame with a placeholder box and a label,
        // because an empty column reads as a bug rather than as a gap in the rip.
        {
            const SDL_FRect portraitFrame{24.0f, 186.0f, 208.0f, 430.0f};
            fill(renderer, portraitFrame, palette.panel);
            border(renderer, portraitFrame, palette.muted);
            const std::string model =
                current == nullptr ? std::string() : portraits.model(currentKind, current->id);
            const bool drawn =
                model.empty() ? false : drawPortrait(renderer, artwork, model, portraitFrame);
            if (!drawn) {
                border(renderer,
                       SDL_FRect{portraitFrame.x + 16, portraitFrame.y + 16, portraitFrame.w - 32,
                                 portraitFrame.h - 32},
                       palette.dim);
                const std::string label = "暂无立绘";
                text.draw(portraitFrame.x + (portraitFrame.w - text.width(label, 20)) * 0.5f,
                          portraitFrame.y + portraitFrame.h * 0.5f - 12, 20, palette.warn, label);
                const std::string why = current == nullptr
                                            ? std::string("未选中条目")
                                            : current->id + " 在 assets 里没有图集";
                text.draw(portraitFrame.x + 14, portraitFrame.y + portraitFrame.h * 0.5f + 18, 15,
                          palette.dim, clipToWidth(text, why, 15, portraitFrame.w - 28));
            }
            const std::string caption =
                current == nullptr
                    ? std::string()
                    : (portraits.fuzzy(currentKind, current->id) ? "立绘：同族匹配" : std::string("立绘：第一帧"));
            if (!caption.empty())
                text.draw(portraitFrame.x + 12, portraitFrame.y + portraitFrame.h - 24, 14,
                          palette.dim, caption);
        }

        // ---- middle column: one page of twelve rows ------------------------------------------
        if (shown.total == 0) {
            text.draw(kListX, kFirstRowY + 20, 22, palette.warn, "没有图鉴条目");
        } else {
            for (int i = 0; i < static_cast<int>(shown.visible.size()); ++i) {
                const AlmanacEntry& entry = list[static_cast<std::size_t>(shown.visible[
                    static_cast<std::size_t>(i)])];
                const SDL_FRect rect{kListX, kFirstRowY + static_cast<float>(i) * kRowStep, kListW,
                                     kRowH};
                SDL_Color background = entry.seen ? palette.row : palette.rowLocked;
                if (shown.visible[static_cast<std::size_t>(i)] == shown.index)
                    background = palette.rowSelected;
                fill(renderer, rect, background);
                if (shown.visible[static_cast<std::size_t>(i)] == shown.index)
                    border(renderer, rect, palette.accent);
                // S8.3: the `#107` ordinal was clipped to `#10` by a 36-pixel column. A number
                // nobody asked for is not worth widening the row for — the icon and the name carry
                // the row now.
                // S8.2: a 24-pixel first frame per row, so the list reads as a roster and not as a
                // column of ids. A row without artwork keeps the slot empty rather than shifting.
                const std::string rowModel = portraits.model(currentKind, entry.id);
                if (!rowModel.empty()) {
                    const SDL_FRect icon{rect.x + 8, rect.y + 2, 26, 24};
                    fill(renderer, icon, palette.panel);
                    if (!drawPortrait(renderer, artwork, rowModel, icon)) {
                        fill(renderer, icon, palette.panel);
                        border(renderer, icon, palette.dim);
                    }
                }
                text.draw(rect.x + 42, rect.y + 3, 18, entry.seen ? palette.ink : palette.dim,
                          clipToWidth(text, almanacNameText(entry), 18, kListW - 110));
                // The right-hand tag was the sheet's world id (`tutorial`, `kongfu`, `steam`).
                // Only a world the content table names is drawn; the rest keep the column empty.
                const auto rowWorld = worldNames.find(entry.world);
                if (rowWorld != worldNames.end())
                    text.draw(rect.x + kListW - 10 - text.width(rowWorld->second, 15), rect.y + 5,
                              15, entry.seen ? palette.muted : palette.dim, rowWorld->second);
                if (shown.visible[static_cast<std::size_t>(i)] == shown.index)
                    result.selectedRect = ScreenRect{rect.x, rect.y, rect.w, rect.h};
            }
            text.draw(kListX, kFirstRowY + static_cast<float>(kAlmanacPageSize) * kRowStep + 8, 16,
                      palette.muted,
                      "显示 " + std::to_string(shown.first + 1) + " - " +
                          std::to_string(shown.last) + " / " + std::to_string(shown.total) +
                          " · 第 " + std::to_string(shown.page + 1) + "/" +
                          std::to_string(shown.pages) + " 页");
        }

        // ---- right column: the detail panel --------------------------------------------------
        fill(renderer, SDL_FRect{kDetailX, 88, kDetailW, 560}, palette.panel);
        border(renderer, SDL_FRect{kDetailX, 88, kDetailW, 560}, palette.muted);
        if (current != nullptr) {
            float y = 104;
            text.draw(kDetailX + 20, y, 26, current->seen ? palette.ink : palette.dim,
                      almanacNameText(*current));
            // S8.3: the `peashooter · plant` line is gone. The title above already is the name, and
            // the id is a data key — two spellings of an internal name on a plant card is the same
            // defect as a template brace. The id still rides in the JSON (`selectedId`).
            y += 40;
            text.draw(kDetailX + 20, y, 18, current->seen ? palette.accent : palette.dim,
                      current->name == current->id ? "名称：缺翻译（原版未收录中文）"
                                                   : "名称：" + current->name);
            y += 26;
            // `世界：tutorial` / `世界：rift1a` were ids, not names. The content table names 26
            // worlds; for the expansion ids it does not name there is no string to print, so the
            // line is simply absent instead of falling back to the sheet's token.
            const auto worldName = worldNames.find(current->world);
            if (current->world.empty()) {
                text.draw(kDetailX + 20, y, 18, palette.muted, "世界：表内未标注");
                y += 26;
            } else if (worldName != worldNames.end()) {
                text.draw(kDetailX + 20, y, 18, palette.muted, "世界：" + worldName->second);
                y += 26;
            }
            const std::string familyText =
                current->family.empty() ? std::string("族/类型：无")
                                        : "族/类型：" + current->family;
            text.draw(kDetailX + 20, y, 18, palette.muted, familyText);
            y += 26;

            // S8.3: the sun cost and the hit points used to be printed here as `阳光：表内无` /
            // `生命：只有分级键 STAT_…`. Both are fact-sheet rows now, with Chinese labels and an
            // em dash when the sheet has no value, so this block is only the level count.
            // The table ships a count of referencing level packages, not a first level id.
            text.draw(kDetailX + 20, y, 18, palette.muted,
                      "出场关卡 " + std::to_string(current->levels) + " 关");
            y += 30;

            // S8.2: the prose ships with inline markers (`{KEYWORD}范围：{STAT}…`). Markers are
            // deleted, the facts this panel already knows are substituted, and any sentence that
            // still depends on a token nobody can fill is dropped — with the token counted rather
            // than printed, because a brace on screen is the bug this task is fixing.
            const std::string& bodyText = current->description;
            const std::vector<std::string>& bodyUnknowns = textUnknowns;
            if (bodyText.empty()) {
                text.draw(kDetailX + 20, y, 17, palette.warn, "描述：原版只有模板标记，已全部删除");
                y += 22;
                if (!bodyUnknowns.empty())
                    text.draw(kDetailX + 20, y, 15, palette.dim,
                              "删掉的模板 " + std::to_string(bodyUnknowns.size()) + " 个");
                y += 26;
            } else {
                text.draw(kDetailX + 20, y, 17, palette.dim, "描述");
                y += 22;
                for (const std::string& line : wrapText(text, bodyText, 17, kDetailW - 40, 6)) {
                    text.draw(kDetailX + 20, y, 17, palette.ink, line);
                    y += 22;
                }
                if (!bodyUnknowns.empty())
                    text.draw(kDetailX + 20, y, 14, palette.dim,
                              "另有 " + std::to_string(bodyUnknowns.size()) + " 个模板标记已删除");
                y += 24;
            }

            // The stat sheet, only the rows the panel has room for. The label is the fact name as the
            // table spells it ("Armor", "Special", …) and the value is a localisation key; with the
            // table available it becomes 普通 / 沙包 …, without it the key is shown as before.
            // S8.3: the sheet's own vocabulary (`suncost`, `armor`, `MISSING INFO`) was the second
            // half of the complaint. A grey label plus the value in body ink reads as a stat card;
            // `almanacFacts` is shared with the test, so what it asserts is what gets painted.
            for (const FactLine& fact : almanacFacts(*current, strings)) {
                if (y > 574) break;
                text.draw(kDetailX + 20, y, 16, palette.dim, fact.label);
                text.draw(kDetailX + 20 + text.width(fact.label, 16) + 10, y, 16, palette.ink,
                          fact.value);
                y += 22;
            }

            text.draw(kDetailX + 20, 596, 16,
                      current->seen ? palette.accent : palette.warn,
                      current->seen ? "已解锁：画面对比度正常" : "未解锁：按存档置灰");
        } else {
            text.draw(kDetailX + 20, 108, 20, palette.warn, "没有可显示的条目");
        }

        text.draw(40, 664, 18, palette.muted,
                  "↑↓ 选择 · PgUp/PgDn 翻页（每页 12 行） · ←→ 切换分类 · Esc 退出");
        if (!data.source.empty()) text.draw(40, 690, 15, palette.dim, almanacDataLabel());
        if (!data.note.empty()) text.draw(40, 706, 14, palette.dim, "备注：" + data.note);

        result.kind = currentKind;
        result.page = shown.page;
        result.pages = shown.pages;
        result.total = shown.total;
        result.index = shown.index;
        result.selectedId = current == nullptr ? std::string() : current->id;
        result.json = almanacJson(currentKind, shown.index, shown.total);
        // New keys only: the four the CLI has always printed keep their meaning.
        const int plantTotal = static_cast<int>(data.entries("plant").size());
        const int zombieTotal = static_cast<int>(data.entries("zombie").size());
        result.json["portraits"] = Json{{"present", portraits.present},
                                        {"plants", plantHave},
                                        {"plantsMissing", plantTotal - plantHave},
                                        {"zombies", zombieHave},
                                        {"zombiesMissing", zombieTotal - zombieHave},
                                        {"fuzzy", fuzzyPortraits}};
        result.json["templateUnknowns"] = textUnknowns;

        if (!options.snapshot.empty()) saveScreenSnapshot(renderer, options.snapshot);
        sdl::require(SDL_RenderPresent(renderer), "present almanac");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }
    return result;
}

Json renderAlmanacHeadless(const std::filesystem::path& contentRoot, const std::string& kind,
                           int index, int frames, const std::filesystem::path& snapshot,
                           const std::filesystem::path& progressFile,
                           const std::filesystem::path& assetRoot) {
    AlmanacData data = loadAlmanac(contentRoot);
    Progress save;
    if (!progressFile.empty()) save = loadProgress(progressFile);
    data = almanacWithProgress(std::move(data), progressFile.empty() ? nullptr : &save);

    AlmanacOptions options;
    options.contentRoot = contentRoot;
    options.assetRoot = assetRoot.empty() ? defaultAssetRoot(contentRoot) : assetRoot;
    options.progressFile = progressFile;
    options.snapshot = snapshot;
    options.frames = frames;
    const AlmanacResult result = runAlmanac(data, kind, index, options);
    return result.json;
}

}  // namespace pvz
