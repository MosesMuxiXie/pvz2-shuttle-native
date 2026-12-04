#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace pvz {

class WorldCarousel {
public:
    static constexpr float spacing = 280.f;

    explicit WorldCarousel(int worlds, int initial = 0)
        : last_(std::max(0, worlds - 1)), selected_(std::clamp(initial, 0, last_)),
          position_(static_cast<float>(selected_)) {}

    int selected() const { return selected_; }
    int focused() const { return dragged_ ? static_cast<int>(std::lround(position_)) : selected_; }
    float position() const { return position_; }

    void select(int index) {
        selected_ = std::clamp(index, 0, last_);
        const float goal = static_cast<float>(selected_);
        position_ = std::clamp(position_, goal - 2.25f, goal + 2.25f);
    }
    void move(int distance) { select(selected_ + distance); }
    void step(float elapsedMs, bool snap = false) {
        if (dragged_) return;
        const float goal = static_cast<float>(selected_);
        position_ = snap || std::abs(position_ - goal) < .001f ? goal :
            std::lerp(position_, goal, 1.f - std::exp(-std::clamp(elapsedMs, 0.f, 140.f) / 80.f));
    }

    SDL_FRect portrait(int index, float seconds = 0.f) const {
        const float offset = static_cast<float>(index) - position_;
        const float distance = std::abs(offset);
        const float scale = 1.f / (1.f + .52f * distance * distance);
        const float width = 420.f * scale;
        const float height = 380.f * scale;
        const float x = 640.f + spacing * offset;
        const float floatY = (std::sin(seconds * 1.85f + index * .71f) - std::sin(index * .71f)) * 2.5f;
        const float y = 266.f + 36.f * std::min(distance, 2.f) + floatY * scale;
        return {x - width * .5f, y - height * .5f, width, height};
    }

    void beginDrag(float x) {
        pressed_ = true;
        dragged_ = false;
        dragStart_ = x;
        dragPosition_ = position_;
    }
    void dragTo(float x) {
        if (!pressed_) return;
        const float travel = dragStart_ - x;
        if (std::abs(travel) < 12.f && !dragged_) return;
        dragged_ = true;
        position_ = std::clamp(dragPosition_ + travel / spacing, 0.f, static_cast<float>(last_));
    }
    bool endDrag(float x) {
        dragTo(x);
        const bool moved = dragged_;
        if (moved) {
            int next = static_cast<int>(std::lround(position_));
            const float travel = dragStart_ - x;
            if (next == selected_ && std::abs(travel) >= 52.f) next += travel > 0 ? 1 : -1;
            select(next);
        }
        cancelDrag();
        return moved;
    }
    void cancelDrag() {
        pressed_ = false;
        dragged_ = false;
    }

private:
    int last_;
    int selected_;
    float position_;
    float dragStart_ = 0.f;
    float dragPosition_ = 0.f;
    bool pressed_ = false;
    bool dragged_ = false;
};

} // namespace pvz
