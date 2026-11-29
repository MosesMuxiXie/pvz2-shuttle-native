#include "shop_view.hpp"
#include "env_path.hpp"

#include "engine/plantfood.hpp"  // generatedDir(): where shop_unlock.json lives

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <stdexcept>

#ifdef PVZ_ENABLE_DESKTOP
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "sdl_support.hpp"
#include "text.hpp"
#endif

namespace pvz {
namespace {

/// Counts how many files the shop has actually decoded. The cache keeps a texture (or a nullptr
/// for a missing one) per relative path, so this number must not move between frames — the test
/// renders twice and compares it.
std::size_t gImageDecodes = 0;
/// Seed rows drawn and portraits resolved, so the test can report "N of 8 rows carry real art"
/// instead of trusting the eye. Both counters live outside the desktop guard: the accessors are
/// part of the library surface and a build without the renderer still has to link them.
std::size_t gPortraitTries = 0;
std::size_t gPortraitHits = 0;

#ifdef PVZ_ENABLE_DESKTOP
struct Palette {
    SDL_Color page{24, 26, 32, 255};
    SDL_Color panel{34, 37, 45, 255};
    SDL_Color row{41, 45, 55, 255};
    SDL_Color rowSelected{58, 74, 96, 255};
    SDL_Color ink{236, 238, 242, 255};
    SDL_Color muted{150, 156, 168, 255};
    SDL_Color good{130, 214, 140, 255};
    SDL_Color warn{236, 190, 100, 255};
    SDL_Color bad{230, 120, 120, 255};
    SDL_Color accent{120, 190, 235, 255};
};

const Palette& palette() {
    static const Palette p;
    return p;
}

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a),
                 "set draw colour");
    sdl::require(SDL_RenderFillRect(renderer, &rect), "fill rectangle");
}

void border(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    sdl::require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a),
                 "set draw colour");
    sdl::require(SDL_RenderRect(renderer, &rect), "draw rectangle");
}

/// PNG when the name says so, the SDL BMP fallback otherwise. Local copy so this screen does not
/// have to link `menu_view.cpp` just to save a picture.
void saveSnapshot(SDL_Renderer* renderer, const std::filesystem::path& path) {
    if (path.extension() == ".png" || path.extension() == ".PNG") {
        sdl::Surface pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
        sdl::require(bool(pixels), "read frame");
        sdl::require(IMG_SavePNG(pixels.get(), pathUtf8(path).c_str()),
                     pathUtf8(path) + ": save snapshot");
        return;
    }
    sdl::snapshot(renderer, path);
}

/// Truncates at a whole code point: cutting by byte left half a Chinese glyph behind, which the
/// font draws as a box. The ellipsis is counted in the width, so the result always fits.
std::string clipped(TextRenderer& text, const std::string& value, float size, float maxWidth) {
    if (text.width(value, size) <= maxWidth) return value;
    std::string out;
    for (std::size_t at = 0; at < value.size();) {
        const unsigned char lead = static_cast<unsigned char>(value[at]);
        std::size_t length = 1;
        if ((lead & 0xE0) == 0xC0) {
            length = 2;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
        }
        length = std::min(length, value.size() - at);
        std::string candidate = out + value.substr(at, length) + "…";
        if (text.width(candidate, size) > maxWidth) break;
        out += value.substr(at, length);
        at += length;
    }
    return out + "…";
}

std::string lowered(std::string value) {
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

/// The first UTF-8 code point of `label`, whole: a byte-wise `label.substr(0, 1)` would draw half a
/// Chinese glyph on the fallback plate.
std::string firstGlyph(const std::string& label) {
    std::size_t start = 0;
    while (start < label.size() && (static_cast<unsigned char>(label[start]) & 0xC0) == 0x80) ++start;
    if (start >= label.size()) return "?";
    const unsigned char lead = static_cast<unsigned char>(label[start]);
    std::size_t length = 1;
    if ((lead & 0xE0) == 0xC0) {
        length = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        length = 3;
    } else if ((lead & 0xF8) == 0xF0) {
        length = 4;
    }
    return label.substr(start, std::min(length, label.size() - start));
}

/// The part after the middle dot of a shop label ("种子包·鸢尾花" -> "鸢尾花"). Without this the
/// fallback plate of every seed row would show the same "种", because every label starts with 种子包.
std::string afterMiddleDot(const std::string& label) {
    const std::size_t dot = label.find("\xC2\xB7");
    if (dot == std::string::npos || dot + 2 >= label.size()) return label;
    return label.substr(dot + 2);
}

/// A portrait is either a whole PNG (`art/<world>/<stem>.png`) or one frame cut out of a DragonBones
/// atlas (`db/plants/<Name>PLANT`, `db/shuttle/shuttle_PLANT<Stem>`). Both end up as one texture plus
/// the sub-rectangle to sample, so the drawing code does not care which of the two it got.
struct PortraitRef {
    SDL_Texture* texture = nullptr;
    SDL_FRect src{0.0f, 0.0f, 0.0f, 0.0f};

    bool ok() const { return texture != nullptr && src.w > 0.0f && src.h > 0.0f; }
};

std::string upperOf(const std::string& value) {
    std::string out = value;
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}


/// Every texture this screen draws, loaded once per path. Eight rows plus a tab strip are on screen
/// every frame, and `IMG_Load` decodes a PNG from scratch: caching is what keeps the screen at frame
/// rate instead of re-decoding forty-four pixels of art sixty times a second.
class ImageCache {
public:
    ImageCache(SDL_Renderer* renderer, std::filesystem::path assets)
        : renderer_(renderer), assets_(std::move(assets)) {}

    ~ImageCache() {
        for (auto& entry : textures_) SDL_DestroyTexture(entry.second);
    }

    ImageCache(const ImageCache&) = delete;
    ImageCache& operator=(const ImageCache&) = delete;

    /// Texture for `relative` below the asset root, or nullptr when the file is not there. Failures
    /// are cached as nullptr on purpose: a build without art must not stat and decode every frame.
    SDL_Texture* texture(const std::string& relative) {
        const auto found = textures_.find(relative);
        if (found != textures_.end()) return found->second;
        SDL_Texture* texture = nullptr;
        std::error_code error;
        const std::filesystem::path file = assets_ / relative;
        if (std::filesystem::is_regular_file(file, error)) {
            ++gImageDecodes;
            sdl::Surface surface(IMG_Load(pathUtf8(file).c_str()), SDL_DestroySurface);
            if (surface) {
                texture = SDL_CreateTextureFromSurface(renderer_, surface.get());
                if (texture != nullptr) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
            }
        }
        textures_.emplace(relative, texture);
        return texture;
    }

    /// Relative path of a plant's portrait under `art/`, or "" when the sheet has no art for that
    /// stem. The art tree is walked once, on the first seed row; later lookups are map hits.
    std::string portrait(const std::string& stem) {
        if (!scanned_) scanArt();
        for (const std::string& candidate : portraitCandidates(stem)) {
            const auto found = art_.find(candidate);
            if (found != art_.end()) return found->second;
        }
        return {};
    }

    /// How many portraits were found and how many textures are live: the test uses this to prove the
    /// cache is not reloading (`loads` stays put across frames).
    std::size_t portraits() const { return art_.size(); }
    std::size_t loads() const { return textures_.size(); }

    /// Portrait for a seed row, resolved once per stem from `art/**` — the only tree that carries a
    /// finished drawing of a plant. The DragonBones rigs under `db/plants` and `db/shuttle` were the
    /// obvious second source and are not usable as portraits: their atlases are parts atlases (a
    /// petal, a glow ring, a muzzle flash), so the largest frame of `shuttle_PLANTIMPATIENSSHOOTER`
    /// is a white flash and the largest of `shuttle_PLANTSTREETLAMP` is a light ring. A miss is
    /// cached too: 81 seed rows must not rescan `art/` on every frame.
    PortraitRef portraitOf(const std::string& stem) {
        const std::string key = lowered(stem);
        if (key.empty()) return {};
        const auto found = portraits_.find(key);
        if (found != portraits_.end()) return found->second;
        const PortraitRef ref = artPortrait(key);
        portraits_.emplace(key, ref);
        return ref;
    }

private:
    /// The plant id reaches us in whatever shape shop.json wrote it ("iris", "plant_iris",
    /// "obb_com.pvz2.plant.119"), so try the obvious spellings instead of guessing one.
    static std::vector<std::string> portraitCandidates(const std::string& stem) {
        std::vector<std::string> out;
        const std::string key = lowered(stem);
        if (!key.empty()) out.push_back(key);
        const std::size_t dot = key.find_last_of('.');
        if (dot != std::string::npos && dot + 1 < key.size()) out.push_back(key.substr(dot + 1));
        const std::size_t underscore = key.find_last_of('_');
        if (underscore != std::string::npos && underscore + 1 < key.size()) {
            out.push_back(key.substr(underscore + 1));
        }
        if (key.rfind("plant_", 0) == 0) out.push_back(key.substr(6));
        return out;
    }

    PortraitRef artPortrait(const std::string& stem) {
        if (!scanned_) scanArt();
        for (const std::string& candidate : portraitCandidates(stem)) {
            const auto found = art_.find(candidate);
            if (found == art_.end()) continue;
            SDL_Texture* sheet = texture(found->second);
            if (sheet == nullptr) continue;
            float width = 0.0f;
            float height = 0.0f;
            if (!SDL_GetTextureSize(sheet, &width, &height)) continue;
            if (width <= 0.0f || height <= 0.0f) continue;
            return PortraitRef{sheet, SDL_FRect{0.0f, 0.0f, width, height}};
        }
        return {};
    }

    void scanArt() {
        scanned_ = true;
        std::error_code error;
        const std::filesystem::path root = assets_ / "art";
        if (!std::filesystem::is_directory(root, error)) return;
        std::filesystem::recursive_directory_iterator it(root, error);
        const std::filesystem::recursive_directory_iterator end;
        while (!error && it != end) {
            if (it->is_regular_file(error) && it->path().extension() == ".png") {
                art_.emplace(lowered(it->path().stem().string()),
                             pathUtf8(std::filesystem::relative(it->path(), assets_, error)));
            }
            it.increment(error);
        }
    }

    SDL_Renderer* renderer_ = nullptr;
    std::filesystem::path assets_;
    std::map<std::string, SDL_Texture*> textures_;
    std::map<std::string, std::string> art_;
    std::map<std::string, PortraitRef> portraits_;
    bool scanned_ = false;
};

/// One row icon, drawn inside `box`: a seed packet with the plant's portrait on it for seed rows, a
/// tinted plate for costumes, and the label's first glyph whenever the art is not there. The screen
/// never draws an empty square: a row with no art still has to be recognisable.
void drawRowIcon(SDL_Renderer* renderer, TextRenderer& text, ImageCache& images, const ShopRow& row,
                 const SDL_FRect& box) {
    const Palette& p = palette();
    const bool seed = row.iconKind == "seed";
    SDL_Texture* plate = images.texture(seed ? "ui/seedpacket.png" : "ui/panel.png");
    if (plate != nullptr) {
        SDL_RenderTexture(renderer, plate, nullptr, &box);
        if (!seed) {
            // Costumes share the panel plate; tint it so two costume rows never look identical.
            fill(renderer, SDL_FRect{box.x + 3.0f, box.y + 3.0f, box.w - 6.0f, box.h - 6.0f},
                 SDL_Color{static_cast<Uint8>(60 + (row.id.size() * 37) % 90),
                           static_cast<Uint8>(70 + (row.id.size() * 53) % 90),
                           static_cast<Uint8>(90 + (row.id.size() * 29) % 90), 210});
        }
    } else {
        fill(renderer, box, seed ? p.rowSelected : p.panel);
        border(renderer, box, p.muted);
    }
    if (seed) {
        const std::string& stem = row.portraitStem.empty() ? row.iconKey : row.portraitStem;
        const PortraitRef portrait = images.portraitOf(stem);
        ++gPortraitTries;
        if (portrait.ok()) {
            ++gPortraitHits;
            // Fit the source frame inside the packet instead of stretching it: a 353x353 street lamp
            // and a 56x96 narcissus both have to stay recognisable at 44 px.
            const float side = std::min(box.w, box.h);
            const SDL_FRect inner{box.x + side * 0.10f, box.y + side * 0.10f, side * 0.80f,
                                  side * 0.80f};
            const float scale = std::min(inner.w / portrait.src.w, inner.h / portrait.src.h);
            const float width = portrait.src.w * scale;
            const float height = portrait.src.h * scale;
            const SDL_FRect dst{inner.x + (inner.w - width) * 0.5f,
                                inner.y + (inner.h - height) * 0.5f, width, height};
            SDL_RenderTexture(renderer, portrait.texture, &portrait.src, &dst);
            return;
        }
    }
    // No portrait: a tinted plate plus the product's own glyph. The tint comes from the row key so
    // two art-less rows never look like the same item, and the glyph skips the shared "种子包·"
    // prefix that would otherwise print "种" on all 81 seed rows.
    std::uint32_t hash = 2166136261u;
    for (const char c : (row.iconKey.empty() ? row.id : row.iconKey)) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    fill(renderer,
         SDL_FRect{box.x + 5.0f, box.y + 5.0f, box.w - 10.0f, box.h - 10.0f},
         SDL_Color{static_cast<Uint8>(52 + (hash >> 3) % 120),
                   static_cast<Uint8>(62 + (hash >> 11) % 120),
                   static_cast<Uint8>(78 + (hash >> 19) % 120), 225});
    const std::string glyph = firstGlyph(afterMiddleDot(row.label));
    const float glyphWidth = text.width(glyph, 20);
    text.draw(box.x + (box.w - glyphWidth) * 0.5f, box.y + box.h * 0.5f - 12.0f, 20, p.ink,
              glyph);
}

/// `PVZ_ASSET_ROOT` wins; otherwise walk up to three directories looking for the two layouts this
/// project's machines use: `<dir>/assets/ui/font_zh.ttc` (a content tree that carries its art) and
/// `<dir>/PvZ2SHUTTLE/assets/ui/font_zh.ttc` (the launcher checkout next to the repo).
std::filesystem::path defaultAssetRoot(const std::filesystem::path& contentRoot) {
    if (const std::filesystem::path configured = pvz::envPath("PVZ_ASSET_ROOT");
        !configured.empty()) {
        return configured;
    }
    // Canonicalise first: a relative `content` has no parent, and `""/assets` would silently miss
    // the art even though the caller is standing in the repository root.
    std::error_code error;
    const std::filesystem::path absolute = std::filesystem::weakly_canonical(contentRoot, error);
    std::filesystem::path root = (error ? contentRoot : absolute).parent_path();
    for (int level = 0; level < 3 && !root.empty(); ++level) {
        if (std::filesystem::is_regular_file(root / "assets" / "ui" / "font_zh.ttc", error)) {
            return root / "assets";
        }
        if (std::filesystem::is_regular_file(root / "PvZ2SHUTTLE" / "assets" / "ui" / "font_zh.ttc",
                                             error)) {
            return root / "PvZ2SHUTTLE" / "assets";
        }
        root = root.parent_path();
    }
    return contentRoot.parent_path() / "assets";
}
#endif  // PVZ_ENABLE_DESKTOP

std::filesystem::path unlockFile() {
    const std::filesystem::path generated = engine::generatedDir();
    if (generated.empty()) {
        throw std::runtime_error(
            "shop screen: shop_unlock.json was not found; set PVZ_GENERATED_DIR or run from the "
            "repository root");
    }
    return generated / "shop_unlock.json";
}

Shop loadShop(const std::filesystem::path& contentRoot) {
    return Shop::load(contentRoot, unlockFile());
}

Progress loadOrEmpty(const std::filesystem::path& progressFile) {
    if (progressFile.empty()) return Progress{};
    return loadProgress(progressFile);
}

std::int64_t nowSeconds() {
    return static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());
}

Json buyResultJson(const BuyResult& result) {
    Json granted = Json::array();
    for (const Grant& grant : result.granted) {
        Json entry{{"kind", grantKindName(grant.kind)}};
        if (!grant.text.empty()) entry["id"] = grant.text;
        if (grant.value.is_number()) entry["value"] = grant.value;
        granted.push_back(std::move(entry));
    }
    return Json{{"ok", result.ok},
                {"itemId", result.itemId},
                {"reason", result.reason},
                {"coinsSpent", result.coinsSpent},
                {"freeByCurrency", result.freeByCurrency},
                {"granted", std::move(granted)}};
}

#ifdef PVZ_ENABLE_DESKTOP
/// Draws one frame of the shop. Split out so the loop below reads as keys-then-draw.
void drawShop(SDL_Renderer* renderer, TextRenderer& text, ImageCache& images, const Shop& shop,
              const Progress& progress, const ShopLayout& layout, const Json* lastResult) {
    const Palette& p = palette();
    sdl::require(SDL_SetRenderDrawColor(renderer, p.page.r, p.page.g, p.page.b, p.page.a), "clear");
    sdl::require(SDL_RenderClear(renderer), "clear");

    // Header: title on the left, wallet on the right. Coins and gems are the two counters a shop
    // row can pay out, so both are always visible even when only coins can be spent.
    text.draw(40.0f, 22.0f, 30, p.ink, "商店");
    const std::string wallet =
        "金币 " + std::to_string(progress.coins) + "    宝石 " + std::to_string(progress.gems);
    const float walletWidth = text.width(wallet, 20);
    text.draw(1240.0f - walletWidth, 30.0f, 20, p.warn, wallet);

    // Tab strip: the current tab is a lighter box with a 2 px accent underline, the others are flat
    // panels. No marker glyph in front of the labels: the Chinese UI font has no `▪`, so the old
    // swatch printed a tofu square before every tab name.
    float tabX = 40.0f;
    for (std::size_t i = 0; i < shopTabs().size(); ++i) {
        const auto& tab = shopTabs()[i];
        const bool current = static_cast<int>(i) == layout.tabIndex;
        const float width = text.width(tab.label, 20) + 24.0f;
        const SDL_FRect box{tabX, 66.0f, width, 32.0f};
        fill(renderer, box, current ? p.rowSelected : p.panel);
        if (current) {
            fill(renderer, SDL_FRect{tabX, 96.0f, width, 2.0f}, p.accent);
        } else {
            border(renderer, box, p.row);
        }
        text.draw(tabX + 12.0f, 72.0f, 20, current ? p.ink : p.muted, tab.label);
        tabX += width + 8.0f;
    }
    text.draw(tabX + 8.0f, 74.0f, 16, p.muted,
              "共 " + std::to_string(layout.total) + " 行 · 第 " + std::to_string(layout.page + 1) +
                  "/" + std::to_string(layout.pages) + " 页");

    // List: at most kShopPageSize rows, the cursor's row highlighted.
    const float listLeft = 40.0f;
    const float listTop = 112.0f;
    const float listWidth = 760.0f;
    const float rowHeight = 56.0f;
    for (int i = layout.first; i < layout.first + layout.count; ++i) {
        const ShopRow& row = layout.rows[static_cast<std::size_t>(i)];
        const bool selected = i == layout.cursor;
        const float y = listTop + static_cast<float>(i - layout.first) * rowHeight;
        SDL_FRect box{listLeft, y, listWidth, rowHeight - 6.0f};
        fill(renderer, box, selected ? p.rowSelected : p.row);
        if (selected) border(renderer, box, p.accent);

        // Row icon: seed packets carry the plant's own portrait, costumes a tinted plate. Drawn from
        // the texture cache, so eight rows a frame cost eight map lookups, not eight PNG decodes.
        const SDL_FRect icon{listLeft + 8.0f, y + 3.0f, 44.0f, 44.0f};
        drawRowIcon(renderer, text, images, row, icon);

        const SDL_Color labelColor = row.affordable ? p.ink : p.muted;
        text.draw(listLeft + 62.0f, y + 8.0f, 20, labelColor,
                  clipped(text, row.label, 20, listWidth - 308.0f));

        // Price on the right of the row: "免费" for free rows, "免费领取（原价 N 宝石）" for the
        // gem/mint rows this client cannot settle, and the coin price otherwise.
        const std::string price = shopPriceLabel(row);
        const float priceWidth = text.width(price, 18);
        text.draw(listLeft + listWidth - priceWidth - 14.0f, y + 8.0f, 18,
                  row.currency == "coin" ? p.warn : p.muted, price);

        // Status word on the row itself. The full sentence lives in the detail panel; the list only
        // needs to separate "can buy" from "cannot", and why it cannot is never hidden.
        const std::string status = row.affordable ? "可购买" : (row.owned ? "已拥有" : "不可购买");
        text.draw(listLeft + 62.0f, y + 30.0f, 15, row.affordable ? p.good : p.bad, status);
    }
    if (layout.count == 0) {
        text.draw(listLeft + 14.0f, listTop + 8.0f, 20, p.muted, "此分页没有商品");
    }

    // Detail panel: the selected row, its price, and — when it cannot be bought — the exact
    // sentence `purchase()` would return. This is the requirement that a refused row must say why.
    SDL_FRect panel{listLeft + listWidth + 20.0f, 112.0f, 380.0f, 460.0f};
    fill(renderer, panel, p.panel);
    border(renderer, panel, p.muted);
    if (layout.total > 0) {
        const ShopRow& row = layout.rows[static_cast<std::size_t>(layout.cursor)];
        float y = 128.0f;
        // The selected row's icon, 72 px, in the panel's top-right corner: the list icon is 44 px,
        // which is enough to recognise a seed packet but not enough to identify the plant.
        const SDL_FRect large{panel.x + panel.w - 88.0f, 124.0f, 72.0f, 72.0f};
        drawRowIcon(renderer, text, images, row, large);
        text.draw(panel.x + 16.0f, y, 24, p.ink, clipped(text, row.label, 24, 236.0f));
        // No id line under the title: `obb_com.pvz2.plant.…` is catalogue plumbing, and clipped to
        // 236 px it read as debris. The id still travels in the JSON (`id`) for anything that needs it.
        y += 48.0f;
        // One price line, not two: `shopPriceDetailLabel` already carries the original price beside
        // what is charged now, so printing "价格 免费领取（原价 …）" above it said the same thing twice.
        // A row whose price never moved says "价格 500 金币"; the original/current pair only earns
        // its space when the two numbers differ, otherwise the parenthetical is noise that then gets
        // clipped by the panel's icon.
        const std::string priceLine = row.originalPrice == row.price
                                          ? "价格 " + shopPriceLabel(row)
                                          : shopPriceDetailLabel(row);
        // Two lines at most, wrapped on the middle dot and the spaces: the free-claim line carries
        // three numbers ("现价 免费领取 · 原价 90000 宝石") and one line does not hold them beside the
        // panel's 72 px icon.
        // Split on the middle dot before wrapping: "现价 免费领取" reads as one fact and "原价
        // 90000 宝石" as another, while a plain word wrap would strand the unit on its own line.
        std::vector<std::string> priceLines;
        if (const std::size_t dot = priceLine.find(" · "); dot != std::string::npos) {
            priceLines.push_back(priceLine.substr(0, dot));
            priceLines.push_back(priceLine.substr(dot + 3));
        } else {
            priceLines.push_back(priceLine);
        }
        for (const std::string& line : priceLines) {
            text.draw(panel.x + 16.0f, y, 18, p.warn, clipped(text, line, 18, 268.0f));
            y += 24.0f;
        }
        y += 10.0f;
        if (row.owned) {
            fill(renderer, SDL_FRect{panel.x + 16.0f, y - 2.0f, 56.0f, 22.0f}, p.rowSelected);
            text.draw(panel.x + 22.0f, y, 16, p.good, "已拥有");
            y += 28.0f;
        }
        text.draw(panel.x + 16.0f, y, 18, row.affordable ? p.good : p.bad,
                  row.affordable ? "现在可以购买" : "现在不能购买");
        y += 32.0f;
        if (!row.affordable) {
            text.draw(panel.x + 16.0f, y, 15, p.muted, "原因");
            y += 24.0f;
            // The refusal sentence is localised for the screen and wrapped at word boundaries: the
            // list used to slice it by pixel, which split "have 0)" into "h" + "ave 0)". Three lines
            // is what fits above the footer; anything longer ends in "…" (see shopWrapWords).
            const ShopTextBlock block = shopWrapWords(
                shopReasonLabel(row.reason), 348.0f,
                [&text](const std::string& line) { return text.width(line, 16); }, 3);
            for (const std::string& line : block.lines) {
                text.draw(panel.x + 16.0f, y, 16, row.unmodelled ? p.warn : p.ink, line);
                y += 22.0f;
            }
            if (block.truncated) {
                text.draw(panel.x + 16.0f, y, 13, p.muted, "（原文见 JSON reason 字段）");
            }
        }
    }

    // Footer: keys, then the standing note about the currencies this client cannot settle.
    text.draw(40.0f, 612.0f, 16, p.muted,
              "↑↓ 移动    Tab / ←→ 切换分页    Enter 购买    Esc 退出");
    text.draw(40.0f, 640.0f, 15, p.warn,
              "宝石与薄荷币行免费领取（原价照录）；不可购买的行都会写明原因");
    text.draw(40.0f, 664.0f, 15, p.muted,
              "目录 " + std::to_string(shop.size()) + " 行 · 可购买 " +
                  std::to_string(shop.buyable()) + " 行");

    if (lastResult != nullptr) {
        const bool ok = lastResult->value("ok", false);
        const std::string freeCurrency = lastResult->value("freeByCurrency", std::string());
        const std::string line =
            ok ? ("已购买 " + lastResult->value("itemId", std::string()) + "，" +
                  (freeCurrency.empty()
                       ? ("花费 " + std::to_string(lastResult->value("coinsSpent", 0)) + " 金币")
                       : ("免费领取（原价 " + freeCurrency + " 计价）")))
               : ("购买失败：" + lastResult->value("reason", std::string()));
        text.draw(40.0f, 584.0f, 16, ok ? p.good : p.bad, clipped(text, line, 16, 1200.0f));
    }
}
#endif  // PVZ_ENABLE_DESKTOP

}  // namespace

std::size_t shopImageDecodeCount() { return gImageDecodes; }

std::size_t shopPortraitHits() { return gPortraitHits; }

std::size_t shopPortraitTries() { return gPortraitTries; }

Json renderShopHeadless(const std::filesystem::path& contentRoot,
                        const std::filesystem::path& progressFile, int frames,
                        const std::filesystem::path& snapshot, int tab, int cursor) {
    const Shop shop = loadShop(contentRoot);
    const Progress progress = loadOrEmpty(progressFile);
    ShopLayout layout = shopLayout(shop, progress, tab, cursor);
#ifdef PVZ_ENABLE_DESKTOP
    if (frames > 0 || !snapshot.empty()) {
        const std::filesystem::path assets = defaultAssetRoot(contentRoot);
        const std::filesystem::path fontFile = assets / "ui" / "font_zh.ttc";
        if (!std::filesystem::is_regular_file(fontFile)) {
            throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");
        }
        sdl::Display display(frames > 0, "PvZ 2 SHUTTLE - Shop");
        TextRenderer text(display.renderer.get(), fontFile);
        ImageCache images(display.renderer.get(), assets);
        int drawn = 0;
        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT) running = false;
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
            }
            drawShop(display.renderer.get(), text, images, shop, progress, layout, nullptr);
            if (!snapshot.empty()) saveSnapshot(display.renderer.get(), snapshot);
            SDL_RenderPresent(display.renderer.get());
            ++drawn;
            if (frames > 0 && drawn >= frames) break;
            if (frames <= 0) SDL_Delay(16);
        }
    }
#else
    (void)frames;
    (void)snapshot;
#endif
    return shopJson(shop, progress, layout);
}

Json runShop(const ShopScreenOptions& options) {
    const Shop shop = loadShop(options.contentRoot);
    Progress progress = loadOrEmpty(options.progressFile);
    int tab = options.tab;
    int cursor = options.cursor;
    ShopLayout layout = shopLayout(shop, progress, tab, cursor);
    Json lastResult = Json();
    bool haveResult = false;

#ifdef PVZ_ENABLE_DESKTOP
    const std::filesystem::path assets = options.assetRoot.empty()
                                             ? defaultAssetRoot(options.contentRoot)
                                             : options.assetRoot;
    const std::filesystem::path fontFile = assets / "ui" / "font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile)) {
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");
    }
    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Shop");
    TextRenderer text(display.renderer.get(), fontFile);
    ImageCache images(display.renderer.get(), assets);
    int drawn = 0;
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (event.type != SDL_EVENT_KEY_DOWN) continue;
            const SDL_Keycode key = event.key.key;
            if (key == SDLK_ESCAPE) {
                running = false;
            } else if (key == SDLK_UP) {
                cursor = layout.total == 0 ? 0 : std::max(0, layout.cursor - 1);
            } else if (key == SDLK_DOWN) {
                cursor = layout.total == 0 ? 0 : std::min(layout.total - 1, layout.cursor + 1);
            } else if (key == SDLK_TAB || key == SDLK_RIGHT || key == SDLK_Q || key == SDLK_E) {
                const int tabs = static_cast<int>(shopTabs().size());
                const int step = (key == SDLK_Q) ? -1 : 1;
                tab = ((tab + step) % tabs + tabs) % tabs;
                cursor = 0;
            } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
                if (layout.total > 0) {
                    const ShopRow row = layout.rows[static_cast<std::size_t>(layout.cursor)];
                    const BuyResult result = purchase(shop, row.id, progress);
                    lastResult = buyResultJson(result);
                    haveResult = true;
                    // Only a caller that named a save file gets a write: a preview session must not
                    // touch the disk (the byte-for-byte test leans on this).
                    if (result.ok && !options.progressFile.empty()) {
                        saveProgress(options.progressFile, progress, nowSeconds());
                    }
                }
            }
        }
        layout = shopLayout(shop, progress, tab, cursor);
        drawShop(display.renderer.get(), text, images, shop, progress, layout,
                 haveResult ? &lastResult : nullptr);
        if (!options.snapshot.empty()) saveSnapshot(display.renderer.get(), options.snapshot);
        SDL_RenderPresent(display.renderer.get());
        ++drawn;
        if (headless && drawn >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }
#else
    (void)options;
#endif
    Json out = shopJson(shop, progress, layout);
    out["lastResult"] = haveResult ? lastResult : Json();
    return out;
}

}  // namespace pvz
