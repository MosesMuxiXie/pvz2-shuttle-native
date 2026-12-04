#include "shop_view.hpp"
#include "env_path.hpp"
#include "rewards.hpp"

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

#include "currency_view.hpp"
#include "dedicated_art.hpp"
#include "portrait_atlas.hpp"
#include "reimagined_ui.hpp"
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
    SDL_Color page{15, 32, 35, 255};
    SDL_Color panel{24, 48, 47, 255};
    SDL_Color row{34, 61, 56, 255};
    SDL_Color rowSelected{65, 92, 71, 255};
    SDL_Color ink{249, 239, 213, 255};
    SDL_Color muted{199, 210, 192, 255};
    SDL_Color good{177, 224, 162, 255};
    SDL_Color warn{242, 202, 125, 255};
    SDL_Color bad{246, 171, 154, 255};
    SDL_Color accent{233, 186, 109, 255};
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

bool drawLocalProduct(SDL_Renderer* renderer, TextRenderer& text, const ShopRow& row, SDL_FRect box) {
    if (!row.id.starts_with("local_") || row.iconKind == "seed") return false;
    using namespace reimagined;
    const bool ice = row.id == "local_ice_charge";
    const bool wind = row.id == "local_gust_charge";
    const bool bolt = row.id == "local_shock_charge";
    const bool sprout = row.id == "local_glasshouse_sprouts";
    const bool ticket = row.id == "local_glasshouse_mint";
    Skin skin(renderer);
    skin.frame({box.x + box.w * .12f, box.y + box.h * .08f, box.w * .76f, box.h * .84f},
               ice || wind ? Material::silver : bolt ? Material::violet : sprout ? Material::leaf : Material::bronze,
               5);
    const float scale = box.w / 84.0f;
    const float x = box.x + box.w * .5f;
    const float y = box.y + box.h * .5f;
    const auto artLine = [&](SDL_FPoint from, SDL_FPoint to, SDL_Color color) {
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
        for (int offset = -1; offset <= 1; ++offset) {
            const float shift = static_cast<float>(offset) * scale;
            SDL_RenderLine(renderer, x + from.x * scale + shift, y + from.y * scale + shift,
                            x + to.x * scale + shift, y + to.y * scale + shift);
        }
    };
    if (ice) {
        constexpr SDL_Color frost{20, 82, 115, 255};
        artLine({0, -18}, {0, 18}, frost);
        for (const float side : {-1.0f, 1.0f}) {
            artLine({-16, side * 9}, {16, -side * 9}, frost);
            artLine({0, side * 12}, {-5, side * 16}, frost);
            artLine({0, side * 12}, {5, side * 16}, frost);
        }
    } else if (wind) {
        constexpr SDL_Color teal{13, 82, 75, 255};
        for (const float offset : {-10.f, 0.f, 10.f}) {
            artLine({-20, offset}, {9, offset}, teal);
            artLine({9, offset}, {17, offset - 4}, teal);
            artLine({17, offset - 4}, {12, offset - 8}, teal);
        }
    } else if (bolt) {
        constexpr SDL_Color amber{255, 224, 127, 255};
        artLine({10, -19}, {-11, 1}, amber);
        artLine({-11, 1}, {9, 1}, amber);
        artLine({9, 1}, {-9, 20}, amber);
    } else if (sprout) {
        artLine({0, 16}, {0, -2}, cream);
        skin.face({x - 20 * scale, y - 12 * scale, 20 * scale, 10 * scale}, Material::leaf, .6f);
        skin.face({x, y - 17 * scale, 20 * scale, 12 * scale}, Material::leaf, .6f);
        artLine({-12, -7}, {0, 1}, cream);
        artLine({0, 0}, {12, -11}, cream);
    } else {
        const int size = static_cast<int>(26 * scale);
        const std::string glyph = ticket ? "券" : row.id == "local_costume_dew" ? "露" :
                                    row.id == "local_costume_amber" ? "珀" : "苔";
        centered(text, x, y - 15 * scale, size, cream, glyph);
    }
    return true;
}

/// One row icon, drawn inside `box`: a seed packet with the plant's portrait on it for seed rows, a
/// tinted plate for costumes, and the label's first glyph whenever the art is not there. The screen
/// never draws an empty square: a row with no art still has to be recognisable.
void drawRowIcon(SDL_Renderer* renderer, TextRenderer& text, ImageCache& images,
                 const DedicatedArt& dedicated, PortraitAtlas& illustrations, const ShopRow& row,
                 const SDL_FRect& box) {
    if (drawLocalProduct(renderer, text, row, box)) return;
    const Palette& p = palette();
    const bool seed = row.iconKind == "seed";
    if (seed) {
        fill(renderer, box, {198, 160, 92, 255});
        fill(renderer, {box.x + 3, box.y + 3, box.w - 6, box.h - 6}, {44, 71, 62, 255});
        fill(renderer, {box.x + 5, box.y + 5, box.w - 10, box.h - 10}, {71, 91, 72, 255});
        const float foot = box.y + box.h - 9;
        fill(renderer, {box.x + 11, foot, box.w - 22, 1}, {165, 148, 100, 255});
    } else if (auto* plate = images.texture("ui/panel.png")) {
        SDL_RenderTexture(renderer, plate, nullptr, &box);
    } else {
        fill(renderer, box, p.panel);
        border(renderer, box, p.muted);
    }
    if (seed) {
        const std::string& stem = row.portraitStem.empty() ? row.iconKey : row.portraitStem;
        const float side = std::min(box.w, box.h);
        const SDL_FRect inner{box.x + side * .11f, box.y + side * .10f, side * .78f, side * .79f};
        ++gPortraitTries;
        if (const auto* unit = dedicatedUnit(true, stem); unit && dedicated.textureFor(*unit)) {
            ActorPose pose;
            const float scale = std::min(inner.h / std::max(unit->idle.crop.h, unit->action.crop.h),
                                         inner.w / std::max(unit->idle.crop.w, unit->action.crop.w));
            pose.x = inner.x + inner.w * .5f + (unit->idle.footX - unit->idle.crop.w * .5f) * scale;
            pose.y = inner.y + (inner.h + unit->idle.crop.h * scale) * .5f;
            if (drawDedicatedUnit(renderer, dedicated, true, stem, false, pose, inner.h, 0, inner.w)) {
                ++gPortraitHits;
                return;
            }
        }
        const PortraitRef portrait = images.portraitOf(stem);
        if (portrait.ok()) {
            ++gPortraitHits;
            const float scale = std::min(inner.w / portrait.src.w, inner.h / portrait.src.h);
            const float width = portrait.src.w * scale;
            const float height = portrait.src.h * scale;
            const SDL_FRect dst{inner.x + (inner.w - width) * 0.5f,
                                inner.y + (inner.h - height) * 0.5f, width, height};
            SDL_RenderTexture(renderer, portrait.texture, &portrait.src, &dst);
            return;
        }
        if (illustrations.drawFit(true, stem, inner) ||
            (stem != row.iconKey && illustrations.drawFit(true, row.iconKey, inner))) {
            ++gPortraitHits;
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

Shop loadShop(const std::filesystem::path& contentRoot, bool offline = false) {
    return Shop::load(contentRoot, unlockFile(), offline);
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
    Json receipt{{"ok", result.ok},
                {"itemId", result.itemId},
                {"reason", result.reason},
                {"coinsSpent", result.coinsSpent},
                {"freeByCurrency", result.freeByCurrency},
                {"granted", std::move(granted)}};
    if (result.gemsSpent) receipt["gemsSpent"] = result.gemsSpent;
    if (result.mintsSpent) receipt["mintsSpent"] = result.mintsSpent;
    return receipt;
}

#ifdef PVZ_ENABLE_DESKTOP
SDL_FRect shopTabRect(int index) {
    return {38 + index * 142.0f, 78, 132, 43};
}

SDL_FRect shopCardRect(int slot) {
    return {38 + (slot % 4) * 205.0f, 150 + (slot / 4) * 219.0f, 193, 205};
}

constexpr SDL_FRect shopBack{1146, 23, 98, 39};
constexpr SDL_FRect shopAction{900, 514, 320, 47};
constexpr SDL_FRect shopSupply{38, 590, 188, 42};
constexpr SDL_FRect shopPrevious{684, 590, 72, 42};
constexpr SDL_FRect shopNext{773, 590, 72, 42};

void drawShop(SDL_Renderer* renderer, TextRenderer& text, reimagined::Skin& skin,
              ImageCache& images, const Shop& shop,
              const Progress& progress, const ShopLayout& layout, const Json* lastResult,
              const DedicatedArt& dedicated, PortraitAtlas& illustrations, SDL_Texture* interior,
              SDL_FPoint pointer = {-1, -1}, SDL_FPoint pressed = {-1, -1}, float previewAmount = 1.f) {
    const Palette& p = palette();
    using reimagined::Material;
    sdl::beginFrame(renderer);
    skin.face({-15, -15, 1310, 750}, Material::dark);
    reimagined::cover(renderer, interior, {0, 0, 1280, 720});
    reimagined::wash(renderer, {0, 0, 1280, 720}, {12, 25, 26, 65}, {12, 25, 26, 30},
                    {14, 23, 21, 170}, {14, 23, 21, 125});
    skin.band({18, 12, 1244, 58});
    reimagined::title(text, 43, 20, 32, "温室商店");
    const bool offline = shop.find("local_ice_charge") != nullptr;
    using reimagined::Currency;
    if (offline)
        reimagined::currencyRow(renderer, text, skin, 1128, 21, {{Currency::coins, progress.coins},
            {Currency::diamonds, progress.gems}, {Currency::mints, progress.mints}});
    else
        reimagined::currencyRow(renderer, text, skin, 1128, 21,
                                {{Currency::coins, progress.coins}, {Currency::diamonds, progress.gems}});

    const auto button = [&](const SDL_FRect& bounds, const std::string& label, Material material) {
        const bool hover = material != Material::locked && SDL_PointInRectFloat(&pointer, &bounds);
        const bool down = hover && SDL_PointInRectFloat(&pressed, &bounds);
        skin.button(bounds, material, hover, down);
        reimagined::centered(text, bounds.x + bounds.w * .5f, bounds.y + (bounds.h - 18) * .5f - 3 +
                             (down ? 2 : 0), 18, material == Material::locked ? p.muted : reimagined::cream, label);
    };
    button(shopBack, "返回", Material::bronze);
    for (std::size_t i = 0; i < shopTabs().size(); ++i)
        button(shopTabRect(static_cast<int>(i)), shopTabs()[i].label,
               static_cast<int>(i) == layout.tabIndex ? Material::leaf : Material::dark);

    for (int slot = 0; slot < layout.count; ++slot) {
        const int index = layout.first + slot;
        const ShopRow& row = layout.rows[static_cast<std::size_t>(index)];
        const SDL_FRect box = shopCardRect(slot);
        const bool selected = index == layout.cursor;
        const bool hover = SDL_PointInRectFloat(&pointer, &box);
        skin.tile(box, selected ? Material::bronze : hover ? Material::leaf : Material::wood, 6);
        skin.face({box.x + 9, box.y + 8, box.w - 18, 111}, Material::recess);
        reimagined::glow(renderer, box.x + box.w * .5f, box.y + 66.f, 75.f, 48.f,
                        selected ? SDL_Color{242, 172, 83, 92} : SDL_Color{108, 181, 151, 58});
        reimagined::glow(renderer, box.x + box.w * .5f, box.y + 106.f, 54.f, 6.f, {8, 20, 18, 208});
        drawRowIcon(renderer, text, images, dedicated, illustrations, row,
                    {box.x + (box.w - 92) * .5f, box.y + 17, 92, 92});

        skin.face({box.x + 8, box.y + 123, box.w - 16, 73}, Material::paper, .70f);
        text.draw(box.x + 15, box.y + 130, 18, reimagined::walnutInk,
                  clipped(text, row.label, 18, box.w - 30));
        const std::string price = row.originalPrice > row.price && row.price == 0
            ? "免费领取" : clipped(text, shopPriceLabel(row), 16, box.w - 32);
        text.draw(box.x + box.w - 16 - text.width(price, 16), box.y + 169, 16,
                  reimagined::walnutInk, price);
        const std::string status = row.affordable ? "可购买" : row.owned ? "已拥有" : "不可购买";
        const float statusWidth = text.width(status, 13);
        const float priceWidth = text.width(price, 16);
        const float statusY = statusWidth + priceWidth + 40 > box.w ? box.y + 153 : box.y + 168;
        skin.face({box.x + 14, statusY, statusWidth + 14, 20},
                  row.affordable ? Material::leaf : Material::locked, .55f);
        reimagined::label(text, box.x + 21, statusY + 1, 13, reimagined::cream, status);
    }

    if (layout.count == 0) text.draw(38, 157, 20, p.muted, "此分类没有商品");

    const SDL_FRect panel{876, 150, 368, 425};
    skin.frame(panel, Material::dark, 9);
    if (layout.total > 0) {
        const ShopRow& row = layout.rows[static_cast<std::size_t>(layout.cursor)];
        skin.face({panel.x + 24, panel.y + 19, panel.w - 48, 144}, Material::recess);
        const float center = panel.x + panel.w * .5f;
        reimagined::glow(renderer, center, panel.y + 84.f, 139.f, 62.f, {240, 186, 104, 102});
        reimagined::glow(renderer, center, panel.y + 144.f, 75.f, 9.f, {10, 24, 23, 216});
        const float iconSize = std::lerp(107.f, 128.f, previewAmount);
        drawRowIcon(renderer, text, images, dedicated, illustrations, row,
                    {center - iconSize * .5f, panel.y + 154.f - iconSize, iconSize, iconSize});
        reimagined::centered(text, panel.x + panel.w * .5f, panel.y + 169, 23, reimagined::cream,
                            clipped(text, row.label, 23, panel.w - 48));
        skin.face({panel.x + 20, panel.y + 204, panel.w - 40, 147}, Material::paper);
        float y = panel.y + 215;
        const std::string priceLine = offline || row.originalPrice == row.price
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
            text.draw(panel.x + 32, y, 17, reimagined::walnutInk, clipped(text, line, 17, panel.w - 64));
            y += 21;
        }
        if (!row.affordable) {
            const ShopTextBlock reason = shopWrapWords(
                shopReasonLabel(row.reason), panel.w - 64,
                [&text](const std::string& line) { return text.width(line, 16); }, 3);
            for (const std::string& line : reason.lines) {
                text.draw(panel.x + 32, y, 16, reimagined::walnutInk, line);
                y += 20;
            }
        }
        const auto* item = shop.find(row.id);
        const bool canEquip = row.owned && item && !item->costumePlant.empty();
        const auto equipped = canEquip ? progress.equippedCostumes.find(item->costumePlant)
                                       : progress.equippedCostumes.end();
        const bool wearing = equipped != progress.equippedCostumes.end() && equipped->second == item->payloadValue;
        const std::string action = canEquip ? (wearing ? "卸下徽章" : "装备徽章")
                                   : !row.affordable ? (row.owned ? "已拥有" : "暂不可购买")
                                   : row.price == 0 ? "领取" : "购买";
        button(shopAction, action, row.affordable || canEquip ? Material::leaf : Material::locked);
    }

    button(shopSupply, "领取今日补给", Material::violet);
    button(shopPrevious, "上一页", layout.page > 0 ? Material::bronze : Material::locked);
    button(shopNext, "下一页", layout.page + 1 < layout.pages ? Material::bronze : Material::locked);
    text.draw(249, 601, 16, p.muted,
              "第 " + std::to_string(layout.page + 1) + " / " + std::to_string(layout.pages) +
              " 页   共 " + std::to_string(layout.total) + " 项");
    skin.face({20, 651, 1240, 43}, Material::recess);
    text.draw(38, 662, 16, p.muted,
              "↑↓ 选择    PgUp / PgDn 翻页    Tab 切换分类    Enter 购买    G 领取补给    Esc 返回");
    const std::string count = "可购买 " + std::to_string(shop.buyable()) + " 项";
    text.draw(1244 - text.width(count, 16), 662, 16, p.muted, count);

    if (lastResult != nullptr) {
        const bool ok = lastResult->value("ok", false);
        const std::string freeCurrency = lastResult->value("freeByCurrency", std::string());
        const std::string line = lastResult->contains("message") ? lastResult->at("message").get<std::string>() :
            ok ? ("已购买 " + lastResult->value("itemId", std::string()) + "，" +
                  (freeCurrency.empty()
                       ? ("花费 " + std::to_string(lastResult->value("coinsSpent", 0)) + " 金币")
                       : ("免费领取（原价 " + freeCurrency + " 计价）")))
               : ("购买失败：" + lastResult->value("reason", std::string()));
        text.draw(38, 635, 16, ok ? p.good : p.bad, clipped(text, line, 16, 1200.0f));
    }
}
#endif  // PVZ_ENABLE_DESKTOP

}  // namespace

std::size_t shopImageDecodeCount() { return gImageDecodes; }

std::size_t shopPortraitHits() { return gPortraitHits; }

std::size_t shopPortraitTries() { return gPortraitTries; }

Json renderShopHeadless(const std::filesystem::path& contentRoot,
                        const std::filesystem::path& progressFile, int frames,
                        const std::filesystem::path& snapshot, int tab, int cursor, bool offline) {
    const Shop shop = loadShop(contentRoot, offline);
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
        reimagined::Skin skin(display.renderer.get());
        const auto dedicated = loadDedicatedArt(display.renderer.get(), contentRoot);
        PortraitAtlas illustrations(display.renderer.get(), contentRoot);
        const auto interior = reimagined::optionalArt(display.renderer.get(), contentRoot / "visuals/reimagined-shop.png");
        int drawn = 0;
        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT) running = false;
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
            }
            drawShop(display.renderer.get(), text, skin, images, shop, progress, layout, nullptr,
                     dedicated, illustrations, interior.get());
            if (!snapshot.empty()) saveSnapshot(display.renderer.get(), snapshot);
            sdl::present(display.renderer.get(), "present shop preview");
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
    const Shop shop = loadShop(options.contentRoot, options.frames == 0 || options.offline);
    Progress progress = options.session ? *options.session : loadOrEmpty(options.progressFile);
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
    const auto dedicated = loadDedicatedArt(display.renderer.get(), options.contentRoot);
    PortraitAtlas illustrations(display.renderer.get(), options.contentRoot);
    reimagined::Skin skin(display.renderer.get());
    const auto interior = reimagined::optionalArt(display.renderer.get(),
                                                 options.contentRoot / "visuals/reimagined-shop.png");
    SDL_FPoint pressed{-1, -1};
    std::string featured;
    Uint64 featuredSince = 0;
    int drawn = 0;
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) pressed = {-1, -1};
            SDL_Keycode key = SDLK_UNKNOWN;
            bool repeat = false;
            if (event.type == SDL_EVENT_KEY_DOWN) {
                key = event.key.key;
                repeat = event.key.repeat;
                pressed = {-1, -1};
            } else if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                       event.button.button == SDL_BUTTON_LEFT) {
                if (!SDL_ConvertEventToRenderCoordinates(display.renderer.get(), &event)) continue;
                const SDL_FPoint point{event.button.x, event.button.y};
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    pressed = point;
                    continue;
                }
                const auto hit = [point, pressed](const SDL_FRect& bounds) {
                    return SDL_PointInRectFloat(&point, &bounds) && SDL_PointInRectFloat(&pressed, &bounds);
                };
                pressed = {-1, -1};
                for (std::size_t i = 0; i < shopTabs().size(); ++i) {
                    if (hit(shopTabRect(static_cast<int>(i)))) {
                        tab = static_cast<int>(i);
                        cursor = 0;
                    }
                }
                for (int slot = 0; slot < layout.count; ++slot)
                    if (hit(shopCardRect(slot))) cursor = layout.first + slot;
                if (hit(shopBack)) key = SDLK_ESCAPE;
                if (hit(shopPrevious)) key = SDLK_PAGEUP;
                if (hit(shopNext)) key = SDLK_PAGEDOWN;
                if (hit(shopSupply)) key = SDLK_G;
                if (hit(shopAction) && layout.total) key = SDLK_RETURN;
            }
            if (key == SDLK_ESCAPE) {
                running = false;
            } else if (key == SDLK_UP) {
                cursor = layout.total == 0 ? 0 : std::max(0, layout.cursor - 1);
            } else if (key == SDLK_DOWN) {
                cursor = layout.total == 0 ? 0 : std::min(layout.total - 1, layout.cursor + 1);
            } else if (key == SDLK_PAGEUP && layout.page > 0) {
                cursor = layout.first - kShopPageSize;
            } else if (key == SDLK_PAGEDOWN && layout.page + 1 < layout.pages) {
                cursor = layout.first + kShopPageSize;
            } else if (key == SDLK_TAB || key == SDLK_RIGHT || key == SDLK_Q || key == SDLK_E) {
                const int tabs = static_cast<int>(shopTabs().size());
                const int step = (key == SDLK_Q) ? -1 : 1;
                tab = ((tab + step) % tabs + tabs) % tabs;
                cursor = 0;
            } else if (key == SDLK_G && !repeat && !headless) {
                const auto day = localToday();
                bool accepted = false;
                std::string feedback = "今天的补给已领取或暂时无法入账";
                try {
                    Progress updated = options.progressFile.empty() ? progress : loadOrEmpty(options.progressFile);
                    if (claimDailySupply(updated, day)) {
                        if (!options.progressFile.empty()) saveProgress(options.progressFile, updated, nowSeconds());
                        progress = std::move(updated);
                        if (options.session) *options.session = progress;
                        accepted = true;
                        feedback = "已领取本日补给 · 100 金币和 1 个种子包";
                    }
                } catch (const std::exception&) {
                    feedback = "存档写入失败，补给尚未入账";
                }
                lastResult = Json{{"ok", accepted}, {"message", feedback}};
                haveResult = true;
            } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !repeat && !headless) {
                if (layout.total > 0) {
                    const ShopRow row = layout.rows[static_cast<std::size_t>(layout.cursor)];
                    try {
                        Progress updated = options.progressFile.empty() ? progress : loadOrEmpty(options.progressFile);
                        const auto* item = shop.find(row.id);
                        bool changed = false;
                        if (item && owns(updated, row.id) && equipShopCostume(*item, updated)) {
                            const bool wearing = updated.equippedCostumes.contains(item->costumePlant);
                            lastResult = Json{{"ok", true}, {"message", wearing ? "已装备徽章" : "已卸下徽章"}};
                            changed = true;
                        } else {
                            const auto result = purchase(shop, row.id, updated, localToday());
                            lastResult = buyResultJson(result);
                            changed = result.ok;
                            if (result.ok) lastResult["message"] = "已购入 " + row.label + " · " + shopPriceLabel(row);
                            else lastResult["message"] = shopReasonLabel(result.reason);
                        }
                        if (changed) {
                            if (!options.progressFile.empty()) saveProgress(options.progressFile, updated, nowSeconds());
                            progress = std::move(updated);
                            if (options.session) *options.session = progress;
                        }
                    } catch (const std::exception&) {
                        lastResult = Json{{"ok", false}, {"message", "存档写入失败，本次交易尚未入账"}};
                    }
                    haveResult = true;
                }
            }
            if (tab != layout.tabIndex || cursor != layout.cursor || key == SDLK_G ||
                key == SDLK_RETURN || key == SDLK_KP_ENTER)
                layout = shopLayout(shop, progress, tab, cursor);
        }
        const std::string item = layout.total > 0 ? layout.rows[static_cast<std::size_t>(layout.cursor)].id : "";
        const Uint64 now = SDL_GetTicks();
        if (item != featured) {
            if (drawn > 0) featuredSince = now;
            featured = item;
        }
        const float focus = featuredSince && !headless
            ? sdl::sceneEase(static_cast<float>(now - featuredSince) / 165.f) : 1.f;
        drawShop(display.renderer.get(), text, skin, images, shop, progress, layout,
                 haveResult ? &lastResult : nullptr, dedicated, illustrations,
                 interior.get(), reimagined::pointer(display.renderer.get(), headless), pressed, focus);
        if (!options.snapshot.empty()) saveSnapshot(display.renderer.get(), options.snapshot);
        sdl::present(display.renderer.get(), "present shop");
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
