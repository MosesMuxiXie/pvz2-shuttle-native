#pragma once

#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace pvz::reimagined {

enum class Material { wood, bronze, leaf, violet, dark, locked, recess, paper, silver, shadow };

inline constexpr SDL_Color cream{255, 239, 195, 255};
inline constexpr SDL_Color brass{255, 207, 123, 255};
inline constexpr SDL_Color walnutInk{57, 35, 20, 255};

inline SDL_FRect inset(const SDL_FRect& box, float padding) {
    return {box.x + padding, box.y + padding, box.w - 2 * padding, box.h - 2 * padding};
}

inline SDL_Color shade(SDL_Color color, float amount) {
    const auto channel = [amount](Uint8 v) {
        return static_cast<Uint8>(std::clamp(std::lround(v + amount), 0L, 255L));
    };
    return {channel(color.r), channel(color.g), channel(color.b), color.a};
}

inline SDL_Color mix(SDL_Color a, SDL_Color b, float amount) {
    const auto channel = [amount](Uint8 x, Uint8 y) {
        return static_cast<Uint8>(std::lround(x + amount * (y - x)));
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
}

inline sdl::Texture optionalArt(SDL_Renderer* renderer, const std::filesystem::path& file) {
    std::error_code error;
    if (std::filesystem::is_regular_file(file, error)) return sdl::texture(renderer, file);
    return {nullptr, SDL_DestroyTexture};
}

inline void cover(SDL_Renderer* renderer, SDL_Texture* image, const SDL_FRect& bounds, float bias = .5f) {
    if (!image) return;
    float width = 0, height = 0;
    sdl::require(SDL_GetTextureSize(image, &width, &height), "measure scenic artwork");
    const float scale = std::max(bounds.w / width, bounds.h / height);
    const float visibleWidth = bounds.w / scale;
    const float visibleHeight = bounds.h / scale;
    const SDL_FRect crop{(width - visibleWidth) * .5f, (height - visibleHeight) * bias,
                         visibleWidth, visibleHeight};
    sdl::require(SDL_RenderTexture(renderer, image, &crop, &bounds), "paint scenic artwork");
}

inline SDL_FColor renderColor(SDL_Color color) {
    return {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
}

inline void wash(SDL_Renderer* renderer, const SDL_FRect& bounds, SDL_Color topLeft, SDL_Color topRight,
                 SDL_Color bottomLeft, SDL_Color bottomRight) {
    const SDL_Vertex vertices[]{
        {{bounds.x, bounds.y}, renderColor(topLeft), {}},
        {{bounds.x + bounds.w, bounds.y}, renderColor(topRight), {}},
        {{bounds.x, bounds.y + bounds.h}, renderColor(bottomLeft), {}},
        {{bounds.x + bounds.w, bounds.y + bounds.h}, renderColor(bottomRight), {}},
    };
    constexpr int triangles[]{0, 1, 2, 1, 3, 2};
    sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend scenic light");
    sdl::require(SDL_RenderGeometry(renderer, nullptr, vertices, 4, triangles, 6), "draw scenic light");
}

inline void glow(SDL_Renderer* renderer, float x, float y, float radiusX, float radiusY, SDL_Color tint) {
    constexpr int count = 20;
    std::array<SDL_Vertex, count + 1> vertices{};
    std::array<int, count * 3> triangles{};
    const auto color = renderColor(tint);
    vertices[0] = {{x, y}, color, {}};
    for (int i = 0; i < count; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / count;
        vertices[i + 1] = {{x + std::cos(angle) * radiusX, y + std::sin(angle) * radiusY},
                           {color.r, color.g, color.b, 0.f}, {}};
        triangles[i * 3 + 1] = i + 1;
        triangles[i * 3 + 2] = (i + 1) % count + 1;
    }
    sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend reflected light");
    sdl::require(SDL_RenderGeometry(renderer, nullptr, vertices.data(), count + 1, triangles.data(), count * 3),
                 "draw reflected light");
}

class Skin {
  public:
    explicit Skin(SDL_Renderer* renderer) : renderer_(renderer) {}

    void face(const SDL_FRect& box, Material material, float scale = 1) {
        if (box.w < 1 || box.h < 1) return;
        const auto [it, inserted] = textures_.try_emplace(material, nullptr, SDL_DestroyTexture);
        if (inserted) it->second = texture(material);
        // Reduce the cap sizes for short rows and meters so the fixed bevel always fits.
        scale = std::min({scale, box.w / 34, box.h / 34});
        sdl::require(SDL_RenderTexture9Grid(renderer_, it->second.get(), nullptr, 16, 16, 16, 16,
                                            scale, &box), "draw Reimagined surface");
    }

    void tile(const SDL_FRect& box, Material material, float lift = 4, float scale = 1) {
        if (lift > 0) face({box.x - 2, box.y + lift - 1, box.w + 4, box.h + 4}, Material::shadow);
        face(box, material, scale);
    }

    void frame(const SDL_FRect& box, Material interior, float molding = 8) {
        tile(box, Material::wood, 6);
        face(inset(box, molding), interior);
    }

    void button(const SDL_FRect& box, Material material, bool hover = false, bool down = false) {
        auto cap = box;
        if (down) cap.y += 2;
        tile(cap, material, down ? 1.0f : 4.0f);
        if (hover && material != Material::locked) {
            const SDL_FRect shine{cap.x + 13, cap.y + 4, std::max(0.0f, cap.w - 26), 1.5f};
            sdl::require(SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND), "blend button shine");
            sdl::require(SDL_SetRenderDrawColor(renderer_, 255, 238, 184, 166), "color button shine");
            sdl::require(SDL_RenderFillRect(renderer_, &shine), "draw button shine");
        }
    }

    void band(const SDL_FRect& box) {
        tile(box, Material::wood, 4);
    }

    void meter(const SDL_FRect& box, float fraction, bool knob) {
        fraction = std::clamp(fraction, 0.f, 1.f);
        face(box, Material::recess);
        auto fill = inset(box, 3);
        fill.w *= fraction;
        if (fill.w > 0) face(fill, Material::leaf);
        if (knob) {
            const float size = box.h + 6;
            const float x = box.x + size * .5f + (box.w - size) * fraction;
            tile({x - size * .5f, box.y - 3, size, size}, Material::silver, 3);
            face({x - size * .19f, box.y + box.h * .5f - 2, size * .38f, 4}, Material::recess);
        }
    }

  private:
    struct Glaze {
        SDL_Color top, base, bottom, rim;
        float grain;
        bool inset;
    };

    static constexpr int side = 64;
    static constexpr std::array<Glaze, 9> glazes{{
        {{137, 85, 50, 255}, {95, 54, 34, 255}, {66, 35, 24, 255}, {214, 149, 85, 255}, 8, false},
        {{187, 115, 63, 255}, {131, 72, 43, 255}, {93, 46, 36, 255}, {231, 179, 105, 255}, 5, false},
        {{137, 181, 67, 255}, {70, 116, 42, 255}, {38, 72, 36, 255}, {229, 208, 116, 255}, 2, false},
        {{140, 105, 183, 255}, {91, 56, 134, 255}, {57, 40, 93, 255}, {222, 185, 244, 255}, 2, false},
        {{66, 113, 101, 255}, {37, 73, 67, 255}, {21, 46, 47, 255}, {122, 157, 127, 255}, 4, false},
        {{90, 92, 81, 255}, {61, 66, 60, 255}, {38, 43, 41, 255}, {126, 122, 95, 255}, 3, false},
        {{26, 44, 45, 255}, {35, 66, 61, 255}, {52, 81, 66, 255}, {96, 117, 89, 255}, 4, true},
        {{251, 223, 172, 255}, {236, 200, 141, 255}, {211, 166, 107, 255}, {155, 105, 60, 255}, 7, true},
        {{226, 221, 197, 255}, {150, 162, 154, 255}, {82, 101, 104, 255}, {198, 205, 179, 255}, 2, false},
    }};

    sdl::Texture texture(Material material) {
        sdl::Surface pixels(SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        sdl::require(bool(pixels), "create Reimagined surface");
        const bool shadow = material == Material::shadow;
        const auto& glaze = glazes[shadow ? 0 : static_cast<std::size_t>(material)];
        constexpr float radius = 12;
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                const float px = x + .5f - side * .5f, py = y + .5f - side * .5f;
                const float wx = std::abs(px) - (side * .5f - radius - 1);
                const float wy = std::abs(py) - (side * .5f - radius - 1);
                const float edge = radius - std::hypot(std::max(wx, 0.f), std::max(wy, 0.f))
                                   - std::min(std::max(wx, wy), 0.f);
                const bool lit = std::abs(px) > std::abs(py) ? px < 0 : py < 0;
                SDL_Color color{};
                if (shadow) {
                    color = {8, 12, 14, static_cast<Uint8>(162 * std::clamp(edge / 5, 0.f, 1.f))};
                } else {
                    const float blend = static_cast<float>(y) / (side - 1);
                    color = blend < .47f ? mix(glaze.top, glaze.base, blend / .47f)
                                         : mix(glaze.base, glaze.bottom, (blend - .47f) / .53f);
                    const float grain = std::sin(py * .41f + std::sin(px * .15f + py * .04f) * .72f);
                    color = shade(color, glaze.grain * .32f * grain);
                    if (edge < 1.7f) color = shade(glaze.bottom, -23);
                    else if (edge < 4.7f)
                        color = shade(glaze.rim, (lit != glaze.inset) ? 11.f : -50.f);
                    else if (edge < 6.3f) color = shade(color, glaze.inset ? -29.f : 28.f);
                    color.a = static_cast<Uint8>(255 * std::clamp(edge + .35f, 0.f, 1.f));
                }
                sdl::require(SDL_WriteSurfacePixel(pixels.get(), x, y, color.r, color.g, color.b, color.a),
                             "paint Reimagined surface");
            }
        }
        auto result = sdl::texture(renderer_, pixels.get());
        sdl::require(SDL_SetTextureBlendMode(result.get(), SDL_BLENDMODE_BLEND), "blend Reimagined surface");
        return result;
    }

    SDL_Renderer* renderer_;
    std::map<Material, sdl::Texture> textures_;
};

inline void label(TextRenderer& font, float x, float y, int size, SDL_Color color, const std::string& text) {
    font.draw(x, y + 1.5f, size, {25, 25, 19, 220}, text);
    font.draw(x, y, size, color, text);
}

inline void centered(TextRenderer& font, float x, float y, int size, SDL_Color color, const std::string& text) {
    label(font, x - font.width(text, size) * .5f, y, size, color, text);
}

inline void title(TextRenderer& font, float x, float y, int size, const std::string& text) {
    const float thickness = size >= 52 ? 2.5f : 1.2f;
    const SDL_Color outline{59, 33, 20, 255};
    font.draw(x, y + thickness * 2, size, {26, 18, 14, 255}, text);
    font.draw(x - thickness, y, size, outline, text);
    font.draw(x + thickness, y, size, outline, text);
    font.draw(x, y - thickness, size, outline, text);
    font.draw(x, y + thickness, size, outline, text);
    font.draw(x, y, size, cream, text);
}

inline SDL_FPoint pointer(SDL_Renderer* renderer, bool headless) {
    SDL_FPoint point{-1, -1};
    if (headless) return point;
    float x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    if (!SDL_RenderCoordinatesFromWindow(renderer, x, y, &point.x, &point.y)) return {-1, -1};
    return point;
}

} // namespace pvz::reimagined
