#include "battle_view.hpp"
#include "battle_art.hpp"
#include "actor_view.hpp"
#include "assets.hpp"
#include "audio/audio_runtime.hpp"
#include "content/model.hpp" // the pack lookups need the complete ContentPack, not catalog.hpp's fwd decl
#include "currency_view.hpp"
#include "dedicated_art.hpp"
#include "portrait_atlas.hpp"
#include "offline_trials.hpp"
#include "battle_setup.hpp"
#include "drag_plant.hpp"    // T50: drag-to-plant state machine (SDL-free, unit tested)
#include "engine/armor.hpp"  // S5.11: armor layer -> gear armature
#include "loc.hpp"
#include "projectile_art.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace pvz {
namespace {
// The stage table supplies per-world board coordinates. These defaults frame the front garden.
constexpr float kBoardX = 190, kBoardY = 120, kCellW = 100, kCellH = 100;
constexpr float kDeckLeft = 150, kDeckRight = 738;
constexpr float kActorTop = 112, kBoardTop = 157, kBoardBottom = 649;
constexpr SDL_FRect kTidePumpButton{18, 112, 144, 34};
constexpr std::uint64_t kAttackTicks = 18;
constexpr float kPoseFadeTicks = 5;
constexpr std::uint64_t kExitTicks = 22;
constexpr std::uint64_t kPickupTossTicks = 24;
enum class LawnTool { none, food, fusion, ice, gust, shock };
struct ToolButton {
    LawnTool tool;
    SDL_Keycode key;
    const char* shortcut;
    const char* label;
    const char* item;
    const char* targetHint;
};
constexpr std::array kTools{
    ToolButton{LawnTool::food, SDLK_E, "E", "能量叶", "", "点击植物使用能量叶。"},
    ToolButton{LawnTool::fusion, SDLK_F, "F", "融合", "", "选择两株相邻的植物进行融合。"},
    ToolButton{LawnTool::ice, SDLK_Z, "Z", "凝冰", "ice_charge", "点击一只地面敌人，冻结 4 秒。"},
    ToolButton{LawnTool::gust, SDLK_X, "X", "风推", "gust_charge", "点击一只地面普通敌人，推远两格。"},
    ToolButton{LawnTool::shock, SDLK_C, "C", "电击", "shock_charge", "点击一只地面敌人，造成 300 点伤害。"},
};

SDL_FRect toolBounds(std::size_t index) {
    return {714.0f + 110.0f * static_cast<float>(index), 668, 104, 45};
}
// Crops inside the original atlas shipped under content/visuals.
constexpr SDL_FRect kKilnArt{109, 78, 490, 437};
constexpr SDL_FRect kSucculentArt{739, 57, 405, 464};
constexpr SDL_FRect kIntruderArt{96, 568, 425, 586};
constexpr SDL_FRect kSweeperArt{633, 697, 582, 432};
constexpr SDL_FRect kTrolleyArt{25, 98, 1725, 740};
const SDL_Color cream{244, 236, 205, 255};
const SDL_Color ink{26, 32, 26, 255};
const SDL_Color leaf{126, 196, 108, 255};
const SDL_Color gold{255, 214, 92, 255};
constexpr SDL_FRect kSunHudIcon{19, 24, 54, 54};

enum class PickupKind { sun, energyLeaf };

struct VisiblePickup {
    engine::EntityId id;
    PickupKind kind;
    SDL_FPoint center;
    float radius;

    bool contains(SDL_FPoint point) const {
        const float dx = point.x - center.x;
        const float dy = point.y - center.y;
        const float hitRadius = radius + 3.f;
        return dx * dx + dy * dy <= hitRadius * hitRadius;
    }
};

struct CollectedPickup {
    PickupKind kind;
    SDL_FPoint origin;
    float radius;
    std::uint64_t tick;
};

struct ArmorDropOrigin {
    SDL_FPoint head;
    float groundY;
};

enum class BossEffect { shell, flame, beam, wind, frost, water, movement, leap, drop, portal, supply, rally };

struct BossCue {
    std::string_view name;
    BossEffect effect;
    SDL_Color color;
};

BossCue bossCue(std::string_view action) {
    using enum BossEffect;
    static constexpr std::pair<std::string_view, BossCue> cues[] = {
        {"ZombieDropActionDefinition", {"投放补给", supply, {153, 241, 159, 255}}},
        {"ZombieDropZombiesOnBoardActionDefinition", {"空投援军", drop, {224, 181, 118, 255}}},
        {"ZombieGridItemSpawnActionDefinition", {"布置障碍", drop, {228, 192, 129, 255}}},
        {"ZombossBeachDiveActionDefinition", {"潜水突袭", water, {105, 220, 239, 255}}},
        {"ZombossCarpImpActionDefinition", {"鱼跃突袭", water, {116, 184, 247, 255}}},
        {"ZombossDarkFireBreathActionDefinition", {"烈焰吐息", flame, {250, 155, 74, 255}}},
        {"ZombossDarkLobFireballsActionDefinition", {"火球抛射", flame, {253, 121, 80, 255}}},
        {"ZombossDarkWalkActionDefinition", {"换道", movement, {231, 165, 114, 255}}},
        {"ZombossDinoLaserActionDefinition", {"贯穿光束", beam, {249, 113, 175, 255}}},
        {"ZombossDinoWalkActionDefinition", {"换道", movement, {202, 198, 153, 255}}},
        {"ZombossDropSandbagActionDefinition", {"空投沙袋", drop, {240, 202, 141, 255}}},
        {"ZombossDropZombieActionDefinition", {"投放援军", drop, {214, 192, 131, 255}}},
        {"ZombossEightiesDropSpeakerActionDefinition", {"架设音箱", drop, {215, 141, 243, 255}}},
        {"ZombossEightiesFireSpeakerRayActionDefinition", {"共振声束", beam, {181, 147, 250, 255}}},
        {"ZombossFanPullActionDefinition", {"强风牵引", wind, {145, 221, 205, 255}}},
        {"ZombossFireActionDefinition", {"火箭齐射", shell, {251, 168, 77, 255}}},
        {"ZombossFreezingWindRowActionDefinition", {"冰风", frost, {163, 228, 255, 255}}},
        {"ZombossGoonBlowActionDefinition", {"阵风", wind, {183, 224, 167, 255}}},
        {"ZombossGoonJumpActionDefinition", {"跃击", leap, {249, 201, 100, 255}}},
        {"ZombossGoonRushActionDefinition", {"冲锋", movement, {254, 128, 89, 255}}},
        {"ZombossGoonShootActionDefinition", {"连续散射", shell, {254, 222, 132, 255}}},
        {"ZombossGoonWalkActionDefinition", {"换道", movement, {228, 189, 148, 255}}},
        {"ZombossImpCannonActionDefinition", {"发射援军", shell, {211, 181, 126, 255}}},
        {"ZombossMausoleumHowlingActionDefinition", {"号令提速", rally, {238, 166, 115, 255}}},
        {"ZombossMausoleumJadeSealActionDefinition", {"玉印封锁", drop, {139, 240, 190, 255}}},
        {"ZombossMausoleumOrbActionDefinition", {"追踪灵珠", portal, {200, 166, 255, 255}}},
        {"ZombossRushActionDefinition", {"冲锋", movement, {254, 140, 91, 255}}},
        {"ZombossSharkMinionAttackActionDefinition", {"激流突袭", water, {103, 196, 238, 255}}},
        {"ZombossSpawnActionDefinition", {"投放援军", portal, {194, 202, 123, 255}}},
        {"ZombossSpawnDinoActionDefinition", {"恐龙支援", rally, {232, 200, 107, 255}}},
        {"ZombossSpawnGlacierColumnActionDefinition", {"冰柱封路", frost, {140, 205, 255, 255}}},
        {"ZombossSummonActionDefinition", {"召集援军", portal, {169, 221, 135, 255}}},
        {"ZombossWalkActionDefinition", {"换道", movement, {220, 202, 160, 255}}},
        {"ZombossWallSummonActionDefinition", {"筑墙", drop, {199, 207, 144, 255}}},
    };
    for (const auto& [id, cue] : cues)
        if (id == action) return cue;
    return {"领主", rally, {255, 214, 92, 255}};
}

float bossProgress(const engine::BossState& boss) {
    if (boss.phaseTotalTicks == 0) return 0;
    return static_cast<float>(boss.phaseElapsedTicks) / static_cast<float>(boss.phaseTotalTicks);
}

std::string challengeHint(const engine::World& world) {
    const auto progress = world.challengeProgress();
    const auto score = [&] { return std::to_string(progress.current) + " / " + std::to_string(progress.target); };
    switch (progress.mode) {
        case engine::ChallengeMode::courier: return "运送植物到终点 " + score();
        case engine::ChallengeMode::duel:
            return "限时擂台 " + score() + " · 剩余 " + std::to_string((progress.remainingTicks + 59) / 60) + " 秒";
        case engine::ChallengeMode::guard: return "守住红线";
        case engine::ChallengeMode::outsize: return world.outsizeScale() < 1 ? "疾行小队" : "重装部队";
        case engine::ChallengeMode::constellation: return "守住标记格 " + score();
        case engine::ChallengeMode::nursery: return "标记格扎根 8 秒 · " + score();
        case engine::ChallengeMode::none: break;
    }
    if (world.columnGoal() > 0)
        return "同列种满三行 · " + std::to_string(world.columnRelays()) + " / " +
               std::to_string(world.columnGoal());
    return {};
}

void color(SDL_Renderer* r, Uint8 red, Uint8 green, Uint8 blue, Uint8 alpha = 255) {
    sdl::require(SDL_SetRenderDrawColor(r, red, green, blue, alpha), "set battle color");
}
void rect(SDL_Renderer* r, float x, float y, float w, float h, SDL_Color tint) {
    color(r, tint.r, tint.g, tint.b, tint.a);
    const SDL_FRect box{x, y, w, h};
    sdl::require(SDL_RenderFillRect(r, &box), "draw battle rectangle");
}
void circle(SDL_Renderer* r, float x, float y, int radius, SDL_Color tint) {
    color(r, tint.r, tint.g, tint.b, tint.a);
    for (int dy = -radius; dy <= radius; ++dy) {
        const auto dx = std::sqrt(static_cast<float>(radius * radius - dy * dy));
        sdl::require(SDL_RenderLine(r, x - dx, y + static_cast<float>(dy), x + dx,
                                    y + static_cast<float>(dy)),
                     "draw battle circle");
    }
}
void groundShadow(SDL_Renderer* renderer, float x, float y, float radius, SDL_Color tint) {
    color(renderer, tint.r, tint.g, tint.b, tint.a);
    for (int row = -5; row <= 5; ++row) {
        const float span = radius * std::sqrt(std::max(0.f, 1.f - row * row / 30.f));
        const float line = y + static_cast<float>(row);
        sdl::require(SDL_RenderLine(renderer, x - span, line, x + span, line), "draw actor shadow");
    }
}

void actorShadow(SDL_Renderer* renderer, float x, float y, float radius, float lift, bool wet) {
    const float strength = 1 - .72f * std::clamp(lift / 60, 0.f, 1.f);
    const auto opacity = [strength](int base) { return static_cast<Uint8>(base * strength); };
    const SDL_Color tone = wet ? SDL_Color{17, 44, 60, 0} : SDL_Color{19, 29, 17, 0};
    groundShadow(renderer, x + 9 + lift * .18f, y + 3, radius * 1.17f,
                 {tone.r, tone.g, tone.b, opacity(40)});
    groundShadow(renderer, x + 3 + lift * .10f, y + 1, radius * .82f,
                 {tone.r, tone.g, tone.b, opacity(73)});
    groundShadow(renderer, x + lift * .04f, y - 1, radius * .47f,
                 {tone.r, tone.g, tone.b, opacity(92)});
}

std::map<engine::EntityId, float> crowdOffsets(const std::vector<engine::ZombieView>& zombies, float width) {
    std::vector<const engine::ZombieView*> ordinary;
    for (const auto& z : zombies)
        if (z.visible && z.hp > 0 && z.family != "boss") ordinary.push_back(&z);
    std::sort(ordinary.begin(), ordinary.end(), [](const auto* a, const auto* b) {
        return std::tie(a->row, a->x, a->id) < std::tie(b->row, b->x, b->id);
    });
    std::map<engine::EntityId, float> result;
    for (std::size_t i = 1; i < ordinary.size(); ++i) {
        const auto& left = *ordinary[i - 1];
        const auto& right = *ordinary[i];
        if (left.row != right.row) continue;
        const float spread = .20f * width *
            std::clamp(1.f - static_cast<float>(right.x - left.x) / .30f, 0.f, 1.f);
        if (spread <= 0) continue;
        result[left.id] = std::clamp(result[left.id] - spread, -.32f * width, .32f * width);
        result[right.id] = std::clamp(result[right.id] + spread, -.32f * width, .32f * width);
    }
    return result;
}

SDL_Color projectileTint(std::string_view element, std::string_view attack = {}) {
    if (element == "fire") return {252, 152, 77, 255};
    if (element == "ice" || attack == "frost_lob") return {145, 224, 255, 255};
    if (element == "thunder" || attack == "reed_chain") return {241, 222, 134, 255};
    if (element == "water" || attack == "lotus_drop") return {98, 191, 248, 255};
    if (element == "wind" || attack == "draft_gust") return {166, 232, 192, 255};
    return {161, 232, 95, 255};
}

struct ShotFlight {
    engine::Trajectory trajectory;
    float row, launchX, launchYRows, landX;

    bool lobbed() const {
        return trajectory == engine::Trajectory::arc || trajectory == engine::Trajectory::drop;
    }

    float heightAt(float column, float boardY, float cellH, float top, float bottom) const {
        const float laneY = boardY + (row + .62f) * cellH;
        const float muzzle = std::clamp(laneY + launchYRows * cellH - 24.f, top, bottom);
        if (!lobbed()) return muzzle;
        const float phase = std::clamp((column - launchX) / std::max(.01f, landX - launchX), 0.f, 1.f);
        const float arc = trajectory == engine::Trajectory::drop
            ? cellH * 1.25f * (1 - phase * phase)
            : cellH * 2.4f * phase * (1 - phase);
        return std::max(top, std::lerp(muzzle, laneY, phase) - arc);
    }
};

void impactFlare(SDL_Renderer* r, float x, float y, float progress, float spread, SDL_Color tint) {
    tint.a = static_cast<Uint8>(220 * (1 - progress));
    const float radius = spread * (.25f + .75f * progress);
    for (int i = 0; i < 7; ++i) {
        const float angle = static_cast<float>(i) * 6.2831853f / 7 + progress;
        const float distance = radius * (i % 2 == 0 ? 1.f : .63f);
        const float sx = x + std::cos(angle) * distance;
        const float sy = y + std::sin(angle) * distance * .68f;
        circle(r, sx, sy, i % 2 == 0 ? 3 : 2, tint);
    }
    circle(r, x, y, std::max(2, static_cast<int>(radius * .33f)), {tint.r, tint.g, tint.b,
           static_cast<Uint8>(tint.a / 2)});
}

void cueLine(SDL_Renderer* renderer, SDL_FPoint from, SDL_FPoint to, SDL_Color tint) {
    color(renderer, tint.r, tint.g, tint.b, tint.a);
    sdl::require(SDL_RenderLine(renderer, from.x, from.y, to.x, to.y), "draw boss effect");
}

template <std::size_t N>
void bossPanel(SDL_Renderer* renderer, const std::array<SDL_FPoint, N>& points, SDL_Color tint) {
    const SDL_FColor rgba{tint.r / 255.f, tint.g / 255.f, tint.b / 255.f, tint.a / 255.f};
    std::array<SDL_Vertex, N> vertices{};
    for (std::size_t index = 0; index < N; ++index) vertices[index] = {points[index], rgba, {}};
    std::array<int, (N - 2) * 3> indices{};
    for (std::size_t triangle = 0; triangle < N - 2; ++triangle) {
        indices[triangle * 3 + 1] = static_cast<int>(triangle) + 1;
        indices[triangle * 3 + 2] = static_cast<int>(triangle) + 2;
    }
    sdl::require(SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(N),
                                   indices.data(), static_cast<int>(indices.size())), "draw boss panel");
}

void drawEnergyLeaf(SDL_Renderer* renderer, SDL_FPoint center, float radius) {
    const auto point = [&](float x, float y) { return SDL_FPoint{center.x + x * radius, center.y + y * radius}; };
    reimagined::glow(renderer, center.x, center.y, radius * 1.55f, radius * 1.55f, {135, 226, 120, 80});
    circle(renderer, center.x, center.y, static_cast<int>(radius), {20, 45, 31, 255});
    circle(renderer, center.x, center.y - radius * .06f, static_cast<int>(radius * .83f), {78, 146, 82, 255});
    bossPanel(renderer, std::array{point(-.66f, .34f), point(-.52f, -.26f), point(-.02f, -.55f),
                                   point(.65f, -.65f), point(.44f, .03f), point(.07f, .42f)}, {156, 233, 128, 255});
    bossPanel(renderer, std::array{point(-.66f, .34f), point(.56f, -.55f), point(.22f, -.05f),
                                   point(-.25f, .35f)}, {205, 246, 148, 255});
    cueLine(renderer, point(-.70f, .51f), point(.31f, -.31f), {51, 108, 66, 255});
}

void drawFallbackGear(SDL_Renderer* renderer, SDL_FPoint center, float size, float angle,
                      bool metal, Uint8 alpha) {
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const auto point = [&](float u, float v) -> SDL_FPoint {
        return {center.x + size * (u * cosine - v * sine), center.y + size * (u * sine + v * cosine)};
    };
    const SDL_Color rim{34, 41, 44, alpha};
    const auto shell = metal ? SDL_Color{106, 141, 151, alpha} : SDL_Color{179, 110, 54, alpha};
    const auto glint = metal ? SDL_Color{193, 216, 213, alpha} : SDL_Color{237, 173, 95, alpha};
    const float crown = metal ? .68f : .35f;
    bossPanel(renderer, std::array{point(-1, .32f), point(-crown, -.77f), point(crown, -.77f), point(1, .32f)}, rim);
    bossPanel(renderer, std::array{point(-.85f, .17f), point(-crown * .85f, -.60f),
                                   point(crown * .85f, -.60f), point(.85f, .17f)}, shell);
    bossPanel(renderer, std::array{point(-.82f, .11f), point(-crown * .76f, -.52f),
                                   point(-crown * .35f, -.52f), point(-.39f, .11f)}, glint);
    bossPanel(renderer, std::array{point(-1, .19f), point(1, .19f), point(.96f, .31f), point(-.96f, .31f)}, glint);
}

struct ArtilleryRig {
    SDL_FPoint pivot, muzzle, flightOrigin, landing;
    float direction = 0;
    float height = 0;
    float recoil = 0;
};

SDL_FPoint alongBarrel(SDL_FPoint from, float angle, float distance, float offset = 0) {
    return {from.x - std::cos(angle) * distance + std::sin(angle) * offset,
            from.y + std::sin(angle) * distance + std::cos(angle) * offset};
}

ArtilleryRig makeArtilleryRig(const engine::BossState& boss, SDL_FPoint feet, SDL_FPoint landing, float unit) {
    ArtilleryRig rig;
    rig.pivot = {feet.x - unit * .27f, feet.y - unit * .88f};
    rig.landing = landing;
    rig.height = std::clamp((rig.pivot.x - landing.x) * .19f, unit * .65f, unit * 1.45f);
    const float aimAngle = std::atan2(landing.y - rig.pivot.y - 4 * rig.height,
                                     std::max(rig.pivot.x - landing.x, unit * .12f));
    rig.flightOrigin = alongBarrel(rig.pivot, aimAngle, unit * .65f);
    float aim = 0;
    if (boss.rocketFlightTicks > 0) {
        using enum engine::BossPhase;
        if (boss.phase == windup) {
            const auto aimTicks = boss.phaseTotalTicks - boss.rocketFlightTicks;
            aim = aimTicks > 0 ? std::min(1.f, static_cast<float>(boss.phaseElapsedTicks) / static_cast<float>(aimTicks)) : 1;
        } else if (boss.phase == impact || boss.phase == recovery) {
            aim = boss.phase == impact ? 1.f : 1.f - bossProgress(boss);
        }
        if (boss.rocketInFlight) {
            const float t = static_cast<float>(boss.rocketFlightElapsedTicks);
            rig.recoil = std::max(0.f, 1 - t / 13) * std::min(1.f, t / 2) * unit * .15f;
        }
    }
    rig.direction = std::lerp(-.12f, aimAngle, aim * aim * (3 - 2 * aim));
    rig.muzzle = alongBarrel(rig.pivot, rig.direction, unit * .65f - rig.recoil);
    return rig;
}

void drawBossCellEffect(SDL_Renderer* renderer, BossEffect effect, SDL_FPoint at,
                        float progress, float strength, SDL_Color tint) {
    using enum BossEffect;
    tint.a = static_cast<Uint8>(230 * strength);
    const float spread = 9 + 23 * progress;
    switch (effect) {
        case frost:
            for (int shard = -2; shard <= 2; ++shard) {
                const float x = at.x + static_cast<float>(shard) * spread * .42f;
                const float height = 8.f + static_cast<float>(2 - std::abs(shard)) * 6.f;
                cueLine(renderer, {x - 5, at.y + 5}, {x + 2, at.y - height}, tint);
                cueLine(renderer, {x + 2, at.y - height}, {x + 6, at.y + 5}, tint);
            }
            break;
        case water:
        case leap:
        case movement:
            groundShadow(renderer, at.x, at.y + 4, spread, {tint.r, tint.g, tint.b, static_cast<Uint8>(tint.a / 2)});
            for (int piece = -2; piece <= 2; ++piece) {
                const float x = at.x + static_cast<float>(piece) * spread * .44f;
                const float height = static_cast<float>(25 - std::abs(piece) * 6);
                const float y = at.y - std::sin(progress * 3.14159265f) * height;
                circle(renderer, x, y, 2 + (piece == 0 ? 2 : 0), tint);
            }
            break;
        case wind:
            for (int streak = 0; streak < 3; ++streak) {
                const float x = at.x + spread - static_cast<float>(25 + streak * 7) * progress;
                const float y = at.y - 10 + static_cast<float>(streak * 9);
                cueLine(renderer, {x - 29, y + 3}, {x, y}, tint);
                cueLine(renderer, {x - 17, y + 6}, {x + 5, y + 1}, tint);
            }
            break;
        case drop: {
            const float size = 12 + spread * .5f;
            const SDL_FRect stamp{at.x - size / 2, at.y - size / 2, size, size};
            color(renderer, tint.r, tint.g, tint.b, tint.a);
            sdl::require(SDL_RenderRect(renderer, &stamp), "draw boss drop stamp");
            cueLine(renderer, {at.x, at.y - 42 * (1 - progress)}, {at.x, at.y - size / 2}, tint);
            break;
        }
        case supply:
            rect(renderer, at.x - 3, at.y - 14 - spread * .25f, 6, 20, tint);
            rect(renderer, at.x - 10, at.y - 7 - spread * .25f, 20, 6, tint);
            break;
        case portal:
        case rally:
            groundShadow(renderer, at.x, at.y, spread, tint);
            for (int spark = 0; spark < 5; ++spark) {
                const float rotation = static_cast<float>(spark) * 1.2566371f + progress * 2;
                circle(renderer, at.x + std::cos(rotation) * spread,
                       at.y + std::sin(rotation) * spread * .42f - progress * 15, 3, tint);
            }
            break;
        case flame:
        case shell:
            for (int spark = 0; spark < 6; ++spark) {
                const float angle = static_cast<float>(spark) * 1.0471976f;
                const float height = effect == flame ? -36 * progress : 0;
                const SDL_FPoint start{at.x + std::cos(angle) * spread * .35f,
                                       at.y + std::sin(angle) * spread * .35f + height};
                const SDL_FPoint end{at.x + std::cos(angle) * spread, at.y + std::sin(angle) * spread + height};
                cueLine(renderer, start, end, tint);
                circle(renderer, start.x, start.y, 3, tint);
            }
            break;
        case beam:
            break;
    }
}

std::string zhName(const Catalog& catalog, const std::string& type) {
    if (type == "tool_projectile_bowlingbulb1") return "轻滚球";
    if (type == "tool_projectile_bowlingbulb2") return "中滚球";
    if (type == "tool_projectile_bowlingbulb3") return "重滚球";
    if (type == "tool_projectile_bowlingbulb_mega") return "贯穿球";
    if (type == "tool_projectile_bowlingbulb_explode") return "爆裂球";
    if (type == "tool_powertile_alpha") return "甲型共鸣格";
    if (type == "tool_powertile_beta") return "乙型共鸣格";
    if (type == "tool_powertile_gamma") return "丙型共鸣格";
    const auto found = catalog.plants.find(type);
    if (found == catalog.plants.end())
        return type;
    const auto raw = found->second.raw.find("name_zh");
    if (raw != found->second.raw.end() && raw->is_string())
        return raw->get<std::string>();
    return found->second.name.empty() ? type : found->second.name;
}
std::string fitLabel(TextRenderer& text, const std::string& label, int size, float width) {
    if (text.width(label, size) <= width)
        return label;
    constexpr char ellipsis[] = "…";
    std::string shorter = label;
    while (!shorter.empty()) {
        std::size_t end = shorter.size() - 1;
        while (end > 0 && (static_cast<unsigned char>(shorter[end]) & 0xc0) == 0x80)
            --end;
        shorter.resize(end);
        const std::string candidate = shorter + ellipsis;
        if (text.width(candidate, size) <= width)
            return candidate;
    }
    return {};
}
std::string plantArt(const Catalog& catalog, const std::string& type) {
    const auto found = catalog.plants.find(type);
    return found == catalog.plants.end() ? std::string{} : found->second.art;
}
std::string zombieArt(const Catalog& catalog, const std::string& type) {
    const auto found = catalog.zombies.find(type);
    return found == catalog.zombies.end() ? std::string{} : found->second.art;
}
/// The pack key the resolver joins the SHUTTLE index on. Empty without a rules pack.
std::string plantPopAnim(const Catalog& catalog, const std::string& type) {
    if (!catalog.rules)
        return {};
    const auto* definition = catalog.rules->findPlant(type);
    return definition == nullptr ? std::string{} : definition->popAnim;
}
std::string zombiePopAnim(const Catalog& catalog, const std::string& type) {
    if (!catalog.rules)
        return {};
    const auto* definition = catalog.rules->findZombie(type);
    return definition == nullptr ? std::string{} : definition->popAnim;
}
std::string firstAnimation(AssetCache& cache, const std::string& model,
                           std::initializer_list<const char*> candidates, std::string* error = nullptr,
                           bool useDefault = true) {
    if (model.empty())
        return {};
    const auto asset = cache.tryModel(model, {}, error);
    if (asset.model == nullptr)
        return {};
    for (const char* name : candidates)
        if (db::findAnimation(asset.model->armature, name) != nullptr)
            return name;
    return useDefault ? asset.model->armature.defaultAnimation : std::string{};
}
// Artwork is optional at runtime: a broken model falls back to the shape stand-in and is
// reported once, so one bad export never takes the whole battle view down.
std::string reportOnce(std::set<std::string>& reported, std::string message) {
    if (!message.empty() && reported.insert(message).second)
        std::fprintf(stderr, "warning: %s\n", message.c_str());
    return message;
}

bool drawSupplement(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect& source,
                    const ActorPose& pose, float width, float angle = 0) {
    if (texture == nullptr) return false;
    const float height = width * source.h / source.w;
    const SDL_FRect target{pose.x - width * 0.5f, pose.y - height, width, height};
    const SDL_FPoint pivot{width * 0.5f, height};
    sdl::require(SDL_SetTextureColorMod(texture, pose.tint.r, pose.tint.g, pose.tint.b), "tint supplement");
    sdl::require(SDL_SetTextureAlphaMod(texture, static_cast<Uint8>(255 * pose.alpha)), "fade supplement");
    sdl::require(SDL_RenderTextureRotated(renderer, texture, &source, &target, angle, &pivot, SDL_FLIP_NONE),
                 "draw supplement");
    return true;
}

bool damageFlash(std::uint64_t tick, std::optional<std::uint64_t> hit) {
    return hit && tick >= *hit && tick - *hit < 6;
}

float hurtAmount(std::uint64_t tick, std::optional<std::uint64_t> hit) {
    return hit && tick >= *hit && tick - *hit < 10 ? 1 - static_cast<float>(tick - *hit) / 10.f : 0;
}
/// Every reason `World::plant()` can return, plus the empty string for success. Keeping the
/// mapping here (rather than in the kernel) means the engine never carries UI text.
std::string localized(const std::string& code) {
    if (code.empty())
        return "已种植。";
    if (code == "cell occupied")
        return "这个格子已经有植物了。";
    if (code == "cooling down")
        return "这张卡还在冷却。";
    if (code == "not enough sun")
        return "阳光不够。";
    if (code == "cell out of bounds")
        return "超出草坪范围。";
    if (code == "not-in-deck")
        return "这张卡不在本关卡组。";
    if (code == "level finished")
        return "这一局已经结束了。";
    if (code == "too many plants")
        return "场上的植物太多了。";
    if (code.rfind("unknown plant", 0) == 0)
        return "这里还没有这种植物。";
    if (code == "cart occupied")
        return "这辆车上已经有一株植物了。";
    if (code == "courier cart already parked")
        return "请给行进中的矿车装载。";
    if (code == "no cart")
        return "这里没有铁轨车。";
    return code;
}
/// S3/A2: a cell that holds a minecart takes the plant *on* the cart, and the cart carries it.
/// Both the click path and the drag path plant through here so the two never diverge.
std::string plantCard(engine::World& world, const std::string& type, int row, int col) {
    if (world.cartAt(row, col) != nullptr) return world.plantOnCart(type, row, col);
    return world.plant(type, row, col);
}
std::string clockText(std::uint64_t ticks) {
    const auto total = static_cast<long long>(ticks / 60);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%lld:%02lld", total / 60, total % 60);
    return buffer;
}
/// The seed bank shows the level deck; a level without one falls back to the four cards the
/// preview has always shipped, because an empty bank leaves the player with nothing to click.
std::vector<std::string> deckOf(const Catalog& catalog, const LevelDefinition& level) {
    if (level.id == "trial_light") return {};
    std::vector<std::string> deck;
    for (const auto& card : level.deck)
        if (catalog.plants.find(card) != catalog.plants.end())
            deck.push_back(card);
    if (!deck.empty())
        return deck;
    for (const char* card : {"sunflower", "peashooter", "wallnut", "potatomine"})
        if (catalog.plants.find(card) != catalog.plants.end())
            deck.emplace_back(card);
    return deck;
}
float cardStep(std::size_t count) {
    return count <= 4 ? 148.0f : (kDeckRight - kDeckLeft) / static_cast<float>(count);
}
float cardBody(std::size_t count) { return std::min(138.0f, cardStep(count) - 8.0f); }
std::uint64_t ticksOf(double seconds) {
    return static_cast<std::uint64_t>(seconds / engine::World::stepSeconds + 0.5);
}
/// One world's measured board rectangle, straight out of `lawn_geometry.json`.
struct BoardRect {
    float x = kBoardX;
    float y = kBoardY;
    float w = 9.0f * kCellW;
    float h = 5.0f * kCellH;
    int rows = 5;
    int cols = 9;
    std::string method;
};

/// Reads the per-world board table once. A missing or unreadable table is not an error: the
/// frontyard numbers stay in force and the run is unchanged (this is how every build behaved
/// before the table existed).
const std::map<std::string, BoardRect>& boardTable() {
    static const std::map<std::string, BoardRect> table = [] {
        std::map<std::string, BoardRect> out;
        const auto directory = engine::generatedDir();
        if (directory.empty()) return out;
        const auto path = directory / "lawn_geometry.json";
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) return out;
        std::ifstream stream(path);
        if (!stream) return out;
        nlohmann::json document;
        try {
            stream >> document;
        } catch (const std::exception&) {
            return out;   // a broken table must not take the battle down
        }
        const auto worlds = document.find("worlds");
        if (worlds == document.end() || !worlds->is_object()) return out;
        for (auto it = worlds->begin(); it != worlds->end(); ++it) {
            if (!it->is_object()) continue;
            const auto rect = it->find("boardRect");
            if (rect == it->end() || !rect->is_object()) continue;
            BoardRect board;
            board.x = rect->value("x", board.x);
            board.y = rect->value("y", board.y);
            board.w = rect->value("w", board.w);
            board.h = rect->value("h", board.h);
            board.rows = it->value("rows", board.rows);
            board.cols = it->value("cols", board.cols);
            board.method = it->value("method", std::string{});
            if (board.rows <= 0 || board.cols <= 0 || board.w <= 0 || board.h <= 0) continue;
            out.emplace(it.key(), board);
        }
        return out;
    }();
    return table;
}

struct LawnArt {
    sdl::Texture texture;
    std::string relative;
};

LawnArt loadLawn(SDL_Renderer* renderer, const std::filesystem::path& assetRoot,
                 const LevelDefinition& level, const Catalog& catalog, const BattleArtwork& art) {
    const auto visuals = level.file.parent_path().parent_path() / "visuals";
    const bool hasInterface = std::filesystem::is_regular_file(assetRoot / "ui/font_zh.ttc");
    if (hasInterface && !art.plate.empty()) {
        if (auto painted = loadBattleTexture(renderer, visuals / art.plate))
            return LawnArt{std::move(painted), "visuals/" + art.plate};
    }
    if (level.world == "pirate") {
        if (auto art = loadBattleTexture(renderer, visuals / "harbor.png"))
            return LawnArt{std::move(art), "visuals/harbor.png"};
    }
    if (level.world == "beach") {
        if (auto art = loadBattleTexture(renderer, visuals / "reimagined-shore.png"))
            return LawnArt{std::move(art), "visuals/reimagined-shore.png"};
    }
    if (hasInterface && art.ground)
        return LawnArt{sdl::Texture(nullptr, SDL_DestroyTexture), "visuals/battle-terrain.png"};
    std::string relative = "lawn/frontyard.png";
    const auto world = catalog.worlds.find(level.world);
    if (world != catalog.worlds.end() && !world->second.lawn.empty())
        relative = world->second.lawn;
    std::filesystem::path path = assetRoot / relative;
    if (!std::filesystem::is_regular_file(path)) {
        relative = "lawn/frontyard.png";
        path = assetRoot / relative;
    }
    if (!std::filesystem::is_regular_file(path)) {
        if (!std::filesystem::is_regular_file(assetRoot / "ui/font_zh.ttc"))
            throw std::runtime_error(pathUtf8(path) + ": missing battle lawn and interface assets");
        return LawnArt{sdl::Texture(nullptr, SDL_DestroyTexture), "procedural"};
    }
    return LawnArt{sdl::texture(renderer, path), relative};
}

/// `神秘埃及 · 第 1 关`, from the catalog rather than the level id.
std::string sceneTitleOf(const Catalog& catalog, const LevelDefinition& level) {
    if (findOfflineTrial(level.id)) return level.title;
    std::string name = level.world;
    const auto world = catalog.worlds.find(level.world);
    if (world != catalog.worlds.end() && !world->second.name.empty())
        name = world->second.name;
    return name + " · 第 " + std::to_string(level.index) + " 关";
}
} // namespace

/// Owns the rendering side of a battle: one `engine::World`, one surface, one deck.
/// Both entry points (`--play` and `--play-script`) draw through this class, so the
/// screenshot a test compares is the same view a player sees.
class BattleScene {
  public:
    BattleScene(const Catalog& catalog, const LevelDefinition& level, const std::filesystem::path& assetRoot,
                bool headless, const char* title, std::uint32_t seed, const engine::WorldOptions& options = {})
        : catalog_(catalog), level_(level), worldOptions_(options),
          world_(std::make_unique<engine::World>(catalog, level, seed, worldOptions_)),
          seed_(seed), auditArtwork_(headless), display_(headless, title), skin_(display_.renderer.get()),
          battleArt_(loadBattleArtwork(display_.renderer.get(), level.file.parent_path().parent_path() / "visuals",
                                       level.world)),
          lawn_(loadLawn(display_.renderer.get(), assetRoot, level, catalog, battleArt_)),
          sunArt_(loadBattleTexture(display_.renderer.get(), assetRoot / "ui/sun.png")),
          standbyArt_(loadBattleTexture(display_.renderer.get(), level.file.parent_path().parent_path() /
                                     "visuals/battle-atlas.png")),
          trolleyArt_(loadBattleTexture(display_.renderer.get(), level.file.parent_path().parent_path() /
                                     "visuals/rail-trolley.png")),
          dedicatedArt_(loadDedicatedArt(display_.renderer.get(), level.file.parent_path().parent_path())),
          paintedActors_(display_.renderer.get(), level.file.parent_path().parent_path(), "battle-actors.json"),
          illustrations_(display_.renderer.get(), level.file.parent_path().parent_path()),
          assets_(display_.renderer.get(), assetRoot),
          text_(display_.renderer.get(), assetRoot / "ui/font_zh.ttc"),
          deck_(deckOf(catalog, level)), started_(headless) {
        for (const auto& card : deck_) {
            std::string error;
            plantIdle_[card] = firstAnimation(assets_, plantModel(card), {"Idle", "Idle1", "Idle2"},
                                              &error);
            reportOnce(reported_, error);
        }
        message_ = starterHint();
        sceneTitle_ = sceneTitleOf(catalog, level);

        // Apply one vertical transform to the measured stage and its grid. First-row actors
        // need room below the seed bank, and the last row must clear the help strip.
        const auto& table = boardTable();
        float boardHeight = 5 * kCellH;
        if (const auto found = table.find(level.world); found != table.end()) {
            boardX = found->second.x;
            boardY = found->second.y;
            cellW = found->second.w / static_cast<float>(world_->cols());
            boardHeight = found->second.h;
            boardMethod_ = found->second.method;
        }
        const float top = std::clamp(boardY, kBoardTop, kBoardBottom - 240);
        const float verticalScale = std::min(1.f, (kBoardBottom - top) / boardHeight);
        lawnRect_ = {0, top - boardY * verticalScale, 1280, 720 * verticalScale};
        boardY = top;
        cellH = boardHeight * verticalScale / static_cast<float>(world_->rows());
        previousNs_ = SDL_GetTicksNS();
        // A screenshot run attaches in `headless` mode, which never opens a device: the pixels
        // below stay byte-identical whether or not this build has a sound card.
        attachAudio(assetRoot, headless);
        playAudioMusicForWorld(level_.world);
    }

    engine::World& world() { return *world_; }
    const std::vector<std::string>& deck() const { return deck_; }
    bool quit() const { return quit_; }
    bool settled() const { return settled_; }
    void enableSettle() { settleOnFinish_ = true; }
    void beginNow() { started_ = true; }

    void configure(const BattleRunOptions& options) {
        preferences_ = normalizeBattlePreferences(options.preferences);
        settlement_ = options.settlement;
        if (world_->seedSlotsOverride() > 0) level_.seedBank = world_->seedSlotsOverride();
        items_ = options.items;
        equippedCostumes_ = options.equippedCostumes;
        consumeItem_ = options.consumeItem;
        if (!options.chooseDeck || vaseOnly() || world_->conveyorLevel() ||
            findOfflineTrial(level_.id) || deck_.empty()) return;
        loadout_ = battleLoadout(catalog_, level_, deck_, options.ownedPlants);
        started_ = false;
        for (const auto& wave : level_.waves) {
            for (const auto& spawn : wave.zombies) {
                if (std::find(foes_.begin(), foes_.end(), spawn.type) == foes_.end())
                    foes_.push_back(spawn.type);
            }
        }
    }

    void settleLoot() {
        if (!settlement_ || rewards_ || quit_ || !world_->finished()) return;
        const auto packageField = level_.extra.find("package");
        const std::string package = packageField != level_.extra.end() && packageField->is_string()
                                        ? packageField->get<std::string>() : "";
        rewards_ = settleRewards(RewardTable::shared(), *world_, level_.world, package, *settlement_);
    }

    RewardGain takeLoot() {
        return rewards_ ? std::move(*rewards_) : RewardGain{};
    }

    void pace(std::uint64_t since) const {
        const auto budget = 1000000000ULL / static_cast<std::uint64_t>(preferences_.frameRate);
        const auto elapsed = SDL_GetTicksNS() - since;
        if (elapsed < budget) SDL_DelayNS(budget - elapsed);
    }

    /// Deterministic auto-play for the flow test. It plants a back line in every row and collects
    /// every sun as it lands, then stops on a win, a loss, or the time budget - so a headless run
    /// can never hang on an unwinnable level.
    void autoPlay(double seconds) {
        const auto board = world_->snapshot();
        (void)world_->plant("sunflower", 0, 0);
        (void)world_->plant("peashooter", 0, 1);
        (void)world_->startLastStand();
        const std::uint64_t limit = ticksOf(seconds);
        for (std::uint64_t i = 0; i < limit && !world_->finished(); ++i) {
            if (i % 30 == 0) {
                std::vector<engine::EntityId> ids;
                for (const auto& sun : world_->suns()) ids.push_back(sun.id);
                for (auto id : ids) (void)world_->collect(id);
                for (int row = 0; row < board.rows; ++row) {
                    (void)world_->plant("sunflower", row, 0);
                    (void)world_->plant("peashooter", row, 1);
                }
            }
            world_->step();
        }
    }

    void reset() {
        world_ = std::make_unique<engine::World>(catalog_, level_, seed_, worldOptions_);
        rewards_.reset();
        selected_ = -1;
        shovel_ = false;
        cancelTool();
        drag_.cancel();
        message_ = starterHint();
        // A fresh world starts a fresh event stream, so the old cursor would skip its first wave.
        audioCursor_ = 0;
        armorDropOrigins_.clear();
        bites_.clear();
        visiblePickups_.clear();
        collectedPickups_.clear();
    }

    std::string starterHint() const {
        if (world_->waitingForLastStand()) return "先布置防线";
        if (world_->vaseBossWithSeedBank()) return "布置防线后敲罐";
        if (vaseOnly()) return "点击罐子";
        if (world_->sunGoal() > 0) return "点击阳光收集";
        return {};
    }

    const std::vector<std::string>& activeCards() const {
        return world_->conveyorLevel() ? world_->conveyorCards() : deck_;
    }

    /// True while this scene is playing a vasebreaker board.
    bool vaseLevel() const { return world_->vasebreaker(); }
    bool vaseOnly() const { return vaseLevel() && !world_->vaseBossWithSeedBank(); }

    /// The scripted demo the smoke test renders: three plants, all suns collected, 1800 ticks.
    void runDemo() {
        (void)world_->plant("sunflower", 0, 0);
        (void)world_->plant("peashooter", 0, 2);
        for (int i = 0; i < 1800; ++i) {
            if (i % 60 == 0) {
                // Collect by id first: `collect` erases from `suns_`, so iterating the live
                // vector would skip entries (the legacy view had the same shape).
                std::vector<engine::EntityId> ids;
                for (const auto& sun : world_->suns()) ids.push_back(sun.id);
                for (auto id : ids) (void)world_->collect(id);
                if (i > 360) (void)world_->plant("sunflower", 1, 0);
                if (i > 720) (void)world_->plant("peashooter", 1, 2);
                if (i > 1200) (void)world_->plant("wallnut", 1, 5);
            }
            world_->step();
        }
    }

    void pollEvents() {
        SDL_Event event;
        while (SDL_PollEvent(&event)) handleEvent(event);
    }

    void advanceFrame() {
        const auto now = SDL_GetTicksNS();
        const double dt = static_cast<double>(now - previousNs_) / 1e9;
        previousNs_ = now;
        // Audio is drained before the pause check: a paused battle still owes the click that
        // paused it, and the queue has to be topped up or the music stutters.
        audioCursor_ = consumeAudioEvents(world_->events(), audioCursor_);
        pumpAudio();
        if (!started_ || world_->paused() || world_->finished()) return;
        world_->advance(std::min(dt, 0.25) * preferences_.speedPercent / 100.0);
    }

    void drawSunIcon(SDL_Renderer* renderer, const SDL_FRect& box) const {
        if (const auto* frame = battleArt_.prop("sun")) {
            const float x = box.x + box.w * .5f, y = box.y + box.h * .5f;
            const float radius = std::min(box.w, box.h) * .5f;
            reimagined::glow(renderer, x, y, radius * 1.16f, radius * 1.16f, {255, 226, 99, 112});
            const float scale = std::min(box.w / frame->w, box.h / frame->h);
            const SDL_FRect target{box.x + (box.w - frame->w * scale) * .5f,
                                   box.y + (box.h - frame->h * scale) * .5f,
                                   frame->w * scale, frame->h * scale};
            auto* texture = battleArt_.props.get();
            sdl::require(SDL_SetTextureColorMod(texture, 255, 255, 255), "reset sun tint");
            sdl::require(SDL_SetTextureAlphaMod(texture, 255), "reset sun opacity");
            sdl::require(SDL_RenderTexture(renderer, texture, frame, &target), "draw painted sun");
            return;
        }
        if (sunArt_) {
            sdl::require(SDL_RenderTexture(renderer, sunArt_.get(), nullptr, &box), "draw sun");
            return;
        }
        const float x = box.x + box.w * .5f;
        const float y = box.y + box.h * .5f;
        const int radius = std::max(2, static_cast<int>(std::min(box.w, box.h) * .32f));
        circle(renderer, x, y, radius, {225, 144, 35, 255});
        circle(renderer, x, y, radius - 1, {255, 211, 66, 255});
        circle(renderer, x - 2, y - 2, std::max(1, radius / 3), {255, 243, 157, 255});
    }

    Json artworkSummary() const {
        Json suns = Json::array();
        for (const auto& pickup : visiblePickups_) {
            if (pickup.kind == PickupKind::sun)
                suns.push_back(Json{{"x", pickup.center.x}, {"y", pickup.center.y}, {"radius", pickup.radius}});
        }
        return Json{{"lawn", lawn_.relative}, {"terrain", battleArt_.terrain},
                    {"sun", battleArt_.prop("sun") ? "painted" : sunArt_ ? "texture" : "drawn"},
                    {"gravestone", battleArt_.prop("stone") ? "painted" : "drawn"},
                    {"sweeper", battleArt_.prop(battleArt_.sweeper) ? battleArt_.sweeper : "garden"},
                    {"units", drawnArtwork_}, {"sunPickups", std::move(suns)}, {"railTracks", drawnRailTracks_}};
    }

    void drawTerrainTile(SDL_Renderer* renderer, const SDL_FRect& tile, int row, int col) const {
        auto* texture = battleArt_.ground.get();
        if (!texture || (lawn_.texture && level_.world != "egypt")) return;
        const auto& crop = battleArt_.terrainCrop;
        const bool sandstone = battleArt_.terrain == "sandstone";
        const float tileWidth = crop.w * .80f / world_->cols();
        const float tileHeight = crop.h * .80f / world_->rows();
        SDL_FRect source{crop.x + crop.w * .10f + col * tileWidth, crop.y + crop.h * .10f + row * tileHeight,
                         tileWidth, tileHeight};
        if (sandstone) {
            const float u = static_cast<float>((row * 7 + col * 5) % 9) / 8.f;
            const float v = static_cast<float>((row * 5 + col * 3) % 9) / 8.f;
            source = {crop.x + crop.w * .49f * u, crop.y + crop.h * .49f * v, crop.w * .51f, crop.h * .51f};
        }
        const bool light = (row + col) % 2 == 0;
        const SDL_Color shade = sandstone
                                    ? (light ? SDL_Color{255, 243, 222, 255} : SDL_Color{217, 208, 180, 255})
                                    : (light ? SDL_Color{255, 255, 248, 255} : SDL_Color{217, 225, 222, 255});
        sdl::require(SDL_SetTextureColorMod(texture, shade.r, shade.g, shade.b), "tint terrain tile");
        sdl::require(SDL_SetTextureAlphaMod(texture, 255), "show terrain tile");
        sdl::require(SDL_RenderTexture(renderer, texture, &source, &tile), "draw painted terrain tile");
        rect(renderer, tile.x + 1, tile.y + 1, tile.w - 2, 2, {255, 244, 212, 35});
        rect(renderer, tile.x + 1, tile.y + tile.h - 3, tile.w - 2, 2, {28, 23, 20, 46});
    }

    void drawRailTracks(SDL_Renderer* renderer, const engine::Snapshot& snap) {
        std::set<int> rows;
        for (const auto& cart : snap.carts) rows.insert(cart.row);
        drawnRailTracks_ = static_cast<int>(rows.size());
        const float width = snap.cols * cellW - 8.f;
        for (const int row : rows) {
            const float edgeY = boardY + (row + .94f) * cellH;
            const float separation = cellH * .14f;
            const float left = boardX + 4.f;
            rect(renderer, left, edgeY - separation - 4, width, separation + 9, {36, 26, 24, 86});
            for (int col = 0; col < snap.cols; ++col) {
                const float x = boardX + col * cellW;
                for (const auto offset : {.22f, .56f, .86f}) {
                    rect(renderer, x + offset * cellW, edgeY - separation - 3, 5, separation + 7,
                         {108, 71, 46, 204});
                }
            }
            for (const float y : {edgeY - separation, edgeY}) {
                rect(renderer, left, y - 1, width, 3, {52, 43, 41, 239});
                rect(renderer, left, y - 1, width, 1, {196, 158, 111, 236});
            }
        }
    }

    void drawFrame() {
        const auto snap = world_->snapshot();
        visiblePickups_.clear();
        auto* r = display_.renderer.get();
        sdl::beginFrame(r);
        color(r, 15, 22, 24);
        sdl::require(SDL_RenderClear(r), "clear battle");
        sdl::require(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND), "set blend mode");
        if (lawn_.texture) {
            sdl::require(SDL_RenderTexture(r, lawn_.texture.get(), nullptr, &lawnRect_), "draw world lawn");
        } else if (battleArt_.ground) {
            auto* texture = battleArt_.ground.get();
            sdl::require(SDL_SetTextureColorMod(texture, 171, 182, 174), "tint terrain surroundings");
            sdl::require(SDL_SetTextureAlphaMod(texture, 255), "show terrain surroundings");
            const SDL_FRect surround{0, 94, 1280, 580};
            sdl::require(SDL_RenderTexture(r, texture, &battleArt_.terrainCrop, &surround),
                         "draw terrain surroundings");
            rect(r, boardX - 7, boardY - 6, snap.cols * cellW + 14, snap.rows * cellH + 12,
                 {37, 41, 35, 180});
        } else {
            const float width = static_cast<float>(snap.cols) * cellW;
            const float height = static_cast<float>(snap.rows) * cellH;
            rect(r, 0, 108, 1280, 553, {42, 63, 57, 255});
            rect(r, boardX - 10, boardY - 10, width + 20, height + 20, {120, 111, 74, 255});
            rect(r, boardX, boardY, width, height, {93, 125, 77, 255});
        }
        for (int row = 0; row < snap.rows; ++row)
            for (int col = 0; col < snap.cols; ++col) {
                const SDL_FRect tile{boardX + static_cast<float>(col) * cellW,
                                     boardY + static_cast<float>(row) * cellH, cellW, cellH};
                drawTerrainTile(r, tile, row, col);
                if ((row + col) % 2 == 0) {
                    color(r, 255, 255, 230, 16);
                    sdl::require(SDL_RenderFillRect(r, &tile), "draw tile fill");
                }
                color(r, 20, 44, 24, 56);
                sdl::require(SDL_RenderRect(r, &tile), "draw tile border");
                if (world_->waterlogged(col))
                    rect(r, tile.x + 1, tile.y + 2, tile.w - 2, tile.h - 3, {26, 142, 210, 59});
                if (world_->columnCharged(col))
                    rect(r, tile.x + tile.w - 6, tile.y + 3, 4, tile.h - 6, {142, 250, 143, 145});
            }
        drawRailTracks(r, snap);
        if (world_->nightMode()) rect(r, 0, 108, 1280, 553, SDL_Color{24, 38, 76, 76});
        if (world_->challengeProgress().mode == engine::ChallengeMode::guard) {
            const float x = boardX + static_cast<float>(engine::World::guardLineColumn) * cellW;
            rect(r, x - 2, boardY, 4, snap.rows * cellH, {253, 105, 71, 215});
        }
        for (const auto& [row, col] : world_->challengeCells()) {
            const float x = boardX + static_cast<float>(col) * cellW;
            const float y = boardY + static_cast<float>(row) * cellH;
            rect(r, x + 6, y + 6, cellW - 12, cellH - 12, {230, 180, 61, 48});
            circle(r, x + 15, y + 13, 6, {250, 203, 91, 255});
        }
        for (const auto& item : world_->gridItems()) {
            if (!item.alive) continue;
            const float x = boardX + static_cast<float>(item.col) * cellW;
            const float y = boardY + static_cast<float>(item.row) * cellH;
            if (const auto* crate = engine::marketCrateOf(item.type); crate && item.expires > snap.tick) {
                const float width = cellW * .65f;
                const float left = x + (cellW - width) * .5f;
                const float life = std::clamp(static_cast<float>(item.expires - snap.tick) /
                    static_cast<float>(engine::kMarketCrateLifetime / engine::World::stepSeconds), 0.f, 1.f);
                const float arrival = std::clamp((1.f - life) * 40.f, 0.f, 1.f);
                const float floor = y + cellH * .83f;
                const float top = floor - cellH * (.47f + (1.f - arrival) * .35f);
                const float front = cellH * .32f;
                const SDL_Color trim = crate->favorable ? SDL_Color{91, 229, 179, 255}
                                                       : SDL_Color{237, 157, 108, 255};
                groundShadow(r, left + width * .5f, floor, width * .64f, {24, 30, 38, 150});
                rect(r, left, top, width, front, {36, 47, 59, 250});
                rect(r, left, top, width, 4.f, trim);
                rect(r, left + width * .80f, top + 4.f, width * .20f, front - 4.f, {23, 31, 45, 255});
                text_.drawCentered(left + width * .48f, top + front * .55f, 12, {236, 242, 236, 255}, std::string(crate->label));
                text_.drawCentered(left + width * .5f, top - 10.f, 11, trim, "75 阳光");
                rect(r, left, top + front + 3.f, width * life, 2.f, trim);
                rect(r, left, top + front + 7.f, width * static_cast<float>(item.hp / item.maxHp),
                     3.f, {255, 214, 143, 255});
                continue;
            }
            if (item.type.starts_with("gravestone")) {
                const float centre = x + cellW * .5f;
                const float foot = y + cellH * .86f;
                const auto* paintedStone = battleArt_.prop("stone");
                const float width = std::min(72.f, cellW * .70f);
                const float height = std::min(96.f, cellH * .95f);
                const auto stone = [=](float dx, float dy) {
                    return SDL_FPoint{centre + width * dx, foot + height * dy};
                };
                groundShadow(r, centre, foot + 1, width * .66f, {25, 30, 30, 115});
                if (paintedStone) {
                    auto* texture = battleArt_.props.get();
                    const SDL_Color tint = battleArt_.terrain == "sandstone"
                                                ? SDL_Color{255, 255, 255, 255} : SDL_Color{193, 211, 222, 255};
                    const SDL_FRect target{centre - width * .5f, foot - height, width, height};
                    sdl::require(SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b), "tint painted stone");
                    sdl::require(SDL_SetTextureAlphaMod(texture, 255), "show painted stone");
                    sdl::require(SDL_RenderTexture(r, texture, paintedStone, &target), "draw painted stone");
                } else {
                    bossPanel(r, std::array{stone(-.52f, 0), stone(-.39f, -.90f), stone(.25f, -1.f),
                                       stone(.54f, -.74f), stone(.56f, 0)}, {93, 101, 119, 255});
                    bossPanel(r, std::array{stone(.25f, -1.f), stone(.54f, -.74f), stone(.56f, 0),
                                       stone(.30f, -.1f)}, {55, 63, 78, 255});
                    bossPanel(r, std::array{stone(-.39f, -.90f), stone(.25f, -1.f), stone(.29f, -.84f),
                                       stone(-.29f, -.74f)}, {169, 176, 181, 255});
                }
                if (item.type == "gravestoneSunOnDestruction") {
                    const float size = height * .44f;
                    drawSunIcon(r, {centre - size * .54f, foot - height * .76f, size, size});
                } else if (item.type == "gravestonePlantfoodOnDestruction") {
                    drawEnergyLeaf(r, {centre - width * .04f, foot - height * .54f}, height * .22f);
                } else if (!paintedStone) {
                    rect(r, centre - width * .22f, foot - height * .58f, width * .39f, 2.f, {159, 167, 171, 255});
                    rect(r, centre - width * .19f, foot - height * .45f, width * .28f, 2.f, {62, 69, 84, 255});
                }
                if (item.hp < item.maxHp * .8) {
                    sdl::require(SDL_SetRenderDrawColor(r, 40, 44, 55, 232), "set gravestone crack color");
                    const std::array crack{stone(-.39f, -.86f), stone(-.21f, -.68f), stone(-.27f, -.50f),
                                           stone(-.15f, -.33f)};
                    sdl::require(SDL_RenderLines(r, crack.data(), static_cast<int>(crack.size())), "draw gravestone crack");
                    if (item.hp < item.maxHp * .45) {
                        const std::array branch{stone(-.27f, -.50f), stone(.01f, -.42f), stone(.12f, -.24f),
                                                stone(.32f, -.23f)};
                        sdl::require(SDL_RenderLines(r, branch.data(), static_cast<int>(branch.size())),
                                     "draw deep gravestone crack");
                    }
                }
                continue;
            }
            if (item.type.find("puddle") != std::string::npos || item.type == "crater" || item.type == "market_crater") {
                const bool crater = item.type == "crater" || item.type == "market_crater";
                const float centre = x + cellW * .5f;
                const float base = y + cellH * .72f;
                groundShadow(r, centre, base, cellW * .40f,
                             crater ? SDL_Color{42, 29, 31, 210} : SDL_Color{32, 89, 113, 216});
                groundShadow(r, centre - cellW * .07f, base - 5, cellW * .27f,
                             crater ? SDL_Color{119, 89, 67, 165} : SDL_Color{101, 194, 199, 190});
                continue;
            }
            if (item.type == "market_frost_plate") {
                rect(r, x + 5, y + cellH * .72f, cellW - 10, cellH * .18f, {69, 150, 204, 85});
                rect(r, x + cellW * .4f, y + cellH * .79f, cellW * .20f, 2.f, {182, 226, 255, 155});
                continue;
            }
            if (item.type == "boss_ice_shard") {
                const float centre = x + cellW * .5f;
                const float base = y + cellH * .85f;
                groundShadow(r, centre, base, cellW * .27f, {24, 48, 65, 135});
                const auto ice = [=](float dx, float dy) {
                    return SDL_FPoint{centre + cellW * dx, base + cellH * dy};
                };
                bossPanel(r, std::array{ice(-.23f, 0), ice(-.13f, -.48f), ice(.07f, -.68f),
                                       ice(.25f, -.17f), ice(.21f, 0)}, {87, 158, 198, 255});
                bossPanel(r, std::array{ice(-.13f, -.48f), ice(.07f, -.68f), ice(.05f, -.12f),
                                       ice(-.15f, 0)}, {180, 231, 235, 255});
                continue;
            }
            if (item.type != "mold") continue;
            rect(r, x + 2, y + 2, cellW - 4, cellH - 4, {44, 61, 39, 125});
            for (int i = 0; i < 5; ++i) {
                const float px = x + cellW * (.18f + .16f * i);
                const float py = y + cellH * (.23f + .12f * ((i + item.row + item.col) % 4));
                circle(r, px, py, 7, {127, 149, 83, 135});
                circle(r, px - 2, py - 2, 3, {191, 187, 111, 145});
            }
        }
        const float fogLeft = static_cast<float>(world_->fogBankTicksLeft() * engine::World::stepSeconds);
        if (fogLeft > 0.0f) {
            const float age = static_cast<float>(engine::tuning::kFogBankSeconds) - fogLeft;
            const float envelope = std::clamp(std::min(age, fogLeft) / .9f, 0.0f, 1.0f);
            const float width = cellW * static_cast<float>(snap.cols);
            const float height = cellH * static_cast<float>(snap.rows);
            constexpr int bands = 32;
            const float band = width / bands;
            for (int i = 0; i < bands; ++i) {
                const float across = static_cast<float>(i) / (bands - 1);
                const float drift = .85f + .15f * std::sin(age * 2.1f - across * 9.0f);
                const auto alpha = static_cast<Uint8>(96 * across * across * drift * envelope);
                rect(r, boardX + i * band, boardY, band, height, {191, 217, 211, alpha});
            }
        }
        constexpr std::array<SDL_Color, 3> relayColors{{{95, 217, 177, 186}, {180, 145, 247, 186},
                                                       {248, 184, 103, 186}}};
        for (int row = 0; row < snap.rows; ++row) {
            for (int col = 0; col < snap.cols; ++col) {
                const int group = world_->relayTileGroup(row, col);
                if (group == 0) continue;
                const auto accent = relayColors[static_cast<std::size_t>(group - 1)];
                const float x = boardX + col * cellW + 7.0f;
                const float y = boardY + row * cellH + 7.0f;
                const float width = cellW - 14.0f;
                const float height = cellH - 14.0f;
                rect(r, x, y, width, height, {30, 42, 44, 112});
                rect(r, x, y, width, 3.0f, accent);
                rect(r, x, y + height - 3.0f, width, 3.0f, accent);
                for (int marker = 0; marker < group; ++marker)
                    circle(r, x + 9.0f + marker * 9.0f, y + 10.0f, 3.0f, accent);
            }
        }
        const auto bossStates = worldOptions_.laneVariants || world_->riftEncounter()
            ? world_->bossStates() : std::vector<engine::BossState>{};
        for (const auto& boss : bossStates) drawBossWarnings(r, snap, boss);
        // T50: the cell under the pointer while a card is being dragged.
        drawDragPreview();
        // A1 (T80): the vases. Drawn only in vasebreaker mode, so a normal battle frame is byte for
        // byte what it was - the headless screenshot comparison pins that.
        for (const auto& vase : snap.vases) {
            const SDL_FRect box{boardX + static_cast<float>(vase.col) * cellW + 20.0f,
                                boardY + static_cast<float>(vase.row) * cellH + 16.0f, cellW - 40.0f,
                                cellH - 32.0f};
            color(r, 158, 104, 52, 235);
            sdl::require(SDL_RenderFillRect(r, &box), "draw vase");
            color(r, 92, 54, 24, 255);
            sdl::require(SDL_RenderRect(r, &box), "draw vase rim");
            const SDL_FRect neck{box.x + box.w * 0.22f, box.y - 8.0f, box.w * 0.56f, 12.0f};
            color(r, 158, 104, 52, 235);
            sdl::require(SDL_RenderFillRect(r, &neck), "draw vase neck");
        }
        const float seconds = static_cast<float>(snap.tick) / 60.0f;
        std::map<engine::EntityId, std::uint64_t> firingAge;
        std::vector<const Json*> plantDeaths;
        std::vector<const Json*> reactions;
        std::vector<const Json*> deathBlasts, shotImpacts, rangedImpacts, armorDrops, lightningChains;
        std::map<std::pair<int, int>, std::uint64_t> producedSun;
        std::map<engine::EntityId, std::uint64_t> foodDropAges;
        std::set<engine::EntityId> droppedArmor;
        std::map<engine::EntityId, ArmorDropOrigin> equipmentHeads;
        std::map<engine::EntityId, const Json*> rangedCasts;
        for (auto event = world_->events().rbegin(); event != world_->events().rend(); ++event) {
            const auto age = snap.tick - event->at("tick").get<std::uint64_t>();
            if (age >= 90) break;
            const auto& details = event->at("details");
            if (event->at("type") == "element_reaction" && age < 54) reactions.push_back(&*event);
            if (event->at("type") == "zombie_death_explosion" && age < kExitTicks)
                deathBlasts.push_back(&*event);
            if (event->at("type") == "shot_fired" && age < kAttackTicks)
                firingAge.try_emplace(details.value("owner", engine::EntityId{}), age);
            if ((event->at("type") == "plant_blast" || event->at("type") == "plant_fed") &&
                age < kAttackTicks)
                firingAge.try_emplace(details.value("id", engine::EntityId{}), age);
            if (age < kAttackTicks) {
                const auto& type = event->at("type").get_ref<const std::string&>();
                if (type == "support_heal" || type == "support_magnet" || type == "support_pulse")
                    firingAge.try_emplace(details.at("plant").get<engine::EntityId>(), age);
                if (type == "sun_spawned" && details.at("row").get<int>() >= 0)
                    producedSun.try_emplace(std::pair{details.at("row").get<int>(),
                                                    static_cast<int>(details.at("x").get<double>())}, age);
            }
            if (event->at("type") == "plant_died" && age < kExitTicks)
                plantDeaths.push_back(&*event);
            if (event->at("type") == "shot_hit" && age < 16) shotImpacts.push_back(&*event);
            if (event->at("type") == "lightning_chain" && age < kAttackTicks) {
                firingAge.try_emplace(details.at("plant").get<engine::EntityId>(), age);
                if (age < 12) lightningChains.push_back(&*event);
            }
            if (event->at("type") == "plant_food_dropped" && age < kPickupTossTicks)
                foodDropAges.emplace(details.at("id").get<engine::EntityId>(), age);
            if ((event->at("type") == "zombie_ranged_cast" || event->at("type") == "zombie_smash_windup") &&
                snap.tick < details.at("impactTick").get<std::uint64_t>())
                rangedCasts.try_emplace(details.at("id").get<engine::EntityId>(), &*event);
            if (event->at("type") == "zombie_ranged_impact" && age < 26) rangedImpacts.push_back(&*event);
            if (event->at("type") == "armor_dropped" && age < 26) {
                armorDrops.push_back(&*event);
                droppedArmor.insert(details.at("id").get<engine::EntityId>());
            }
        }
        // Ground shadows sit below the actors and their own shadows.
        for (const auto& sun : snap.suns) {
            // A sky sun and a plant sun have the same lifetime in the engine. Their entry
            // animations use battle ticks so pause, game speed and scripted frames agree.
            const auto remaining = sun.expires > snap.tick ? sun.expires - snap.tick : 0;
            const auto ticksLeft = std::min(remaining,
                static_cast<std::uint64_t>(engine::tuning::kSunLifetimeTicks));
            const float age = static_cast<float>((engine::tuning::kSunLifetimeTicks - ticksLeft) *
                                                  engine::World::stepSeconds);
            float x = boardX + static_cast<float>(sun.x) * cellW;
            float y = boardY + static_cast<float>(sun.y) * cellH;
            float landingY = y;
            if (sun.row < 0) {
                const float phase = std::min(age / 1.65f, 1.f);
                const float descent = phase * phase * (3.f - 2.f * phase);
                const float landing = .23f + .055f * static_cast<float>(sun.id % 5);
                landingY += cellH * static_cast<float>(snap.rows) * landing;
                y = std::lerp(y, landingY, descent);
                const float direction = sun.id % 2 == 0 ? 1.f : -1.f;
                x += direction * cellW * .17f * std::sin(phase * 6.2831853f) * (1.f - phase);
            } else {
                const float phase = std::min(age / .45f, 1.f);
                y -= 4.f * phase * (1.f - phase) * std::min(cellH * .24f, 22.f);
            }
            const float radius = 27.f + 1.6f * std::sin(age * 3.f + static_cast<float>(sun.id % 7));
            const float groundX = boardX + static_cast<float>(sun.x) * cellW;
            groundShadow(r, groundX, landingY + radius * .82f, radius * .82f,
                         {44, 37, 22, static_cast<Uint8>(74.f / (1.f + (landingY - y) / 25.f))});
            visiblePickups_.push_back({sun.id, PickupKind::sun, {x, y}, radius});
        }
        for (const auto& pickup : world_->plantFoodPickups()) {
            const auto drop = foodDropAges.find(pickup.id);
            const float phase = drop == foodDropAges.end() ? 1.f : static_cast<float>(drop->second) / kPickupTossTicks;
            const float lift = std::min(30.f, cellH * .30f) * 4.f * phase * (1.f - phase);
            const float radius = 18.f + 2.f * phase * (1.f - phase);
            const float x = boardX + static_cast<float>(pickup.x) * cellW;
            const float y = boardY + (static_cast<float>(pickup.row) + .44f) * cellH;
            groundShadow(r, x, y + radius * .88f, radius * .89f,
                         {23, 47, 29, static_cast<Uint8>(110.f / (1.f + lift / 18.f))});
            const SDL_FPoint center{x, y - lift};
            visiblePickups_.push_back({pickup.id, PickupKind::energyLeaf, center, radius});
        }
        const auto spread = crowdOffsets(snap.zombies, cellW);
        for (const auto& boss : bossStates) drawBossEffects(r, snap, boss);
        for (const auto& cart : snap.carts) {
            ActorPose pose;
            pose.x = boardX + (static_cast<float>(cart.x) + 0.5f) * cellW;
            pose.y = boardY + (static_cast<float>(cart.row) + 0.95f) * cellH;
            pose.tint = cart.derailed ? SDL_Color{163, 154, 139, 255} : pose.tint;
            if (!drawSupplement(r, trolleyArt_.get(), kTrolleyArt, pose,
                                std::clamp(cellW * 0.94f, 24.0f, 108.0f), cart.derailed ? 12.0f : 0.0f)) {
                rect(r, pose.x - 26, pose.y - 24, 52, 21, SDL_Color{104, 112, 124, 255});
                circle(r, pose.x - 13, pose.y - 2, 6, ink);
                circle(r, pose.x + 13, pose.y - 2, 6, ink);
            }
        }
        std::set<engine::EntityId> fedPlants;
        if (world_->plantFoodCapacity() > 0) {
            for (const auto& food : world_->plantFoodStates()) fedPlants.insert(food.plant);
        }
        const auto* fusionAnchor = fusionFirst_ == 0 ? nullptr : world_->plantById(fusionFirst_);
        // Draw from the back lane to the front so tall actors cross a lane edge naturally.
        for (int lane = 0; lane < snap.rows; ++lane) {
            for (const auto& p : snap.plants) {
                if (p.row != lane) continue;
                // C55: the protect sheet can stack plants on one cell (`lostcity_45` seven of them), so
                // each one is lifted by its depth instead of being drawn on top of the others. Depth 0
                // stays exactly where it always was, which is why every level without a stack renders
                // byte-identically.
                const float lift = static_cast<float>(p.stackDepth) * 11.0f;
                const float sideStep = static_cast<float>(p.stackDepth) * 7.0f;
                const float anchorX = boardX + (static_cast<float>(p.col) + 0.5f) * cellW + sideStep;
                const float anchorY = boardY + (static_cast<float>(p.row) + 1.0f) * cellH - 14.0f - lift;
                const bool fusionPartner = fusionAnchor != nullptr && fusionAnchor->alive && p.id != fusionFirst_ &&
                    std::abs(fusionAnchor->row - p.row) <= 1 && std::abs(fusionAnchor->col - p.col) <= 1 &&
                    world_->fusionTable()->find(fusionAnchor->type, p.type) != nullptr;
                if (p.id == fusionFirst_ || fusionPartner || fedPlants.contains(p.id)) {
                    const auto glow = p.id == fusionFirst_ ? SDL_Color{245, 207, 116, 130}
                                                           : SDL_Color{125, 235, 163, 135};
                    const SDL_FRect box{boardX + static_cast<float>(p.col) * cellW + 2,
                                        boardY + static_cast<float>(p.row) * cellH + 2, cellW - 4, cellH - 4};
                    color(r, glow.r, glow.g, glow.b, glow.a);
                    sdl::require(SDL_RenderRect(r, &box), "draw selected battle cell");
                    groundShadow(r, anchorX, anchorY + 3, cellW * .33f, glow);
                }
                actorShadow(r, anchorX, anchorY, cellW * .32f, lift, world_->waterlogged(p.col));
                ActorPose pose;
                pose.model = plantModel(p.type);
                pose.x = anchorX;
                pose.y = anchorY;
                pose.seconds = seconds + static_cast<float>(p.id % 7);
                const auto idle = plantIdle_.find(p.type);
                pose.animation = idle == plantIdle_.end() ? std::string{"Idle"} : idle->second;
                const std::string reference = pose.animation;
                float kick = 0;
                if (actorMotionProfile(true, p.type, actorFamily(true, p.type)).style == ActorMotionStyle::bloom)
                    if (const auto sun = producedSun.find({p.row, p.col}); sun != producedSun.end())
                        firingAge.try_emplace(p.id, sun->second);
                if (const auto shot = firingAge.find(p.id); shot != firingAge.end()) {
                    const float age = static_cast<float>(shot->second);
                    kick = 1 - age / static_cast<float>(kAttackTicks);
                    const auto& attack = actionClip(plantShoot_, pose.model, {"Shoot", "Attack", "Fire", "Spit", "Produce"});
                    applyFiniteAttackPose(pose, attack, age, static_cast<float>(kAttackTicks), true);
                }
                applyHitPose(pose, snap.tick, p.damagePulse);
                if (!drawBattleUnit(r, true, p.type, pose, reference, kick > 0, -8 * kick,
                                    1, nullptr, 0, 0, kick, false, hurtAmount(snap.tick, p.damagePulse))) {
                    const bool drawn = drawSupplement(r, standbyArt_.get(), plantStandbyArt(p.type), pose,
                                                      battleHeight(true, p.type), -9 * kick);
                    drawPlantMarker(r, p.type, anchorX, anchorY, drawn);
                }
                drawCostumeBadge(r, p.type, anchorX + cellW * .27f, anchorY - 14, 8);
                if (p.hp < p.maxHp * 0.999) {
                    rect(r, anchorX - 30, anchorY + 6, 60, 5, SDL_Color{22, 34, 20, 190});
                    rect(r, anchorX - 30, anchorY + 6,
                         static_cast<float>(60.0 * p.hp / std::max(p.maxHp, 1.0)), 5,
                         SDL_Color{126, 220, 108, 255});
                }
            }
            for (const auto* event : plantDeaths) {
                const auto& details = event->at("details");
                if (details.at("row").get<int>() != lane) continue;
                const auto type = details.at("type").get<std::string>();
                const auto age = snap.tick - event->at("tick").get<std::uint64_t>();
                const float life = 1 - static_cast<float>(age) / static_cast<float>(kExitTicks);
                ActorPose pose;
                pose.model = plantModel(type);
                pose.x = boardX + (static_cast<float>(details.at("col").get<int>()) + 0.5f) * cellW;
                pose.y = boardY + (static_cast<float>(details.at("row").get<int>()) + 1) * cellH - 14;
                pose.y += (1 - life) * 10;
                pose.alpha = life;
                pose.animation = actionClip(deathClips_, pose.model, {"Die", "Death", "Disappear"});
                pose.seconds = static_cast<float>(age) / 60;
                const auto idle = plantIdle_.find(type);
                const std::string reference = idle == plantIdle_.end() ? "Idle" : idle->second;
                if (!drawBattleUnit(r, true, type, pose, reference, false, -(1 - life) * 26, .75f + .25f * life))
                    drawSupplement(r, standbyArt_.get(), plantStandbyArt(type), pose,
                                   battleHeight(true, type) * life, -(1 - life) * 26);
            }
            for (const auto& z : snap.zombies) {
                if (!z.visible) continue;
                const auto boss = std::find_if(bossStates.begin(), bossStates.end(),
                    [id = z.id](const auto& state) { return state.id == id; });
                const bool staged = boss != bossStates.end() && boss->stages > 0;
                const auto placement = projectZombie(z, staged ? &*boss : nullptr, spread);
                if (const auto* actor = world_->zombieById(z.id); actor && actor->marketAllyUntil != 0) {
                    groundShadow(r, placement.feet.x, placement.feet.y, cellW * .39f, {77, 235, 164, 205});
                }
                if (static_cast<int>(std::lround(placement.row)) != lane) continue;
                const auto [anchorX, anchorY] = placement.feet;
                const float groundY = placement.groundY;
                const bool artillery = z.type == engine::kArtilleryBoss;
                const bool rift = z.type == engine::kRiftBoss;
                if (z.family == "boss" && (artillery || rift) && (staged || z.hp <= 0)) {
                    const SDL_FPoint feet{anchorX, groundY};
                    const auto drawMachine = [&](const engine::BossState& state, SDL_FPoint anchor,
                                                 bool hit, float alpha) {
                        if (artillery) drawArtilleryBoss(r, state, anchor, hit, alpha);
                        else drawRiftBoss(r, state, anchor, hit, alpha, seconds);
                    };
                    if (staged) {
                        drawMachine(*boss, feet, damageFlash(snap.tick, z.damagePulse), 1.f);
                    } else {
                        const float fade = 1 - static_cast<float>(std::min(snap.tick - z.deathTick, kExitTicks)) /
                                                   static_cast<float>(kExitTicks);
                        drawMachine({}, {feet.x, feet.y + (1 - fade) * 8}, false, fade);
                    }
                    continue;
                }
                const int groundCol = std::clamp(static_cast<int>(std::floor(placement.column)), 0, snap.cols - 1);
                actorShadow(r, anchorX, groundY, cellW * .35f, groundY - anchorY, world_->waterlogged(groundCol));
                ActorPose pose;
                pose.model = zombieModel(z.type);
                pose.x = anchorX;
                pose.y = anchorY;
                // The supplied walking rigs already face into the board.
                const float walkSeconds = static_cast<float>(z.motionTick) / 60.f + static_cast<float>(z.id % 11) * .37f;
                pose.seconds = walkSeconds;
                const auto walk = zombieWalkOf(z.type);
                const std::string idle = staged ? bossClip(pose.model, "idle").name : std::string{};
                const std::string reference = !idle.empty() ? idle : walk.empty() ? std::string{"Walk"} : walk;
                pose.animation = reference;
                const float enemyScale = boss == bossStates.end() ? static_cast<float>(world_->outsizeScale()) : 1.f;
                const float bossAngle = staged ? poseBoss(pose, *boss) : 0.f;
                if (z.hp <= 0) {
                    const auto age = snap.tick - z.deathTick;
                    const float life = 1 - static_cast<float>(std::min(age, kExitTicks)) /
                                               static_cast<float>(kExitTicks);
                    pose.animation = actionClip(deathClips_, pose.model, {"Die", "Death", "Death1"});
                    pose.seconds = static_cast<float>(age) / 60;
                    pose.alpha = life;
                    pose.y += (1 - life) * 12;
                    if (!drawBattleUnit(r, false, z.type, pose, reference, false, 52 * (1 - life),
                                        .78f + .22f * life))
                        drawSupplement(r, standbyArt_.get(), kIntruderArt, pose,
                                       battleHeight(false, z.type) * life, 52 * (1 - life));
                    continue;
                }
                const bool biting = z.eating && !z.frozen;
                const float stride = std::sin(pose.seconds * (biting ? 15 : 9));
                float effort = 0;
                if (!staged && !z.frozen) applyBitePose(pose, z.id, biting, snap.tick);
                if (biting) effort = (stride + 1) * .5f;
                if (const auto cast = rangedCasts.find(z.id); !z.frozen && cast != rangedCasts.end()) {
                    const auto start = cast->second->at("tick").get<std::uint64_t>();
                    const auto impact = cast->second->at("details").at("impactTick").get<std::uint64_t>();
                    const float elapsed = static_cast<float>(snap.tick - start);
                    const float duration = std::max(1.f, static_cast<float>(impact - start));
                    const float phase = elapsed / duration;
                    effort = std::sin(3.14159265f * std::clamp(phase, 0.f, 1.f));
                    if (!staged) {
                        const auto& attack = actionClip(zombieRanged_, pose.model, {"Throw", "Shoot", "Spell", "Attack"});
                        applyFiniteAttackPose(pose, attack, elapsed, duration);
                    }
                }
                if (!staged && !z.frozen) applyHitPose(pose, snap.tick, z.damagePulse);
                else if (damageFlash(snap.tick, z.damagePulse)) pose.tint = {255, 191, 168, 255};
                if (z.frozen) pose.tint = SDL_Color{143, 202, 253, 255};
                const bool armored = z.armor > 0;
                ActorPose rig;
                ActorArtAnchors anchors{};
                bool drawnActor = false;
                if (staged && pose.animation != reference) {
                    const float share = bossClipShare(*boss);
                    if (share < 1) {
                        ActorPose rest = pose;
                        rest.animation = reference;
                        rest.seconds = walkSeconds;
                        rest.alpha *= 1 - share;
                        drawnActor = drawBattleUnit(r, false, z.type, rest, reference, false, bossAngle, enemyScale);
                    }
                    if (share > 0) {
                        ActorPose action = pose;
                        action.alpha *= share;
                        drawnActor |= drawBattleUnit(r, false, z.type, action, reference, false, bossAngle, enemyScale, &rig);
                    }
                } else {
                    drawnActor = drawBattleUnit(r, false, z.type, pose, reference,
                                               effort > .35f,
                                               staged ? bossAngle : 4 * stride, enemyScale, &rig, 0, 0,
                                               effort, !staged && !biting && effort == 0 &&
                                               z.airborneProgress <= 0,
                                               z.frozen ? 0.f : hurtAmount(snap.tick, z.damagePulse), &anchors,
                                               armored);
                }
                if (!drawnActor) {
                    const bool drawn = drawSupplement(r, standbyArt_.get(), kIntruderArt, pose,
                                                      battleHeight(false, z.type) * enemyScale,
                                                      staged ? bossAngle : 6 * stride);
                    if (drawn) {
                        const auto definition = catalog_.zombies.find(z.type);
                        const std::string label = definition != catalog_.zombies.end() &&
                                                  !definition->second.name.empty() ? definition->second.name : z.type;
                        drawSupplementLabel(r, staged ? pose.x : anchorX, staged ? pose.y : anchorY, label);
                    } else {
                        SDL_Color tint = staged || z.frozen ? pose.tint : SDL_Color{112, 140, 104, 255};
                        tint.a = static_cast<Uint8>(255 * pose.alpha);
                        rect(r, (staged ? pose.x : anchorX) - 18, (staged ? pose.y : anchorY) - 60, 36, 60, tint);
                    }
                }
                if (armored || droppedArmor.contains(z.id)) {
                    ActorPose gear;
                    gear.model = pose.model;
                    gear.seconds = pose.seconds;
                    gear.flip = pose.flip;
                    const bool attached = !rig.model.empty() &&
                        (actorBonePosition(assets_, rig, "head", gear.x, gear.y) ||
                         actorBonePosition(assets_, rig, "Head", gear.x, gear.y) ||
                         actorBonePosition(assets_, rig, "head1", gear.x, gear.y));
                    const float size = std::clamp(cellW * .15f, 8.0f, 20.0f);
                    const auto head = attached ? SDL_FPoint{gear.x, gear.y - size * .22f} :
                        drawnActor && !staged && rig.model.empty() ? anchors.head : SDL_FPoint{
                        pose.x - size * .24f, pose.y - std::min(battleHeight(false, z.type), pose.y - kActorTop) * .82f};
                    if (droppedArmor.contains(z.id)) equipmentHeads.emplace(z.id, ArmorDropOrigin{head, groundY});
                    if (armored && !anchors.integratedArmor) {
                        bool metal = false;
                        gear.armature = zombieArmorArmature(z, pose.model, metal);
                        gear.scale = rig.scale;
                        if (!attached || drawActor(r, assets_, gear) == 0) drawFallbackGear(r, head, size, 0, metal, 255);
                    }
                }
                const double total = zombieTotal(z);
                const double remaining = z.hp + z.armor;
                rect(r, anchorX - 26, anchorY + 4, 52, 5, SDL_Color{30, 18, 18, 170});
                rect(r, anchorX - 26, anchorY + 4,
                     static_cast<float>(52.0 * std::clamp(remaining / total, 0.0, 1.0)), 5,
                     SDL_Color{226, 82, 62, 255});
                for (std::size_t i = 0; i < std::min<std::size_t>(z.elements.size(), 4); ++i) {
                    const auto& element = z.elements[i];
                    const SDL_Color tint = element == "fire" ? SDL_Color{243, 129, 68, 255} :
                                           element == "ice" ? SDL_Color{125, 215, 250, 255} :
                                           element == "water" ? SDL_Color{103, 156, 247, 255} :
                                           element == "wind" ? SDL_Color{159, 221, 161, 255} :
                                           SDL_Color{195, 145, 235, 255};
                    circle(r, anchorX - 21 + static_cast<float>(i) * 10, anchorY + 15, 4, tint);
                }
            }
        }
        std::erase_if(bites_, [&](const auto& entry) { return entry.second.sampleTick != snap.tick; });
        drawVolcanoCues(r, snap.tick);
        // Flight, trails and impact project the same swept lane coordinates into the view.
        const float shotTop = boardY + 12.0f;
        const float shotBottom =
            boardY + static_cast<float>(snap.rows > 0 ? snap.rows : 5) * cellH - 12.0f;
        for (const auto& shot : world_->shots()) {
            if (!shot.alive) continue;
            const ShotFlight flight{shot.trajectory, static_cast<float>(shot.row), static_cast<float>(shot.launchX),
                                    static_cast<float>(shot.launchYRows), static_cast<float>(shot.landX)};
            const auto heightAt = [&](float column) {
                return flight.heightAt(column, boardY, cellH, shotTop, shotBottom);
            };
            const float column = static_cast<float>(shot.x);
            const float x = boardX + column * cellW;
            const float y = heightAt(column);
            const auto style = projectileArtStyle(shot.projectileType, shot.element, flight.lobbed());
            const auto tone = projectileArtColor(style, projectileTint(shot.element));
            const float radius = shot.lobbed ? 10.f : 7.f;
            const auto headingAt = [&](float sample) {
                return std::atan2(heightAt(sample + .05f) - heightAt(sample - .05f), cellW * .10f);
            };
            if (shot.trajectory != engine::Trajectory::stationary) {
                for (int i = 3; i > 0; --i) {
                    const float sample = column - .085f * static_cast<float>(i);
                    if (sample < shot.launchX) continue;
                    auto trailTone = tone;
                    trailTone.a = static_cast<Uint8>(115 - i * 28);
                    drawProjectileArt(r, style, {boardX + sample * cellW, heightAt(sample)},
                        radius * (.7f - .13f * i), headingAt(sample), trailTone);
                }
            }
            const float roll = style == ProjectileArtStyle::pelt ? (column - static_cast<float>(shot.launchX)) * 1.8f : 0.f;
            drawProjectileArt(r, style, {x, y}, radius, headingAt(column) + roll, tone);
        }
        for (const auto* event : lightningChains) {
            const auto& points = event->at("details").at("points");
            const auto age = snap.tick - event->at("tick").get<std::uint64_t>();
            const auto alpha = static_cast<Uint8>(220 - 15 * age);
            const auto project = [&](const Json& point) {
                return SDL_FPoint{boardX + point[1].get<float>() * cellW,
                                  boardY + (point[0].get<float>() + .5f) * cellH};
            };
            for (std::size_t index = 1; index < points.size(); ++index) {
                const auto from = project(points[index - 1]);
                const auto to = project(points[index]);
                const SDL_FPoint bend{std::lerp(from.x, to.x, .45f),
                                      std::lerp(from.y, to.y, .45f) - cellH * .12f};
                cueLine(r, from, bend, {140, 224, 255, alpha});
                cueLine(r, bend, to, {219, 249, 255, alpha});
                circle(r, to.x, to.y, 3, {232, 251, 255, alpha});
            }
        }
        for (const auto* event : shotImpacts) {
            const auto& detail = event->at("details");
            const float age = static_cast<float>(snap.tick - event->at("tick").get<std::uint64_t>()) / 16;
            const ShotFlight flight{detail.at("trajectory").get<engine::Trajectory>(), detail.at("row").get<float>(),
                detail.at("launchX").get<float>(), detail.at("launchYRows").get<float>(), detail.at("landX").get<float>()};
            const float column = detail.at("x").get<float>();
            const float x = boardX + column * cellW;
            const float y = flight.heightAt(column, boardY, cellH, shotTop, shotBottom);
            const auto element = detail.value("element", "");
            const auto style = projectileArtStyle(detail.at("projectile").get_ref<const std::string&>(),
                                                  element, flight.lobbed());
            auto tone = projectileArtColor(style, projectileTint(element));
            if (style == ProjectileArtStyle::seed) {
                impactFlare(r, x, y, age, 23, tone);
                continue;
            }
            tone.a = static_cast<Uint8>(240 * (1 - age));
            for (int i = 0; i < 5; ++i) {
                const float direction = (static_cast<float>(i) + .24f) * 1.256637f;
                const float distance = (7 + 21 * age) * (i % 2 == 0 ? 1.f : .72f);
                drawProjectileArt(r, style, {x + std::cos(direction) * distance,
                    y + std::sin(direction) * distance * .68f}, 5 - 3 * age, direction, tone);
            }
        }
        for (const auto& [id, event] : rangedCasts) {
            const auto caster = std::find_if(snap.zombies.begin(), snap.zombies.end(),
                [id](const auto& z) { return z.id == id && z.hp > 0; });
            if (caster == snap.zombies.end()) continue;
            const auto& detail = event->at("details");
            const auto start = event->at("tick").get<std::uint64_t>();
            const auto stop = detail.at("impactTick").get<std::uint64_t>();
            const float phase = static_cast<float>(snap.tick - start) / std::max(1.f, static_cast<float>(stop - start));
            const auto attack = detail.at("attack").get<std::string>();
            const auto tint = projectileTint({}, attack);
            const float x0 = boardX + detail.at("x").get<float>() * cellW;
            const float y0 = boardY + (detail.at("row").get<float>() + .32f) * cellH;
            const float x1 = boardX + (detail.at("targetColumn").get<float>() + .5f) * cellW;
            const float y1 = boardY + (detail.at("targetRow").get<float>() + .77f) * cellH;
            if (attack == "heavy_strike") {
                if (caster->windingUpSmash)
                    groundShadow(r, x1, y1, cellW * (.22f + phase * .14f),
                                 {255, 147, 66, static_cast<Uint8>(70 + phase * 110)});
                continue;
            }
            groundShadow(r, x1, y1, cellW * .23f, {tint.r, tint.g, tint.b, static_cast<Uint8>(70 + phase * 85)});
            for (int i = 3; i >= 0; --i) {
                const float t = std::max(0.f, phase - .065f * static_cast<float>(i));
                const float arc = attack == "lotus_drop" ? .86f * (1 - t * t) :
                                  attack == "frost_lob" ? 2.9f * t * (1 - t) :
                                  attack == "reed_chain" ? .048f * std::sin(t * 48) : .16f * std::sin(t * 20);
                const float x = attack == "lotus_drop" ? x1 : std::lerp(x0, x1, t);
                const float y = std::max(shotTop, std::lerp(y0, y1, t) - cellH * arc);
                circle(r, x, y, 8 - i, {tint.r, tint.g, tint.b, static_cast<Uint8>(220 - i * 49)});
            }
        }
        for (const auto* event : rangedImpacts) {
            const auto& detail = event->at("details");
            const float age = static_cast<float>(snap.tick - event->at("tick").get<std::uint64_t>()) / 26;
            const float x = boardX + (detail.at("column").get<float>() + .5f) * cellW;
            const float y = boardY + (detail.at("row").get<float>() + .76f) * cellH;
            const auto attack = detail.at("attack").get<std::string>();
            impactFlare(r, x, y, age, attack == "draft_gust" ? cellW * .6f : cellW * .36f,
                        projectileTint({}, attack));
        }
        std::erase_if(armorDropOrigins_, [&](const auto& entry) { return snap.tick - entry.first.second >= 26; });
        for (const auto* event : armorDrops) {
            const auto& detail = event->at("details");
            const auto id = detail.at("id").get<engine::EntityId>();
            const auto tick = event->at("tick").get<std::uint64_t>();
            const auto key = std::pair{id, tick};
            auto origin = armorDropOrigins_.find(key);
            if (origin == armorDropOrigins_.end()) {
                if (const auto head = equipmentHeads.find(id); head != equipmentHeads.end()) {
                    origin = armorDropOrigins_.emplace(key, head->second).first;
                } else {
                    const auto owner = std::find_if(snap.zombies.begin(), snap.zombies.end(),
                        [id](const auto& z) { return z.id == id; });
                    if (owner == snap.zombies.end() || !owner->visible) continue;
                    const float x = boardX + static_cast<float>(owner->x) * cellW;
                    const float groundY = boardY + (static_cast<float>(owner->row) + 1.f) * cellH - 10.f;
                    const float lift = static_cast<float>(owner->airborneProgress) * 48.f;
                    const float headY = groundY - lift - battleHeight(false, owner->type) * .79f;
                    origin = armorDropOrigins_.emplace(key, ArmorDropOrigin{{x, headY}, groundY}).first;
                }
            }
            const auto armor = detail.value("armor", std::string{});
            const bool metal = armor.find("bucket") != std::string::npos || armor.find("metal") != std::string::npos ||
                               armor.find("steel") != std::string::npos;
            const float age = static_cast<float>(snap.tick - tick) / 26;
            const auto fall = equipmentFall(age, metal);
            const float size = std::clamp(cellW * .15f, 8.f, 20.f);
            const auto& start = origin->second;
            const float x = start.head.x + fall.x * cellW;
            const float y = std::lerp(start.head.y, start.groundY - size * .42f, fall.y);
            const float opacity = 1 - age * age;
            if (fall.y > .65f)
                groundShadow(r, x, start.groundY + 2.f, size * .74f,
                             {26, 23, 16, static_cast<Uint8>(opacity * 88 * fall.y)});
            drawFallbackGear(r, {x, y}, size, fall.angle, metal, static_cast<Uint8>(230 * opacity));
        }
        for (const auto& mower : snap.mowers)
            if (mower.state < 2) {
                const float x = boardX + static_cast<float>(mower.x) * cellW,
                            y = boardY + (static_cast<float>(mower.row) + 0.78f) * cellH;
                ActorPose pose;
                pose.x = x;
                pose.y = y + 10;
                const float tilt = mower.state == 1 ? 4 * std::sin(seconds * 20) : 0;
                if (const auto* frame = battleArt_.prop(battleArt_.sweeper)) {
                    const float width = std::min(cellW * .94f, cellH * .74f * frame->w / frame->h);
                    groundShadow(r, pose.x, pose.y + 1, width * .45f, {32, 26, 17, 116});
                    if (drawSupplement(r, battleArt_.props.get(), *frame, pose, width, tilt)) continue;
                }
                if (drawSupplement(r, standbyArt_.get(), kSweeperArt, pose,
                                   std::clamp(cellW * 0.84f, 32.0f, 78.0f), tilt))
                    continue;
                rect(r, x - 24, y - 16, 48, 22, SDL_Color{186, 44, 38, 255});
                rect(r, x - 24, y - 2, 48, 6, SDL_Color{120, 24, 22, 255});
                circle(r, x - 14, y + 10, 7, SDL_Color{34, 34, 34, 255});
                circle(r, x + 14, y + 10, 7, SDL_Color{34, 34, 34, 255});
            }
        for (const auto& pickup : visiblePickups_) {
            const auto [x, y] = pickup.center;
            const float radius = pickup.radius;
            if (pickup.kind == PickupKind::sun) {
                reimagined::glow(r, x, y, radius * 1.42f, radius * 1.4f, {255, 199, 83, 82});
                drawSunIcon(r, {x - radius, y - radius, 2.f * radius, 2.f * radius});
            } else {
                drawEnergyLeaf(r, pickup.center, radius);
            }
        }
        for (const auto* reaction : reactions) {
            const auto& detail = reaction->at("details");
            const float age = static_cast<float>(snap.tick - reaction->at("tick").get<std::uint64_t>());
            const float x = boardX + detail.at("x").get<float>() * cellW;
            const float lane = boardY + static_cast<float>(detail.at("row").get<int>()) * cellH;
            if (age < 30) {
                const auto attack = detail.at("attack").get<std::string>();
                const auto attached = detail.at("attached").get<std::string>();
                const float phase = age / 30;
                impactFlare(r, x, lane + cellH * .59f, phase, cellW * .48f, projectileTint(attack));
                impactFlare(r, x + 8 * phase, lane + cellH * .47f - 19 * phase, phase, cellW * .28f,
                            projectileTint(attached));
            }
            drawSupplementLabel(r, x, std::max(lane - age * .32f, kActorTop + 14),
                                detail.at("name").get<std::string>());
        }
        for (const auto* blast : deathBlasts) {
            const auto& detail = blast->at("details");
            const float age = static_cast<float>(snap.tick - blast->at("tick").get<std::uint64_t>()) /
                              static_cast<float>(kExitTicks);
            const float x = boardX + detail.at("x").get<float>() * cellW;
            const float y = boardY + (static_cast<float>(detail.at("row").get<int>()) + .65f) * cellH;
            const auto radius = static_cast<int>(std::clamp(detail.value("radius", 1.0f) * cellW * (.36f + .55f * age),
                                                            8.0f, 135.0f));
            circle(r, x, y, radius, SDL_Color{248, 143, 62, static_cast<Uint8>(136 * (1 - age))});
        }
        if (!started_ && loadout_) {
            drawLoadout();
            return;
        }
        using reimagined::Material;
        skin_.band({3, 1, 1274, 106});
        skin_.face({14, 15, 126, 74}, Material::recess);
        drawSunIcon(r, kSunHudIcon);
        const std::string sunText = std::to_string(snap.sun);
        const int sunSize = text_.width(sunText, 30) > 58 ? 22 : 30;
        reimagined::label(text_, 134 - text_.width(sunText, sunSize), 33, sunSize,
                          reimagined::cream, sunText);
        // A1 (T80): a vasebreaker board has no seed bank - the engine refuses every plant call
        // with "no seed bank" - so the strip would only offer cards that cannot be played. It is
        // drawn empty and a hint takes its place. `count` is the only thing the loop below keys
        // off, so an ordinary level keeps the identical strip and its frame stays byte for byte.
        const bool vaseBoard = vaseOnly();
        const bool preparing = world_->waitingForLastStand();
        const auto& cards = activeCards();
        const bool belt = world_->conveyorLevel();
        const std::size_t count = vaseBoard ? 0 : cards.size();
        const bool compact = count > 4;
        const float step = cardStep(count), body = cardBody(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& card = cards[i];
            const float x = kDeckLeft + static_cast<float>(i) * step;
            const float center = x + body * 0.5f;
            const int cost = belt ? 0 : world_->plantSunCost(card);
            const bool affordable = snap.sun >= cost;
            const bool selected = selected_ == static_cast<int>(i);
            skin_.tile({x, 12, body, 84}, selected ? Material::leaf :
                       affordable ? Material::bronze : Material::locked, 3);
            const auto idle = plantIdle_.find(card);
            const std::string reference = idle == plantIdle_.end() ? "Idle" : idle->second;
            const SDL_FRect portrait{compact ? x + 4 : x + 5, compact ? 36.0f : 23.0f,
                                    compact ? body - 8 : body * .43f, compact ? 36.0f : 62.0f};
            drawCardPortrait(r, card, reference, portrait, seconds);
            if (belt && world_->conveyorCardBoosted(i))
                drawEnergyLeaf(r, {x + body - 11, 33}, 8);

            const std::string name = zhName(catalog_, card);
            const auto price = std::to_string(cost);
            const auto readyTick = belt ? 0 : world_->cooldown(card);
            const std::uint64_t remaining = readyTick > snap.tick ? readyTick - snap.tick : 0;
            if (compact) {
                text_.drawCentered(center, 18, 13, cream, fitLabel(text_, name, 13, body - 8));
                const std::string shortcut = i < 8 ? " · " + std::to_string(i + 1) : "";
                text_.drawCentered(center, 74, 13, cream, price + shortcut);
            } else {
                int nameSize = 17;
                while (nameSize > 11 && text_.width(name, nameSize) > body * 0.45f)
                    --nameSize;
                text_.draw(center, 16, nameSize, SDL_Color{252, 246, 224, 255},
                           fitLabel(text_, name, nameSize, body * .46f));
                if (remaining == 0) {
                    text_.draw(center, 44, 15, SDL_Color{255, 232, 168, 255}, price);
                    text_.draw(center + body * 0.3f, 44, 15, SDL_Color{226, 206, 160, 235}, "阳");
                }
                text_.drawCentered(center, 72, 13, SDL_Color{240, 228, 198, 220}, std::to_string(i + 1));
            }
            if (remaining > 0) {
                const double fullCooldown = static_cast<double>(ticksOf(world_->plantPacketCooldown(card)));
                const float fraction =
                    std::clamp(static_cast<float>(static_cast<double>(remaining) / std::max(fullCooldown, 1.0)), 0.0f, 1.0f);
                rect(r, x, 12, body, 84.0f * fraction, SDL_Color{16, 24, 20, 170});
                text_.drawCentered(x + body * 0.5f, 40, 20, cream,
                                   std::to_string((remaining + 59) / 60) + "s");
            }
        }
        if (vaseBoard) reimagined::label(text_, 200, 26, 26, cream, "砸罐子");
        if (world_->tideMode()) {
            const auto ready = world_->tidePumpReadyTick();
            const auto label = ready > snap.tick ? "水泵 " + std::to_string((ready - snap.tick + 59) / 60) + " 秒"
                                                : std::string("水泵 [T]");
            skin_.face(kTidePumpButton, ready > snap.tick ? Material::locked :
                tidePumpSelected_ ? Material::leaf : Material::silver);
            reimagined::centered(text_, 90, 119, 17, ready > snap.tick ? cream : ink, label);
        }
        if (const std::string hint = challengeHint(*world_); !hint.empty()) {
            const float width = text_.width(hint, 17);
            skin_.face({1242 - width - 22, 112, width + 22, 34}, Material::recess);
            reimagined::label(text_, 1242 - width - 10, 119, 17, cream, hint);
        }
        const auto* trial = findOfflineTrial(level_.id);
        const bool lightTrial = world_->sunGoal() > 0;
        if (world_->riftEncounter()) drawRiftBattery(r, world_->riftBattery(), snap.status);
        if (lightTrial) {
            const auto ticksLeft = world_->sunDeadline() > snap.tick ? world_->sunDeadline() - snap.tick : 0;
            const auto secondsLeft = static_cast<int>(std::ceil(static_cast<double>(ticksLeft) *
                                                               engine::World::stepSeconds));
            reimagined::label(text_, 216, 26, 26, cream, "拾光计时");
            reimagined::label(text_, 748, 20, 20, cream,
                "阳光 " + std::to_string(world_->collectedSuns()) + " / " + std::to_string(world_->sunGoal()));
            reimagined::label(text_, 748, 51, 18, cream, std::to_string(secondsLeft) + " 秒");
        } else {
            const auto boss = std::find_if(bossStates.begin(), bossStates.end(),
                [](const auto& state) { return state.stages > 0; });
            if (boss != bossStates.end())
                text_.draw(748, 18, 18, cream, (boss->type == engine::kRiftBoss ? "裂隙阶段 " : "领主阶段 ") +
                           std::to_string(boss->stageIndex + 1) + " / " +
                           std::to_string(boss->stages));
            else if (!vaseBoard)
                text_.draw(748, 18, 18, cream,
                           "第 " + std::to_string(snap.wave) + " / " + std::to_string(snap.waves) + " 波");
            text_.draw(748, 53, 16, SDL_Color{206, 220, 198, 255},
                       preparing ? "部署中" : "僵尸 " + std::to_string(snap.zombies.size()) +
                                             "  ·  " + clockText(snap.tick));
            // The wave meter: wave N of M as one bar, because a raw tick counter told the player
            // nothing about how much of the level was left.
            {
                float share = boss != bossStates.end() && boss->maxHp > 0
                                        ? std::clamp(static_cast<float>(boss->hp / boss->maxHp), 0.f, 1.f)
                                    : snap.waves > 0
                                        ? std::clamp(static_cast<float>(snap.wave) /
                                                         static_cast<float>(snap.waves),
                                                     0.0f, 1.0f)
                                        : 0.0f;
                if (boss != bossStates.end() && boss->phase == engine::BossPhase::transition) {
                    const float progress = bossProgress(*boss);
                    share *= progress * progress * (3 - 2 * progress);
                }
                skin_.meter({748, 91, 300, 12}, share, false);
                if (boss != bossStates.end() && boss->type == engine::kRiftBoss)
                    drawRiftPhaseRail(r, *boss);
            }
            skin_.button({946, 20, 134, 56}, shovel_ ? Material::leaf : Material::bronze);
            reimagined::centered(text_, 1013, 25, 20, reimagined::cream, "铲子");
            text_.drawCentered(1013, 57, 12, SDL_Color{216, 226, 208, 220}, "S");
        }
        skin_.button({1092, 20, 154, 56}, preparing || world_->paused() ? Material::leaf : Material::violet);
        reimagined::centered(text_, 1169, 25, 20, reimagined::cream,
                             preparing ? "开战" : world_->paused() ? "继续" : "暂停");
        text_.drawCentered(1169, 57, 12, SDL_Color{216, 226, 208, 220}, preparing ? "Enter" : "空格");
        skin_.face({0, 663, 1280, 56}, Material::recess);
        text_.draw(20, 670, 16, SDL_Color{206, 220, 198, 255},
                   lightTrial || vaseBoard ? "R 重开" : "1–8 选卡 · 右键取消 · R 重开");
        text_.draw(20, 692, 16, gold, message_);
        const bool toolsVisible = world_->plantFoodCapacity() > 0 && !lightTrial;
        if (toolsVisible) drawTools();
        drawCollectedPickups(r, snap.tick);
        if (!started_ || world_->paused() || snap.status != "playing") {
            rect(r, 0, 112, 1280, 548, SDL_Color{12, 16, 14, 117});
            skin_.frame({300, 240, 680, 290}, Material::recess, 13);
            const std::string title = !started_ ? sceneTitle_
                                      : world_->paused() ? "已暂停"
                                      : snap.status == "won" ? "关卡完成"
                                      : lightTrial ? "时间到"
                                      : world_->challengeProgress().mode != engine::ChallengeMode::none ||
                                            world_->columnGoal() > 0 ? "挑战未达成"
                                                   : "防线失守";
            reimagined::title(text_, 640 - text_.width(title, 38) * .5f, 279, 38, title);
            const std::string subtitle =
                !started_ ? (trial ? trial->rule : vaseBoard ? "敲开全部罐子并清除僵尸" : "")
                : world_->paused() ? "空格 继续"
                : settleOnFinish_ ? "Enter 返回" : snap.status == "won" ? "R 重开" : "R 重试";
            reimagined::centered(text_, 640, 344, 19, cream, subtitle);
            if (rewards_ && world_->finished()) {
                using reimagined::Currency;
                if (rewards_->gems > 0)
                    reimagined::currencyRow(r, text_, skin_, 640, 382,
                        {{Currency::coins, rewards_->coins}, {Currency::diamonds, rewards_->gems}}, true);
                else
                    reimagined::currencyRow(r, text_, skin_, 640, 382, {{Currency::coins, rewards_->coins}}, true);
                std::string gain = std::to_string(rewards_->seeds.size()) + " 种子包";
                if (rewards_->sprouts > 0) gain += " · " + std::to_string(rewards_->sprouts) + " 嫩芽";
                reimagined::centered(text_, 640, 434, 18, gold, gain);
            }
            if (!started_) {
                skin_.button({440, 430, 400, 60}, Material::leaf);
                reimagined::centered(text_, 640, 444, 26, cream, "开始 [空格]");
            }
        }
    }

    void writeSnapshot(const std::filesystem::path& path) {
        sdl::Surface pixels(SDL_RenderReadPixels(display_.renderer.get(), nullptr), SDL_DestroySurface);
        sdl::require(bool(pixels), "read frame");
        // `--snapshot out.png` has to be a real PNG: the CLI names the file and a BMP payload
        // behind a .png extension would break every downstream viewer.
        const auto extension = path.extension().string();
        if (extension == ".png" || extension == ".PNG")
            sdl::require(IMG_SavePNG(pixels.get(), pathUtf8(path).c_str()), pathUtf8(path) + ": save snapshot");
        else
            sdl::require(SDL_SaveBMP(pixels.get(), pathUtf8(path).c_str()), pathUtf8(path) + ": save snapshot");
    }
    void present() { sdl::present(display_.renderer.get(), "present battle"); }

  private:
    void drawCardPortrait(SDL_Renderer* renderer, const std::string& id, const std::string& reference,
                          const SDL_FRect& box, float seconds) {
        ActorPose pose;
        pose.model = plantModel(id);
        pose.animation = reference;
        pose.seconds = seconds;
        pose.x = box.x + box.w * .5f;
        pose.y = box.y + box.h;
        if (!drawBattleUnit(renderer, true, id, pose, reference, false, 0, 1, nullptr, box.w, box.h) &&
            !drawSupplement(renderer, standbyArt_.get(), plantStandbyArt(id), pose, box.h))
            circle(renderer, pose.x, pose.y - box.h * .35f, std::min(box.w, box.h) * .22f, leaf);
        drawCostumeBadge(renderer, id, box.x + box.w - 7, box.y + box.h - 10, 6);
        if (world_->gardenBoostReady(id)) {
            circle(renderer, box.x + 7, box.y + 7, 7, SDL_Color{67, 126, 78, 255});
            text_.drawCentered(box.x + 7, box.y + 1, 11, cream, "芽");
        }
    }

    void drawCostumeBadge(SDL_Renderer* renderer, const std::string& plant, float x, float y,
                          int radius) const {
        const auto costume = equippedCostumes_.find(plant);
        if (costume == equippedCostumes_.end()) return;
        constexpr std::array enamel{SDL_Color{130, 219, 193, 255}, SDL_Color{247, 181, 92, 255},
                                    SDL_Color{177, 162, 234, 255}, SDL_Color{234, 146, 160, 255}};
        const auto colorIndex = std::hash<std::string>{}(costume->second) % enamel.size();
        circle(renderer, x, y, radius, SDL_Color{84, 55, 37, 255});
        circle(renderer, x, y, radius - 2, enamel[colorIndex]);
        circle(renderer, x - 1, y - 2, radius / 3, cream);
    }

    struct ZombiePlacement {
        float row;
        float column;
        float groundY;
        SDL_FPoint feet;
    };

    ZombiePlacement projectZombie(const engine::ZombieView& zombie, const engine::BossState* staged,
                                  const std::map<engine::EntityId, float>& spread) const {
        const float row = static_cast<float>(staged ? staged->renderRow : zombie.row);
        const float column = static_cast<float>(staged ? staged->renderColumn : zombie.x);
        const auto crowd = spread.find(zombie.id);
        const float x = boardX + column * cellW + (crowd == spread.end() ? 0.f : crowd->second);
        const float groundY = boardY + (row + 1.f) * cellH - 10.f;
        return {row, column, groundY, {x, groundY - static_cast<float>(zombie.airborneProgress) * 48.f}};
    }

    bool largeEnemy(std::string_view id) const {
        return id.find("garg") != std::string_view::npos || id.find("boss") != std::string_view::npos;
    }

    float battleHeight(bool plant, std::string_view id) const {
        if (id.starts_with("zombossmech_fairytale_head")) return cellH * .91f;
        return cellH * (plant ? .96f : largeEnemy(id) ? 1.60f : 1.29f);
    }

    std::string_view actorFamily(bool plant, std::string_view id) const {
        if (plant) {
            const auto found = catalog_.plants.find(std::string(id));
            if (found != catalog_.plants.end()) return found->second.behavior;
        } else {
            const auto found = catalog_.zombies.find(std::string(id));
            if (found != catalog_.zombies.end()) return found->second.behavior;
        }
        return {};
    }

    bool drawBattleUnit(SDL_Renderer* renderer, bool plant, std::string_view id, const ActorPose& ground,
                        const std::string& reference, bool action, float angle, float size = 1,
                        ActorPose* fitted = nullptr, float maxWidth = 0, float maxHeight = 0,
                        float effort = 0, bool walking = false, float hit = 0,
                        ActorArtAnchors* anchors = nullptr, bool armored = true) {
        const float height = maxHeight > 0 ? maxHeight :
                             std::min(battleHeight(plant, id) * size, std::max(32.f, ground.y - kActorTop));
        const float width = maxWidth > 0 ? maxWidth :
                            cellW * (plant ? 1.12f : largeEnemy(id) ? 1.58f : 1.25f) * size;
        const auto remember = [&](std::string_view source) {
            if (auditArtwork_) drawnArtwork_.insert_or_assign((plant ? "plant:" : "zombie:") + std::string(id), source);
            return true;
        };
        if (drawDedicatedUnit(renderer, dedicatedArt_, plant, id, action, ground, height, angle, width, effort,
                              walking, hit, true, anchors))
            return remember("dedicated");
        if (!ground.model.empty()) {
            // Size and placement come from the same fixed frame throughout an action. Using the
            // current frame here would resize and move the feet every time a limb extends.
            const auto key = std::tuple{ground.model, ground.armature, reference, ground.flip};
            const auto [it, inserted] = restBounds_.try_emplace(key);
            if (inserted) {
                ActorPose rest;
                rest.model = ground.model;
                rest.armature = ground.armature;
                rest.animation = reference;
                rest.flip = ground.flip;
                it->second = actorBounds(assets_, rest);
            }
            if (const auto& bounds = it->second; bounds && bounds->w > 0 && bounds->h > 0) {
                ActorPose pose = ground;
                pose.scale = std::min(height / bounds->h, width / bounds->w);
                pose.x -= (bounds->x + bounds->w * .5f) * pose.scale;
                pose.y -= (bounds->y + bounds->h) * pose.scale;
                if (drawActor(renderer, assets_, pose)) {
                    if (fitted) *fitted = std::move(pose);
                    return remember("rig");
                }
            }
        }
        const auto family = actorFamily(plant, id);
        const auto unarmored = plant ? std::string_view{} : paintedActors_.unarmoredVariant(id);
        const auto painting = !armored && !unarmored.empty() ? unarmored : id;
        if (paintedActors_.drawActor(plant, painting, ground, height, width, angle, effort, walking, hit, family, anchors)) {
            if (anchors) anchors->integratedArmor = armored && !unarmored.empty();
            return remember("painted");
        }
        if (illustrations_.drawActor(plant, id, ground, height, width, angle, effort, walking, hit, family, anchors))
            return remember("illustrated");
        remember("stand-in");
        return false;
    }

    const std::string& actionClip(std::map<std::string, std::string>& cache, const std::string& model,
                                  std::initializer_list<const char*> names) {
        const auto [found, inserted] = cache.try_emplace(model);
        if (inserted) found->second = firstAnimation(assets_, model, names, nullptr, false);
        return found->second;
    }

    static float poseWeight(float phase) {
        return phase * phase * (3.f - 2.f * phase);
    }

    void applyFiniteAttackPose(ActorPose& pose, const std::string& attack, float elapsed, float duration,
                               bool released = false) {
        if (attack.empty()) return;
        const auto asset = assets_.tryModel(pose.model, pose.armature);
        const auto* clip = asset.model ? asset.model->findAnimation(attack) : nullptr;
        if (clip == nullptr || clip->frameRate <= 0 || clip->duration <= 0) return;
        const float ramp = std::min(kPoseFadeTicks, duration * .5f);
        const float blend = std::clamp(std::min(elapsed, duration - elapsed) / ramp, 0.f, 1.f);
        float firstFrame = 0.f;
        if (released) {
            // Plant events here record a completed shot, strike, or production cue.
            for (const auto* name : {"Shoot", "shoot", "attackGoal", "chomp", "Produce", "explode"}) {
                const auto cue = clip->eventFrames.find(name);
                if (cue != clip->eventFrames.end()) {
                    firstFrame = static_cast<float>(std::clamp(cue->second, 0, clip->duration));
                    break;
                }
            }
        }
        const float frame = std::lerp(firstFrame, static_cast<float>(clip->duration), elapsed / duration);
        pose.blend = db::PoseBlend{attack, frame / clip->frameRate, poseWeight(blend), false};
    }

    struct BiteMotion {
        std::uint64_t startTick, sampleTick;
        float phase = 0.f;
        bool eating = false;
    };

    void applyBitePose(ActorPose& pose, engine::EntityId id, bool eating, std::uint64_t tick) {
        auto found = bites_.find(id);
        if (found == bites_.end()) {
            if (!eating) return;
            found = bites_.emplace(id, BiteMotion{tick, tick, 0.f, true}).first;
        }
        auto& bite = found->second;
        const float elapsed = static_cast<float>(tick - bite.sampleTick) / kPoseFadeTicks;
        bite.phase = std::clamp(bite.phase + (bite.eating ? elapsed : -elapsed), 0.f, 1.f);
        if (bite.phase == 0.f) {
            if (!eating) {
                bites_.erase(found);
                return;
            }
            if (!bite.eating) bite.startTick = tick;
        }
        bite.eating = eating;
        bite.sampleTick = tick;
        const auto& attack = actionClip(zombieBite_, pose.model, {"Eat", "Attack", "Bite", "_Eat"});
        if (!attack.empty()) {
            const float seconds = static_cast<float>(tick - bite.startTick) / 60.f;
            pose.blend = db::PoseBlend{attack, seconds, poseWeight(bite.phase)};
        }
    }

    void applyHitPose(ActorPose& pose, std::uint64_t tick, std::optional<std::uint64_t> hit) {
        if (!damageFlash(tick, hit)) return;
        pose.tint = {255, 174, 143, 255};
        const auto& clip = actionClip(hitClips_, pose.model, {"Hit", "Hurt", "Damage"});
        if (!clip.empty()) {
            pose.blend.reset();
            pose.animation = clip;
            pose.seconds = static_cast<float>(tick - *hit) / 60;
        }
    }

    SDL_FPoint bossPoint(double row, double column) const {
        return {boardX + static_cast<float>(column) * cellW,
                boardY + (static_cast<float>(row) + .58f) * cellH};
    }

    SDL_FPoint artilleryFeet(const engine::BossState& boss) const {
        return {boardX + static_cast<float>(boss.renderColumn) * cellW,
                boardY + (static_cast<float>(boss.renderRow) + 1.f) * cellH - 10.f};
    }

    ArtilleryRig artilleryRig(const engine::BossState& boss, SDL_FPoint feet, float unit) const {
        const auto landing = boss.targetColumn < 0 ? SDL_FPoint{feet.x - unit * 3, feet.y} :
            bossPoint(boss.targetRow, boss.targetColumn + .5);
        return makeArtilleryRig(boss, feet, landing, unit);
    }

    void drawArtilleryBoss(SDL_Renderer* renderer, const engine::BossState& boss, SDL_FPoint feet,
                           bool hit, float opacity) const {
        using enum engine::BossPhase;
        const float unit = std::min(cellW, cellH);
        if (boss.phase == arrival) {
            const float progress = bossProgress(boss);
            opacity *= .25f + .75f * progress;
            feet.y -= unit * .18f * (1 - progress);
        }
        const auto rig = artilleryRig(boss, feet, unit);
        const auto paint = [opacity](Uint8 red, Uint8 green, Uint8 blue, Uint8 alpha = 255) {
            return SDL_Color{red, green, blue, static_cast<Uint8>(alpha * opacity)};
        };
        const auto point = [feet, unit](float x, float y) {
            return SDL_FPoint{feet.x + x * unit, feet.y + y * unit};
        };
        const auto layer = [&](SDL_FPoint at, float radius, SDL_Color tint) {
            circle(renderer, at.x, at.y, std::max(1, static_cast<int>(radius * unit)), tint);
        };
        const auto dark = paint(21, 27, 35);
        const auto gunmetal = paint(63, 76, 86);
        const auto metal = paint(116, 145, 151);
        const auto edge = paint(176, 199, 194);
        const auto armor = hit ? paint(200, 116, 92) : paint(74, 132, 128);
        const auto brass = paint(207, 153, 67);
        const auto lamp = paint(251, 202, 102);

        groundShadow(renderer, feet.x, feet.y + 2, unit * .77f, paint(9, 16, 14, 132));
        bossPanel(renderer, std::array{point(-.72f, -.24f), point(-.55f, -.45f), point(.59f, -.45f),
                                        point(.73f, -.25f), point(.61f, -.07f), point(-.60f, -.07f)}, dark);
        for (const float x : {-.49f, -.15f, .22f, .53f}) {
            const auto hub = point(x, -.20f);
            layer(hub, .205f, dark);
            layer(hub, .165f, gunmetal);
            layer(hub, .125f, metal);
            layer(hub, .098f, dark);
            const float turn = static_cast<float>(boss.renderColumn) * 2.1f + x + rig.recoil * .016f;
            for (int spoke = 0; spoke < 5; ++spoke) {
                const float angle = turn + static_cast<float>(spoke) * 1.2566371f;
                cueLine(renderer, hub, {hub.x + std::cos(angle) * unit * .088f,
                                       hub.y + std::sin(angle) * unit * .088f}, brass);
            }
            layer(hub, .035f, brass);
        }
        bossPanel(renderer, std::array{point(-.74f, -.27f), point(-.59f, -.60f), point(.45f, -.62f),
                                        point(.69f, -.50f), point(.72f, -.28f)}, dark);
        bossPanel(renderer, std::array{point(-.66f, -.32f), point(-.52f, -.56f), point(.46f, -.57f),
                                        point(.63f, -.48f), point(.62f, -.34f)}, armor);
        cueLine(renderer, point(-.51f, -.55f), point(.44f, -.55f), edge);
        bossPanel(renderer, std::array{point(-.42f, -.60f), point(-.39f, -.88f), point(-.05f, -1.08f),
                                        point(.43f, -1.08f), point(.61f, -.89f), point(.58f, -.58f)}, dark);
        bossPanel(renderer, std::array{point(-.34f, -.64f), point(-.31f, -.84f), point(-.02f, -1.00f),
                                        point(.41f, -1.00f), point(.54f, -.86f), point(.52f, -.65f)}, armor);
        bossPanel(renderer, std::array{point(-.03f, -.86f), point(.12f, -.94f), point(.42f, -.94f),
                                        point(.45f, -.83f), point(.40f, -.75f), point(.01f, -.75f)}, dark);
        cueLine(renderer, point(.12f, -.88f), point(.41f, -.88f), lamp);
        for (int vent = 0; vent < 5; ++vent) {
            const float x = .04f + static_cast<float>(vent) * .074f;
            cueLine(renderer, point(x, -.70f), point(x + .018f, -.66f), dark);
        }
        for (int stage = 0; stage < 3; ++stage) {
            const float x = -.27f + static_cast<float>(stage) * .13f;
            layer(point(x, -.44f), .047f, dark);
            layer(point(x, -.44f), .023f, stage <= boss.stageIndex ? lamp : metal);
        }
        for (const float x : {-.56f, .52f}) {
            layer(point(x, -.44f), .036f, dark);
            layer(point(x, -.44f), .019f, edge);
        }

        const auto tube = [&](float distance, float offset) {
            return alongBarrel(rig.pivot, rig.direction, unit * distance - rig.recoil, unit * offset);
        };
        bossPanel(renderer, std::array{tube(-.10f, -.095f), tube(.56f, -.078f), tube(.62f, .079f),
                                        tube(-.10f, .105f)}, dark);
        bossPanel(renderer, std::array{tube(.02f, -.059f), tube(.53f, -.051f), tube(.56f, .037f),
                                        tube(.02f, .061f)}, metal);
        cueLine(renderer, tube(.06f, -.051f), tube(.51f, -.045f), edge);
        bossPanel(renderer, std::array{tube(.50f, -.103f), tube(.65f, -.096f), tube(.65f, .097f),
                                        tube(.50f, .110f)}, dark);
        cueLine(renderer, tube(.55f, -.081f), tube(.55f, .084f), brass);
        layer(rig.pivot, .146f, dark);
        layer(rig.pivot, .107f, gunmetal);
        layer(rig.pivot, .054f, brass);
        if (boss.rocketInFlight && boss.rocketFlightElapsedTicks < 7) {
            const float glow = 1.f - static_cast<float>(boss.rocketFlightElapsedTicks) / 7;
            const auto tip = alongBarrel(rig.muzzle, rig.direction, unit * (.11f + .16f * glow));
            bossPanel(renderer, std::array{tube(.64f, -.063f), tip, tube(.64f, .06f)},
                      paint(254, 162, 68, static_cast<Uint8>(245 * glow)));
            layer(rig.muzzle, .069f, paint(255, 228, 136, static_cast<Uint8>(240 * glow)));
        }
    }

    void drawArtilleryRocket(SDL_Renderer* renderer, const engine::BossState& boss) const {
        if (!boss.rocketInFlight || boss.rocketFlightTicks == 0) return;
        const float unit = std::min(cellW, cellH);
        const auto rig = artilleryRig(boss, artilleryFeet(boss), unit);
        const float age = static_cast<float>(boss.rocketFlightElapsedTicks) / static_cast<float>(boss.rocketFlightTicks);
        const auto flightPoint = [&rig](float t) {
            return SDL_FPoint{std::lerp(rig.flightOrigin.x, rig.landing.x, t),
                              std::lerp(rig.flightOrigin.y, rig.landing.y, t) - 4 * rig.height * t * (1 - t)};
        };
        for (int particle = 10; particle > 0; --particle) {
            const float delay = static_cast<float>(particle) * .019f;
            if (delay >= age) continue;
            const auto smoke = flightPoint(age - delay);
            const auto alpha = static_cast<Uint8>(177 - particle * 14);
            circle(renderer, smoke.x, smoke.y, 3 + particle / 2, SDL_Color{254, 176, 81, alpha});
        }
        const auto head = flightPoint(age);
        const auto ahead = flightPoint(std::min(.999f, age + .018f));
        const float direction = std::atan2(ahead.y - head.y, -(ahead.x - head.x));
        const auto base = alongBarrel(head, direction, -unit * .13f);
        const auto side = [&](float offset) { return alongBarrel(base, direction, 0, offset); };
        bossPanel(renderer, std::array{side(-unit * .037f), head, side(unit * .037f), base},
                  SDL_Color{246, 216, 143, 255});
        circle(renderer, base.x, base.y, 3, SDL_Color{253, 151, 63, 235});
    }

    void drawRiftBoss(SDL_Renderer* renderer, const engine::BossState& boss, SDL_FPoint feet,
                      bool hit, float opacity, float seconds) const {
        using enum engine::BossPhase;
        const float unit = std::min(cellW, cellH);
        const float progress = bossProgress(boss);
        const float attack = boss.phase == windup ? progress :
                             boss.phase == impact ? 1.f :
                             boss.phase == recovery ? 1.f - progress :
                             boss.phase == interrupted ? .4f * (1.f - progress) : 0.f;
        const float settle = boss.phase == transition ? std::sin(progress * 3.14159265f) : 0.f;
        const float appear = boss.phase == arrival ? progress * progress * (3 - 2 * progress) : 1.f;
        opacity *= .25f + .75f * appear;
        const float bob = .021f * std::sin(seconds * 4.f) * opacity;
        const float lift = bob + attack * .085f - settle * .16f + (1 - appear) * .20f;
        const auto tone = [opacity](Uint8 red, Uint8 green, Uint8 blue, Uint8 alpha = 255) {
            return SDL_Color{red, green, blue, static_cast<Uint8>(alpha * opacity)};
        };
        const auto point = [feet, unit](float x, float y) {
            return SDL_FPoint{feet.x + x * unit, feet.y + y * unit};
        };
        const auto body = [&](float x, float y) {
            return point(x - attack * .09f + settle * .10f, y - lift);
        };
        const auto disc = [&](SDL_FPoint at, float radius, SDL_Color tint) {
            circle(renderer, at.x, at.y, std::max(1, static_cast<int>(radius * unit)), tint);
        };
        const auto dark = tone(26, 29, 43);
        const auto shell = hit ? tone(170, 103, 94) : tone(103, 104, 131);
        const auto plate = tone(150, 156, 174);
        const auto bronze = tone(178, 127, 80);
        const auto charge = tone(125, 237, 207);
        const auto alarm = tone(255, 170, 107);
        const auto limb = [&](SDL_FPoint from, SDL_FPoint to, float width, SDL_Color tint) {
            const float distance = std::hypot(to.x - from.x, to.y - from.y);
            const float crossX = (to.y - from.y) * width * unit / distance;
            const float crossY = (from.x - to.x) * width * unit / distance;
            bossPanel(renderer, std::array{SDL_FPoint{from.x + crossX, from.y + crossY},
                                           SDL_FPoint{to.x + crossX, to.y + crossY},
                                           SDL_FPoint{to.x - crossX, to.y - crossY},
                                           SDL_FPoint{from.x - crossX, from.y - crossY}}, tint);
        };

        groundShadow(renderer, feet.x, feet.y + 1, unit * .82f, tone(13, 14, 24, 142));
        for (const float side : {-1.f, 1.f}) {
            const auto shoulder = body(side * .48f, -.65f);
            const auto knee = point(side * (.70f + .07f * attack), -.32f + side * bob);
            const auto toe = point(side * (.82f - .05f * settle), -.085f);
            limb(shoulder, knee, .084f, dark);
            limb(knee, toe, .068f, dark);
            limb(shoulder, knee, .036f, bronze);
            limb(knee, toe, .030f, shell);
            disc(knee, .097f, dark);
            disc(knee, .058f, bronze);
            disc(knee, .026f, charge);
            bossPanel(renderer, std::array{SDL_FPoint{toe.x - .14f * unit, toe.y + .065f * unit},
                                           SDL_FPoint{toe.x - .065f * unit, toe.y - .08f * unit},
                                           SDL_FPoint{toe.x + .07f * unit, toe.y - .08f * unit},
                                           SDL_FPoint{toe.x + .15f * unit, toe.y + .065f * unit}}, dark);
        }
        bossPanel(renderer, std::array{body(-.61f, -.65f), body(-.57f, -1.02f), body(-.26f, -1.16f),
                                       body(.44f, -1.13f), body(.62f, -.86f), body(.51f, -.61f),
                                       body(.18f, -.46f), body(-.37f, -.48f)}, dark);
        bossPanel(renderer, std::array{body(-.53f, -.67f), body(-.48f, -.96f), body(-.23f, -1.08f),
                                       body(.41f, -1.06f), body(.53f, -.85f), body(.46f, -.67f),
                                       body(.16f, -.53f), body(-.34f, -.56f)}, shell);
        bossPanel(renderer, std::array{body(-.47f, -.96f), body(-.23f, -1.08f), body(.40f, -1.06f),
                                       body(.48f, -.94f), body(-.25f, -.94f)}, plate);
        const auto chamber = body(-.02f, -.805f);
        disc(chamber, .209f, dark);
        disc(chamber, .158f, bronze);
        disc(chamber, .128f, tone(37, 69, 79));
        const float spin = seconds * (2.1f + static_cast<float>(boss.stageIndex) * .65f) + attack * 2.f;
        for (int blade = 0; blade < 3; ++blade) {
            const float angle = spin + static_cast<float>(blade) * 2.0943951f;
            const SDL_FPoint tip{chamber.x + std::cos(angle) * unit * .112f,
                                 chamber.y + std::sin(angle) * unit * .112f};
            limb(chamber, tip, .019f, attack > .78f ? alarm : charge);
        }
        disc(chamber, .038f, charge);
        for (int gauge = 0; gauge < boss.stages; ++gauge) {
            const auto socket = body(-.24f + static_cast<float>(gauge) * .107f, -.59f);
            disc(socket, .033f, dark);
            disc(socket, .021f, gauge < boss.stageIndex ? shell : gauge == boss.stageIndex ? alarm : charge);
        }

        const auto cradle = body(-.29f, -1.07f);
        const auto mast = body(-.43f - .15f * attack, -1.31f - .23f * attack);
        limb(cradle, mast, .062f, dark);
        limb(cradle, mast, .027f, plate);
        disc(cradle, .081f, bronze);
        disc(mast, .098f, dark);
        disc(mast, .062f, attack > .78f ? alarm : charge);
        if (attack > .65f) {
            auto spark = bossCue(boss.castAction).color;
            spark.a = static_cast<Uint8>(opacity * (attack - .65f) / .35f * 235);
            for (int ray = 0; ray < 3; ++ray) {
                const float direction = spin * 3.f + static_cast<float>(ray) * 2.0943951f;
                const SDL_FPoint tip{mast.x + std::cos(direction) * .17f * unit,
                                     mast.y + std::sin(direction) * .17f * unit};
                cueLine(renderer, mast, tip, spark);
            }
        }
    }

    void drawRiftBattery(SDL_Renderer* renderer, const engine::RiftBatteryState& battery, std::string_view status) {
        const float x = 16.f;
        const float y = std::max(119.f, boardY + 13.f);
        const float width = std::clamp(boardX - 29.f, 102.f, 154.f);
        skin_.face({x, y, width, 154.f}, reimagined::Material::recess);
        text_.draw(x + 10, y + 8, 17, cream, "裂隙电池");
        const SDL_Color seam{120, 174, 163, 150};
        rect(renderer, x + 10, y + 31, width - 20, 1, seam);
        struct Meter {
            const char* name;
            int total;
            SDL_Color accent;
        };
        const Meter channels[] = {
            {"宝石", battery.gems, {180, 145, 245, 255}},
            {"金币", battery.goldCoins, {241, 193, 88, 255}},
            {"银币", battery.silverCoins, {192, 219, 229, 255}},
            {"幼苗", battery.sprouts, {148, 223, 133, 255}},
        };
        for (std::size_t index = 0; index < std::size(channels); ++index) {
            const auto& channel = channels[index];
            const float row = y + 38 + static_cast<float>(index) * 20;
            circle(renderer, x + 13, row + 7, 3, channel.accent);
            text_.draw(x + 23, row, 14, cream, channel.name);
            const std::string count = std::to_string(channel.total);
            text_.draw(x + width - 11 - text_.width(count, 15), row, 15, channel.accent, count);
        }
        rect(renderer, x + 10, y + 121, width - 20, 1, seam);
        const std::string caption = status == "lost" ? "战斗未完成" : status == "won" ? "结算完成" :
            battery.cleared ? "等待结算" : battery.active ? "胜利后结算" : "等待领主入场";
        text_.draw(x + 10, y + 129, 12, SDL_Color{163, 219, 207, 255}, caption);
    }

    void drawRiftPhaseRail(SDL_Renderer* renderer, const engine::BossState& boss) const {
        const float spacing = 300.f / static_cast<float>(boss.stages);
        for (int phase = 0; phase < boss.stages; ++phase) {
            const SDL_Color tint = phase < boss.stageIndex ? SDL_Color{77, 123, 117, 255} :
                phase == boss.stageIndex ? SDL_Color{247, 183, 100, 255} : SDL_Color{67, 78, 101, 255};
            rect(renderer, 748 + static_cast<float>(phase) * spacing, 105, spacing - 3, 3, tint);
        }
    }

    void drawVolcanoCues(SDL_Renderer* renderer, std::uint64_t tick) const {
        constexpr SDL_Color orange{255, 153, 77, 255};
        for (const auto& strike : world_->volcanoStrikes()) {
            const SDL_FRect area{boardX + static_cast<float>(strike.col) * cellW + 3,
                                 boardY + static_cast<float>(strike.row) * cellH + 3, cellW - 6, cellH - 6};
            const float centerX = area.x + area.w * .5f;
            if (tick >= strike.impactTick) {
                const float progress = static_cast<float>(tick - strike.impactTick) /
                                       static_cast<float>(strike.visibleUntil - strike.impactTick);
                rect(renderer, area.x, area.y, area.w, area.h,
                     {255, 177, 83, static_cast<Uint8>(170 * (1 - progress))});
                impactFlare(renderer, centerX, area.y + area.h * .60f, progress, area.w * .36f, orange);
                continue;
            }

            const float progress = static_cast<float>(tick - strike.warningTick) /
                                   static_cast<float>(strike.impactTick - strike.warningTick);
            const float pulse = .5f + .5f * std::sin(progress * 18.85f);
            rect(renderer, area.x, area.y, area.w, area.h,
                 {107, 43, 27, static_cast<Uint8>(34 + 38 * progress + 28 * pulse)});
            color(renderer, orange.r, orange.g, orange.b);
            sdl::require(SDL_RenderRect(renderer, &area), "draw volcano target");
            rect(renderer, area.x + 4, area.y + area.h - 6, (area.w - 8) * (1 - progress), 3, orange);
            const float markY = area.y + 12;
            circle(renderer, centerX, markY, 9, {67, 33, 24, 235});
            rect(renderer, centerX - 1.5f, markY - 5, 3, 6, orange);
            rect(renderer, centerX - 1.5f, markY + 3, 3, 2, orange);
        }
    }

    void drawBossWarnings(SDL_Renderer* renderer, const engine::Snapshot& snapshot,
                          const engine::BossState& boss) {
        using enum engine::BossPhase;
        if (boss.phase == idle || boss.phase == impact || boss.phase == recovery) return;
        const auto cue = bossCue(boss.castAction);
        const float progress = bossProgress(boss);
        SDL_Color tint = cue.color;
        std::string label;
        if (boss.phase == windup) {
            for (const auto& [row, col] : boss.targets) {
                if (row < 0 || row >= snapshot.rows || col < 0 || col >= snapshot.cols) continue;
                const SDL_FRect area{boardX + static_cast<float>(col) * cellW + 2,
                                     boardY + static_cast<float>(row) * cellH + 3, cellW - 4, cellH - 6};
                SDL_Color fill = tint;
                fill.a = static_cast<Uint8>(35 + progress * 69);
                rect(renderer, area.x, area.y, area.w, area.h, fill);
                color(renderer, tint.r, tint.g, tint.b, 205);
                sdl::require(SDL_RenderRect(renderer, &area), "draw boss target");
                if (progress > 0)
                    rect(renderer, area.x + 4, area.y + area.h - 5, (area.w - 8) * progress, 2, tint);
            }
            const auto tenths = (boss.castRemainingTicks + 5) / 6;
            label = std::string(cue.name) + " · " + std::to_string(tenths / 10) + "." +
                    std::to_string(tenths % 10) + " 秒";
            if (boss.canInterrupt) label += " · 可打断";
        } else if (boss.phase == arrival) {
            label = "领主入场";
        } else if (boss.phase == transition) {
            label = "领主换阶段";
        } else if (boss.phase == interrupted) {
            label = "已打断 · " + std::string(cue.name);
        }
        const int row = std::clamp(boss.targetRow < 0 ? boss.row : boss.targetRow, 0, snapshot.rows - 1);
        const float y = boardY + static_cast<float>(row) * cellH + 6;
        const float width = text_.width(label, 17);
        skin_.face({boardX + 7, y, width + 22, 31}, reimagined::Material::recess);
        reimagined::label(text_, boardX + 18, y + 5, 17, tint, label);
    }

    void drawBossEffects(SDL_Renderer* renderer, const engine::Snapshot& snapshot,
                         const engine::BossState& boss) const {
        using enum engine::BossPhase;
        const float progress = bossProgress(boss);
        const auto actor = bossPoint(boss.renderRow, boss.renderColumn);
        if (boss.phase == idle) return;
        if (boss.phase == arrival || boss.phase == transition || boss.phase == interrupted) {
            const SDL_Color tint = boss.phase == interrupted ? SDL_Color{248, 147, 111, 255} : gold;
            const float envelope = boss.phase == interrupted ? 1 - progress :
                std::sin(progress * 3.14159265f);
            drawBossCellEffect(renderer, BossEffect::rally, actor, progress, envelope, tint);
            return;
        }
        const auto cue = bossCue(boss.castAction);
        const auto valid = [&snapshot](int row, int col) {
            return row >= 0 && row < snapshot.rows && col >= 0 && col < snapshot.cols;
        };
        if (boss.phase == windup) {
            if (boss.rocketFlightTicks > 0) {
                drawArtilleryRocket(renderer, boss);
                return;
            }
            if (cue.effect != BossEffect::shell && cue.effect != BossEffect::flame &&
                cue.effect != BossEffect::portal && cue.effect != BossEffect::drop &&
                cue.effect != BossEffect::water) return;
            SDL_Color trace = cue.color;
            trace.a = static_cast<Uint8>(195 * progress * progress);
            if (boss.targets.empty()) {
                drawBossCellEffect(renderer, cue.effect, actor, progress, .5f * progress, trace);
                return;
            }
            for (const auto& [row, col] : boss.targets) {
                if (!valid(row, col)) continue;
                const auto landing = bossPoint(row, col + .5);
                const auto flight = cue.effect == BossEffect::drop ? SDL_FPoint{landing.x, landing.y - 43} :
                    SDL_FPoint{actor.x - 10, actor.y - cellH * .30f};
                const auto travel = [&](float t) {
                    return SDL_FPoint{std::lerp(flight.x, landing.x, t),
                                      std::lerp(flight.y, landing.y, t) -
                                          37 * std::sin(t * 3.14159265f)};
                };
                if (progress > .55f) {
                    const float t = (progress - .55f) / .45f;
                    const auto point = travel(t);
                    cueLine(renderer, travel(std::max(0.f, t - .15f)), point, trace);
                    circle(renderer, point.x, point.y, 3, trace);
                }
            }
            return;
        }
        const float strength = boss.phase == impact ? 1 - .72f * progress : .28f * (1 - progress);
        const float age = boss.phase == impact ? .73f * progress : .73f + .27f * progress;
        if (cue.effect == BossEffect::beam) {
            std::map<int, int> starts;
            for (const auto& [row, col] : boss.targets) {
                if (valid(row, col)) starts[row] = std::max(starts[row], col);
            }
            SDL_Color edge = cue.color;
            edge.a = static_cast<Uint8>(185 * strength);
            for (const auto& [row, col] : starts) {
                const auto start = bossPoint(row, static_cast<double>(col) + .65);
                const float end = boardX + (start.x - boardX) * .14f * age;
                const float height = 2 + 9 * strength;
                rect(renderer, end, start.y - height * .5f, start.x - end, height, edge);
                cueLine(renderer, {end, start.y}, start, {255, 251, 235, edge.a});
            }
            return;
        }
        for (const auto& [row, col] : boss.targets) {
            if (valid(row, col))
                drawBossCellEffect(renderer, cue.effect, bossPoint(row, col + .5), age, strength, cue.color);
        }
        if (boss.targets.empty() || cue.effect == BossEffect::rally)
            drawBossCellEffect(renderer, cue.effect, actor, age, strength, cue.color);
    }

    struct BossClip {
        std::string name;
        float seconds = 0;
    };

    const BossClip& bossClip(const std::string& model, std::string_view action) {
        const auto [found, inserted] = bossCastClips_.try_emplace(std::pair(model, std::string(action)));
        if (!inserted) return found->second;
        const auto match = [&](std::initializer_list<const char*> names) {
            found->second.name = firstAnimation(assets_, model, names, nullptr, false);
        };
        if (action == "idle") match({"Idle", "idle", "Stand", "power_idle"});
        else if (action == "arrival") match({"Intro", "intro", "intro01", "Enter"});
        else if (action == "transition") match({"Stagger", "Stun", "PhaseChange", "Recover"});
        else if (action.find("Jump") != std::string::npos) match({"Jump", "Leap", "Stomp"});
        else if (action.find("Dive") != std::string::npos) match({"Dive", "Submerge", "Swim"});
        else if (action.find("Walk") != std::string::npos) match({"Walk", "Move"});
        else if (action.find("Rush") != std::string::npos) match({"Rush", "Charge", "Run"});
        else if (action.find("Breath") != std::string::npos) match({"FireBreath", "Breath", "Attack"});
        else if (action.find("Laser") != std::string::npos || action.find("Ray") != std::string::npos)
            match({"Laser", "Ray", "Beam", "Attack"});
        else if (action.find("Wind") != std::string::npos || action.find("Blow") != std::string::npos ||
                 action.find("Fan") != std::string::npos)
            match({"Blow", "Fan", "Wind", "Attack"});
        else if (action.find("Spawn") != std::string::npos || action.find("Summon") != std::string::npos)
            match({"Summon", "Spawn", "Attack"});
        else if (action.find("Howl") != std::string::npos) match({"Howl", "Roar", "Attack"});
        else if (action.find("Drop") != std::string::npos) match({"Drop", "Throw", "Spawn", "Attack"});
        else match({"Fire", "Shoot", "Attack", "Skill"});
        if (!found->second.name.empty()) {
            const auto asset = assets_.tryModel(model, {});
            if (const auto* animation = asset.model == nullptr ? nullptr : asset.model->findAnimation(found->second.name);
                animation != nullptr && animation->frameRate > 0)
                found->second.seconds = static_cast<float>(animation->duration) / animation->frameRate;
        }
        return found->second;
    }

    float poseBoss(ActorPose& pose, const engine::BossState& boss) {
        using enum engine::BossPhase;
        const float phase = bossProgress(boss);
        if (boss.phase == idle) return 0;
        if (boss.phase == arrival || boss.phase == transition) {
            const auto& clip = bossClip(pose.model, engine::bossPhaseName(boss.phase));
            if (!clip.name.empty()) {
                pose.animation = clip.name;
                pose.seconds = std::min(phase, .999f) * clip.seconds;
            }
            const float ease = phase * phase * (3 - 2 * phase);
            if (boss.phase == arrival) {
                pose.alpha = .22f + .78f * ease;
                pose.y -= (1 - ease) * cellH * .20f;
                return (1 - ease) * -9;
            }
            const float recoil = std::sin(phase * 3.14159265f);
            pose.x += 9 * recoil;
            pose.y += 10 * recoil;
            pose.tint = {255, static_cast<Uint8>(255 - 60 * recoil), static_cast<Uint8>(255 - 96 * recoil), 255};
            return 9 * recoil;
        }
        const auto cue = bossCue(boss.castAction);
        const auto& clip = bossClip(pose.model, boss.castAction);
        const float play = boss.actionTotalTicks == 0 ? 0 :
            static_cast<float>(boss.actionElapsedTicks) / static_cast<float>(boss.actionTotalTicks);
        if (!clip.name.empty()) {
            pose.animation = clip.name;
            pose.seconds = std::min(play, .999f) * clip.seconds;
        }
        const float envelope = std::sin(play * 3.14159265f) * (boss.phase == interrupted ? (1 - phase) : 1);
        const auto wash = [envelope](Uint8 component) {
            return static_cast<Uint8>(std::lerp(255.f, static_cast<float>(component), envelope * .45f));
        };
        pose.tint = {wash(cue.color.r), wash(cue.color.g), wash(cue.color.b), 255};
        if (boss.phase == interrupted) {
            const float recoil = std::sin(phase * 3.14159265f);
            pose.x += 14 * recoil;
            pose.y += 10 * recoil;
            return 14 * recoil;
        }
        if (boss.castAction == "ZombossBeachDiveActionDefinition") {
            const float submerged = boss.phase == windup ? std::clamp(phase * 2, 0.f, 1.f)
                                   : boss.phase == impact ? 1 - phase : 0;
            pose.y += submerged * cellH * .22f;
            pose.alpha = 1 - .64f * submerged;
            return 0;
        }
        if (cue.effect == BossEffect::leap) {
            pose.y += boss.phase == windup ? std::sin(phase * 3.14159265f) * 7
                     : boss.phase == impact ? -std::sin(phase * 3.14159265f) * .40f * cellH : 0;
            return -6 * envelope;
        }
        const bool heavy = cue.effect == BossEffect::shell || cue.effect == BossEffect::flame ||
                           cue.effect == BossEffect::beam;
        const float impulse = boss.phase == impact ? std::sin(phase * 3.14159265f) : 0;
        pose.x += (heavy ? -10 * envelope + 14 * impulse : -4 * envelope);
        if (boss.castAction.find("Rush") != std::string::npos) pose.x -= cellW * .55f * impulse;
        pose.y -= 5 * envelope;
        return (heavy ? -8 : -4) * envelope + impulse * 9;
    }

    float bossClipShare(const engine::BossState& boss) const {
        using enum engine::BossPhase;
        const bool entering = boss.phase == arrival || boss.phase == transition;
        const auto elapsed = entering ? boss.phaseElapsedTicks : boss.actionElapsedTicks;
        const auto remaining = entering ? boss.phaseTotalTicks - boss.phaseElapsedTicks :
                                          boss.actionTotalTicks - boss.actionElapsedTicks;
        const float edge = std::min(1.f, static_cast<float>(std::min(elapsed, remaining)) / 9);
        const float amount = edge * edge * (3 - 2 * edge);
        return boss.phase == interrupted ? amount * (1 - bossProgress(boss)) : amount;
    }

    const SDL_FRect& plantStandbyArt(const std::string& type) const {
        const auto definition = catalog_.plants.find(type);
        if (definition == catalog_.plants.end()) return kSucculentArt;
        const auto& family = definition->second.behavior;
        return family == "shoot" || family == "fume" || family == "lob" || family == "instant"
                   ? kKilnArt : kSucculentArt;
    }

    void drawSupplementLabel(SDL_Renderer* renderer, float x, float y, const std::string& label) {
        const float width = std::clamp(cellW - 6, 24.0f, 86.0f);
        rect(renderer, x - width * 0.5f, y - 14, width, 18, SDL_Color{23, 47, 39, 235});
        text_.drawCentered(x, y - 12, 12, cream, fitLabel(text_, label, 12, width - 6));
    }

    void drawPlantMarker(SDL_Renderer* renderer, const std::string& type, float x, float y,
                         bool hasSupplement) {
        if (!plantNames_) {
            const auto root = level_.file.parent_path().parent_path();
            plantNames_ = loc::load(root);
            if (plantNames_->empty() && !root.empty())
                plantNames_ = loc::load({});
        }
        const auto [entry, inserted] = markerLabels_.try_emplace(type);
        if (inserted) {
            std::string key = type;
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
                return static_cast<char>(std::toupper(c));
            });
            entry->second = loc::resolve(*plantNames_, key, zhName(catalog_, type));
        }
        if (hasSupplement) {
            drawSupplementLabel(renderer, x, y, entry->second);
            return;
        }
        const float width = std::clamp(cellW - 6.0f, 20.0f, 92.0f);
        const float left = x - width * 0.5f;
        rect(renderer, left, y - 44, width, 34, SDL_Color{188, 204, 135, 255});
        rect(renderer, left + 1, y - 42, width - 2, 31, SDL_Color{23, 47, 39, 255});
        rect(renderer, x - 2, y - 10, 4, 8, SDL_Color{188, 204, 135, 255});
        int size = 17;
        const auto& label = entry->second;
        while (size > 11 && text_.width(label, size) > width - 6)
            --size;
        text_.drawCentered(x, y - 39, size, cream, fitLabel(text_, label, size, width - 6));
    }

    /// Every model lookup goes through the resolver: `db/<art>` (legacy web export) first, then
    /// the SHUTTLE index joined on the pack's `popAnim`. A miss is reported once, counted by the
    /// asset cache, and drawn as the existing shape stand-in rather than silently skipped.
    std::string modelOf(bool plant, const std::string& type) {
        const std::string art = plant ? plantArt(catalog_, type) : zombieArt(catalog_, type);
        const std::string popAnim =
            plant ? plantPopAnim(catalog_, type) : zombiePopAnim(catalog_, type);
        const auto resolution = assets_.art(art, popAnim);
        if (resolution.hit())
            return resolution.dir;
        reportOnce(reported_, std::string(plant ? "plant " : "zombie ") + type +
                                  ": no skeletal artwork for " +
                                  (art.empty() ? std::string{"<no art key>"} : art) +
                                  (popAnim.empty() ? std::string{} : " / " + popAnim));
        return {};
    }
    std::string plantModel(const std::string& type) { return modelOf(true, type); }
    std::string zombieModel(const std::string& type) { return modelOf(false, type); }
    std::string zombieWalkOf(const std::string& type) {
        const auto found = zombieWalk_.find(type);
        if (found != zombieWalk_.end())
            return found->second;
        std::string error;
        const std::string animation =
            firstAnimation(assets_, zombieModel(type), {"Walk", "_Walk", "Idle"}, &error);
        reportOnce(reported_, error);
        return zombieWalk_.emplace(type, animation).first->second;
    }
    /// S5.11: which armature to draw on the head. The armor sheet names the layer
    /// (`zombie_armor_bucket_norm`), but content models declare their armor armatures as
    /// "Cone"/"Bucket" — the sheet's names only exist on SHUTTLE-derived rigs. So the sheet name
    /// is used only when the loaded model really declares that armature; otherwise the content
    /// `armature`; otherwise the pre-S5.11 default. 13 of the 102 armors carry no ArmorLayers at
    /// all (`counts.withoutArmorLayer`) and 45 of the 55 content zombies have no bridge row, so
    /// the content fallback is the common path, not the exception.
    std::string zombieArmorArmature(const engine::ZombieView& z, const std::string& model, bool& metallic) {
        metallic = false;
        std::string contentArmature;
        const auto definition = catalog_.zombies.find(z.type);
        if (definition != catalog_.zombies.end()) {
            const Json& raw = definition->second.raw;
            const auto armor = raw.find("armor");
            if (armor != raw.end() && armor->is_array() && !armor->empty()) {
                const Json& first = armor->front();
                if (first.is_object()) {
                    const auto armature = first.find("armature");
                    if (armature != first.end() && armature->is_string())
                        contentArmature = armature->get<std::string>();
                    const auto metal = first.find("metal");
                    if (metal != first.end() && metal->is_boolean()) metallic = metal->get<bool>();
                }
            }
        }
        const auto& table = engine::ArmorTable::shared();
        std::vector<engine::ArmorLayer> layers = table.contentArmorLayers(z.type);
        if (layers.empty()) layers = table.zombieArmorLayers(z.type);
        const std::string fallback = contentArmature.empty() ? std::string{"Cone"} : contentArmature;
        if (layers.empty()) return fallback;
        const engine::ArmorLayer& outer = layers.front(); // sheet order, never sorted
        metallic = metallic || outer.metallic();
        if (!outer.artLayer.empty() && !model.empty()) {
            const auto asset = assets_.tryModel(model);
            if (asset.model != nullptr && asset.model->findArmature(outer.artLayer) != nullptr)
                return outer.artLayer;
        }
        if (contentArmature.empty())
            reportOnce(reported_, "zombie " + z.type + ": armor layer " +
                                      (outer.artLayer.empty() ? std::string{"<no layer>"} : outer.artLayer) +
                                      " is not in the model, drawing the default cone");
        return fallback;
    }
    double zombieTotal(const engine::ZombieView& z) const {
        const auto definition = catalog_.zombies.find(z.type);
        if (definition == catalog_.zombies.end())
            return std::max(z.maxHp + z.armor, 1.0);
        const double armor = definition->second.armor.empty() ? 0.0 : definition->second.armor.front();
        return std::max(definition->second.hp + armor, 1.0);
    }
    /// The board numbers this view draws with, handed to the drag unit so the preview and the
    /// plant land in the same cell.
    ui::DragGeometry dragGeometry() const {
        ui::DragGeometry geometry;
        geometry.boardX = boardX;
        geometry.boardY = boardY;
        geometry.cellW = cellW;
        geometry.cellH = cellH;
        geometry.cols = world_->cols();
        geometry.rows = world_->rows();
        return geometry;
    }

    /// Hit-test the same deck slots used by the renderer.
    int cardAt(float x, float y) const {
        if (vaseOnly()) return -1;
        const std::size_t count = activeCards().size();
        if (count == 0 || y < 12 || y > 96) return -1;
        const float step = cardStep(count);
        const float offset = x - kDeckLeft;
        if (offset < 0 || offset >= step * static_cast<float>(count)) return -1;
        const auto index = static_cast<int>(offset / step);
        return offset - static_cast<float>(index) * step <= cardBody(count) ? index : -1;
    }

    /// Pointer moved with the left button held: update the preview cell and its verdict. No world
    /// mutation happens here — a drag that sweeps over ten cells still plants nothing until the
    /// button comes up.
    void updateDragPreview(float x, float y) {
        if (!drag_.active()) return;
        const int card = drag_.state().card;
        if (card < 0 || card >= static_cast<int>(activeCards().size())) {
            drag_.cancel();
            return;
        }
        const ui::DragCell cell = dragGeometry().cellAt(x, y);
        drag_.moved(cell, ui::dragRulesFor(*world_, catalog_, activeCards()[static_cast<std::size_t>(card)], cell));
    }

    /// Left button released over (x, y): plant when the drop is legal, otherwise say why nothing
    /// happened. A refused drop sends no `input` to the world and costs no sun.
    void finishDrag(float x, float y) {
        if (!drag_.active()) return;
        const int card = drag_.state().card;
        if (card < 0 || card >= static_cast<int>(activeCards().size())) {
            drag_.cancel();
            return;
        }
        const auto geometry = dragGeometry();
        const ui::DragCell cell = geometry.cellAt(x, y);
        const std::string id = activeCards()[static_cast<std::size_t>(card)];
        const int planted = drag_.release(cell, ui::dragRulesFor(*world_, catalog_, id, cell));
        if (planted >= 0) {
            const std::string reason = plantCard(*world_, id, cell.row, cell.col);
            message_ = localized(reason);
            if (reason.empty()) selected_ = -1;
            return;
        }
        // The state machine keeps the verdict of the release, so the HUD can explain it even
        // though the drag itself is over.
        if (geometry.onBoard(x, y)) message_ = ui::dragVerdictText(drag_.state().verdict);
    }

    /// The border under the pointer while dragging: green = release plants, red = occupied or
    /// still cooling, grey = not enough sun.
    void drawDragPreview() {
        if (!drag_.active()) return;
        const auto& state = drag_.state();
        if (!state.cell.inside() || state.verdict == ui::DragVerdict::offBoard) return;
        SDL_Color tint{};
        switch (state.verdict) {
        case ui::DragVerdict::legal:
            tint = SDL_Color{96, 208, 112, 255};
            break;
        case ui::DragVerdict::noSun:
            tint = SDL_Color{150, 150, 150, 240};
            break;
        default: // occupied / cooling: a refused drop
            tint = SDL_Color{214, 78, 66, 255};
            break;
        }
        auto* r = display_.renderer.get();
        const float x = boardX + static_cast<float>(state.cell.col) * cellW;
        const float y = boardY + static_cast<float>(state.cell.row) * cellH;
        rect(r, x, y, cellW, cellH, SDL_Color{tint.r, tint.g, tint.b, 54});
        rect(r, x, y, cellW, 4, tint);
        rect(r, x, y + cellH - 4, cellW, 4, tint);
        rect(r, x, y, 4, cellH, tint);
        rect(r, x + cellW - 4, y, 4, cellH, tint);
    }

    static constexpr int kLoadoutPage = 12;

    SDL_FRect loadoutSlot(int index) const {
        return {108.0f + 264.0f * static_cast<float>(index % 4),
                250.0f + 86.0f * static_cast<float>(index / 4), 246.0f, 68.0f};
    }

    void drawLoadout() {
        auto* renderer = display_.renderer.get();
        const SDL_Color ink{245, 240, 221, 255};
        const SDL_Color muted{179, 196, 185, 255};
        using reimagined::Material;
        skin_.frame({70, 104, 1140, 518}, Material::recess, 12);
        skin_.band({92, 121, 1096, 49});
        reimagined::title(text_, 109, 123, 31, "布阵准备");
        text_.draw(310, 133, 20, muted, sceneTitle_);
        text_.draw(108, 181, 19, ink, "卡组 " + std::to_string(loadout_->selected.size()) + "/" +
                                     std::to_string(loadout_->capacity) + " · 点击卡片装入或移除");
        std::string threat = "可预览的来袭类型";
        std::size_t visible = 0;
        for (const auto& id : foes_) {
            const auto actor = catalog_.zombies.find(id);
            const std::string& name = actor == catalog_.zombies.end() ? id : actor->second.name;
            const std::string line = threat + "  ·  " + (name.empty() ? id : name);
            if (text_.width(line, 16) > 1035) break;
            threat = line;
            ++visible;
        }
        if (visible < foes_.size()) threat += "  …";
        text_.draw(108, 215, 16, muted, threat);
        for (int i = 0; i < kLoadoutPage; ++i) {
            const auto index = static_cast<std::size_t>(loadoutPage_ * kLoadoutPage + i);
            if (index >= loadout_->offered.size()) break;
            const auto& id = loadout_->offered[index];
            const auto bounds = loadoutSlot(i);
            const auto& picked = loadout_->selected;
            const auto pos = std::find(picked.begin(), picked.end(), id);
            skin_.tile(bounds, pos == picked.end() ? Material::dark : Material::leaf, 3);
            const auto idle = plantIdle_.find(id);
            const std::string reference = idle == plantIdle_.end() ? "Idle" : idle->second;
            drawCardPortrait(renderer, id, reference, {bounds.x + 10, bounds.y + 5, 60, 56}, 0);
            text_.draw(bounds.x + 82, bounds.y + 12, 18, ink,
                       fitLabel(text_, zhName(catalog_, id), 18, bounds.w - 94));
            text_.draw(bounds.x + 82, bounds.y + 39, 15, muted,
                       std::to_string(world_->plantSunCost(id)) + " 阳光 · " +
                       std::to_string(world_->plantLevel(id)) + " 级");
            if (pos != picked.end())
                text_.draw(bounds.x + 196, bounds.y + 40, 15, ink,
                           "#" + std::to_string(pos - picked.begin() + 1));
        }
        text_.draw(108, 563, 18, muted, "PgUp/PgDn 翻页 · Esc 返回");
        const bool ready = !loadout_->selected.empty();
        skin_.button({888, 545, 256, 48}, ready ? Material::leaf : Material::locked);
        reimagined::centered(text_, 1016, 555, 18, reimagined::cream,
                             ready ? "开始 [Enter]" : "至少选择一张卡");
    }

    void startPreparedBattle() {
        if (loadout_) {
            if (loadout_->selected.empty()) return;
            deck_ = loadout_->selected;
            level_.deck = deck_;
            reset();
        }
        previousNs_ = SDL_GetTicksNS();
        started_ = true;
    }

    void toggleBattleClock() {
        if (world_->waitingForLastStand()) {
            if (world_->startLastStand()) {
                world_->pause(false);
                message_.clear();
            }
        } else {
            world_->pause(!world_->paused());
        }
    }

    void drawCollectedPickups(SDL_Renderer* renderer, std::uint64_t tick) {
        constexpr std::uint64_t duration = 18;
        std::erase_if(collectedPickups_, [tick](const CollectedPickup& pickup) {
            return tick - pickup.tick >= duration;
        });
        for (const auto& pickup : collectedPickups_) {
            const auto hud = pickup.kind == PickupKind::sun ? kSunHudIcon : toolBounds(0);
            const float t = static_cast<float>(tick - pickup.tick) / duration;
            const float travel = t * (2.f - t);
            const float x = std::lerp(pickup.origin.x, hud.x + hud.w * .5f, travel);
            const float y = std::lerp(pickup.origin.y, hud.y + hud.h * .5f, travel) - 48.f * t * (1.f - t);
            const float radius = std::lerp(pickup.radius, 5.f, t);
            if (pickup.kind == PickupKind::sun)
                drawSunIcon(renderer, {x - radius, y - radius, radius * 2.f, radius * 2.f});
            else
                drawEnergyLeaf(renderer, {x, y}, radius);
        }
    }

    bool showTool(const ToolButton& button) const {
        if (world_->plantFoodCapacity() == 0 || world_->sunGoal() > 0) return false;
        if (button.tool == LawnTool::fusion) return world_->fusionTable() != nullptr;
        return button.tool == LawnTool::food || static_cast<bool>(consumeItem_);
    }

    int itemCount(const ToolButton& button) const {
        const auto found = items_.find(button.item);
        return found == items_.end() ? 0 : found->second;
    }

    bool toolReady(const ToolButton& button) const {
        if (button.tool == LawnTool::food) return world_->plantFoodCharges() > 0;
        if (button.tool == LawnTool::fusion) return true;
        return itemCount(button) > 0;
    }

    void drawTools() {
        using reimagined::Material;
        for (std::size_t i = 0; i < kTools.size(); ++i) {
            const auto& button = kTools[i];
            if (!showTool(button)) continue;
            const auto bounds = toolBounds(i);
            skin_.button(bounds, tool_ == button.tool ? Material::leaf :
                                 toolReady(button) ? Material::bronze : Material::locked);
            text_.drawCentered(bounds.x + bounds.w * .5f, bounds.y + 5, 16, cream, button.label);
            std::string subtitle = button.shortcut;
            if (button.tool == LawnTool::food) {
                subtitle += " · " + std::to_string(world_->plantFoodCharges()) + "/" +
                            std::to_string(world_->plantFoodCapacity());
            } else if (*button.item != '\0') {
                subtitle += " · " + std::to_string(itemCount(button));
            }
            text_.drawCentered(bounds.x + bounds.w * .5f, bounds.y + 25, 12, cream, subtitle);
        }
    }

    void cancelTool() {
        tidePumpSelected_ = false;
        tool_ = LawnTool::none;
        fusionFirst_ = 0;
    }

    void selectTidePump() {
        const bool select = !tidePumpSelected_;
        cancelTool();
        drag_.cancel();
        selected_ = -1;
        shovel_ = false;
        if (!select || world_->paused() || world_->finished()) return;
        if (world_->tick() < world_->tidePumpReadyTick()) {
            message_ = "水泵正在冷却。";
            return;
        }
        tidePumpSelected_ = true;
        message_ = "点选一列积水格。";
    }

    void selectTool(const ToolButton& button) {
        if (world_->paused() || world_->finished()) return;
        if (!toolReady(button)) {
            message_ = button.tool == LawnTool::food ? "每击败 6 个敌人掉落一片能量叶。" : "道具用完了，商店有补给。";
            return;
        }
        const bool activate = tool_ != button.tool;
        cancelTool();
        selected_ = -1;
        shovel_ = false;
        drag_.cancel();
        if (!activate) {
            message_ = starterHint();
            return;
        }
        tool_ = button.tool;
        message_ = button.targetHint;
    }

    void applyTool(float x, float y, int row, int col) {
        const auto* plant = world_->plantAt(row, col);
        if (tool_ == LawnTool::food) {
            if (plant != nullptr && world_->usePlantFood(plant->id)) {
                message_ = "已激发植物。";
                cancelTool();
            } else {
                message_ = "请点击一株站在草坪上的植物。";
            }
            return;
        }
        if (tool_ == LawnTool::fusion) {
            if (plant == nullptr || plant->protectedPlant || plant->stackDepth > 0 ||
                world_->cartAt(row, col) != nullptr) {
                message_ = "请点击一株可融合的植物。";
                return;
            }
            const auto* first = world_->plantById(fusionFirst_);
            if (first == nullptr || !first->alive || first->id == plant->id) {
                fusionFirst_ = plant->id;
                message_ = "选择高亮邻株进行融合。";
                return;
            }
            const auto* recipe = world_->fusionTable()->find(first->type, plant->type);
            if (recipe == nullptr || std::abs(first->row - row) > 1 || std::abs(first->col - col) > 1) {
                message_ = "这两株无法融合，请选择其他邻株。";
                return;
            }
            const int cost = world_->plantSunCost(recipe->result);
            if (world_->sun() < cost) {
                message_ = "融合需要 " + std::to_string(cost) + " 阳光。";
                return;
            }
            if (world_->tryFuse(fusionFirst_, plant->id, true)) {
                message_ = "已融合 · " + zhName(catalog_, recipe->result) + " · " + std::to_string(cost) + " 阳光";
                cancelTool();
            } else {
                message_ = "这两株暂时无法融合。";
            }
            return;
        }
        const auto tool = std::find_if(kTools.begin(), kTools.end(),
                                       [this](const ToolButton& button) { return button.tool == tool_; });
        if (tool == kTools.end()) return;
        engine::EntityId target = 0;
        float best = 1.f;
        const auto snap = world_->snapshot();
        const auto spread = crowdOffsets(snap.zombies, cellW);
        const auto bosses = worldOptions_.laneVariants || world_->riftEncounter()
            ? world_->bossStates() : std::vector<engine::BossState>{};
        for (const auto& zombie : snap.zombies) {
            if (!zombie.visible || !world_->canUseBattleItem(tool->item, zombie.id)) continue;
            const auto boss = std::find_if(bosses.begin(), bosses.end(), [&](const auto& state) {
                return state.id == zombie.id && state.stages > 0;
            });
            const auto position = projectZombie(zombie, boss == bosses.end() ? nullptr : &*boss, spread);
            const float size = boss == bosses.end() ? static_cast<float>(world_->outsizeScale()) : 1.f;
            const float height = std::min(battleHeight(false, zombie.type) * size,
                                          std::max(32.f, position.feet.y - kActorTop));
            const float width = cellW * (largeEnemy(zombie.type) ? .79f : .52f) * size;
            const float distance = std::hypot((x - position.feet.x) / width,
                                              (y - (position.feet.y - height * .5f)) / (height * .62f));
            if (distance >= best) continue;
            target = zombie.id;
            best = distance;
        }
        if (target == 0) {
            message_ = "请点击一个有效目标。";
        } else if (!consumeItem_ || !consumeItem_(tool->item)) {
            message_ = "道具未能扣除，请重试。";
        } else if (world_->useBattleItem(tool->item, target)) {
            --items_.at(tool->item);
            message_ = std::string(tool->label) + " 已生效。";
            cancelTool();
        }
    }

    void handleEvent(const SDL_Event& event) {
        auto* r = display_.renderer.get();
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            quit_ = true;
            return;
        }
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && started_ && !world_->finished() &&
            !world_->waitingForLastStand())
            world_->pause(true);
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
            const auto key = event.key.key;
            if (!started_ && loadout_) {
                if (key == SDLK_ESCAPE) quit_ = true;
                else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE)
                    startPreparedBattle();
                else if (key == SDLK_PAGEUP && loadoutPage_ > 0) --loadoutPage_;
                else if (key == SDLK_PAGEDOWN &&
                         static_cast<std::size_t>((loadoutPage_ + 1) * kLoadoutPage) < loadout_->offered.size())
                    ++loadoutPage_;
                return;
            }
            if (key == SDLK_ESCAPE) {
                selected_ = -1;
                shovel_ = false;
                drag_.cancel();
                cancelTool();
            } else if (key == SDLK_SPACE) {
                if (!started_)
                    started_ = true;
                else
                    toggleBattleClock();
            } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && started_ && world_->waitingForLastStand()) {
                toggleBattleClock();
            } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && settleOnFinish_ &&
                       world_->finished()) {
                // P0: a caller that owns the save gets the result here instead of the scene
                // swallowing it. `R` still restarts for the preview.
                settled_ = true;
            } else if (key == SDLK_R) {
                reset();
            } else if (key == SDLK_S) {
                shovel_ = !shovel_;
                selected_ = -1;
                cancelTool();
            } else if (key >= SDLK_1 && key <= SDLK_8) {
                const int index = int(key - SDLK_1);
                if (index >= 0 && index < static_cast<int>(activeCards().size())) {
                    selected_ = index;
                    shovel_ = false;
                    cancelTool();
                }
            } else if (key == SDLK_T && started_ && world_->tideMode()) {
                selectTidePump();
            } else if (started_) {
                for (const auto& button : kTools)
                    if (key == button.key && showTool(button)) selectTool(button);
            }
            return;
        }
        // T50: dragging a card. Motion only updates the preview; the release decides. Both events
        // carry pointer coordinates in the same window space as a button press, so the same
        // logical-viewport mapping applies.
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            if (!drag_.active()) return;
            SDL_Event mapped = event;
            sdl::require(SDL_ConvertEventToRenderCoordinates(r, &mapped), "map pointer to logical viewport");
            updateDragPreview(mapped.motion.x, mapped.motion.y);
            return;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT) {
            if (!drag_.active()) return;
            SDL_Event mapped = event;
            sdl::require(SDL_ConvertEventToRenderCoordinates(r, &mapped), "map pointer to logical viewport");
            finishDrag(mapped.button.x, mapped.button.y);
            return;
        }
        if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
            return;
        SDL_Event mapped = event;
        sdl::require(SDL_ConvertEventToRenderCoordinates(r, &mapped), "map pointer to logical viewport");
        const float x = mapped.button.x, y = mapped.button.y;
        if (mapped.button.button == SDL_BUTTON_RIGHT) {
            selected_ = -1;
            shovel_ = false;
            drag_.cancel();
            cancelTool();
            return;
        }
        if (mapped.button.button != SDL_BUTTON_LEFT)
            return;
        if (!started_) {
            if (loadout_) {
                if (x >= 888 && x <= 1144 && y >= 545 && y <= 593) startPreparedBattle();
                else {
                    for (int i = 0; i < kLoadoutPage; ++i) {
                        const auto index = static_cast<std::size_t>(loadoutPage_ * kLoadoutPage + i);
                        if (index >= loadout_->offered.size()) break;
                        const auto slot = loadoutSlot(i);
                        if (x >= slot.x && x < slot.x + slot.w && y >= slot.y && y < slot.y + slot.h) {
                            loadout_->toggle(loadout_->offered[index]);
                            break;
                        }
                    }
                }
            } else if (x >= 440 && x <= 840 && y >= 430 && y <= 490) {
                startPreparedBattle();
            }
            return;
        }
        if (x >= 1092 && x <= 1246 && y >= 20 && y <= 76) {
            toggleBattleClock();
            return;
        }
        if (x >= 946 && x <= 1080 && y >= 20 && y <= 76) {
            shovel_ = !shovel_;
            selected_ = -1;
            cancelTool();
            return;
        }
        if (world_->paused() || world_->finished())
            return;
        const SDL_FPoint mouse{x, y};
        if (world_->tideMode() && SDL_PointInRectFloat(&mouse, &kTidePumpButton)) {
            selectTidePump();
            return;
        }
        for (std::size_t i = 0; i < kTools.size(); ++i) {
            const auto bounds = toolBounds(i);
            if (!showTool(kTools[i]) || !SDL_PointInRectFloat(&mouse, &bounds)) continue;
            selectTool(kTools[i]);
            return;
        }
        const bool usingItem = tool_ == LawnTool::ice || tool_ == LawnTool::gust || tool_ == LawnTool::shock;
        if (!usingItem) {
            // Resolve overlaps in reverse draw order, using the last presented position and size.
            for (auto pickup = visiblePickups_.rbegin(); pickup != visiblePickups_.rend(); ++pickup) {
                if (!pickup->contains(mouse)) continue;
                if (pickup->kind == PickupKind::energyLeaf) {
                    if (!world_->collectPlantFood(pickup->id)) {
                        message_ = "能量叶已满，先使用一片。";
                        return;
                    }
                    message_ = "收集能量叶 · 可为植物充能。";
                } else if (!world_->collect(pickup->id)) {
                    continue;
                }
                collectedPickups_.push_back({pickup->kind, pickup->center, pickup->radius, world_->tick()});
                visiblePickups_.erase(std::next(pickup).base());
                return;
            }
        }
        const std::size_t count = activeCards().size();
        if (const int index = cardAt(x, y); index >= 0) {
            selected_ = index;
            shovel_ = false;
            cancelTool();
            // A press also arms the drag. Releasing on the card leaves it selected.
            drag_.begin(index);
            return;
        }
        const int col = int(std::floor((x - boardX) / cellW)), row = int(std::floor((y - boardY) / cellH));
        if (usingItem) {
            applyTool(x, y, row, col);
            return;
        }
        if (col >= 0 && col < world_->cols() && row >= 0 && row < world_->rows()) {
            if (tidePumpSelected_) {
                if (world_->pumpTideColumn(col)) {
                    message_ = "已排水，8 秒内本列恢复正常。";
                    cancelTool();
                } else {
                    message_ = "请选择积水的一列。";
                }
                return;
            }
            if (tool_ != LawnTool::none) {
                applyTool(x, y, row, col);
                return;
            }
            // A1 (T80): on a vasebreaker board a tap opens the vase instead of planting. A card a
            // plant vase handed over is played by tapping a cell next to the vase it came from; the
            // mode has no seed bank, so there is nothing else a lawn tap could mean.
            if (vaseOnly() || (vaseLevel() && (world_->vaseAt(row, col) != nullptr ||
                (selected_ < 0 && !shovel_ && !world_->vaseCards().empty())))) {
                if (world_->vaseAt(row, col) != nullptr) {
                    const engine::World::VaseBreak broken = world_->breakVase(row, col);
                    if (!broken.ok) {
                        message_ = "这里没有罐子。";
                    } else if (broken.kind == "zombie") {
                        message_ = "罐子里是僵尸！";
                    } else if (broken.kind == "plant") {
                        message_ = "得到一张植物卡，点它旁边的格子种下。";
                    } else if (broken.kind == "sun") {
                        message_ = "+" + std::to_string(broken.sun) + " 阳光。";
                    } else if (broken.value == "plantfood" && world_->plantFoodCapacity() > 0) {
                        message_ = "罐子里是能量叶，点击叶片收集。";
                    } else {
                        message_ = "捡到一个道具：" + broken.value;
                    }
                } else if (const auto* item = world_->gridItemAt(row, col);
                           item != nullptr && item->type.starts_with("gravestone")) {
                    message_ = world_->shovel(row, col) ? "碎石已清理。" : "这块墓石无法清理。";
                } else if (!world_->vaseCards().empty()) {
                    message_ = localized(world_->plantVaseCard(world_->vaseCards().size() - 1, row, col));
                } else {
                    message_ = "这里没有罐子。";
                }
            } else if (shovel_)
                message_ = world_->shovel(row, col) ? "已铲除，不返还阳光。" : "这里没有植物。";
            else if (selected_ >= 0 && selected_ < static_cast<int>(count)) {
                const std::string card = activeCards()[static_cast<std::size_t>(selected_)];
                const std::string reason = plantCard(*world_, card, row, col);
                message_ = localized(reason);
                if (reason.empty())
                    selected_ = -1;
            } else if (const auto* item = world_->gridItemAt(row, col);
                       item && item->expires > world_->tick() && engine::marketCrateOf(item->type)) {
                const auto result = world_->openMarketCrate(row, col);
                if (result.empty()) message_ = "已花费 75 阳光开箱。";
                else if (result == "not enough sun") message_ = "开箱需要 75 阳光，也可用植物击破。";
                else message_ = localized(result);
            } else {
                const auto result = world_->activatePlant(row, col);
                if (result.empty()) message_ = "棱镜草已发射。";
                else if (result == "plant ability cooling down") message_ = "棱镜草正在冷却。";
                else if (result == "plant frozen") message_ = "棱镜草被冻住了。";
                else if (result == "battle not running") message_ = "战斗开始后可点击发射。";
                else if (result == "too many shots") message_ = "请稍后再点击发射。";
                else if (result == "no plant ability") message_ = "先点一张卡，再点草坪格子。";
                else message_ = localized(result);
            }
        }
    }

    const Catalog& catalog_;
    LevelDefinition level_;
    std::optional<loc::Strings> plantNames_;
    std::map<std::string, std::string> markerLabels_;
    engine::WorldOptions worldOptions_;
    std::unique_ptr<engine::World> world_;
    std::uint32_t seed_ = 1;
    bool auditArtwork_ = false;
    sdl::Display display_;
    reimagined::Skin skin_;
    // Artwork is resolved before the asset cache and the font on purpose: a missing artwork
    // tree must fail with the lawn diagnostic, not with whichever texture came first.
    BattleArtwork battleArt_;
    LawnArt lawn_;
    SDL_FRect lawnRect_{};
    /// P0-3: per-world board rect (pixels) and cell size, resolved from the stage art.
    float boardX = kBoardX;
    float boardY = kBoardY;
    float cellW = kCellW;
    float cellH = kCellH;
    sdl::Texture sunArt_, standbyArt_, trolleyArt_;
    DedicatedArt dedicatedArt_;
    PortraitAtlas paintedActors_;
    PortraitAtlas illustrations_;
    std::map<std::string, std::string> drawnArtwork_;
    int drawnRailTracks_ = 0;
    std::map<std::tuple<std::string, std::string, std::string, bool>, std::optional<SDL_FRect>> restBounds_;
    std::map<std::pair<engine::EntityId, std::uint64_t>, ArmorDropOrigin> armorDropOrigins_;
    std::map<engine::EntityId, BiteMotion> bites_;
    std::string sceneTitle_;
    /// How `boardRect` was measured (lawn_geometry.json `method`); empty = frontyard default.
    std::string boardMethod_;
    /// P0: set by runBattleLevel so Enter hands the result back to the game loop.
    bool settleOnFinish_ = false;
    bool settled_ = false;
    AssetCache assets_;
    TextRenderer text_;
    std::vector<std::string> deck_;
    BattlePreferences preferences_;
    std::optional<SettlementOptions> settlement_;
    std::optional<RewardGain> rewards_;
    std::optional<BattleLoadout> loadout_;
    std::map<std::string, int> items_;
    std::map<std::string, std::string> equippedCostumes_;
    std::function<bool(const std::string&)> consumeItem_;
    std::vector<std::string> foes_;
    int loadoutPage_ = 0;
    std::map<std::string, std::string> plantIdle_;
    std::map<std::string, std::string> plantShoot_, zombieBite_, zombieRanged_, deathClips_, hitClips_;
    std::map<std::pair<std::string, std::string>, BossClip> bossCastClips_;
    std::map<std::string, std::string> zombieWalk_;
    std::set<std::string> reported_;
    std::vector<VisiblePickup> visiblePickups_;
    std::vector<CollectedPickup> collectedPickups_;
    int selected_ = -1;
    /// T50 drag-to-plant: armed by a press on a card, resolved by the release.
    ui::DragController drag_;
    LawnTool tool_ = LawnTool::none;
    bool tidePumpSelected_ = false;
    engine::EntityId fusionFirst_ = 0;
    bool shovel_ = false, started_ = false, quit_ = false;
    std::string message_;
    std::uint64_t previousNs_ = 0;
    /// How much of `world_->events()` the audio cursor has already played. The stream only grows,
    /// so an index is enough and a tick is never replayed.
    std::size_t audioCursor_ = 0;
};

namespace {
/// `--play-script` gets no asset directory on the command line, so probe the two layouts the
/// repository and an installed build use (shared with `--art-audit`, which needs the same answer).
std::filesystem::path locateAssets(const std::filesystem::path& contentRoot) {
    return locateAssetRoot(contentRoot);
}
} // namespace

Json playScriptSummary(const engine::World& world, const PlayStats& stats) {
    Json summary = engine::summarize(world);
    summary["planted"] = stats.planted;
    summary["collected"] = stats.collected;
    summary["shoveled"] = stats.shoveled;
    summary["rejectedInputs"] = stats.rejected;
    summary["plants"] = world.plants().size();
    summary["zombies"] = world.zombies().size();
    summary["suns"] = world.suns().size();
    summary["shots"] = world.shots().size();
    summary["seed"] = world.seed();
    for (const auto& boss : world.bossStates()) {
        summary["bosses"].push_back(Json{
            {"type", boss.type}, {"stage", boss.stageIndex + 1},
            {"phase", std::string(engine::bossPhaseName(boss.phase))}, {"action", boss.castAction},
            {"phaseElapsed", boss.phaseElapsedTicks}, {"phaseTicks", boss.phaseTotalTicks},
            {"rocketInFlight", boss.rocketInFlight}, {"rocketFlightElapsed", boss.rocketFlightElapsedTicks},
            {"rocketFlightTicks", boss.rocketFlightTicks},
            {"row", boss.renderRow}, {"column", boss.renderColumn}});
    }
    return summary;
}

void runBattlePreview(const Catalog& catalog, const std::filesystem::path& assetRoot, bool smokeTest,
                      const std::filesystem::path& snapshot) {
    const auto& level = catalog.levels.at("frontyard_1");
    BattleScene scene(catalog, level, assetRoot, smokeTest, "PvZ 2 SHUTTLE - Native battle preview", 1);
    if (smokeTest)
        scene.runDemo();
    while (!scene.quit()) {
        scene.pollEvents();
        scene.advanceFrame();
        scene.drawFrame();
        if (!snapshot.empty())
            scene.writeSnapshot(snapshot);
        scene.present();
        if (smokeTest)
            break;
        SDL_Delay(1);
    }
}

Json runPlayScript(const Catalog& catalog, const std::string& levelId, const engine::Script& script,
                   const PlayScriptOptions& options) {
    const auto found = catalog.levels.find(levelId);
    if (found == catalog.levels.end())
        throw std::runtime_error("unknown level: " + levelId);
    const auto& level = found->second;
    engine::WorldOptions worldOptions;
    worldOptions.laneVariants = options.laneVariants;
    if (options.snapshot.empty()) {
        engine::World world(catalog, level, script.seed, worldOptions);
        const auto stats = engine::runScript(world, script, options.seconds);
        return playScriptSummary(world, stats);
    }
    auto assetRoot = options.assetRoot;
    if (assetRoot.empty())
        assetRoot = locateAssets(catalog.levels.at(levelId).file.empty()
                                     ? std::filesystem::path{}
                                     : catalog.levels.at(levelId).file.parent_path().parent_path());
    if (assetRoot.empty())
        throw std::runtime_error("cannot locate battle assets (lawn/frontyard.png); pass --assets <dir>");
    BattleScene scene(catalog, level, assetRoot, true, "PvZ 2 SHUTTLE - play script", script.seed, worldOptions);
    const auto stats = engine::runScript(scene.world(), script, options.seconds);
    Json summary = playScriptSummary(scene.world(), stats);
    scene.drawFrame();
    scene.writeSnapshot(options.snapshot);
    summary["snapshot"] = pathUtf8(options.snapshot);
    summary["visuals"] = scene.artworkSummary();
    std::error_code ec;
    const auto bytes = std::filesystem::file_size(options.snapshot, ec);
    summary["snapshotBytes"] = ec ? 0 : static_cast<std::uint64_t>(bytes);
    return summary;
}

BattleRunResult runBattleLevel(const Catalog& catalog, const std::string& levelId,
                               const BattleRunOptions& options) {
    const auto found = catalog.levels.find(levelId);
    if (found == catalog.levels.end()) throw std::runtime_error("unknown level: " + levelId);
    auto assetRoot = options.assetRoot;
    if (assetRoot.empty())
        assetRoot = locateAssets(found->second.file.empty()
                                     ? std::filesystem::path{}
                                     : found->second.file.parent_path().parent_path());
    if (assetRoot.empty())
        throw std::runtime_error("cannot locate battle assets (lawn/frontyard.png); pass --assets <dir>");
    BattleScene scene(catalog, found->second, assetRoot, options.headless, "PvZ 2 SHUTTLE",
                      options.seed, options.world);
    scene.enableSettle();
    scene.configure(options);
    if (options.autoPlaySeconds > 0.0) {
        scene.beginNow();
        scene.autoPlay(options.autoPlaySeconds);
    } else if (!options.headless) {
        while (!scene.quit() && !scene.settled()) {
            const auto frameStart = SDL_GetTicksNS();
            scene.pollEvents();
            scene.advanceFrame();
            scene.settleLoot();
            scene.drawFrame();
            scene.present();
            scene.pace(frameStart);
        }
    }
    scene.drawFrame();
    if (!options.snapshot.empty()) scene.writeSnapshot(options.snapshot);
    BattleRunResult result;
    result.levelId = levelId;
    result.status = scene.world().status();
    result.attempt = pvz::outcomeOf(scene.world());
    result.gardenBoostsUsed = scene.world().gardenBoostsUsed();
    scene.settleLoot();
    result.rewards = scene.takeLoot();
    result.quit = scene.quit();
    return result;
}
} // namespace pvz
