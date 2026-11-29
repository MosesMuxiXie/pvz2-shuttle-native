#include "shop_layout.hpp"

#include <algorithm>
#include <map>

namespace pvz {
namespace {

/// True when the refusal blames the client, not the wallet. Kept here next to the sentences so a
/// new refusal reason has to decide which side it is on.
bool blamesClient(const ShopItem& item) {
    if (!item.implemented) return true;
    if (item.unlock == UnlockKind::unknown) return true;
    const bool payable = item.currency == "coin" || item.currency == "free" ||
                         item.currency == "gem" || item.currency == "mint";
    if (!payable) return true;
    return !item.payloadModelled;
}

/// A gem/mint row is a free claim: the client has no store to settle those currencies, so the row
/// costs nothing and the original price is reported separately instead of being charged.
bool isFreeClaim(const std::string& currency) {
    return currency == "gem" || currency == "mint";
}

bool startsWith(const std::string& text, const std::string& prefix) {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

/// Every run of digits in `text`, in order. The refusal sentences carry at most two numbers, and an
/// unknown sentence falls back to the English original rather than inventing one.
std::vector<int> numbersIn(const std::string& text) {
    std::vector<int> numbers;
    long long value = -1;
    for (const char c : text) {
        if (c >= '0' && c <= '9') {
            value = (value < 0 ? 0 : value) * 10 + (c - '0');
            if (value > 2'000'000'000LL) value = 2'000'000'000LL;  // keep it inside int
            continue;
        }
        if (value >= 0) {
            numbers.push_back(static_cast<int>(value));
            value = -1;
        }
    }
    if (value >= 0) numbers.push_back(static_cast<int>(value));
    return numbers;
}

/// The tail of `reason` after `prefix`, or the whole reason when the prefix is not there.
std::string after(const std::string& reason, const std::string& prefix) {
    return startsWith(reason, prefix) ? reason.substr(prefix.size()) : reason;
}

}  // namespace

const std::vector<ShopTab>& shopTabs() {
    static const std::vector<ShopTab> tabs{
        {"buyable", "可购买"},
        {"coin", "金币"},
        {"gem", "宝石"},
        {"mint", "薄荷币"},
        {"free", "免费"},
    };
    return tabs;
}

std::string shopRefusalReason(const ShopItem& item, const Progress& progress) {
    // Same order, same words as `purchase()` (native/src/shop.cpp:319-380). A difference here is a
    // screen that lies about what Enter will do, so the test compares the two directly.
    if (item.oneTime && owns(progress, item.id)) return "already owned";
    if (!item.implemented) return "not implemented in this client";
    if (item.unlock == UnlockKind::stars) {
        return "star-gated: needs " + std::to_string(item.unlockStars) + " stars";
    }
    if (item.unlock == UnlockKind::unknown) return "unlock kind is unknown for this row";
    int cost = 0;
    if (item.currency == "free" || isFreeClaim(item.currency)) {
        cost = 0;
    } else if (item.currency == "coin") {
        if (item.price <= 0) return "item has no coin price";
        cost = item.price;
    } else {
        return "currency " + item.currency + " is not modelled yet";
    }
    if (!item.payloadModelled) {
        if (item.undeliverable.empty()) return "row grants nothing this client models";
        std::string named;
        for (const std::string& key : item.undeliverable) {
            if (!named.empty()) named += ", ";
            named += key;
        }
        return "payload " + named + " is not modelled yet";
    }
    if (progress.coins < cost) {
        return "not enough coins (need " + std::to_string(cost) + ", have " +
               std::to_string(progress.coins) + ")";
    }
    return {};
}

std::string shopPriceLabel(const ShopRow& row) {
    if (!row.freeByCurrency.empty()) {
        const std::string verb = row.freeByCurrency == "gem" ? "宝石" : "薄荷币";
        return "免费领取（原价 " + std::to_string(row.originalPrice) + " " + verb + "）";
    }
    if (row.currency == "free") return "免费";
    // The screen is Chinese: the row cell prints "500 金币", not "500 coin". The JSON keeps the raw
    // currency code (`currency`, `price`), so nothing downstream loses the original spelling.
    const std::string unit = row.currency == "coin"   ? "金币"
                             : row.currency == "gem"  ? "宝石"
                             : row.currency == "mint" ? "薄荷币"
                                                      : row.currency;
    return std::to_string(row.price) + " " + unit;
}

std::vector<ShopRow> shopRowsForTab(const Shop& shop, const Progress& progress, int tab) {
    const auto& tabs = shopTabs();
    const int index = std::clamp(tab, 0, static_cast<int>(tabs.size()) - 1);
    const std::string& key = tabs[static_cast<std::size_t>(index)].key;

    std::vector<ShopRow> rows;
    rows.reserve(shop.items().size());
    for (const ShopItem& item : shop.items()) {
        if (key == "buyable") {
            // The one view that is a filter, and it must agree with `Shop::buyable_` exactly
            // (native/src/shop.cpp:283-296): spendable means a free/gem/mint row or a positive
            // coin price.
            const bool spendable = item.currency == "free" || isFreeClaim(item.currency) ||
                                   (item.currency == "coin" && item.price > 0);
            if (!spendable || !item.implemented || item.unlock == UnlockKind::stars ||
                item.unlock == UnlockKind::unknown || !item.payloadModelled) {
                continue;
            }
        } else if (item.currency != key) {
            continue;
        }
        ShopRow row;
        row.id = item.id;
        row.label = item.nameZh.empty() ? item.id : item.nameZh;
        row.currency = item.currency;
        // A free claim costs nothing; the sheet's price is kept beside it so the screen can say
        // "领（原价 90000 宝石）" without pretending the row was never priced.
        row.originalPrice = item.price;
        row.price = isFreeClaim(item.currency) ? 0 : item.price;
        row.freeByCurrency = isFreeClaim(item.currency) ? item.currency : std::string();
        row.owned = owns(progress, item.id);
        row.reason = shopRefusalReason(item, progress);
        row.affordable = row.reason.empty();
        row.unmodelled = !row.affordable && blamesClient(item);
        // Icon material, chosen from the catalogue row so the screen never has to guess: the seed
        // rows (`category: seeds`, payload `plant_id`) are drawn as a seed packet with that plant's
        // portrait on it, costumes (`item_type: costume`, payload `costume_id`) as a tinted plate.
        if (item.category == "seeds" || item.itemType == "plant") {
            row.iconKind = "seed";
            row.iconKey = item.payloadValue.empty() ? item.id : item.payloadValue;
            row.portraitStem = shopPortraitStem(item.id, item.payloadValue);
        } else if (item.itemType == "costume") {
            row.iconKind = "costume";
            row.iconKey = item.payloadValue.empty() ? item.id : item.payloadValue;
        } else {
            row.iconKind = "other";
            row.iconKey = item.id;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

ShopLayout shopLayout(const Shop& shop, const Progress& progress, int tab, int cursor) {
    const auto& tabs = shopTabs();
    ShopLayout layout;
    layout.tabIndex = std::clamp(tab, 0, static_cast<int>(tabs.size()) - 1);
    layout.tabKey = tabs[static_cast<std::size_t>(layout.tabIndex)].key;
    layout.tabLabel = tabs[static_cast<std::size_t>(layout.tabIndex)].label;
    layout.rows = shopRowsForTab(shop, progress, layout.tabIndex);
    layout.total = static_cast<int>(layout.rows.size());
    layout.pageSize = kShopPageSize;
    layout.pages = layout.total == 0 ? 1 : (layout.total + layout.pageSize - 1) / layout.pageSize;
    layout.cursor = layout.total == 0 ? 0 : std::clamp(cursor, 0, layout.total - 1);
    layout.page = layout.cursor / layout.pageSize;
    layout.first = layout.page * layout.pageSize;
    layout.count = std::min(layout.pageSize, layout.total - layout.first);
    return layout;
}

Json shopJson(const Shop& shop, const Progress& progress, const ShopLayout& layout) {
    Json items = Json::array();
    for (int i = layout.first; i < layout.first + layout.count; ++i) {
        const ShopRow& row = layout.rows[static_cast<std::size_t>(i)];
        Json entry{{"id", row.id},
                   {"label", row.label},
                   {"price", row.price},
                   {"originalPrice", row.originalPrice},
                   {"freeByCurrency", row.freeByCurrency},
                   {"currency", row.currency},
                   {"affordable", row.affordable},
                   {"owned", row.owned},
                   {"unmodelled", row.unmodelled},
                   {"reason", row.reason}};
        entry["selected"] = (i == layout.cursor);
        items.push_back(std::move(entry));
    }
    return Json{{"screen", "shop"},
                {"coins", progress.coins},
                {"gems", progress.gems},
                {"buyable", static_cast<int>(shop.buyable())},
                {"rows", static_cast<int>(shop.size())},
                {"tab", layout.tabKey},
                {"tabLabel", layout.tabLabel},
                {"tabIndex", layout.tabIndex},
                {"cursor", layout.cursor},
                {"page", layout.page},
                {"pages", layout.pages},
                {"totalInTab", layout.total},
                {"items", std::move(items)}};
}

Json shopSummaryJson(const Shop& shop, const Progress& progress) {
    // `buyable` splits by the row's own `itemType`, which is what the report's table shows.
    std::map<std::string, int> byType;
    for (const ShopRow& row : shopRowsForTab(shop, progress, 0)) {
        const ShopItem* item = shop.find(row.id);
        byType[item != nullptr && !item->itemType.empty() ? item->itemType : "unknown"] += 1;
    }
    Json types = Json::object();
    for (const auto& [type, count] : byType) types[type] = count;

    Json tabs = Json::object();
    int partition = 0;
    for (std::size_t i = 0; i < shopTabs().size(); ++i) {
        const int size = static_cast<int>(shopRowsForTab(shop, progress, static_cast<int>(i)).size());
        tabs[shopTabs()[i].key] = size;
        if (i > 0) partition += size;  // tab 0 is a view over the same rows, so it is not counted
    }
    // Every row of the catalogue, once, bucketed by the sentence it would return. The map makes the
    // histogram stable so the report can quote it and a test can pin it.
    std::map<std::string, int> reasons;
    for (const ShopItem& item : shop.items()) {
        const std::string reason = shopRefusalReason(item, progress);
        reasons[reason.empty() ? "(buyable)" : reason] += 1;
    }
    Json reasonCounts = Json::object();
    for (const auto& [reason, count] : reasons) reasonCounts[reason] = count;

    return Json{{"rows", static_cast<int>(shop.size())},
                {"buyable", static_cast<int>(shop.buyable())},
                {"unmodelledCurrency", static_cast<int>(shop.unmodelledCurrency())},
                {"buyableByType", std::move(types)},
                {"tabSizes", std::move(tabs)},
                {"currencyPartition", partition},
                {"reasons", std::move(reasonCounts)}};
}

ShopTextBlock shopWrapWords(const std::string& text, float maxWidth, const ShopMeasure& measure,
                            int maxLines) {
    ShopTextBlock block;
    if (text.empty() || maxLines <= 0 || maxWidth <= 0.0f || !measure) return block;

    // Break opportunities are spaces and hyphens, and the hyphen stays on the left piece, which is
    // what keeps "star-gated:" readable. `spaceBefore` remembers whether joining two pieces needs a
    // space: never after a hyphen, otherwise yes.
    std::vector<std::string> words;
    std::vector<bool> spaceBefore;
    std::string word;
    bool pendingSpace = false;
    const auto flushWord = [&](bool nextSpace) {
        if (word.empty()) return;
        words.push_back(word);
        spaceBefore.push_back(words.size() == 1 ? false : pendingSpace);
        word.clear();
        pendingSpace = nextSpace;
    };
    for (const char c : text) {
        if (c == ' ') {
            flushWord(true);
            continue;
        }
        word.push_back(c);
        if (c == '-') flushWord(false);
    }
    flushWord(false);

    // A single token wider than the panel is the only thing that may split inside a token;
    // otherwise there would be no way to keep it inside the box.
    std::vector<std::string> pieces;
    std::vector<bool> pieceSpace;
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (measure(words[i]) <= maxWidth) {
            pieces.push_back(words[i]);
            pieceSpace.push_back(spaceBefore[i]);
            continue;
        }
        std::string chunk;
        bool firstPiece = true;
        for (const char c : words[i]) {
            const std::string candidate = chunk + c;
            if (!chunk.empty() && measure(candidate) > maxWidth) {
                pieces.push_back(chunk);
                pieceSpace.push_back(firstPiece ? spaceBefore[i] : false);
                firstPiece = false;
                chunk.clear();
            }
            chunk.push_back(c);
        }
        if (!chunk.empty()) {
            pieces.push_back(chunk);
            pieceSpace.push_back(firstPiece ? spaceBefore[i] : false);
        }
    }

    std::string line;
    std::size_t next = 0;
    while (next < pieces.size() && static_cast<int>(block.lines.size()) < maxLines) {
        const std::string candidate =
            line.empty() ? pieces[next] : line + (pieceSpace[next] ? " " : "") + pieces[next];
        if (line.empty() || measure(candidate) <= maxWidth) {
            line = candidate;
            ++next;
            continue;
        }
        block.lines.push_back(line);
        line.clear();
    }
    if (static_cast<int>(block.lines.size()) < maxLines && !line.empty()) {
        block.lines.push_back(line);
        line.clear();
    }
    if (next < pieces.size() || !line.empty()) {
        block.truncated = true;
        if (block.lines.empty()) {
            block.lines.push_back("…");
            return block;
        }
        std::string last = block.lines.back();
        while (!last.empty() && measure(last + "…") > maxWidth) last.pop_back();
        block.lines.back() = last + "…";
    }
    return block;
}

std::string shopReasonLabel(const std::string& reason) {
    if (reason.empty()) return reason;
    const std::vector<int> numbers = numbersIn(reason);
    if (reason == "already owned") return "已拥有";
    if (reason == "not implemented in this client") return "此客户端尚未实现";
    if (reason == "unlock kind is unknown for this row") return "这一行的解锁方式未知";
    if (reason == "item has no coin price") return "这一行没有金币价格";
    if (reason == "row grants nothing this client models") return "这一行没有本客户端能交付的内容";
    if (startsWith(reason, "not enough coins")) {
        const int need = numbers.size() > 0 ? numbers[0] : 0;
        const int have = numbers.size() > 1 ? numbers[1] : 0;
        return "金币不足：需要 " + std::to_string(need) + "，现有 " + std::to_string(have);
    }
    if (startsWith(reason, "star-gated:")) {
        const int stars = numbers.empty() ? 0 : numbers[0];
        return "需要 " + std::to_string(stars) + " 颗星才能解锁";
    }
    if (startsWith(reason, "currency ")) {
        const std::string rest = after(reason, "currency ");
        const std::string name = rest.substr(0, rest.find(' '));
        return "货币 " + name + " 尚未建模";
    }
    if (startsWith(reason, "payload ")) {
        std::string keys = after(reason, "payload ");
        const std::string tail = " is not modelled yet";
        if (keys.size() >= tail.size() && keys.compare(keys.size() - tail.size(), tail.size(), tail) == 0) {
            keys.resize(keys.size() - tail.size());
        }
        return "载荷 " + keys + " 尚未建模";
    }
    if (startsWith(reason, "unknown item ")) return "未知商品 " + after(reason, "unknown item ");
    return reason;
}

std::string shopPriceDetailLabel(const ShopRow& row) {
    const std::string unit = row.currency == "gem"      ? "宝石"
                             : row.currency == "mint"   ? "薄荷币"
                             : row.currency == "coin"   ? "金币"
                                                        : std::string();
    if (!row.freeByCurrency.empty()) {
        return "现价 免费领取 · 原价 " + std::to_string(row.originalPrice) + " " + unit;
    }
    if (row.currency == "free") return "免费（行内没有价格）";
    if (row.originalPrice == row.price) {
        return "价格 " + std::to_string(row.price) + " " + unit + "（与原价相同）";
    }
    return "原价 " + std::to_string(row.originalPrice) + " " + unit + " · 现价 " +
           std::to_string(row.price) + " " + unit;
}

/// The id tail is the plant ("obb_com.pvz2.plant.impatiensshooter"), but a handful of rows carry a
/// numeric tail ("obb_com.pvz2.plant.141") with the name in the payload instead. Both are lowercased
/// so the lookup does not care which spelling the sheet used; nothing here reaches the JSON.
std::string shopPortraitStem(const std::string& id, const std::string& payload) {
    const auto numeric = [](const std::string& value) {
        return !value.empty() &&
               std::all_of(value.begin(), value.end(),
                           [](unsigned char c) { return c >= '0' && c <= '9'; });
    };
    std::string tail = id;
    if (const std::size_t dot = tail.find_last_of('.'); dot != std::string::npos) {
        tail = tail.substr(dot + 1);
    }
    // Coin rows are keyed `seed_iris`: the plant is the part after the prefix, not the whole key.
    if (tail.rfind("seed_", 0) == 0 && tail.size() > 5) tail = tail.substr(5);
    std::string stem;
    if (!tail.empty() && !numeric(tail)) {
        stem = tail;
    } else if (!payload.empty() && !numeric(payload)) {
        stem = payload;
    }
    for (char& c : stem) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return stem;
}

}  // namespace pvz
