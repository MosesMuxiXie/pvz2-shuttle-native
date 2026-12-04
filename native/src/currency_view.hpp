#pragma once

#include "reimagined_ui.hpp"

#include <initializer_list>

namespace pvz::reimagined {

enum class Currency { coins, diamonds, mints };

struct CurrencyAmount {
    Currency currency;
    int amount;
};

namespace detail {

inline void medallion(SDL_Renderer* renderer, float x, float y, float radiusX, float radiusY,
                      SDL_Color light, SDL_Color shade) {
    constexpr int sides = 24;
    std::array<SDL_Vertex, sides + 1> vertices{};
    std::array<int, sides * 3> indices{};
    vertices[0] = {{x, y}, renderColor(mix(light, shade, .4f)), {}};
    for (int i = 0; i < sides; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / sides;
        const float height = std::sin(angle);
        vertices[i + 1] = {{x + radiusX * std::cos(angle), y + radiusY * height},
                           renderColor(mix(light, shade, (height + 1.f) * .5f)), {}};
        indices[i * 3 + 1] = i + 1;
        indices[i * 3 + 2] = (i + 1) % sides + 1;
    }
    sdl::require(SDL_RenderGeometry(renderer, nullptr, vertices.data(), sides + 1,
                                    indices.data(), sides * 3), "draw currency rim");
}

inline void currencyIcon(SDL_Renderer* renderer, float x, float y, Currency currency) {
    if (currency == Currency::diamonds) {
        const SDL_FPoint left{x - 15, y - 4}, upperLeft{x - 8, y - 11}, upperRight{x + 8, y - 11},
                         right{x + 15, y - 4}, base{x, y + 14}, middle{x, y - 3};
        const auto facet = [renderer](SDL_FPoint a, SDL_FPoint b, SDL_FPoint c,
                                      SDL_Color first, SDL_Color second, SDL_Color third) {
            const SDL_Vertex vertices[]{{a, renderColor(first), {}}, {b, renderColor(second), {}},
                                        {c, renderColor(third), {}}};
            sdl::require(SDL_RenderGeometry(renderer, nullptr, vertices, 3, nullptr, 0), "draw diamond facet");
        };
        constexpr SDL_Color glint{231, 249, 255, 255}, ice{124, 226, 249, 255},
                            blue{73, 157, 233, 255}, indigo{101, 87, 174, 255}, shadow{38, 43, 86, 255};
        facet({left.x, left.y + 2}, {right.x, right.y + 2}, {base.x, base.y + 3}, shadow, shadow, shadow);
        facet(left, upperLeft, middle, ice, glint, ice);
        facet(upperLeft, upperRight, middle, glint, ice, ice);
        facet(upperRight, right, middle, ice, blue, ice);
        facet(left, middle, base, blue, ice, indigo);
        facet(middle, right, base, ice, indigo, blue);
        return;
    }
    const bool mint = currency == Currency::mints;
    const auto rim = mint ? SDL_Color{190, 244, 179, 255} : SDL_Color{255, 238, 162, 255};
    const auto wall = mint ? SDL_Color{29, 71, 58, 255} : SDL_Color{114, 61, 30, 255};
    const auto edge = mint ? SDL_Color{74, 143, 111, 255} : SDL_Color{204, 126, 38, 255};
    const auto seal = mint ? SDL_Color{147, 222, 166, 255} : SDL_Color{255, 218, 117, 255};
    medallion(renderer, x, y + 2, 13.f, 14.f, wall, wall);
    medallion(renderer, x, y, 13.f, 13.f, rim, edge);
    medallion(renderer, x, y, 9.3f, 9.3f, edge, rim);
    medallion(renderer, x, y, 6.f, 7.6f, seal, edge);
    medallion(renderer, x - 3, y - 6, 2.6f, 1.3f, rim, rim);
}

} // namespace detail

// `right` is the trailing edge. Centered reward groups use the same chip spacing as wallets.
inline void currencyRow(SDL_Renderer* renderer, TextRenderer& font, Skin& skin, float right, float y,
                        std::initializer_list<CurrencyAmount> amounts, bool centered = false) {
    constexpr float gap = 8.f;
    constexpr int size = 24;
    const auto chipWidth = [&font](int amount) {
        return std::max(86.f, 55.f + font.width(std::to_string(amount), size));
    };
    if (centered && amounts.size() > 0) {
        float width = -gap;
        for (const auto& entry : amounts) width += chipWidth(entry.amount) + gap;
        right += width * .5f;
    }
    for (auto entry = amounts.end(); entry != amounts.begin();) {
        --entry;
        const auto number = std::to_string(entry->amount);
        const float width = chipWidth(entry->amount);
        const float left = right - width;
        skin.tile({left, y, width, 39.f}, Material::bronze, 2.f, .78f);
        skin.face({left + 28.f, y + 4.f, width - 32.f, 31.f}, Material::recess, .65f);
        detail::currencyIcon(renderer, left + 23.f, y + 18.f, entry->currency);
        label(font, right - 12.f - font.width(number, size), y + 3.f, size, cream, number);
        right = left - gap;
    }
}

} // namespace pvz::reimagined
