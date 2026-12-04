#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <span>
#include <string>
#include <string_view>

namespace pvz {

enum class ProjectileArtStyle { seed, pelt, crystal, drop, spark, ember, gust };

inline ProjectileArtStyle projectileArtStyle(std::string_view projectile, std::string_view element, bool lobbed) {
    using enum ProjectileArtStyle;
    std::string name(projectile);
    std::transform(name.begin(), name.end(), name.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    const auto has = [&name](std::string_view pattern) { return name.find(pattern) != std::string::npos; };
    if (lobbed) return pelt;
    if (element == "ice" || has("icepea") || has("snow") || has("iceball")) return crystal;
    if (element == "water" || has("lotus") || has("bubble")) return drop;
    if (element == "thunder" || has("lightning") || has("electric")) return spark;
    if (element == "fire" || has("firepea") || has("flame")) return ember;
    if (element == "wind" || has("gust") || has("breath")) return gust;
    return seed;
}

inline std::span<const SDL_FPoint> projectileContour(ProjectileArtStyle style) {
    static constexpr SDL_FPoint seedShape[]{{1, 0}, {.70f, -.67f}, {0, -.82f}, {-.68f, -.60f},
                                      {-.92f, 0}, {-.61f, .68f}, {.08f, .84f}, {.72f, .53f}};
    static constexpr SDL_FPoint peltShape[]{{1, -.16f}, {.67f, -.76f}, {-.12f, -.94f}, {-.84f, -.45f},
                                      {-1, .18f}, {-.43f, .81f}, {.39f, .78f}, {.95f, .48f}};
    static constexpr SDL_FPoint crystalShape[]{{1.25f, -.05f}, {.40f, -.86f}, {-.30f, -.70f}, {-1.25f, .04f},
                                         {-.59f, .77f}, {.31f, .65f}};
    static constexpr SDL_FPoint dropShape[]{{1.13f, 0}, {.84f, -.63f}, {.27f, -.72f}, {-1.40f, -.06f},
                                      {.18f, .72f}, {.78f, .61f}};
    static constexpr SDL_FPoint sparkShape[]{{1.41f, -.23f}, {.19f, -.68f}, {-.13f, -.35f}, {-1.13f, -.20f},
                                       {-.46f, .14f}, {-1.28f, .61f}, {-.08f, .52f}, {.39f, .74f}};
    static constexpr SDL_FPoint emberShape[]{{1.16f, -.04f}, {.57f, -.71f}, {-.30f, -.58f}, {-1.37f, -.51f},
                                       {-.77f, -.03f}, {-1.25f, .48f}, {.28f, .76f}, {.88f, .47f}};
    static constexpr SDL_FPoint gustShape[]{{1.15f, -.10f}, {.59f, -.76f}, {-.80f, -.81f}, {-.43f, -.26f},
                                      {-1.05f, .27f}, {-.11f, .75f}, {.82f, .56f}};
    using enum ProjectileArtStyle;
    switch (style) {
        case pelt: return peltShape;
        case crystal: return crystalShape;
        case drop: return dropShape;
        case spark: return sparkShape;
        case ember: return emberShape;
        case gust: return gustShape;
        default: return seedShape;
    }
}

inline SDL_Color projectileArtColor(ProjectileArtStyle style, SDL_Color fallback) {
    using enum ProjectileArtStyle;
    switch (style) {
        case crystal: return {147, 222, 255, 255};
        case drop: return {98, 191, 248, 255};
        case spark: return {251, 222, 130, 255};
        case ember: return {252, 152, 77, 255};
        case gust: return {166, 232, 192, 255};
        default: return fallback;
    }
}

inline bool drawProjectileArt(SDL_Renderer* renderer, ProjectileArtStyle style, SDL_FPoint at,
                             float size, float angle, SDL_Color tone) {
    const auto shape = projectileContour(style);
    std::array<SDL_Vertex, 9> vertices{};
    std::array<int, 24> indices{};
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const auto place = [&](SDL_FPoint p) {
        return SDL_FPoint{at.x + (p.x * cosine - p.y * sine) * size,
                          at.y + (p.x * sine + p.y * cosine) * size};
    };
    const auto lightColor = [tone](float shade, float shine) {
        const auto channel = [=](Uint8 c) { return std::lerp(static_cast<float>(c) * shade / 255.f, 1.f, shine); };
        return SDL_FColor{channel(tone.r), channel(tone.g), channel(tone.b), tone.a / 255.f};
    };
    vertices[0] = {place({.25f, -.28f}), lightColor(1.0f, .62f), {}};
    for (std::size_t i = 0; i < shape.size(); ++i) {
        const float shade = shape[i].y < 0 ? .90f : .52f;
        vertices[i + 1] = {place(shape[i]), lightColor(shade, .04f), {}};
        indices[i * 3 + 1] = static_cast<int>(i + 1);
        indices[i * 3 + 2] = static_cast<int>((i + 1) % shape.size() + 1);
    }
    return SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(shape.size() + 1),
                              indices.data(), static_cast<int>(shape.size() * 3));
}

} // namespace pvz
