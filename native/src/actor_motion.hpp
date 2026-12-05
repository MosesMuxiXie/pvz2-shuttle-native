#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace pvz {

enum class ActorMotionStyle { snap, lob, bloom, brace, stride, biter, heavy, ranged };

struct ActorMotionProfile {
    ActorMotionStyle style;
    float phase;
    float pace;
    bool plant;
};

inline ActorMotionProfile actorMotionProfile(bool plant, std::string_view id, std::string_view family = {}) {
    using enum ActorMotionStyle;
    const auto has = [id](std::string_view token) { return id.find(token) != std::string_view::npos; };
    ActorMotionStyle style = stride;
    if (plant) {
        if (has("chomp") || has("snapdragon") || has("bonk") || family == "melee" || family == "bite")
            style = biter;
        else if (id == "akee" || has("mortar") || has("pult") || family == "lob" || family == "catapult")
            style = lob;
        else if (id == "aloes" || has("sunflower") || has("sunshroom") || family == "produce" || family == "sun")
            style = bloom;
        else if (has("wallnut") || has("tallnut") || has("endurian") || family == "wall" ||
                 family == "shield" || family == "support" || family == "trap")
            style = brace;
        else
            style = snap;
    } else if (has("garg") || has("mech") || has("armor") || has("bucket") || family == "heavy") {
        style = heavy;
    } else if (id == "zombotany_wintermelon") {
        style = lob;
    } else if (id == "zombotany_draftodil") {
        style = bloom;
    } else if (has("zombotany_") || has("wizard") || has("octo") || has("sorcer") || family == "ranged") {
        style = ranged;
    } else if (id == "modern_superfanimp" || has("weasel") || has("dog") || has("raptor") || family == "biter") {
        style = biter;
    }
    std::uint32_t hash = 2166136261u;
    for (const char ch : id) hash = (hash ^ static_cast<unsigned char>(ch)) * 16777619u;
    return {style, static_cast<float>(hash % 360u) * .0174532925f,
            .89f + static_cast<float>((hash >> 16) % 23u) * .01f, plant};
}

struct MotionOffset { float x, y; };

class ActorMotion {
  public:
    ActorMotion(ActorMotionProfile profile, float seconds, float effort, bool walking, float hit = 0,
                bool animated = true)
        : profile_(profile), drive_(std::clamp(effort, 0.f, 1.f)),
          hit_(std::clamp(hit, 0.f, 1.f)), walking_(walking && !profile.plant) {
        if (animated) {
            const float cadence = profile.plant ? 3.4f : profile.style == ActorMotionStyle::heavy ? 6.3f : 9.f;
            const float phase = seconds * cadence * profile.pace + profile.phase;
            swing_ = std::sin(phase);
            breath_ = std::cos(phase);
        }
    }

    MotionOffset offset(float u, float v, float footU) const {
        const float flex = std::max(0.f, (.90f - v) / .90f);
        const float head = flex * flex;
        const float side = u - footU;
        const float facing = profile_.plant ? 1.f : -1.f;
        MotionOffset out{side * .035f * swing_ * flex, breath_ * .012f * flex};
        using enum ActorMotionStyle;
        switch (profile_.style) {
            case snap:
                out.x += (.038f * swing_ - .140f * drive_) * facing * head;
                out.y += .041f * drive_ * flex;
                break;
            case lob:
                out.x += (.041f * swing_ + drive_ * (.20f * drive_ - .11f)) * facing * head;
                out.y -= .090f * drive_ * head + .015f * drive_ * flex;
                break;
            case bloom:
                out.x += side * (.044f * breath_ + .155f * drive_) * flex;
                out.y -= (.030f * breath_ + .076f * drive_) * flex;
                break;
            case brace:
                out.x += (.012f * swing_ * facing + side * .18f * drive_) * flex;
                out.y += (.018f * breath_ + .082f * drive_) * flex;
                break;
            case stride:
                out.x += (.051f * swing_ + .18f * drive_) * facing * head;
                out.y += .054f * drive_ * flex;
                break;
            case biter:
                out.x += (.044f * swing_ * head + .21f * drive_ * (flex - .35f * head)) * facing;
                out.y += drive_ * (.12f * head - .022f * flex);
                break;
            case heavy:
                out.x += (.021f * swing_ + .13f * drive_) * facing * head;
                out.y += (.025f * std::abs(swing_) + .081f * drive_) * flex;
                break;
            case ranged:
                out.x += (.021f * swing_ - .16f * drive_) * facing * head;
                out.y -= .078f * drive_ * head;
                break;
        }
        if (walking_) {
            const float gait = profile_.style == heavy ? .55f : 1.f;
            const float shin = std::max(0.f, (v - .62f) / .38f);
            const float step = swing_ * side * shin * gait;
            out.x += step * .15f;
            out.y -= std::max(0.f, step) * .13f;
        }
        out.x -= hit_ * .10f * facing * head;
        out.y += hit_ * .049f * flex;
        return out;
    }

  private:
    ActorMotionProfile profile_;
    float drive_, hit_;
    bool walking_;
    float swing_ = 0, breath_ = 0;
};

// y interpolates from the actor's head to the lawn at the release location.
struct EquipmentFall { float x, y, angle; };

inline EquipmentFall equipmentFall(float elapsed, bool metal) {
    const float t = std::clamp(elapsed / (metal ? .68f : .83f), 0.f, 1.f);
    return {(metal ? .26f : .43f) * t, t * t - .33f * t * (1 - t),
            (metal ? 2.8f : 5.1f) * t};
}

} // namespace pvz
