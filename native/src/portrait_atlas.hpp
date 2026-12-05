#pragma once

#include "actor_art_motion.hpp"
#include "sdl_support.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <string_view>

namespace pvz {

enum class AtlasArtwork { missing, dedicated, variant };

class PortraitAtlas {
  public:
    PortraitAtlas(SDL_Renderer* renderer, const std::filesystem::path& contentRoot,
                  const char* file = "portraits.json")
        : renderer_(renderer), directory_(contentRoot / "visuals/reimagined") {
        std::ifstream stream(directory_ / file);
        if (!stream) return;
        const Json manifest = Json::parse(stream, nullptr, false);
        if (!manifest.is_object() || !manifest.contains("version") || manifest["version"] != 1 ||
            !manifest.contains("portraits") || !manifest["portraits"].is_object()) return;
        const int extent = integer(manifest, "sheetSize");
        width_ = integer(manifest, "sheetWidth", extent);
        height_ = integer(manifest, "sheetHeight", extent);
        if (width_ < 1 || width_ > 4096 || height_ < 1 || height_ > 4096) return;
        if (const auto image = manifest.find("image"); image != manifest.end() && image->is_string()) {
            const auto candidate = std::filesystem::path(image->get<std::string>());
            if (candidate.filename() != candidate || candidate.extension() != ".png") return;
            image_ = candidate;
        }
        for (const auto& [id, record] : manifest["portraits"].items()) {
            if (!record.is_object() || !record.contains("rect") || !record.contains("sheet") ||
                !record["sheet"].is_number_unsigned() ||
                !record.contains("foot") || !record["foot"].is_number()) continue;
            const auto& rect = record["rect"];
            if (!rect.is_array() || rect.size() != 4 ||
                !std::all_of(rect.begin(), rect.end(), [](const Json& v) { return v.is_number_integer(); })) continue;
            const SDL_FRect crop{rect[0].get<float>(), rect[1].get<float>(),
                                 rect[2].get<float>(), rect[3].get<float>()};
            const float foot = record["foot"].get<float>();
            if (crop.x < 0 || crop.y < 0 || crop.w < 1 || crop.h < 1 || crop.x + crop.w > width_ ||
                crop.y + crop.h > height_ || foot < 0 || foot > crop.w ||
                (!image_.empty() && record["sheet"] != 0)) continue;
            const auto role = record.find("artwork");
            const auto artwork = role != record.end() && *role == "dedicated"
                                     ? AtlasArtwork::dedicated : AtlasArtwork::variant;
            const auto alternate = record.find("unarmored");
            frames_.emplace(id, Frame{record["sheet"].get<unsigned>(), crop, foot, artwork,
                                      alternate != record.end() && alternate->is_string()
                                          ? alternate->get<std::string>() : std::string{}});
        }
    }

    bool available(bool plant, std::string_view id) {
        return artwork(plant, id) != AtlasArtwork::missing;
    }

    AtlasArtwork artwork(bool plant, std::string_view id) {
        const Frame* frame = find(plant, id);
        return frame && texture(frame->sheet) && frame->visible ? frame->artwork : AtlasArtwork::missing;
    }

    std::string_view unarmoredVariant(std::string_view id) const {
        const auto* frame = find(false, id);
        return frame ? std::string_view(frame->unarmored) : std::string_view{};
    }

    bool drawFit(bool plant, std::string_view id, const SDL_FRect& box) {
        const Frame* frame = find(plant, id);
        if (!frame) return false;
        const ActorPose pose = fitPose(*frame, box);
        return drawStill(*frame, pose, box.h, box.w);
    }

    bool drawFitAnimated(bool plant, std::string_view id, const SDL_FRect& box, float seconds, float effort = 0,
                         std::string_view family = {}) {
        const Frame* frame = find(plant, id);
        if (!frame) return false;
        const SDL_FRect inset{box.x + box.w * .05f, box.y + box.h * .04f, box.w * .9f, box.h * .92f};
        ActorPose pose = fitPose(*frame, inset);
        pose.seconds = seconds;
        const ActorMotion motion(actorMotionProfile(plant, id, family), seconds, effort, !plant && effort == 0);
        return drawMotion(*frame, pose, inset.h, inset.w, 0, motion, nullptr);
    }

    bool drawActor(bool plant, std::string_view id, const ActorPose& pose,
                   float height, float width, float angle = 0, float effort = 0, bool walking = true,
                   float hit = 0, std::string_view family = {}, ActorArtAnchors* anchors = nullptr) {
        const Frame* frame = find(plant, id);
        const ActorMotion motion(actorMotionProfile(plant, id, family), pose.seconds, effort, walking, hit);
        return frame && drawMotion(*frame, pose, height, width, angle, motion, anchors);
    }

  private:
    static int integer(const Json& doc, const char* key, int fallback = 0) {
        const auto found = doc.find(key);
        return found != doc.end() && found->is_number_integer() ? found->get<int>() : fallback;
    }

    struct Frame {
        unsigned sheet;
        SDL_FRect crop;
        float foot;
        AtlasArtwork artwork;
        std::string unarmored;
        bool visible = false;
        SDL_FPoint head{.5f, .20f};
    };

    const Frame* find(bool plant, std::string_view id) const {
        std::string key = plant ? "plant:" : "zombie:";
        key.append(id);
        const auto found = frames_.find(key);
        return found == frames_.end() ? nullptr : &found->second;
    }

    SDL_Texture* texture(unsigned sheet) {
        const auto [it, inserted] = sheets_.try_emplace(sheet, nullptr, SDL_DestroyTexture);
        if (inserted) {
            char name[32];
            std::snprintf(name, sizeof name, "portraits-%02u.png", sheet);
            try {
                const auto path = directory_ / (image_.empty() ? std::filesystem::path{name} : image_);
                const auto image = sdl::loadArtwork(path);
                if (image && image->w == width_ && image->h == height_) {
                    sdl::Surface rgba(SDL_ConvertSurface(image.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
                    if (rgba && SDL_LockSurface(rgba.get())) {
                        for (auto& [id, frame] : frames_) {
                            if (frame.sheet != sheet) continue;
                            frame.visible = visibleCrop(*rgba, frame.crop);
                            if (frame.visible && id.starts_with("zombie:")) frame.head.x = headColumn(*rgba, frame);
                        }
                        SDL_UnlockSurface(rgba.get());
                        it->second = sdl::texture(renderer_, rgba.get());
                    }
                }
            } catch (const std::exception&) {
                // A missing sheet is reported by the coverage check and can use the legacy fallback in battle.
            }
        }
        return it->second.get();
    }

    static ActorPose fitPose(const Frame& frame, const SDL_FRect& box) {
        const float height = std::min(box.h, box.w * frame.crop.h / frame.crop.w);
        ActorPose pose;
        pose.x = box.x + box.w * .5f + (frame.foot - frame.crop.w * .5f) * height / frame.crop.h;
        pose.y = box.y + (box.h + height) * .5f;
        return pose;
    }

    bool drawStill(const Frame& frame, const ActorPose& pose, float height, float width) {
        auto* image = texture(frame.sheet);
        if (!image || !frame.visible) return false;
        const float scale = std::min(height / frame.crop.h, width / frame.crop.w);
        const SDL_FPoint feet{frame.foot * scale, frame.crop.h * scale};
        const SDL_FRect dest{pose.x - feet.x, pose.y - feet.y, frame.crop.w * scale, feet.y};
        sdl::require(SDL_SetTextureColorMod(image, pose.tint.r, pose.tint.g, pose.tint.b), "tint portrait");
        sdl::require(SDL_SetTextureAlphaMod(image, static_cast<Uint8>(255 * std::clamp(pose.alpha, 0.0f, 1.0f))),
                     "fade portrait");
        sdl::require(SDL_RenderTexture(renderer_, image, &frame.crop, &dest),
                     "draw portrait atlas");
        return true;
    }

    bool drawMotion(const Frame& frame, const ActorPose& pose, float height, float width, float angle,
                    const ActorMotion& motion, ActorArtAnchors* anchors) {
        auto* image = texture(frame.sheet);
        if (!image || !frame.visible) return false;
        const float scale = std::min(height / frame.crop.h, width / frame.crop.w);
        return drawActorArt(renderer_, image, frame.crop, frame.foot, pose, scale, angle, motion, frame.head, anchors);
    }

    static float headColumn(const SDL_Surface& surface, const Frame& frame) {
        const auto* pixels = static_cast<const std::uint8_t*>(surface.pixels);
        const int x = static_cast<int>(frame.crop.x);
        const int y = static_cast<int>(frame.crop.y);
        const int width = static_cast<int>(frame.crop.w);
        const int height = static_cast<int>(frame.crop.h);
        int mass = 0;
        float total = 0;
        for (int row = height / 7; row <= height / 4; ++row) {
            const auto* alpha = pixels + (y + row) * surface.pitch + x * 4 + 3;
            for (int column = 0; column < width; ++column) {
                if (alpha[column * 4] < 128) continue;
                total += static_cast<float>(column);
                ++mass;
            }
        }
        return mass > 0 ? total / (static_cast<float>(mass) * frame.crop.w) : frame.foot / frame.crop.w;
    }

    static bool visibleCrop(const SDL_Surface& surface, const SDL_FRect& crop) {
        const auto* pixels = static_cast<const std::uint8_t*>(surface.pixels);
        const int x = static_cast<int>(crop.x);
        const int y = static_cast<int>(crop.y);
        const int width = static_cast<int>(crop.w);
        const int height = static_cast<int>(crop.h);
        for (int row = y; row < y + height; ++row) {
            const auto* alpha = pixels + row * surface.pitch + x * 4 + 3;
            for (int col = 0; col < width; ++col)
                if (alpha[col * 4] >= 32) return true;
        }
        return false;
    }

    SDL_Renderer* renderer_;
    std::filesystem::path directory_;
    std::filesystem::path image_;
    int width_ = 0, height_ = 0;
    std::map<std::string, Frame, std::less<>> frames_;
    std::map<unsigned, sdl::Texture> sheets_;
};

}  // namespace pvz
