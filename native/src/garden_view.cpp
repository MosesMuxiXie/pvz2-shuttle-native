#include "garden_view.hpp"

#include "actor_view.hpp"
#include "almanac_view.hpp"
#include "art_index.hpp"
#include "assets.hpp"
#include "env_path.hpp"
#include "loc.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <optional>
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
    SDL_Color page = rgb(15, 22, 20);
    SDL_Color panel = rgb(24, 35, 30);
    SDL_Color row = rgb(32, 46, 38);
    SDL_Color rowSelected = rgb(48, 84, 60);
    SDL_Color ink = rgb(236, 238, 228);
    SDL_Color muted = rgb(146, 162, 154);
    SDL_Color dim = rgb(92, 108, 100);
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

std::size_t utf8Step(const std::string& text, std::size_t pos) {
    if (pos >= text.size()) return text.size();
    const unsigned char lead = static_cast<unsigned char>(text[pos]);
    std::size_t length = 1;
    if ((lead & 0xE0) == 0xC0) length = 2;
    else if ((lead & 0xF0) == 0xE0) length = 3;
    else if ((lead & 0xF8) == 0xF0) length = 4;
    return std::min(text.size(), pos + length);
}

/// Shortens a single line to `maxWidth`. Cutting by codepoint because every label here is Chinese:
/// a byte-wise cut would leave half a UTF-8 sequence and the renderer would draw a box.
std::string clip(TextRenderer& text, const std::string& value, int size, float maxWidth) {
    if (text.width(value, size) <= maxWidth) return value;
    std::string out;
    std::size_t pos = 0;
    while (pos < value.size()) {
        const std::size_t next = utf8Step(value, pos);
        if (text.width(out + value.substr(pos, next - pos) + "…", size) > maxWidth) break;
        out += value.substr(pos, next - pos);
        pos = next;
    }
    return out + "…";
}

/// Same geometry the almanac uses for its portraits: scale the armature bounds into the box and
/// anchor at the feet, because the actor origin sits there.
bool drawPortrait(SDL_Renderer* renderer, AssetCache& cache, const std::string& model,
                  const SDL_FRect& box) {
    if (model.empty()) return false;
    const AssetCache::ModelAsset asset = cache.tryModel(model);
    if (asset.model == nullptr || asset.texture == nullptr) return false;
    // The rigs are authored at about the size the board draws them (`battle_view.cpp` uses 0.62),
    // and their `bounds` are far wider than the character, so deriving the scale from `bounds.width`
    // shrank a plant to a sliver. A fixed board-like scale plus a clip to the box keeps the whole
    // figure inside the panel and readable whatever the rig's declared extent is.
    // `battle_view.cpp` draws these rigs at 0.62 with the pose origin at the feet, and the armature
    // `bounds` are the rig's authored extent rather than the drawn silhouette (they run to thousands
    // of units for some groups, which shrank the portrait to a sliver). The board scale plus the clip
    // below is what keeps the figure legible; the bounds are only used to avoid upscaling a tiny rig.
    const db::Bounds& bounds = asset.model->armature.bounds;
    float scale = 0.62f;
    if (bounds.height > 0.0f && bounds.height < box.h) scale = std::max(0.62f, box.h * 0.8f / bounds.height);
    SDL_Rect previous{};
    SDL_GetRenderClipRect(renderer, &previous);
    const SDL_Rect clip{static_cast<int>(box.x), static_cast<int>(box.y),
                        static_cast<int>(box.w), static_cast<int>(box.h)};
    SDL_SetRenderClipRect(renderer, &clip);
    ActorPose pose;
    pose.model = model;
    pose.scale = scale;
    pose.x = box.x + box.w * 0.5f;
    pose.y = box.y + box.h - box.h * 0.06f;
    const int drawn = drawActor(renderer, cache, pose);
    // SDL reports "no clip" as an empty rect; handing that back would clip the rest of the frame.
    SDL_SetRenderClipRect(renderer, previous.w > 0 && previous.h > 0 ? &previous : nullptr);
    return drawn > 0;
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

/// A property sheet value as text. Numbers keep their own spelling (`18000`, `1.7413`) rather than
/// going through a formatter that would turn `2` into `2.000000` on screen.
std::string scalarText(const Json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_boolean()) return value.get<bool>() ? "true" : "false";
    if (value.is_number_integer()) return std::to_string(value.get<long long>());
    if (value.is_number_unsigned()) return std::to_string(value.get<unsigned long long>());
    if (value.is_number_float()) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%.4g", value.get<double>());
        return buffer;
    }
    return {};
}

GardenSale readSale(const Json& soldAs) {
    GardenSale sale;
    if (!soldAs.is_object()) return sale;
    sale.matched = true;
    sale.matchKind = textField(soldAs, "matchKind");
    sale.sku = textField(soldAs, "sku");
    sale.objectItem = textField(soldAs, "objectItem");
    sale.priceKind = textField(soldAs, "priceKind");
    const std::string coins = textField(soldAs, "priceCoins");
    const std::string gems = textField(soldAs, "priceGems");
    const std::string mints = textField(soldAs, "priceMints");
    const std::string usd = textField(soldAs, "priceUsd");
    if (sale.priceKind == "gems") sale.amount = gems;
    else if (sale.priceKind == "coins") sale.amount = coins;
    else if (sale.priceKind == "mints") sale.amount = mints;
    else if (sale.priceKind == "usd") sale.amount = usd;
    // A matched row can still be priceless: `pinata_egypt` matched a SKU whose price fields are all
    // empty. That is the original's state, not a parse failure, so it prints as "未标价".
    sale.priced = !sale.priceKind.empty() && !sale.amount.empty() && sale.amount != "0";
    return sale;
}

std::vector<GardenDropSource> readSources(const Json& rows) {    std::vector<GardenDropSource> out;
    if (!rows.is_array()) return out;
    for (const Json& row : rows) {
        GardenDropSource source;
        source.table = textField(row, "table");
        const auto examples = row.find("examples");
        if (examples != row.end() && examples->is_array()) {
            for (const Json& example : *examples)
                if (example.is_string()) source.examples.push_back(example.get<std::string>());
        }
        out.push_back(std::move(source));
    }
    return out;
}

GardenZen readZen(const Json& zen) {
    GardenZen out;
    if (!zen.is_object()) return out;
    for (const char* name : {"props", "slotProps", "bee", "floatingText"}) {
        const auto found = zen.find(name);
        if (found != zen.end() && found->is_object()) out.tables.push_back(name);
    }
    const auto props = zen.find("props");
    if (props != zen.end() && props->is_object()) {
        for (auto entry = props->begin(); entry != props->end(); ++entry) {
            if (entry.value().is_object()) {
                // `PotCosts` is an object of per-slot gem prices; flattened so the panel can list it.
                for (auto inner = entry.value().begin(); inner != entry.value().end(); ++inner) {
                    const std::string text = scalarText(inner.value());
                    if (!text.empty())
                        out.values.push_back(ZenValue{entry.key() + "." + inner.key(), text});
                }
                continue;
            }
            const std::string text = scalarText(entry.value());
            if (!text.empty()) out.values.push_back(ZenValue{entry.key(), text});
        }
    }
    const auto pots = zen.find("pots");
    if (pots != zen.end() && pots->is_array()) {
        for (const Json& pot : *pots) {
            ZenPot row;
            // The sheet spells these with capital initials (`PositionKey`, `Position`,
            // `UnlockIndex`) and `PositionKey` is a number, so both spellings and both types are
            // accepted; a lowercase field name here read as empty for every pot before.
            row.positionKey = textField(pot, "PositionKey");
            if (row.positionKey.empty()) {
                const auto keyIt = pot.find("PositionKey");
                if (keyIt != pot.end()) row.positionKey = scalarText(*keyIt);
            }
            if (row.positionKey.empty()) row.positionKey = textField(pot, "positionKey");
            const auto position = pot.find("Position");
            const auto lowerPosition = pot.find("position");
            const auto& at = position != pot.end() ? position : lowerPosition;
            if (at != pot.end() && at->is_object()) {
                row.position = scalarText((*at)["mX"]) + "," + scalarText((*at)["mY"]);
            }
            const auto unlock = pot.find("UnlockIndex");
            if (unlock != pot.end()) row.unlockIndex = scalarText(*unlock);
            if (row.unlockIndex.empty()) {
                const auto lowerUnlock = pot.find("unlockIndex");
                if (lowerUnlock != pot.end()) row.unlockIndex = scalarText(*lowerUnlock);
            }
            out.pots.push_back(std::move(row));
        }
    }
    const auto rewards = zen.find("plantRewards");
    if (rewards != zen.end() && rewards->is_array())
        out.plantRewards = static_cast<int>(rewards->size());
    return out;
}

}  // namespace

GardenData loadGarden(const std::filesystem::path& contentRoot) {
    GardenData data;
    data.source = metagameTablePath(contentRoot);
    std::string note;
    const Json document = readJsonOrNull(data.source, note);
    data.note = note;
    if (!document.is_object()) {
        throw std::runtime_error(pathUtf8(data.source) +
                                 ": cannot read metagame.json (regenerate it with "
                                 "tools/contentc/metagame.py)");
    }
    const auto garden = document.find("garden");
    if (garden == document.end() || !garden->is_object())
        throw std::runtime_error(pathUtf8(data.source) + ": metagame.json has no garden block");

    const auto collectables = garden->find("collectables");
    if (collectables != garden->end() && collectables->is_array()) {
        // B6b: the drop names live in the localisation table, keyed by `rewardDialogTitleKey`.
        // `loc::load` probes `<repo>/native/generated/` from the metagame table's grandparent and
        // never throws, so a build without the table keeps `title` empty and the panel falls back to
        // the "只有键" wording it printed before.
        const loc::Strings strings = loc::load(data.source.parent_path().parent_path().string());
        for (const Json& row : *collectables) {
            GardenItem item;
            item.typeName = textField(row, "typeName");
            if (item.typeName.empty()) continue;
            item.collectableClass = textField(row, "collectableClass");
            item.image = textField(row, "image");
            item.popAnim = textField(row, "popAnim");
            item.titleKey = textField(row, "rewardDialogTitleKey");
            if (!item.titleKey.empty())
                item.title = loc::resolve(strings, item.titleKey, std::string());
            item.storeCategory = textField(row, "storeCategory");
            const auto soldAs = row.find("soldAs");
            if (soldAs != row.end()) item.sale = readSale(*soldAs);
            const auto sources = row.find("dropSources");
            if (sources != row.end()) item.sources = readSources(*sources);
            data.drops.push_back(std::move(item));
        }
    }
    // Sorted by type name so the list does not reshuffle when the table is regenerated; the arrays
    // in `metagame.json` keep the OBB's own order, which is not stable across a recompile.
    std::sort(data.drops.begin(), data.drops.end(),
              [](const GardenItem& a, const GardenItem& b) { return a.typeName < b.typeName; });

    const auto zen = garden->find("zenGarden");
    if (zen != garden->end()) {
        data.zen = readZen(*zen);
        // The screen draws `data.pots`; the sheet only describes the slots, so the planting state
        // arrives later (see `applyGardenPlantings`) and stays empty until a save says otherwise.
        for (const ZenPot& row : data.zen.pots) {
            GardenPot pot;
            pot.index = static_cast<int>(data.pots.size());
            pot.positionKey = row.positionKey;
            pot.position = row.position;
            pot.unlockIndex = row.unlockIndex;
            data.pots.push_back(std::move(pot));
        }
        const auto sheetPots = zen->find("pots");
        if (sheetPots != zen->end() && sheetPots->is_array()) {
            std::size_t at = 0;
            for (const Json& row : *sheetPots) {
                if (at >= data.pots.size()) break;
                const auto locked = row.find("IsLocked");
                data.pots[at].locked =
                    locked != row.end() && locked->is_boolean() && locked->get<bool>();
                ++at;
            }
        }
    }
    return data;
}

void applyGardenPlantings(GardenData& data, const std::filesystem::path& saveFile) {
    if (saveFile.empty()) return;
    std::string note;
    const Json document = readJsonOrNull(saveFile, note);
    if (!note.empty()) {
        data.note = data.note.empty() ? note : data.note + " · " + note;
        return;
    }
    if (!document.is_object()) return;
    const auto garden = document.find("zenGarden");
    if (garden == document.end() || !garden->is_object()) {
        // The original keeps the garden on the account, so a save without the block is normal and
        // the pots honestly stay empty instead of inventing plants.
        if (data.note.empty())
            data.note = "存档没有 zenGarden 块：12 个盆位保持为空（原版把种植状态放账号侧）";
        return;
    }
    const auto pots = garden->find("pots");
    if (pots == garden->end() || !pots->is_array()) return;
    for (const Json& row : *pots) {
        const auto slotIt = row.find("slot");
        if (slotIt == row.end() || !slotIt->is_number_integer()) continue;
        const int slot = slotIt->get<int>();
        if (slot < 0 || slot >= static_cast<int>(data.pots.size())) continue;
        GardenPot& pot = data.pots[static_cast<std::size_t>(slot)];
        pot.plant = textField(row, "plant");
        const auto harvest = row.find("harvestable");
        const auto ready = row.find("readyAt");
        const auto readyAt = ready != row.end() && ready->is_number_integer() ? ready->get<std::int64_t>() : 0;
        pot.harvestable = gardenPotReady({pot.plant, readyAt, harvest != row.end() && *harvest == true},
                                        std::time(nullptr));
    }
}

GardenPage gardenPage(const std::vector<GardenItem>& drops, int index, int pageSize) {
    GardenPage page;
    page.total = static_cast<int>(drops.size());
    if (page.total == 0 || pageSize <= 0) return page;
    page.index = std::clamp(index, 0, page.total - 1);
    page.pages = (page.total + pageSize - 1) / pageSize;
    page.page = page.index / pageSize;
    page.first = page.page * pageSize;
    page.last = std::min(page.total, page.first + pageSize);
    for (int i = page.first; i < page.last; ++i) page.visible.push_back(i);
    return page;
}

Json gardenJson(int drops, int zen, int pots) {
    return Json{{"screen", "garden"}, {"drops", drops}, {"zen", zen}, {"pots", pots}};
}

namespace {

/// The 24 collectable ids the shipped table has no row for (`collectable_bacon`, `pinata_*`,
/// `powerup*` …). They still have to read as words: the sheet's key would otherwise be the only
/// thing left, which is the defect this pass removes. Twelve of them are per-world pinatas, spelled
/// out below with the world name the content table carries.
const std::map<std::string, std::string>& dropGlossary() {
    static const std::map<std::string, std::string> kNames{
        {"collectable_bacon", "培根"},
        {"costume_reward", "装扮奖励"},
        {"endlevelreward", "通关奖励"},
        {"giftbox", "礼物盒"},
        {"lawn_mower", "割草机"},
        {"pinata", "彩罐"},
        {"sprout", "幼苗"},
        {"taco", "墨西哥卷饼"},
        {"powerupflamethrower", "道具：火焰喷射"},
        {"powerupflickzombie", "道具：弹飞僵尸"},
        {"poweruppinchzombie", "道具：捏碎僵尸"},
        {"powerupsnowball", "道具：雪球"},
    };
    return kNames;
}

/// `pinata_cowboy` → 彩罐 · 狂野西部. A world the content table does not name keeps the bare 彩罐.
std::string pinataName(const std::string& typeName,
                       const std::map<std::string, std::string>& worlds) {
    static const std::string kPrefix = "pinata_";
    if (typeName.rfind(kPrefix, 0) != 0) return {};
    const std::string world = typeName.substr(kPrefix.size());
    const auto found = worlds.find(world);
    if (found == worlds.end() || found->second.empty()) return "彩罐";
    return "彩罐 · " + found->second;
}

/// Price kinds, sale match kinds, store categories and drop table names are the sheet's own
/// vocabulary as well; none of them is a word a player reads.
const std::map<std::string, std::string>& sheetWords() {
    static const std::map<std::string, std::string> kWords{
        {"coins", "金币"},          {"gems", "钻石"},        {"mints", "薄荷糖"},
        {"usd", "美元"},            {"sku", "商城条目"},     {"item", "商品名"},
        {"pinata", "彩罐"},         {"sprout", "幼苗"},
        {"QuestRewardTablesProps", "任务奖励表"},
        {"StoreProductProps", "商店商品表"},
    };
    return kWords;
}

/// A sheet word when the table knows it, the caller-supplied fallback otherwise (never a raw id).
std::string sheetWord(const std::string& word, const std::string& fallback) {
    if (word.empty()) return std::string();
    const auto& words = sheetWords();
    const auto found = words.find(word);
    return found == words.end() ? fallback : found->second;
}

}  // namespace

std::string gardenDropName(const GardenItem& item,
                           const std::map<std::string, std::string>& worlds) {
    // LawnStrings first: 41 of the 65 collectables ship a `rewardDialogTitleKey` the table can read
    // (提基文明传承者, 冰封战场 …).
    if (!item.title.empty()) return item.title;
    const std::string pinata = pinataName(item.typeName, worlds);
    if (!pinata.empty()) return pinata;
    const auto& glossary = dropGlossary();
    const auto found = glossary.find(item.typeName);
    if (found != glossary.end()) return found->second;
    // Last resort: the id, but with the sheet's prefix taken off so the row does not read as a key.
    static const char* kPrefixes[] = {"collectable_", "costume_", "dangerroom_", "powerup"};
    std::string label = item.typeName;
    for (const char* prefix : kPrefixes) {
        const std::size_t length = std::char_traits<char>::length(prefix);
        if (label.rfind(prefix, 0) == 0) {
            label = label.substr(length);
            break;
        }
    }
    if (label.empty()) label = item.typeName;
    return label;
}

GardenPotWords gardenPotWords(const GardenPot& pot,
                              const std::map<std::string, std::string>& plants) {
    GardenPotWords words;
    if (pot.plant.empty()) {
        words.name = "空盆";
    } else {
        const auto named = plants.find(pot.plant);
        // The bracket the panel used to print — `豌豆射手 (peashooter)` — was the id again; the name
        // alone is what a player reads, and `?` marks the row the content table never translated.
        words.name = named == plants.end() || named->second.empty() ? "?" + pot.plant : named->second;
    }
    // The sheet ships no star gate for a pot (only `UnlockIndex` ordinals), so this is the wording
    // the data supports; a pot that needs an earlier garden segment says so without inventing a
    // number.
    words.unlock = pot.locked ? std::string("解锁：需先解锁前一段花园") : std::string("解锁：初始");
    words.state = pot.locked ? std::string("状态：锁定") : std::string("状态：已解锁");
    words.harvest = pot.harvestable ? std::string("可收获：是") : std::string("可收获：否");
    return words;
}

std::string gardenDataLabel() { return "数据：本地花园表"; }

std::string gardenSaveLabel(const std::filesystem::path& saveFile) {
    if (saveFile.empty()) return "存档：无（未指定）";
    return "存档：" + pathUtf8(saveFile.filename());
}

GardenResult runGarden(GardenData data, int index, const GardenOptions& options) {
    const auto fontFile = options.assetRoot / "ui" / "font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile))
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");

    int selected = index;
    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Garden");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    const Palette palette;
    reimagined::Skin skin(renderer);
    using reimagined::Material;

    // The garden takes the left two thirds because it is the screen the audit asked for; the drop
    // table keeps a narrow column and the detail panel switches with the cursor.
    constexpr float kGardenX = 32.0f;
    constexpr float kGardenW = 620.0f;
    constexpr float kListX = 672.0f;
    constexpr float kListW = 280.0f;
    constexpr float kDetailX = 976.0f;
    constexpr float kDetailW = 272.0f;
    constexpr float kRowH = 28.0f;
    constexpr float kRowStep = 30.0f;
    constexpr float kFirstRowY = 158.0f;
    constexpr int kPotCols = 4;
    constexpr int kPotRows = 3;
    constexpr float kPotW = 96.0f;
    constexpr float kPotH = 96.0f;
    constexpr float kPotGap = 20.0f;
    constexpr float kPotX = 120.0f;
    constexpr float kPotY = 200.0f;

    const int zenSheets = static_cast<int>(data.zen.tables.size());
    const int potCount = static_cast<int>(data.pots.size());
    int planted = 0;
    for (const GardenPot& pot : data.pots)
        if (!pot.plant.empty()) ++planted;

    // The save only carries plant ids, so the names come from the content table and the artwork from
    // the same portrait table the almanac uses. Both are optional: without them the pots still draw,
    // as empty outlines.
    const bool editable = !headless && (options.session || !options.progressFile.empty());
    Progress progress = options.session ? *options.session :
                        editable ? loadProgress(options.progressFile) : Progress{};
    std::string feedback;
    std::vector<std::string> cultivars;
    std::size_t cultivar = 0;

    std::string plantsNote;
    const Json plantsTable = readJsonOrNull(options.contentRoot / "plants.json", plantsNote);
    std::map<std::string, std::string> plantNames;
    if (plantsTable.is_array()) {
        for (const Json& row : plantsTable) {
            const std::string id = textField(row, "id");
            if (id.empty()) continue;
            const std::string nameZh = textField(row, "name_zh");
            const std::string nameEn = textField(row, "name_en");
            plantNames[id] = nameZh.empty() ? nameEn : nameZh;
            if (editable && canPlantInGarden(progress, id)) cultivars.push_back(id);
        }
    }
    // `pinata_cowboy` reads as 彩罐 · 狂野西部 only when the world name is known, so the same pass
    // that names the plants also names the worlds.
    std::string worldsNote;
    std::map<std::string, std::string> worldNames;
    const Json worldsTable = readJsonOrNull(options.contentRoot / "worlds.json", worldsNote);
    if (worldsTable.is_array()) {
        for (const Json& row : worldsTable) {
            const std::string id = textField(row, "id");
            const std::string nameZh = textField(row, "name_zh");
            if (!id.empty() && !nameZh.empty()) worldNames[id] = nameZh;
        }
    }
    const PortraitTable portraits = loadPortraits(options.contentRoot, options.assetRoot);
    AssetCache artwork(renderer, options.assetRoot);

    int potIndex = 0;
    bool focusPots = true;
    GardenResult result;
    constexpr SDL_FRect waterButton{kDetailX + 14, 286, 75, 34};
    constexpr SDL_FRect fertilizerButton{kDetailX + 97, 286, 75, 34};
    constexpr SDL_FRect beeButton{kDetailX + 180, 286, 75, 34};
    const auto careForPot = [&](std::optional<GardenCare> care = std::nullopt, bool useSprout = false) {
        if (!editable || potIndex >= potCount || data.pots[static_cast<std::size_t>(potIndex)].locked) return;
        try {
            Progress next = options.progressFile.empty() ? progress : loadProgress(options.progressFile);
            const auto now = std::time(nullptr);
            const auto day = localToday();
            const bool occupied = next.garden.contains(potIndex);
            if (useSprout && (occupied || next.sprouts <= 0)) {
                feedback = "需要空盆和一份嫩芽";
                return;
            }
            if (!occupied && cultivars.empty()) return;
            const bool changed = care ? tendGardenPot(next, potIndex, *care, now, day)
                                      : occupied ? harvestGardenPot(next, potIndex, now)
                                                 : plantGardenPot(next, potIndex, cultivars[cultivar], now, day);
            if (!changed) {
                feedback = care ? "这盆目前无法进行所选养护"
                                : occupied ? "这盆暂时无法收获" : "无法种下这株植物";
                return;
            }
            if (useSprout) {
                --next.sprouts;
                next.garden.at(potIndex).readyAt -= 1800;
            }
            const bool boosted = occupied && !care &&
                next.gardenBoosts != progress.gardenBoosts;
            if (!options.progressFile.empty()) saveProgress(options.progressFile, next, now);
            progress = std::move(next);
            if (options.session) *options.session = progress;
            feedback = care ? "已养护，生长缩短 15 分钟"
                            : occupied ? (boosted ? "已收获 50 金币和一次战斗增益" : "已收获 50 金币")
                                       : (useSprout ? "嫩芽已使用，30 分钟后可收获" : "已种下，1 小时后可收获");
        } catch (const std::exception&) {
            feedback = "存档写入失败";
        }
    };
    bool running = true;
    int frame = 0;
    while (running) {
        const GardenPage page = gardenPage(data.drops, selected);
        selected = page.index;
        potIndex = potCount == 0 ? 0 : std::clamp(potIndex, 0, potCount - 1);

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                const SDL_Keycode key = event.key.key;
                if (key == SDLK_ESCAPE) {
                    running = false;
                } else if (key == SDLK_TAB) {
                    focusPots = !focusPots;
                } else if (focusPots) {
                    if (!event.key.repeat && (key == SDLK_RETURN || key == SDLK_KP_ENTER)) careForPot();
                    if (!event.key.repeat && key == SDLK_W) careForPot(GardenCare::water);
                    if (!event.key.repeat && key == SDLK_F) careForPot(GardenCare::fertilizer);
                    if (!event.key.repeat && key == SDLK_B) careForPot(GardenCare::bee);
                    if (!event.key.repeat && key == SDLK_H) careForPot(std::nullopt, true);
                    if (!cultivars.empty() && key == SDLK_J)
                        cultivar = (cultivar + cultivars.size() - 1) % cultivars.size();
                    if (!cultivars.empty() && key == SDLK_K)
                        cultivar = (cultivar + 1) % cultivars.size();
                    switch (key) {
                        case SDLK_LEFT:
                            potIndex = std::max(0, potIndex - 1);
                            break;
                        case SDLK_RIGHT:
                            potIndex = potCount == 0 ? 0 : std::min(potCount - 1, potIndex + 1);
                            break;
                        case SDLK_UP:
                            potIndex = std::max(0, potIndex - kPotCols);
                            break;
                        case SDLK_DOWN:
                            potIndex = potCount == 0
                                           ? 0
                                           : std::min(potCount - 1, potIndex + kPotCols);
                            break;
                        case SDLK_PAGEUP:
                            potIndex = std::max(0, potIndex - kPotCols * kPotRows);
                            break;
                        case SDLK_PAGEDOWN:
                            potIndex = potCount == 0
                                           ? 0
                                           : std::min(potCount - 1,
                                                      potIndex + kPotCols * kPotRows);
                            break;
                        default:
                            break;
                    }
                } else {
                    switch (key) {
                        case SDLK_DOWN:
                            selected = std::min(page.total - 1, selected + 1);
                            break;
                        case SDLK_UP:
                            selected = std::max(0, selected - 1);
                            break;
                        case SDLK_PAGEDOWN:
                            selected = std::min(page.total - 1, selected + kGardenPageSize);
                            break;
                        case SDLK_PAGEUP:
                            selected = std::max(0, selected - kGardenPageSize);
                            break;
                        default:
                            break;
                    }
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
                if (!SDL_ConvertEventToRenderCoordinates(renderer, &event)) continue;
                const SDL_FPoint pointer{event.button.x, event.button.y};
                if (editable && focusPots) {
                    if (SDL_PointInRectFloat(&pointer, &waterButton)) careForPot(GardenCare::water);
                    if (SDL_PointInRectFloat(&pointer, &fertilizerButton)) careForPot(GardenCare::fertilizer);
                    if (SDL_PointInRectFloat(&pointer, &beeButton)) careForPot(GardenCare::bee);
                }
                for (int i = 0; i < potCount; ++i) {
                    const SDL_FRect rect{
                        kPotX + static_cast<float>(i % kPotCols) * (kPotW + kPotGap),
                        kPotY + static_cast<float>(i / kPotCols) * (kPotH + kPotGap), kPotW, kPotH};
                    if (event.button.x >= rect.x && event.button.x <= rect.x + rect.w &&
                        event.button.y >= rect.y && event.button.y <= rect.y + rect.h) {
                        focusPots = true;
                        potIndex = i;
                        if (event.button.clicks == 2) careForPot();
                    }
                }
                for (int i = 0; i < static_cast<int>(page.visible.size()); ++i) {
                    const SDL_FRect rect{kListX + 8, kFirstRowY + static_cast<float>(i) * kRowStep,
                                         kListW - 16, kRowH};
                    if (event.button.x >= rect.x && event.button.x <= rect.x + rect.w &&
                        event.button.y >= rect.y && event.button.y <= rect.y + rect.h) {
                        focusPots = false;
                        selected = page.visible[static_cast<std::size_t>(i)];
                    }
                }
            }
        }

        if (editable) {
            planted = 0;
            const auto now = std::time(nullptr);
            for (auto& cell : data.pots) {
                const auto it = progress.garden.find(cell.index);
                cell.plant = it == progress.garden.end() ? "" : it->second.plant;
                cell.harvestable = it != progress.garden.end() && gardenPotReady(it->second, now);
                if (!cell.plant.empty()) ++planted;
            }
        }
        const GardenPage shown = gardenPage(data.drops, selected);
        const GardenItem* current =
            data.drops.empty() ? nullptr : &data.drops[static_cast<std::size_t>(shown.index)];
        const GardenPot* pot =
            data.pots.empty() ? nullptr : &data.pots[static_cast<std::size_t>(potIndex)];

        sdl::beginFrame(renderer);
        skin.face({-15, -15, kWidth + 30, kHeight + 30}, Material::dark);
        skin.band({18, 8, kWidth - 36, 60});
        reimagined::title(text, 40, 13, 30, "花园");
        text.draw(128, 22, 20, palette.muted,
                  "掉落物 " + std::to_string(data.drops.size()) + " · 盆 " +
                      std::to_string(potCount) + " · 已种 " + std::to_string(planted));
        const std::string zenCounters = "Zen " + std::to_string(zenSheets) + "/4";
        text.draw(kWidth - 40 - text.width(zenCounters, 20), 24, 20, palette.accent, zenCounters);

        // ---- the garden itself: a 4x3 grid of pots ------------------------------------------
        skin.frame({kGardenX, 88, kGardenW, 560}, Material::recess, 7);
        text.draw(kGardenX + 20, 98, 22, palette.ink, "禅境花园");
        // `· props · slotProps · bee · floatingText` were four sheet-table names in a row. One
        // sentence says what the player is looking at; the sheet names stay in the JSON.
        // The summary sat at y=108 and collided with the 22 px title; the panel has room, so the
        // title keeps y=98 and the two summary lines move to 130 / 154 above the first pot row.
        text.draw(kGardenX + 20, 130, 15, palette.accent,
                  "可种 " + std::to_string(potCount) + " 盆 · 已种 " + std::to_string(planted) +
                      " · 掉落 " + std::to_string(static_cast<int>(data.drops.size())));
        text.draw(kGardenX + 20, 154, 16, palette.dim,
                  "植物奖励表 " + std::to_string(data.zen.plantRewards) + " 张 · Zen " +
                      std::to_string(zenSheets) + "/4");
        for (int i = 0; i < potCount; ++i) {
            const GardenPot& cell = data.pots[static_cast<std::size_t>(i)];
            const SDL_FRect rect{
                kPotX + static_cast<float>(i % kPotCols) * (kPotW + kPotGap),
                kPotY + static_cast<float>(i / kPotCols) * (kPotH + kPotGap), kPotW, kPotH};
            const bool active = focusPots && i == potIndex;
            if (active) result.selectedRect = ScreenRect{rect.x, rect.y, rect.w, rect.h};
            skin.tile(rect, active ? Material::bronze : cell.locked ? Material::locked : Material::dark, 3);
            const std::string model =
                cell.plant.empty() ? std::string() : portraits.model("plant", cell.plant);
            const bool drawn =
                model.empty() ? false : drawPortrait(renderer, artwork, model, rect);
            if (!drawn) {
                // The empty pot the audit asked for: an outline plus what the slot holds, so twelve
                // pots still read as twelve pots instead of as blank cells.
                border(renderer,
                       SDL_FRect{rect.x + 12, rect.y + 30, rect.w - 24, rect.h - 40}, palette.muted);
                const GardenPotWords words = gardenPotWords(cell, plantNames);
                const std::string label = words.name;
                text.draw(rect.x + (rect.w - text.width(label, 15)) * 0.5f,
                          rect.y + rect.h * 0.5f - 4, 15,
                          cell.plant.empty() ? palette.dim : palette.warn,
                          clip(text, label, 15, rect.w - 12));
            }
            // The corner used to print `PositionKey` (0, 1, 2, 100 …), a coordinate written as a
            // number. The slot ordinal is what the panel's `盆位 N` actually counts.
            text.draw(rect.x + 6, rect.y + 6, 13, palette.muted, std::to_string(i + 1));
            if (cell.locked) text.draw(rect.x + rect.w - 30, rect.y + 6, 13, palette.warn, "锁");
            if (cell.harvestable)
                text.draw(rect.x + 6, rect.y + rect.h - 20, 13, palette.accent, "可收获");
        }
        const std::string potNote =
            planted == 0
                ? std::string("存档没有盆位种植记录：原版把种植状态放账号侧，这里如实留空")
                : "存档记录 " + std::to_string(planted) + " 个盆位已种";
        text.draw(kGardenX + 20, 566, 15, palette.dim, clip(text, potNote, 15, kGardenW - 40));
        // A drive letter and a directory tree are not save information; the file name is.
        text.draw(kGardenX + 20, 590, 14, palette.dim,
                  clip(text, gardenSaveLabel(options.progressFile), 14, kGardenW - 40));
        if (!data.note.empty())
            text.draw(kGardenX + 20, 614, 14, palette.dim, clip(text, data.note, 14, kGardenW - 40));

        // ---- middle column: the drop list ----------------------------------------------------
        skin.frame({kListX, 88, kListW, 560}, Material::dark, 7);
        text.draw(kListX + 12, 100, 19, palette.ink, "掉落物 " + std::to_string(shown.total) + " 条");
        text.draw(kListX + 12, 126, 13, focusPots ? palette.dim : palette.accent,
                  focusPots ? "Tab 切到掉落物" : "↑↓ 选择 · PgUp/PgDn 翻页");
        for (int i = 0; i < static_cast<int>(shown.visible.size()); ++i) {
            const GardenItem& item =
                data.drops[static_cast<std::size_t>(shown.visible[static_cast<std::size_t>(i)])];
            const SDL_FRect rect{kListX + 8, kFirstRowY + static_cast<float>(i) * kRowStep,
                                 kListW - 16, kRowH};
            const bool active = !focusPots && shown.visible[static_cast<std::size_t>(i)] == shown.index;
            skin.face(rect, active ? Material::bronze : Material::dark, .6f);
            text.draw(rect.x + 8, rect.y + 4, 16, palette.ink,
                      clip(text, gardenDropName(item, worldNames), 16, 150));
            const std::string price =
                item.sale.priced
                    ? item.sale.amount + " " + item.sale.priceKind
                    : (item.sale.matched ? std::string("未标价") : std::string());
            if (!price.empty())
                text.draw(rect.x + rect.w - 8 - text.width(price, 14), rect.y + 6, 14,
                          item.sale.priced ? palette.accent : palette.dim, price);
            if (active) result.selectedRect = ScreenRect{rect.x, rect.y, rect.w, rect.h};
        }
        if (shown.total == 0)
            text.draw(kListX + 12, kFirstRowY + 10, 17, palette.warn, "没有掉落物");
        text.draw(kListX + 12, kFirstRowY + static_cast<float>(kGardenPageSize) * kRowStep + 8, 14,
                  palette.muted,
                  std::to_string(shown.first + 1) + "-" + std::to_string(shown.last) + " / " +
                      std::to_string(shown.total) + " · 第 " + std::to_string(shown.page + 1) + "/" +
                      std::to_string(shown.pages) + " 页");

        // ---- right column: the pot or the collectable the cursor sits on ---------------------
        skin.frame({kDetailX, 88, kDetailW, 560}, Material::dark, 7);
        if (focusPots && pot != nullptr) {
            float dy = 104;
            // `键 0` / `位置 -201,-61` / `解锁序 0` were the pot's three sheet fields, and
            // `立绘：db/plants/PeashooterPLANT` was an asset path. All four are gone: the slot
            // number, the wording the data supports, the plant's name and whether it can be picked.
            text.draw(kDetailX + 14, dy, 20, palette.ink, "盆位 " + std::to_string(pot->index + 1));
            dy += 30;
            const GardenPotWords words = gardenPotWords(*pot, plantNames);
            text.draw(kDetailX + 14, dy, 15, pot->locked ? palette.warn : palette.dim, words.unlock);
            dy += 24;
            text.draw(kDetailX + 14, dy, 15, pot->locked ? palette.warn : palette.muted, words.state);
            dy += 26;
            text.draw(kDetailX + 14, dy, 17,
                      pot->plant.empty() ? palette.dim : palette.ink,
                      clip(text, words.name, 17, 244));
            dy += 24;
            if (pot->plant.empty() && editable && !cultivars.empty()) {
                const auto& id = cultivars[cultivar];
                const auto& name = plantNames.at(id);
                text.draw(kDetailX + 14, dy, 15, palette.accent, clip(text, "待种  " + name, 15, 244));
            } else if (pot->plant.empty()) {
                text.draw(kDetailX + 14, dy, 14, palette.dim, "存档没有记录这个盆位种了什么");
            } else {
                text.draw(kDetailX + 14, dy, 15,
                          pot->harvestable ? palette.accent : palette.muted, words.harvest);
            }
            if (editable) {
                const auto planting = progress.garden.find(potIndex);
                const bool growing = planting != progress.garden.end() && !pot->harvestable;
                if (growing) {
                    const auto seconds = std::max<std::int64_t>(0, planting->second.readyAt - std::time(nullptr));
                    text.draw(kDetailX + 14, 245, 15, palette.muted,
                              "生长剩余 " + std::to_string((seconds + 59) / 60) + " 分钟");
                }
                const auto day = progress.daily.find(localToday());
                const bool beeUsed = day != progress.daily.end() && day->second.claims.contains("garden_bee");
                const auto drawCare = [&](SDL_FRect rect, const char* label, bool enabled) {
                    skin.face(rect, enabled ? Material::leaf : Material::recess);
                    reimagined::label(text, rect.x + 7, rect.y + 8, 14,
                                      enabled ? palette.ink : palette.dim, label);
                };
                drawCare(waterButton, "W 浇水", growing && !planting->second.watered);
                drawCare(fertilizerButton, "F 施肥", growing && !planting->second.fertilized && progress.coins >= 15);
                drawCare(beeButton, "B 蜜蜂", growing && !planting->second.pollinated && !beeUsed);
                text.draw(kDetailX + 14, 338, 14, palette.muted, "施肥 15 金币，蜜蜂每日一次");
                text.draw(kDetailX + 14, 361, 14, palette.muted, "浇水并施肥或授粉可收获增益");
                text.draw(kDetailX + 14, 384, 14, palette.muted, "战斗中首次种下即触发叶绿素");
                text.draw(kDetailX + 14, 425, 14, palette.muted, "J/K 换植物 · Enter 种植或收获");
                text.draw(kDetailX + 14, 448, 14, palette.muted, "H 用嫩芽快种 · 余 " + std::to_string(progress.sprouts));
                if (!feedback.empty())
                    text.draw(kDetailX + 14, 488, 14, palette.accent, clip(text, feedback, 14, 244));
            }
        } else if (current != nullptr) {
            float dy = 104;
            text.draw(kDetailX + 14, dy, 20, palette.ink,
                      clip(text, gardenDropName(*current, worldNames), 20, 244));
            dy += 30;
            // `CollectableCostumeReward` used to sit right under the name; the title and the sources
            // below already say what the drop is.
            dy += 0;
            text.draw(kDetailX + 14, dy, 15, palette.muted,
                      current->title.empty() ? "标题：原版无文案" : "标题：" + current->title);
            dy += 22;
            if (!current->storeCategory.empty()) {
                text.draw(kDetailX + 14, dy, 14, palette.dim,
                          "品类：" + sheetWord(current->storeCategory, "采集品"));
                dy += 20;
            }
            if (current->sale.matched) {
                text.draw(kDetailX + 14, dy, 15, palette.muted,
                          "商店匹配：" + sheetWord(current->sale.matchKind, "按名称"));
                dy += 20;
                text.draw(kDetailX + 14, dy, 15,
                          current->sale.priced ? palette.accent : palette.warn,
                          current->sale.priced
                              ? "价格：" + current->sale.amount + " " +
                                    sheetWord(current->sale.priceKind, "代币")
                              : std::string("价格：原版未标价"));
                dy += 22;
            } else {
                text.draw(kDetailX + 14, dy, 15, palette.dim, "商店：没有对应商品");
                dy += 22;
            }
            text.draw(kDetailX + 14, dy, 15, palette.muted, "掉落来源");
            dy += 22;
            if (current->sources.empty()) {
                text.draw(kDetailX + 14, dy, 14, palette.dim, "原版没有登记来源");
            } else {
                for (const GardenDropSource& source : current->sources) {
                    text.draw(kDetailX + 14, dy, 15, palette.ink,
                              clip(text, sheetWord(source.table, "掉落表"), 15, 244));
                    dy += 19;
                    for (const std::string& example : source.examples) {
                        if (dy > 600) break;
                        text.draw(kDetailX + 26, dy, 14, palette.dim,
                                  clip(text, example, 14, 232));
                        dy += 17;
                    }
                }
            }
        } else {
            text.draw(kDetailX + 14, 108, 18, palette.warn, "没有可显示的条目");
        }

        text.draw(40, 664, 18, palette.muted,
                  "↑↓←→ 选盆（Tab 切到掉落物） · PgUp/PgDn 翻页 · Esc 退出");
        if (!data.source.empty()) text.draw(40, 690, 15, palette.dim, gardenDataLabel());
        if (!plantsNote.empty())
            text.draw(40, 706, 14, palette.dim, "内容表：" + plantsNote);

        result.drops = shown.total;
        result.zen = zenSheets;
        result.zenTables = zenSheets;
        result.zenPots = potCount;
        result.planted = planted;
        result.selectedTypeName = current == nullptr ? std::string() : current->typeName;
        result.selectedPot = pot == nullptr
                                 ? std::string()
                                 : std::to_string(pot->index) + ":" + pot->plant;
        result.focus = focusPots ? "pots" : "drops";
        result.json = gardenJson(shown.total, zenSheets, potCount);
        // Extra keys only: the four the CLI prints keep their meaning.
        result.json["potsPlanted"] = planted;
        result.json["focus"] = result.focus;
        result.json["selectedPot"] = result.selectedPot;
        result.json["zenTables"] = zenSheets;

        if (!options.snapshot.empty()) saveScreenSnapshot(renderer, options.snapshot);
        sdl::present(renderer, "present garden");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }
    return result;
}

Json renderGardenHeadless(const std::filesystem::path& contentRoot,
                          const std::filesystem::path& progressPath, int frames,
                          const std::filesystem::path& snapshot,
                          const std::filesystem::path& assetRoot) {
    GardenData data = loadGarden(contentRoot);
    GardenOptions options;
    options.contentRoot = contentRoot;
    options.assetRoot = assetRoot.empty() ? defaultAssetRoot(contentRoot) : assetRoot;
    options.snapshot = snapshot;
    options.frames = frames;
    // `main.cpp` has no flag for the save, so the planting state comes from the environment. Without
    // it the twelve pots stay empty, which is what a shipped save looks like anyway.
    options.progressFile = progressPath.empty() ? envPath("PVZ_PROGRESS") : progressPath;
    applyGardenPlantings(data, options.progressFile);
    const GardenResult result = runGarden(data, 0, options);
    return result.json;
}

// Same screen, no explicit save: the environment variable decides, which is what the render test
// and the interactive window have always done.
Json renderGardenHeadless(const std::filesystem::path& contentRoot, int frames,
                          const std::filesystem::path& snapshot,
                          const std::filesystem::path& assetRoot) {
    return renderGardenHeadless(contentRoot, std::filesystem::path{}, frames, snapshot, assetRoot);
}

}  // namespace pvz
