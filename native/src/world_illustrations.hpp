#pragma once

#include "reimagined_ui.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace pvz {

class WorldIllustrations {
public:
    WorldIllustrations(SDL_Renderer* renderer, std::filesystem::path root)
        : renderer_(renderer), root_(std::move(root)) {}

    static std::size_t indexOf(std::string_view world) {
        return static_cast<std::size_t>(std::find(ids.begin(), ids.end(), world) - ids.begin());
    }

    bool draw(std::string_view world, const SDL_FRect& bounds, Uint8 opacity) {
        const auto index = indexOf(world);
        if (index == ids.size()) return false;
        auto& sheet = sheets_[index / 9];
        if (!sheet) {
            auto art = reimagined::optionalArt(renderer_, root_ / ("worlds-" + std::to_string(index / 9 + 1) + ".png"));
            if (art) sdl::require(SDL_SetTextureBlendMode(art.get(), SDL_BLENDMODE_BLEND), "blend world artwork");
            sheet.emplace(std::move(art));
        }
        auto* atlas = sheet->get();
        if (!atlas) return false;
        float width = 0, height = 0;
        sdl::require(SDL_GetTextureSize(atlas, &width, &height), "measure world atlas");
        const auto cell = index % 9;
        const SDL_FRect source{width * (cell % 3) / 3.f + 1.f, height * (cell / 3) / 3.f + 1.f,
                               width / 3.f - 2.f, height / 3.f - 2.f};
        sdl::require(SDL_SetTextureAlphaMod(atlas, opacity) &&
                     SDL_RenderTexture(renderer_, atlas, &source, &bounds) &&
                     SDL_SetTextureAlphaMod(atlas, 255), "draw world illustration");
        return true;
    }

private:
    static constexpr std::array<std::string_view, 26> ids{
        "frontyard", "egypt", "pirate", "cowboy", "future", "dark", "beach", "lostcity", "iceage",
        "kongfu", "dino", "eighties", "modern", "sky", "chinesegarden", "heian", "fairy", "mausoleum",
        "steam", "memorytour", "losantosvice", "lunarrainbowmarket", "renai", "muji", "carnival", "plantagenet",
    };
    SDL_Renderer* renderer_;
    std::filesystem::path root_;
    std::array<std::optional<sdl::Texture>, 3> sheets_;
};

} // namespace pvz
