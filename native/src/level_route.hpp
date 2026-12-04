#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace pvz {

class LevelRoute {
public:
    static constexpr int levelsPerPage = 7;
    static constexpr float interval = 117.f;

    explicit LevelRoute(int count) : last_(std::max(0, count - 1)) {}

    SDL_FPoint node(int index) const {
        constexpr std::array heights{342.f, 406.f, 352.f, 267.f, 241.f, 312.f,
                                     378.f, 412.f, 351.f, 286.f, 254.f, 305.f};
        return {origin + interval * static_cast<float>(index) - camera_,
                heights[static_cast<std::size_t>(index) % heights.size()]};
    }

    int selected() const { return selected_; }
    int focused() const { return dragging_ ? dragSelection() : selected_; }
    void select(int index) {
        selected_ = std::clamp(index, 0, last_);
        const float target = destination();
        camera_ = std::clamp(camera_, target - 3.f * interval, target + 3.f * interval);
    }

    void step(float milliseconds, bool snap = false) {
        if (dragging_) return;
        const float target = destination();
        camera_ = snap || std::abs(camera_ - target) < .05f ? target :
            std::lerp(camera_, target, 1.f - std::exp(-std::min(milliseconds, 120.f) / 90.f));
    }

    void beginDrag(float x) {
        start_ = x;
        startCamera_ = camera_;
        dragging_ = false;
    }
    void dragTo(float x) {
        const float distance = start_ - x;
        if (!dragging_ && std::abs(distance) < 13.f) return;
        dragging_ = true;
        camera_ = std::clamp(startCamera_ + distance, 0.f, limit());
    }
    bool endDrag(float x) {
        dragTo(x);
        if (!dragging_) return false;
        const float travel = start_ - x;
        int next = dragSelection();
        if (next == selected_ && std::abs(travel) >= 55.f && std::abs(camera_ - startCamera_) >= 1.f)
            next += travel > 0.f ? 1 : -1;
        select(next);
        cancelDrag();
        return true;
    }
    void cancelDrag() { dragging_ = false; }

private:
    static constexpr float origin = 392.f;
    float limit() const { return std::max(0.f, origin + interval * static_cast<float>(last_) - 1040.f); }
    float destination() const { return std::min(limit(), interval * static_cast<float>(selected_)); }
    int dragSelection() const {
        return std::clamp(selected_ + static_cast<int>(std::lround((camera_ - startCamera_) / interval)), 0, last_);
    }

    int last_;
    int selected_ = 0;
    float camera_ = 0.f;
    float start_ = 0.f;
    float startCamera_ = 0.f;
    bool dragging_ = false;
};

} // namespace pvz
