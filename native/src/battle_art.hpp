#pragma once
#include "catalog.hpp"
#include "sdl_support.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <optional>
#include <string_view>

namespace pvz {

inline sdl::Texture loadBattleTexture(SDL_Renderer* renderer, const std::filesystem::path& file) {
    std::error_code error;
    if (std::filesystem::is_regular_file(file, error)) {
        try {
            return sdl::texture(renderer, file);
        } catch (const std::exception& failure) {
            std::fprintf(stderr, "warning: %s\n", failure.what());
        }
    }
    return sdl::Texture(nullptr, SDL_DestroyTexture);
}

struct BattleArtwork {
    sdl::Texture ground{nullptr, SDL_DestroyTexture};
    sdl::Texture props{nullptr, SDL_DestroyTexture};
    std::string terrain;
    std::string plate;
    std::string sweeper;
    SDL_FRect terrainCrop{};
    std::map<std::string, SDL_FRect, std::less<>> propCrops;

    const SDL_FRect* prop(std::string_view key) const {
        const auto found = propCrops.find(key);
        return found == propCrops.end() ? nullptr : &found->second;
    }
};

inline BattleArtwork loadBattleArtwork(SDL_Renderer* renderer, const std::filesystem::path& visuals,
                               const std::string& world) {
    BattleArtwork out;
    std::ifstream stream(visuals / "battle-art.json");
    if (!stream) return out;
    const Json manifest = Json::parse(stream, nullptr, false);
    if (!manifest.is_object() || manifest.value("version", Json()) != 1) return out;
    const auto crop = [](const Json& entries, std::string_view key, SDL_Texture* texture)
        -> std::optional<SDL_FRect> {
        if (!entries.is_object() || texture == nullptr) return std::nullopt;
        const auto found = entries.find(std::string(key));
        if (found == entries.end() || !found->is_array() || found->size() != 4 ||
            !std::all_of(found->begin(), found->end(), [](const Json& v) { return v.is_number(); }))
            return std::nullopt;
        const auto& v = *found;
        const SDL_FRect box{v[0].get<float>(), v[1].get<float>(), v[2].get<float>(), v[3].get<float>()};
        float width = 0, height = 0;
        if (!(box.x >= 0 && box.y >= 0 && box.w > 0 && box.h > 0) ||
            !SDL_GetTextureSize(texture, &width, &height) || box.x + box.w > width || box.y + box.h > height)
            return std::nullopt;
        return box;
    };
    const auto worlds = manifest.value("worlds", Json());
    const auto setting = worlds.is_object() ? worlds.value(world, Json::object()) : Json::object();
    if (setting.is_object()) {
        if (const auto family = setting.find("terrain"); family != setting.end() && family->is_string()) {
            auto texture = loadBattleTexture(renderer, visuals / "battle-terrain.png");
            const auto name = family->get<std::string>();
            if (const auto box = crop(manifest.value("terrainCrops", Json()), name, texture.get())) {
                out.ground = std::move(texture);
                out.terrain = name;
                out.terrainCrop = *box;
            }
        }
        if (const auto file = setting.find("plate"); file != setting.end() && file->is_string()) {
            const std::filesystem::path name(file->get<std::string>());
            if (name.filename() == name && name.extension() == ".png") out.plate = pathUtf8(name);
        }
        if (const auto mower = setting.find("sweeper"); mower != setting.end() && mower->is_string()) {
            out.sweeper = mower->get<std::string>();
        }
    }
    if (out.sweeper.empty()) out.sweeper = "garden";
    out.props = loadBattleTexture(renderer, visuals / "battle-props.png");
    const auto props = manifest.value("propCrops", Json());
    for (const auto name : {"sun", "stone", "sand", "marsh"}) {
        if (const auto box = crop(props, name, out.props.get())) out.propCrops.emplace(name, *box);
    }
    return out;
}

inline void paintBattleTerrain(SDL_Renderer* renderer, const BattleArtwork& art,
                               const SDL_FRect& box, SDL_Color shade) {
    if (!art.ground) return;
    auto* texture = art.ground.get();
    sdl::require(SDL_SetTextureColorMod(texture, shade.r, shade.g, shade.b), "tint arcade terrain");
    sdl::require(SDL_SetTextureAlphaMod(texture, shade.a), "blend arcade terrain");
    sdl::require(SDL_RenderTexture(renderer, texture, &art.terrainCrop, &box), "draw arcade terrain");
}

} // namespace pvz
