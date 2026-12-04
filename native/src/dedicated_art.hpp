#pragma once
#include "actor_art_motion.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <string_view>

namespace pvz {
struct DedicatedFrame {
    SDL_FRect crop;
    float footX;
    SDL_FPoint head{.5f, .20f};
};
struct DedicatedUnit {
    DedicatedFrame idle;
    DedicatedFrame action;
    std::size_t sheet = 0;
};

inline const DedicatedUnit* dedicatedUnit(bool plant, std::string_view id) {
    static constexpr DedicatedUnit bloom{
        {{90, 95, 407, 458}, 198}, {{654, 56, 580, 496}, 216}};
    static constexpr DedicatedUnit diver{
        {{52, 615, 507, 544}, 286, {.57f, .18f}}, {{588, 664, 651, 491}, 324, {.48f, .14f}}};
    static constexpr DedicatedUnit dispenser{
        {{44, 12, 362, 487}, 211}, {{531, 12, 432, 486}, 224}, 1};
    static constexpr DedicatedUnit resonator{
        {{44, 536, 363, 439}, 219}, {{532, 535, 387, 440}, 219}, 1};
    static constexpr DedicatedUnit surveyor{
        {{110, 1010, 279, 491}, 134, {.49f, .18f}}, {{521, 1030, 394, 472}, 267, {.60f, .16f}}, 1};
    if (plant && id == "aloes") return &dispenser;
    if (plant && id == "applemortar") return &resonator;
    if (!plant && id == "modern_superfanimp") return &surveyor;
    if (plant && id == "akee") return &bloom;
    if (!plant && (id == "atlantis" || id == "atlantis_basic")) return &diver;
    return nullptr;
}

struct DedicatedArt {
    std::array<sdl::Texture, 2> sheets;
    SDL_Texture* textureFor(const DedicatedUnit& unit) const { return sheets[unit.sheet].get(); }

    bool available(bool plant, std::string_view id) const {
        const auto* unit = dedicatedUnit(plant, id);
        return unit && textureFor(*unit);
    }
};

inline sdl::Texture loadDedicatedSheet(SDL_Renderer* renderer, const std::filesystem::path& file,
                                      float expectedWidth, float expectedHeight) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) return {nullptr, SDL_DestroyTexture};
    try {
        auto texture = sdl::texture(renderer, file);
        float width = 0, height = 0;
        if (SDL_GetTextureSize(texture.get(), &width, &height) && width == expectedWidth && height == expectedHeight)
            return texture;
    } catch (const std::exception&) {
        // A damaged optional image leaves the existing visual fallback available.
    }
    return {nullptr, SDL_DestroyTexture};
}

inline DedicatedArt loadDedicatedArt(SDL_Renderer* renderer, const std::filesystem::path& contentRoot) {
    return {{loadDedicatedSheet(renderer, contentRoot / "visuals/dedicated-units.png", 1261, 1247),
             loadDedicatedSheet(renderer, contentRoot / "visuals/field-journal-actors.png", 1024, 1536)}};
}

inline bool drawDedicatedUnit(SDL_Renderer* renderer, const DedicatedArt& art, bool plant,
                              std::string_view id, bool action, const ActorPose& pose,
                              float height, float angle = 0,
                              float width = std::numeric_limits<float>::max(), float effort = 0,
                              bool walking = false, float hit = 0, bool animated = false,
                              ActorArtAnchors* anchors = nullptr) {
    const auto* unit = dedicatedUnit(plant, id);
    if (!unit) return false;
    auto* texture = art.textureFor(*unit);
    if (!texture) return false;
    const auto& frame = action ? unit->action : unit->idle;
    const float scale = std::min(height / std::max(unit->idle.crop.h, unit->action.crop.h),
                                 width / std::max(unit->idle.crop.w, unit->action.crop.w));
    const ActorMotion motion(actorMotionProfile(plant, id), pose.seconds, effort, walking, hit, animated);
    return drawActorArt(renderer, texture, frame.crop, frame.footX, pose, scale, angle, motion, frame.head, anchors);
}
} // namespace pvz
