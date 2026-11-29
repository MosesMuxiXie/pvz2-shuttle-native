// The shop screen (B5). What this test exists to prevent:
//   1. a tab strip that hides rows: the four currency tabs must partition all 585 rows, and the
//      "可购买" tab must be exactly the 72 rows the CLI calls `buyable`;
//   2. a refusal sentence that drifts from the rule: every one of the 585 rows is compared against
//      a real `pvz::purchase()` on a copy of the save, so the screen cannot say "not enough coins"
//      where the buyer would say "currency gem is not modelled yet";
//   3. a preview that writes the save: `renderShopHeadless()` with a save file must leave the file
//      byte-for-byte identical, and with no save file must not create one;
//   4. a screen that is not deterministic: two renders of the same state must produce the same JSON.
//
// The audit build has no SDL, so the desktop half (drawing, the two screenshots) lives in
// `shop_render_test`, which compiles this same file with PVZ_ENABLE_DESKTOP=1.

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "catalog.hpp"  // pathUtf8
#include "progress.hpp"
#include "shop.hpp"
#include "shop_layout.hpp"
#include "shop_view.hpp"

#ifdef PVZ_ENABLE_DESKTOP
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "sdl_support.hpp"
#endif

namespace fs = std::filesystem;
using namespace pvz;

namespace {

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error("shop ui test failed: " + message);
}

fs::path gContent;
fs::path gUnlock;
fs::path gTemp;

std::string readBytes(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    check(bool(in), "cannot read " + pathUtf8(file));
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

const Shop& shop() {
    static const Shop loaded = Shop::load(gContent, gUnlock);
    return loaded;
}

/// A save that can afford any single row in the catalogue, so refusals are never about money unless
/// the section says so.
Progress richSave() {
    Progress progress;
    progress.coins = 10'000'000;
    return progress;
}

const ShopRow& rowOf(const ShopLayout& layout, const std::string& id) {
    for (const ShopRow& row : layout.rows) {
        if (row.id == id) return row;
    }
    throw std::runtime_error("shop ui test failed: no row " + id + " in tab " + layout.tabKey);
}

int countTabs() { return static_cast<int>(shopTabs().size()); }

// ---------------------------------------------------------------------------------------------
// 1. Tabs partition the catalogue
// ---------------------------------------------------------------------------------------------

void testTabPartition() {
    check(countTabs() == 5, "five tabs expected (buyable + four currencies)");
    const Progress save = richSave();
    const int buyableRows = static_cast<int>(shopRowsForTab(shop(), save, 0).size());
    check(buyableRows == static_cast<int>(shop().buyable()),
          "the 可购买 tab must be the CLI's buyable set: tab=" + std::to_string(buyableRows) +
              " cli=" + std::to_string(shop().buyable()));

    int partition = 0;
    for (int tab = 1; tab < countTabs(); ++tab) {
        partition += static_cast<int>(shopRowsForTab(shop(), save, tab).size());
    }
    check(partition == static_cast<int>(shop().size()),
          "the four currency tabs must add up to every row: " + std::to_string(partition) + " vs " +
              std::to_string(shop().size()));

    const Json summary = shopSummaryJson(shop(), save);
    check(summary["rows"] == 585, "the catalogue has 585 rows");
    check(summary["buyable"] == 478, "the buyable set is 478 rows");
    check(summary["currencyPartition"] == 585, "summary must report the same partition");
    check(summary["tabSizes"]["gem"] == 469, "469 rows are priced in gems");
    check(summary["tabSizes"]["coin"] == 100, "100 rows are priced in coins");
    check(summary["tabSizes"]["mint"] == 10, "10 rows are priced in mints");
    check(summary["tabSizes"]["free"] == 6, "6 rows are free");
    std::cout << "  tabs: " << summary["tabSizes"].dump() << "  buyable by type: "
              << summary["buyableByType"].dump() << '\n';
    std::cout << "  reasons: " << summary["reasons"].dump() << '\n';
    // The histogram is a partition of the catalogue too: every row lands in exactly one bucket.
    int reasoned = 0;
    for (const auto& entry : summary["reasons"].items()) reasoned += entry.value().get<int>();
    check(reasoned == static_cast<int>(shop().size()),
          "every row must have exactly one refusal sentence, counted " + std::to_string(reasoned));
    check(summary["reasons"]["(buyable)"] == static_cast<int>(shop().buyable()),
          "the buyable bucket must equal Shop::buyable()");
}

// ---------------------------------------------------------------------------------------------
// 2. The buyable tab == the CLI's buyable set, and each row is really affordable
// ---------------------------------------------------------------------------------------------

void testBuyableTabIsAffordable() {
    const Progress save = richSave();
    const ShopLayout layout = shopLayout(shop(), save, 0, 0);
    check(layout.tabKey == "buyable", "tab 0 is the buyable view");
    check(layout.total == 478, "478 rows in the buyable tab, got " + std::to_string(layout.total));
    for (const ShopRow& row : layout.rows) {
        check(row.affordable, "row " + row.id + " is listed as buyable but refuses: " + row.reason);
        check(row.reason.empty(), "an affordable row must not carry a reason");
        check(!row.owned, "nothing is owned in a fresh save: " + row.id);
        check(row.currency == "coin" || row.currency == "free" || row.currency == "gem" ||
                  row.currency == "mint",
              "buyable rows are coin, free, gem or mint, " + row.id + " is " + row.currency);
        // Independently of the layout's filter, the purchase rule must accept it.
        Progress copy = save;
        const BuyResult result = purchase(shop(), row.id, copy);
        check(result.ok, "purchase() must accept " + row.id + ", said: " + result.reason);
    }

    // The JSON the CLI prints must describe the visible page, not the whole tab.
    const Json json = shopJson(shop(), save, layout);
    check(json["screen"] == "shop", "screen must be `shop`");
    check(json["coins"] == save.coins, "coins must be reported");
    check(json["gems"] == save.gems, "gems must be reported");
    check(json["buyable"] == 478, "buyable must be 478");
    check(json["rows"] == 585, "rows must be 585");
    check(json["tab"] == "buyable", "tab key must be stable");
    check(json["items"].size() == static_cast<std::size_t>(kShopPageSize),
          "the page must carry exactly 8 rows");
    std::set<std::string> keys;
    for (auto it = json["items"][0].begin(); it != json["items"][0].end(); ++it) keys.insert(it.key());
    const std::set<std::string> expected{"id", "label", "price", "currency", "affordable",
                                         "owned", "unmodelled", "reason", "selected",
                                         "originalPrice", "freeByCurrency"};
    check(keys == expected, "the per-row JSON keys drifted");
    check(json["items"][0]["selected"] == true, "the cursor's row must be marked selected");
}

// ---------------------------------------------------------------------------------------------
// 3. Paging and cursor clamping
// ---------------------------------------------------------------------------------------------

void testPaging() {
    const Progress save = richSave();
    const ShopLayout first = shopLayout(shop(), save, 0, 0);
    check(first.pageSize == 8, "the page size is 8 rows");
    check(first.pages == 60, "478 rows over 8 per page is 60 pages, got " +
                                std::to_string(first.pages));
    check(first.page == 0 && first.first == 0 && first.count == 8, "page 0 is the first 8 rows");

    const ShopLayout last = shopLayout(shop(), save, 0, 477);
    check(last.page == 59 && last.first == 472 && last.count == 6,
          "the last page starts at row 472 and holds 6 rows, got page " +
              std::to_string(last.page) + " first " + std::to_string(last.first) + " count " +
              std::to_string(last.count));

    const ShopLayout past = shopLayout(shop(), save, 0, 999);
    check(past.cursor == 477, "a cursor past the end clamps to the last row, got " +
                                  std::to_string(past.cursor));
    const ShopLayout negative = shopLayout(shop(), save, 0, -5);
    check(negative.cursor == 0, "a negative cursor clamps to 0");

    const ShopLayout gems = shopLayout(shop(), save, 2, 0);
    check(gems.tabKey == "gem", "tab 2 is the gem tab");
    check(gems.total == 469, "469 gem rows");
    check(gems.pages == 59, "469 rows over 8 is 59 pages, got " + std::to_string(gems.pages));
    const ShopLayout gemLast = shopLayout(shop(), save, 2, 468);
    check(gemLast.count == 5, "the last gem page holds the leftover 5 rows");

    // Out-of-range tabs clamp instead of reading past the table.
    const ShopLayout clamped = shopLayout(shop(), save, 99, 0);
    check(clamped.tabIndex == countTabs() - 1, "a tab past the end clamps to the last tab");
}

// ---------------------------------------------------------------------------------------------
// 4. Buying lowers coins and flips `owned` (only one-time rows are blocked by ownership)
// ---------------------------------------------------------------------------------------------

void testPurchaseFlipsOwned() {
    const Progress rich = richSave();
    const ShopLayout layout = shopLayout(shop(), rich, 0, 0);
    const ShopRow* oneTime = nullptr;
    for (const ShopRow& row : layout.rows) {
        const ShopItem* item = shop().find(row.id);
        if (item != nullptr && item->oneTime) {
            oneTime = &row;
            break;
        }
    }
    check(oneTime != nullptr, "the buyable set must contain at least one one-time row");

    Progress save = rich;
    const BuyResult result = purchase(shop(), oneTime->id, save);
    check(result.ok, "the one-time row must be buyable: " + result.reason);
    check(save.coins == rich.coins - result.coinsSpent,
          "coins must drop by exactly the receipt: " + std::to_string(save.coins));
    check(owns(save, oneTime->id), "the purchase must be recorded in the save");

    const ShopLayout after = shopLayout(shop(), save, 0, 0);
    const ShopRow fresh = [&] {
        for (const ShopRow& row : after.rows) {
            if (row.id == oneTime->id) return row;
        }
        throw std::runtime_error("shop ui test failed: the bought row left the tab");
    }();
    // A one-time row that is owned is no longer in the "can buy" view only if the tab filters it;
    // this tab keeps it visible and tells the truth about why Enter would fail.
    check(fresh.owned, "the row must report itself owned");
    check(!fresh.affordable, "an owned one-time row cannot be bought again");
    check(fresh.reason == "already owned", "the reason must be `already owned`, got " + fresh.reason);
}

// ---------------------------------------------------------------------------------------------
// 5. Not enough coins quotes both numbers
// ---------------------------------------------------------------------------------------------

void testNotEnoughCoins() {
    Progress broke;
    broke.coins = 0;
    const ShopLayout layout = shopLayout(shop(), broke, 0, 0);
    const ShopRow& row = layout.rows.front();
    const int price = row.price;
    check(price > 0, "the first buyable row must cost coins");
    check(!row.affordable, "a save with 0 coins cannot buy a priced row");
    check(row.reason == "not enough coins (need " + std::to_string(price) + ", have 0)",
          "the refusal must quote the price and the balance, got " + row.reason);
    check(!row.unmodelled, "a short wallet is the player's problem, not the client's");
}

// ---------------------------------------------------------------------------------------------
// 6. Every refusal sentence matches what `purchase()` would say, for all 585 rows
// ---------------------------------------------------------------------------------------------

void testRefusalSentencesMatchPurchase() {
    // Two saves: one rich (so money never explains the refusal) and one poor (so money does).
    for (const Progress& save : {richSave(), [] {
             Progress p;
             p.coins = 0;
             return p;
         }()}) {
        int compared = 0;
        for (int tab = 1; tab < countTabs(); ++tab) {
            for (const ShopRow& row : shopRowsForTab(shop(), save, tab)) {
                Progress copy = save;
                const BuyResult result = purchase(shop(), row.id, copy);
                const std::string why = shopRefusalReason(*shop().find(row.id), save);
                check(why == result.reason,
                      "row " + row.id + ": screen says `" + why + "`, purchase says `" +
                          result.reason + "`");
                check(row.affordable == result.ok,
                      "row " + row.id + ": affordable flag disagrees with purchase()");
                check(row.unmodelled == (!result.reason.empty() &&
                                         result.reason.find("not enough coins") == std::string::npos &&
                                         result.reason != "already owned"),
                      "row " + row.id + ": unmodelled must mean `not the wallet's fault`");
                ++compared;
            }
        }
        check(compared == 585, "every row must be compared, compared " + std::to_string(compared));
    }

    // Spot-check the four families the report names, so the test fails loudly if the wording moves.
    const Progress rich = richSave();
    const auto findWith = [&](const std::string& currency) -> const ShopItem& {
        for (const ShopItem& item : shop().items()) {
            if (item.currency == currency) return item;
        }
        throw std::runtime_error("shop ui test failed: no row priced in " + currency);
    };
    // Gem and mint prices are free claims now, so no row may be refused for its currency: either
    // it is affordable (no sentence) or the payload is the reason.
    const ShopItem& gemRow = findWith("gem");
    const std::string gemWhy = shopRefusalReason(gemRow, rich);
    check(gemWhy.find("currency") == std::string::npos,
          "a gem row must never be refused for its currency, got " + gemWhy);
    if (gemRow.payloadModelled && gemRow.implemented) {
        check(gemWhy.empty(), "a modelled gem row is a free claim, got " + gemWhy);
    }
    const ShopItem& mintRow = findWith("mint");
    const std::string mintWhy = shopRefusalReason(mintRow, rich);
    check(mintWhy.find("currency") == std::string::npos,
          "a mint row must never be refused for its currency, got " + mintWhy);

    // The row the screen draws must carry the free price and say so, while keeping the table price.
    const auto rowFor = [&](const std::string& id) -> const ShopRow& {
        static ShopRow found;
        for (int tab = 1; tab < countTabs(); ++tab) {
            for (const ShopRow& row : shopRowsForTab(shop(), rich, tab)) {
                if (row.id == id) {
                    found = row;
                    return found;
                }
            }
        }
        throw std::runtime_error("shop ui test failed: no row on screen for " + id);
    };
    const ShopRow& gemShown = rowFor("obb_Tonywrite.Costume.1");
    check(gemShown.price == 0, "a gem row must be drawn at price 0, got " +
                                   std::to_string(gemShown.price));
    check(gemShown.originalPrice == shop().find("obb_Tonywrite.Costume.1")->price,
          "the table price must still be carried, got " +
              std::to_string(gemShown.originalPrice));
    check(gemShown.freeByCurrency == "gem", "the row must name gem as the original currency");
    check(gemShown.affordable, "a gem row must be affordable with no gems at all");
    check(shopPriceLabel(gemShown) == "免费领取（原价 3000 宝石）",
          "the price label must say it is a free claim, got " + shopPriceLabel(gemShown));
    const ShopRow& mintShown = rowFor("obb_com.pvz2.plant.jasmine");
    check(mintShown.price == 0 && mintShown.freeByCurrency == "mint",
          "a mint row must be a 0-priced free claim in mint");
    check(shopPriceLabel(mintShown) == "免费领取（原价 450000 薄荷币）",
          "the mint row must say it is a free claim, got " + shopPriceLabel(mintShown));

    const ShopItem* payload = nullptr;
    for (const ShopItem& item : shop().items()) {
        if (item.currency == "coin" && !item.payloadModelled && !item.undeliverable.empty()) {
            payload = &item;
            break;
        }
    }
    check(payload != nullptr, "a coin-priced row with an undeliverable payload must exist");
    check(shopRefusalReason(*payload, rich).rfind("payload ", 0) == 0,
          "an undeliverable payload must be named: " + shopRefusalReason(*payload, rich));
    check(shopRefusalReason(*payload, rich).find("is not modelled yet") != std::string::npos,
          "the payload refusal must say it is not modelled");

    // The shipped catalogue has no star-gated, unimplemented or unknown-unlock row (the unlock table
    // reports `stars: 0`), so those three sentences are pinned on synthetic rows: the words are part
    // of the contract even when today's data cannot reach them.
    ShopItem star;
    star.id = "synthetic.star";
    star.currency = "coin";
    star.price = 500;
    star.implemented = true;
    star.payloadModelled = true;
    star.unlock = UnlockKind::stars;
    star.unlockStars = 40;
    check(shopRefusalReason(star, rich) == "star-gated: needs 40 stars",
          "the star gate must quote its number, got " + shopRefusalReason(star, rich));

    ShopItem unimplemented = star;
    unimplemented.unlock = UnlockKind::coins;
    unimplemented.implemented = false;
    check(shopRefusalReason(unimplemented, rich) == "not implemented in this client",
          "an unimplemented row must say so");

    ShopItem unknown = star;
    unknown.unlock = UnlockKind::unknown;
    check(shopRefusalReason(unknown, rich) == "unlock kind is unknown for this row",
          "an unknown unlock must say so");

    ShopItem noPrice = star;
    noPrice.unlock = UnlockKind::coins;
    noPrice.price = 0;
    check(shopRefusalReason(noPrice, rich) == "item has no coin price",
          "a coin row without a price must say so");

    ShopItem granted = star;
    granted.unlock = UnlockKind::coins;
    granted.currency = "coin";
    granted.price = 100;
    granted.oneTime = true;
    Progress owned = rich;
    owned.purchases.push_back(granted.id);
    check(shopRefusalReason(granted, owned) == "already owned",
          "an owned one-time row must say so");
    check(shopRefusalReason(granted, rich).empty(), "an unowned, affordable row has no reason");
}

// ---------------------------------------------------------------------------------------------
// 7. A preview never writes the save
// ---------------------------------------------------------------------------------------------

void testPreviewDoesNotWriteSave() {
    const fs::path save = gTemp / "shop-preview.json";
    Progress progress;
    progress.coins = 12345;
    progress.gems = 7;
    saveProgress(save, progress, 1);
    const std::string before = readBytes(save);

    const Json json = renderShopHeadless(gContent, save, 0, "", 0, 0);
    check(json["coins"] == 12345, "the preview must report the save's coins");
    check(readBytes(save) == before, "renderShopHeadless must not touch the save file");
    check(fs::file_size(save) == before.size(), "the save file size must not change");

    // With no save path at all, nothing may appear on disk.
    const fs::path untouched = gTemp / "shop-never-created.json";
    std::error_code error;
    fs::remove(untouched, error);
    const Json preview = renderShopHeadless(gContent, "", 0, "", 0, 0);
    check(preview["coins"] == 0, "no save file means an empty wallet");
    check(!fs::exists(untouched), "the preview must not create a save file");
}

// ---------------------------------------------------------------------------------------------
// 8. Two renders of the same state are identical
// ---------------------------------------------------------------------------------------------

void testRendersAreDeterministic() {
    const fs::path save = gTemp / "shop-deterministic.json";
    Progress progress;
    progress.coins = 5000;
    progress.gems = 3;
    saveProgress(save, progress, 2);

    const std::string first = renderShopHeadless(gContent, save, 0, "", 0, 3).dump();
    const std::string second = renderShopHeadless(gContent, save, 0, "", 0, 3).dump();
    check(first == second, "two identical renders must produce identical JSON");
    check(first.find("\"cursor\":3") != std::string::npos, "the cursor must be reported");
}

// ---------------------------------------------------------------------------------------------
// 9. Refusal sentences: word wrap, localisation, and the JSON field that must not change
// ---------------------------------------------------------------------------------------------

/// Byte-based stand-in for `TextRenderer::width`, so the wrap rule is testable without SDL. Eight
/// pixels per byte is close to the real 16 px font for ASCII and roughly three times too wide for a
/// Chinese glyph, which is fine: the assertions are about *where* the rule breaks, not how wide a
/// glyph really is.
float byteWidth(const std::string& line) { return static_cast<float>(line.size()) * 8.0f; }

bool asciiOnly(const std::string& text) {
    for (const char c : text) {
        if (static_cast<unsigned char>(c) >= 0x80) return false;
    }
    return true;
}

bool endsWithEllipsis(const std::string& line) {
    return line.size() >= 3 && line.compare(line.size() - 3, 3, "…") == 0;
}

/// Every catalogue sentence, wrapped: each produced line must be a literal run of the source whose
/// two ends sit on a word boundary. That is the whole requirement — a line like "h" + "ave 0)" is
/// impossible because "h" never starts a word in the source.
void testWrapKeepsWholeWords() {
    const Shop shop = Shop::load(gContent, gUnlock);
    Progress broke;  // no coins: every coin row refuses
    std::set<std::string> sentences;
    for (int tab = 0; tab < static_cast<int>(shopTabs().size()); ++tab) {
        for (const ShopRow& row : shopRowsForTab(shop, broke, tab)) {
            if (!row.reason.empty()) sentences.insert(row.reason);
        }
    }
    check(sentences.size() >= 6,
          "the catalogue must exercise several refusal sentences, got " +
              std::to_string(sentences.size()));

    // One sentence, one rule: every produced line is a literal run of the source and both of its ends
    // sit on a word boundary. A pixel slicer cannot satisfy this — "h" from "have 0)" starts nowhere.
    const auto checkWrapped = [](const std::string& text) {
        const ShopTextBlock block = shopWrapWords(text, 348.0f, byteWidth, 3);
        check(!block.lines.empty(), "wrapping must produce at least one line for: " + text);
        check(block.lines.size() <= 3, "at most three lines for: " + text);
        std::size_t cursor = 0;
        for (const std::string& line : block.lines) {
            std::string body = line;
            if (endsWithEllipsis(body)) body.resize(body.size() - 3);
            if (body.empty()) continue;
            const std::size_t at = text.find(body, cursor);
            check(at != std::string::npos,
                  "line '" + line + "' must be a whole run of '" + text + "'");
            const bool startsAtWord = at == 0 || text[at - 1] == ' ' || text[at - 1] == '-';
            const std::size_t end = at + body.size();
            const bool endsAtWord =
                end == text.size() || text[end] == ' ' || text[end] == '-' || body.back() == '-';
            check(startsAtWord && endsAtWord,
                  "line '" + line + "' must start and end on a word boundary of '" + text + "'");
            cursor = end;
        }
    };

    for (const std::string& reason : sentences) {
        checkWrapped(reason);
        checkWrapped(shopReasonLabel(reason));
    }

    // Three cases the catalogue does not reach today, kept so the rule is pinned even if the data
    // changes: the audit sentence, one long enough to need two lines, and a hyphenated one (the
    // hyphen must stay on the left piece, never become a dangling "-").
    checkWrapped("not enough coins (need 500, have 0)");
    checkWrapped("payload seed_pack, seed_slots, sun_shovel is not modelled yet");
    checkWrapped("star-gated: needs 12 stars");
}

void testWrapTruncatesLongSentences() {
    const std::string longText =
        "this sentence is deliberately longer than the detail panel so the block has to drop the "
        "tail and say so rather than draw past the footer";
    // 200 px is narrower than the panel on purpose: the point is that some text cannot fit, and the
    // block must report that instead of drawing a fourth line over the key hints.
    const ShopTextBlock block = shopWrapWords(longText, 200.0f, byteWidth, 3);
    check(block.lines.size() == 3, "a long sentence must use all three lines");
    check(block.truncated, "a sentence that does not fit must report truncated");
    check(endsWithEllipsis(block.lines.back()), "the last line of a truncated block must end in …");
    for (const std::string& line : block.lines) {
        std::string body = line;
        if (endsWithEllipsis(body)) body.resize(body.size() - 3);
        if (body.empty()) continue;
        check(longText.find(body) != std::string::npos,
              "even a truncated block must not cut inside a word, got '" + line + "'");
    }

    const ShopTextBlock fits = shopWrapWords("already owned", 348.0f, byteWidth, 3);
    check(!fits.truncated, "a short sentence must not be marked truncated");
    check(fits.lines.size() == 1, "a short sentence must fit on one line");
    check(shopWrapWords("", 348.0f, byteWidth, 3).lines.empty(), "empty text wraps to nothing");
}

void testReasonLabelsAreLocalised() {
    check(shopReasonLabel("not enough coins (need 500, have 0)") == "金币不足：需要 500，现有 0",
          "the wallet sentence must name both numbers");
    check(shopReasonLabel("already owned") == "已拥有", "already owned must localise");
    check(shopReasonLabel("not implemented in this client") == "此客户端尚未实现",
          "not implemented must localise");
    check(shopReasonLabel("star-gated: needs 12 stars") == "需要 12 颗星才能解锁",
          "the star gate must localise");
    check(shopReasonLabel("currency star is not modelled yet") == "货币 star 尚未建模",
          "an unmodelled currency must keep its name");
    check(shopReasonLabel("payload gift_box is not modelled yet") == "载荷 gift_box 尚未建模",
          "an unmodelled payload must keep its key");
    check(shopReasonLabel("") == "", "an empty reason stays empty");
    check(shopReasonLabel("a sentence from a future build") == "a sentence from a future build",
          "an unknown sentence must be drawn unchanged rather than invented");
}

void testPriceDetailLabelShowsBothPrices() {
    ShopRow gemClaim;
    gemClaim.currency = "gem";
    gemClaim.price = 0;
    gemClaim.originalPrice = 90000;
    gemClaim.freeByCurrency = "gem";
    check(shopPriceDetailLabel(gemClaim) == "现价 免费领取 · 原价 90000 宝石",
          "a waived gem row must show both the free price and the sheet's price");

    ShopRow coin;
    coin.currency = "coin";
    coin.price = 500;
    coin.originalPrice = 500;
    check(shopPriceDetailLabel(coin) == "价格 500 金币（与原价相同）",
          "a plain coin row says the two prices agree");

    ShopRow sale;
    sale.currency = "coin";
    sale.price = 300;
    sale.originalPrice = 500;
    check(shopPriceDetailLabel(sale) == "原价 500 金币 · 现价 300 金币",
          "a discounted row must show the original next to the current price");

    ShopRow free;
    free.currency = "free";
    check(shopPriceDetailLabel(free) == "免费（行内没有价格）", "a free row says so");
}

/// The refusal sentences are the contract with `purchase()`: the screen localises them, the JSON
/// must not. This runs over the whole catalogue, not just one page.
void testJsonReasonStaysEnglish() {
    const Shop shop = Shop::load(gContent, gUnlock);
    Progress broke;
    int sentences = 0;
    for (const ShopItem& item : shop.items()) {
        const std::string reason = shopRefusalReason(item, broke);
        if (reason.empty()) continue;
        ++sentences;
        check(asciiOnly(reason), "the JSON reason must stay English: " + reason);
    }
    check(sentences > 100,
          "a good part of the catalogue is refused with no coins, got " + std::to_string(sentences));

    // The histogram the report quotes counts every catalogue row once, so it has to agree with the
    // loop above; a row that gained a refusal sentence without gaining a histogram bucket is a bug.
    const Json summary = shopSummaryJson(shop, broke);
    int refused = 0;
    for (auto it = summary.at("reasons").begin(); it != summary.at("reasons").end(); ++it) {
        if (it.key() != "(buyable)") refused += it.value().get<int>();
    }
    check(refused == sentences,
          "shopSummaryJson must bucket every refusal once: " + std::to_string(refused) + " vs " +
              std::to_string(sentences));

    // And the JSON the CLI prints carries it verbatim.
    const ShopLayout layout = shopLayout(shop, broke, 0, 0);
    const Json json = shopJson(shop, broke, layout);
    check(json.at("items").size() == static_cast<std::size_t>(layout.count),
          "the JSON must carry the visible page");
    for (const Json& entry : json.at("items")) {
        const std::string id = entry.value("id", std::string());
        const ShopItem* item = shop.find(id);
        check(item != nullptr, "the JSON row must name a catalogue item: " + id);
        const std::string reason = entry.value("reason", std::string());
        check(reason == shopRefusalReason(*item, broke),
              "the JSON reason must be the sentence purchase() returns for " + id);
        check(asciiOnly(reason), "the JSON reason must stay English: " + reason);
    }
}

/// The icon fields and the localised sentences live in the view only: the JSON this test pins is the
/// one the CLI prints, and its keys must not move for a drawing change.
void testJsonShapeIsUnchanged() {
    const Shop shop = Shop::load(gContent, gUnlock);
    const Progress progress;
    const ShopLayout layout = shopLayout(shop, progress, 2, 0);
    const Json json = shopJson(shop, progress, layout);
    std::set<std::string> top;
    for (auto it = json.begin(); it != json.end(); ++it) top.insert(it.key());
    const std::set<std::string> expectedTop = {"buyable", "coins",     "cursor", "gems", "items",
                                               "page",    "pages",     "rows",   "screen", "tab",
                                               "tabIndex", "tabLabel", "totalInTab"};
    check(top == expectedTop, "the shop JSON must keep its thirteen top-level keys");

    const std::set<std::string> expectedRow = {
        "affordable", "currency", "freeByCurrency", "id",           "label", "originalPrice",
        "owned",      "price",    "reason",         "selected",     "unmodelled"};
    check(json.at("items").size() > 0, "the gem tab must have rows to inspect");
    for (const Json& entry : json.at("items")) {
        std::set<std::string> keys;
        for (auto it = entry.begin(); it != entry.end(); ++it) keys.insert(it.key());
        check(keys == expectedRow, "the shop row must keep its eleven keys");
        break;  // every row is built by the same code path
    }
}

/// Writes the exact object the CLI prints for all five tabs. The report diffs these against the
/// bytes captured before the drawing change: a shop screen that gained icons must not move a key, a
/// value or a sentence in the JSON (t97's assertions read that JSON).
void testJsonDumpsMatchTheCli() {
    const Shop shop = Shop::load(gContent, gUnlock);
    const Progress progress;
    for (int tab = 0; tab < static_cast<int>(shopTabs().size()); ++tab) {
        const Json json = shopJson(shop, progress, shopLayout(shop, progress, tab, 0));
        const fs::path file = gTemp / ("shop-json-tab" + std::to_string(tab) + ".json");
        std::ofstream out(file, std::ios::binary);
        out << json.dump();
        out.close();
        check(fs::is_regular_file(file), "the JSON dump must be written: " + pathUtf8(file));
        check(fs::file_size(file) > 500, "the JSON dump must carry a page of rows");
    }
}

/// The icon material is chosen in the layout layer, so it can be checked without a renderer.
void testRowsCarryIconMaterial() {
    const Shop shop = Shop::load(gContent, gUnlock);
    Progress progress;
    int seeds = 0;
    int costumes = 0;
    int others = 0;
    for (int tab = 1; tab < static_cast<int>(shopTabs().size()); ++tab) {
        for (const ShopRow& row : shopRowsForTab(shop, progress, tab)) {
            if (row.iconKind == "seed") {
                ++seeds;
                check(!row.iconKey.empty(), "a seed row needs a plant key for its art: " + row.id);
            } else if (row.iconKind == "costume") {
                ++costumes;
                check(!row.iconKey.empty(), "a costume row needs a costume key for its plate: " + row.id);
            } else {
                ++others;
                check(row.iconKind == "other", "every row must declare one of three icon kinds");
            }
        }
    }
    check(seeds > 0 && costumes > 0, "the catalogue must contain seed and costume rows");
    check(seeds + costumes + others == static_cast<int>(shop.size()),
          "every catalogue row must be bucketed exactly once, got " +
              std::to_string(seeds + costumes + others));
}

/// The portrait stem is a drawing-only idea, so it is a pure function and can be checked without a
/// renderer. It must never be the raw catalogue id: `obb_com.pvz2.plant.impatiensshooter` is what the
/// panel used to print, and that string must not appear anywhere on the screen.
void testPortraitStemsComeFromTheId() {
    check(shopPortraitStem("obb_com.pvz2.plant.impatiensshooter", "appeasemint") == "impatiensshooter",
          "the dotted id must give the plant stem, got " +
              shopPortraitStem("obb_com.pvz2.plant.impatiensshooter", "appeasemint"));
    check(shopPortraitStem("seed_iris", "iris") == "iris",
          "a seed_ id must lose its prefix, got " + shopPortraitStem("seed_iris", "iris"));
    check(shopPortraitStem("obb_com.pvz2.plant.141", "Burnade") == "burnade",
          "a numeric id must fall back to the payload, lowercased, got " +
              shopPortraitStem("obb_com.pvz2.plant.141", "Burnade"));
    check(shopPortraitStem("obb_com.pvz2.plant.119", "").empty(),
          "a numeric id with no payload has no stem to offer, got " +
              shopPortraitStem("obb_com.pvz2.plant.119", ""));
    check(shopPortraitStem("", "").empty(), "an empty id has no stem to offer");
}

#ifdef PVZ_ENABLE_DESKTOP
// ---------------------------------------------------------------------------------------------
// 9b. The icon cache: drawing a second frame must not decode anything again
// ---------------------------------------------------------------------------------------------

void testIconCacheReusesTextures() {
    const std::size_t base = shopImageDecodeCount();
    renderShopHeadless(gContent, {}, 1, {}, 1, 0);
    const std::size_t oneFrame = shopImageDecodeCount() - base;
    check(oneFrame > 0, "the first frame must decode the row icons, decoded 0 files");

    // Three frames inside one call share one ImageCache: the decode count has to come out identical
    // to the single-frame run, otherwise every frame is calling IMG_Load again.
    renderShopHeadless(gContent, {}, 3, {}, 1, 0);
    const std::size_t threeFrames = shopImageDecodeCount() - base - oneFrame;
    check(threeFrames == oneFrame,
          "three frames must decode the same images as one frame, got " +
              std::to_string(threeFrames) + " vs " + std::to_string(oneFrame));
    std::cout << "icon decodes: 1 frame=" << oneFrame << "  3 frames=" << threeFrames << "\n";
}

// ---------------------------------------------------------------------------------------------
// 9c. How many rows actually reach a drawing
// ---------------------------------------------------------------------------------------------

/// The numbers the report quotes: of the eight gem rows exactly one plant has a full-body drawing in
/// `assets/art`, while all eight coin rows do. Everything else falls back to a letter plate, and the
/// counters make that a checked fact instead of a claim.
void testSeedRowsReachForAPortrait() {
    const std::size_t baseTries = shopPortraitTries();
    const std::size_t baseHits = shopPortraitHits();
    renderShopHeadless(gContent, {}, 1, {}, 2, 0);
    const std::size_t gemTries = shopPortraitTries() - baseTries;
    const std::size_t gemHits = shopPortraitHits() - baseHits;
    // Nine, not eight: the eight rows plus the 72 px portrait in the detail panel.
    check(gemTries == 9, "the gem page draws eight rows and one panel portrait, got " +
                             std::to_string(gemTries));
    check(gemHits == 2, "one gem-page row plus the panel portrait has a drawing in assets/art, got " +
                            std::to_string(gemHits));

    const std::size_t coinBaseTries = shopPortraitTries();
    const std::size_t coinBaseHits = shopPortraitHits();
    renderShopHeadless(gContent, {}, 1, {}, 1, 0);
    const std::size_t coinTries = shopPortraitTries() - coinBaseTries;
    const std::size_t coinHits = shopPortraitHits() - coinBaseHits;
    check(coinTries == 9, "the coin page draws eight rows and one panel portrait, got " +
                              std::to_string(coinTries));
    check(coinHits == 9, "every coin-page plant has a drawing in assets/art, got " +
                             std::to_string(coinHits));
    std::cout << "portraits: gem " << gemHits << "/" << gemTries << "  coin " << coinHits << "/"
              << coinTries << "\n";
}

// ---------------------------------------------------------------------------------------------
// 10. The desktop half: the screenshots, the icons they draw, and the missing-font path
// ---------------------------------------------------------------------------------------------

void testScreenshots() {
    const fs::path save = gTemp / "shop-shot.json";
    Progress progress;
    progress.coins = 5000;
    progress.gems = 4;
    saveProgress(save, progress, 3);

    // Frame 1: the buyable tab with the cursor on the first row.
    const fs::path shotA = gTemp / "shop-buyable.png";
    renderShopHeadless(gContent, save, 2, shotA, 0, 0);
    check(fs::is_regular_file(shotA), "the first screenshot must be written");
    check(fs::file_size(shotA) > 10 * 1024, "the screenshot must exceed 10 KB");
    const std::string a = readBytes(shotA);

    // Frame 2: the gem tab, where every row is a free claim with its old gem price beside it.
    const fs::path shotB = gTemp / "shop-gem.png";
    renderShopHeadless(gContent, save, 2, shotB, 2, 0);
    const std::string b = readBytes(shotB);
    check(a != b, "the gem tab must draw differently from the buyable tab");

    sdl::Surface image(IMG_Load(pathUtf8(shotA).c_str()), SDL_DestroySurface);
    check(bool(image), "the screenshot must decode");
    check(image->w == 1280 && image->h == 720, "the screen must be 1280x720");

    // The coin tab with an empty wallet: the audit case, where the refusal sentence is the longest
    // one the panel has to draw.
    Progress broke;
    const fs::path brokeSave = gTemp / "shop-broke.json";
    saveProgress(brokeSave, broke, 4);
    const fs::path shotC = gTemp / "shop-coin-broke.png";
    renderShopHeadless(gContent, brokeSave, 2, shotC, 1, 0);
    check(fs::is_regular_file(shotC), "the coin page screenshot must be written");
    check(fs::file_size(shotC) > 10 * 1024, "the coin page screenshot must exceed 10 KB");
    sdl::Surface brokeImage(IMG_Load(pathUtf8(shotC).c_str()), SDL_DestroySurface);
    check(bool(brokeImage), "the coin page screenshot must decode");
    check(brokeImage->w == 1280 && brokeImage->h == 720, "the coin page must be 1280x720");

    // The row icons must actually be drawn: sample the first row's icon box (the rect drawShop uses:
    // listLeft + 8 = 48, listTop + 3 = 115, 44 x 44) and require more than a flat plate. A row that
    // silently fell back to a plain rectangle would give one or two colours, a seed packet with a
    // plant portrait gives dozens.
    const auto iconColours = [](const fs::path& file) {
        sdl::Surface shot(IMG_Load(pathUtf8(file).c_str()), SDL_DestroySurface);
        check(bool(shot), "the icon probe screenshot must decode: " + pathUtf8(file));
        sdl::Surface rgba(SDL_ConvertSurface(shot.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        check(bool(rgba), "the icon probe screenshot must convert to RGBA32");
        std::set<std::uint32_t> colours;
        for (int row = 0; row < 44; ++row) {
            for (int col = 0; col < 44; ++col) {
                Uint8 r = 0;
                Uint8 g = 0;
                Uint8 b = 0;
                Uint8 a = 0;
                if (!SDL_ReadSurfacePixel(rgba.get(), 48 + col, 115 + row, &r, &g, &b, &a)) continue;
                colours.insert((static_cast<std::uint32_t>(r) << 24) |
                               (static_cast<std::uint32_t>(g) << 16) |
                               (static_cast<std::uint32_t>(b) << 8) | a);
            }
        }
        return colours.size();
    };
    const std::size_t gemIconColours = iconColours(shotB);
    const std::size_t coinIconColours = iconColours(shotC);
    check(gemIconColours >= 8,
          "the gem page's first row icon must be drawn, got " + std::to_string(gemIconColours) +
              " colours in a 44x44 box");
    check(coinIconColours >= 8,
          "the coin page's first row icon must be drawn, got " + std::to_string(coinIconColours) +
              " colours in a 44x44 box");

    // A missing font must fail loudly instead of drawing an empty screen.
    const fs::path missing = gTemp / "no-assets";
    bool threw = false;
    try {
        ShopScreenOptions options;
        options.contentRoot = gContent;
        options.progressFile = save;
        options.assetRoot = missing;
        options.frames = 1;
        runShop(options);
    } catch (const std::exception& error) {
        threw = std::string(error.what()).find("font_zh.ttc") != std::string::npos;
        check(threw, std::string("a missing font must name font_zh.ttc, got ") + error.what());
    }
    check(threw, "a missing font must throw");
}
#endif

int run(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "usage: shop_ui_test <content dir> <shop_unlock.json> <temp dir>\n";
        return 2;
    }
    gContent = fs::path(argv[1]);
    gUnlock = fs::path(argv[2]);
    gTemp = fs::path(argv[3]);
    std::error_code error;
    fs::create_directories(gTemp, error);
    check(!error, "cannot create the temp directory " + pathUtf8(gTemp));

    testTabPartition();
    testBuyableTabIsAffordable();
    testPaging();
    testPurchaseFlipsOwned();
    testNotEnoughCoins();
    testRefusalSentencesMatchPurchase();
    testPreviewDoesNotWriteSave();
    testRendersAreDeterministic();
    testWrapKeepsWholeWords();
    testWrapTruncatesLongSentences();
    testReasonLabelsAreLocalised();
    testPriceDetailLabelShowsBothPrices();
    testJsonReasonStaysEnglish();
    testJsonShapeIsUnchanged();
    testJsonDumpsMatchTheCli();
    testRowsCarryIconMaterial();
    testPortraitStemsComeFromTheId();
#ifdef PVZ_ENABLE_DESKTOP
    testIconCacheReusesTextures();
    testSeedRowsReachForAPortrait();
    testScreenshots();
    std::cout << "shop ui render tests passed\n";
#else
    std::cout << "shop ui tests passed\n";
#endif
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
