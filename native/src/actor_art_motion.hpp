#pragma once

#include "actor_motion.hpp"
#include "actor_view.hpp"

#include <array>

namespace pvz {

struct ActorArtAnchors {
    SDL_FPoint head;
    bool integratedArmor = false;
};

inline bool drawActorArt(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect& crop,
                         float foot, const ActorPose& pose, float scale, float angle,
                         const ActorMotion& motion, SDL_FPoint head, ActorArtAnchors* anchors = nullptr) {
    float sheetWidth = 0, sheetHeight = 0;
    if (!SDL_GetTextureSize(texture, &sheetWidth, &sheetHeight)) return false;
    static constexpr std::array vertical{0.f, .20f, .40f, .60f, .76f, .88f, .94f, 1.f};
    static constexpr std::array horizontal{0.f, .2f, .4f, .6f, .8f, 1.f};
    constexpr int columns = static_cast<int>(horizontal.size());
    const float footU = foot / crop.w;
    const float width = crop.w * scale;
    const float height = crop.h * scale;
    const float fade = std::clamp(pose.alpha, 0.f, 1.f);
    const float fall = fade < .999f ? angle * SDL_PI_F / 180.f : 0.f;
    const float cosine = std::cos(fall), sine = std::sin(fall);
    const auto place = [&](float u, float v) -> SDL_FPoint {
        const auto offset = motion.offset(u, v, footU);
        const float flex = std::max(0.f, (.90f - v) / .90f);
        float x = width * (u - footU) + height * offset.x;
        const float y = height * (v - 1 + offset.y);
        if (fall == 0) x += height * (angle / 180.f) * flex * flex * .35f;
        if (pose.flip) x = -x;
        return {pose.x + x * cosine - y * sine, pose.y + x * sine + y * cosine};
    };

    std::array<SDL_Vertex, horizontal.size() * vertical.size()> mesh{};
    for (std::size_t row = 0; row < vertical.size(); ++row) {
        const float v = vertical[row];
        for (std::size_t column = 0; column < horizontal.size(); ++column) {
            const float u = horizontal[column];
            const float screenU = pose.flip ? 1 - u : u;
            const float light = .86f + .12f * (1 - screenU);
            mesh[row * columns + column] = {place(u, v),
                {light * pose.tint.r / 255.f, light * pose.tint.g / 255.f, light * pose.tint.b / 255.f,
                 fade * pose.tint.a / 255.f},
                {(crop.x + u * crop.w) / sheetWidth, (crop.y + v * crop.h) / sheetHeight}};
        }
    }
    static constexpr auto faces = [] {
        std::array<int, (columns - 1) * (vertical.size() - 1) * 6> indices{};
        std::size_t index = 0;
        for (int row = 0; row < static_cast<int>(vertical.size()) - 1; ++row) {
            for (int column = 0; column < columns - 1; ++column) {
                const int left = row * columns + column;
                for (int vertex : {left, left + 1, left + columns + 1, left, left + columns + 1, left + columns})
                    indices[index++] = vertex;
            }
        }
        return indices;
    }();
    if (anchors) {
        // Match the triangle's interpolation so the head pin follows the textured pixel exactly.
        const auto col = std::clamp<std::ptrdiff_t>(std::upper_bound(horizontal.begin(), horizontal.end(), head.x) -
                                                 horizontal.begin() - 1, 0, columns - 2);
        const auto row = std::clamp<std::ptrdiff_t>(std::upper_bound(vertical.begin(), vertical.end(), head.y) -
                                                 vertical.begin() - 1, 0, vertical.size() - 2);
        const float u = (head.x - horizontal[col]) / (horizontal[col + 1] - horizontal[col]);
        const float v = (head.y - vertical[row]) / (vertical[row + 1] - vertical[row]);
        const auto a = mesh[row * columns + col].position;
        const auto b = mesh[(row + 1) * columns + col + 1].position;
        const auto c = v > u ? mesh[(row + 1) * columns + col].position : mesh[row * columns + col + 1].position;
        anchors->head = {a.x * (1 - std::max(u, v)) + b.x * std::min(u, v) + c.x * std::abs(u - v),
                         a.y * (1 - std::max(u, v)) + b.y * std::min(u, v) + c.y * std::abs(u - v)};
    }
    return SDL_RenderGeometry(renderer, texture, mesh.data(), static_cast<int>(mesh.size()),
                              faces.data(), static_cast<int>(faces.size()));
}

} // namespace pvz
