#include "actor_view.hpp"
#include <algorithm>

namespace pvz {
namespace {
db::Matrix placement(const ActorPose& pose) {
    db::Matrix origin;
    origin.tx = pose.x;
    origin.ty = pose.y;
    db::Matrix offset;
    offset.a = pose.flip ? -pose.scale : pose.scale;
    offset.d = pose.scale;
    return origin * offset;
}

db::Pose evaluateActor(const db::Model& model, const ActorPose& pose) {
    if (pose.blend)
        return db::evaluate(model, model.armature, pose.animation, pose.seconds, *pose.blend);
    return db::evaluate(model, pose.animation, pose.seconds);
}

template<class Draw>
int visitSprites(AssetCache& cache, const ActorPose& pose, Draw draw) {
    if (pose.model.empty())
        return 0;
    const auto asset = cache.tryModel(pose.model, pose.armature);
    if (asset.model == nullptr || asset.texture == nullptr || asset.model->unassembledAtlas)
        return 0;
    const db::Pose posed = evaluateActor(*asset.model, pose);
    float textureW = 0, textureH = 0;
    sdl::require(SDL_GetTextureSize(asset.texture, &textureW, &textureH), "read actor atlas size");
    const db::Matrix world = placement(pose);
    int drawn = 0;
    for (const auto index : posed.drawOrder) {
        const int display = posed.display[index];
        const auto& slot = asset.model->armature.slots[index];
        const auto alpha = static_cast<Uint8>(std::clamp(pose.alpha * posed.alpha[index], 0.0f, 1.0f) *
                                              static_cast<float>(pose.tint.a));
        if (display < 0 || display >= static_cast<int>(slot.displays.size()) || alpha == 0)
            continue;
        const auto& sprite = slot.displays[static_cast<std::size_t>(display)];
        const db::Sprite* found = findSprite(asset.model->atlas, sprite);
        if (found == nullptr || found->width <= 0 || found->height <= 0 ||
            found->x < 0 || found->y < 0 || found->x + found->width > textureW ||
            found->y + found->height > textureH)
            continue;
        const db::Matrix local = world * posed.slots[index];
        const float frameW = found->frameWidth > 0 ? found->frameWidth : found->width;
        const float frameH = found->frameHeight > 0 ? found->frameHeight : found->height;
        const float x = found->offsetX - frameW * sprite.pivot.x;
        const float y = found->offsetY - frameH * sprite.pivot.y;
        const db::Point topLeft = db::apply(local, {x, y});
        const db::Point topRight = db::apply(local, {x + found->width, y});
        const db::Point bottomLeft = db::apply(local, {x, y + found->height});
        const SDL_FRect source{found->x, found->y, found->width, found->height};
        draw(asset.texture, source, topLeft, topRight, bottomLeft, alpha);
        ++drawn;
    }
    return drawn;
}
} // namespace

int drawActor(SDL_Renderer* renderer, AssetCache& cache, const ActorPose& pose) {
    SDL_Texture* used = nullptr;
    const int drawn = visitSprites(cache, pose, [&](SDL_Texture* texture, const SDL_FRect& source,
                                                  db::Point topLeft, db::Point topRight,
                                                  db::Point bottomLeft, Uint8 alpha) {
        if (used == nullptr) {
            sdl::require(SDL_SetTextureColorMod(texture, pose.tint.r, pose.tint.g, pose.tint.b), "set actor tint");
            used = texture;
        }
        sdl::require(SDL_SetTextureAlphaMod(texture, alpha), "set slot alpha");
        const SDL_FPoint corner{topLeft.x, topLeft.y};
        const SDL_FPoint right{topRight.x, topRight.y};
        const SDL_FPoint down{bottomLeft.x, bottomLeft.y};
        sdl::require(SDL_RenderTextureAffine(renderer, texture, &source, &corner, &right, &down),
                     "draw actor sprite");
    });
    if (used != nullptr)
        sdl::require(SDL_SetTextureAlphaMod(used, 255), "reset actor alpha");
    return drawn;
}

std::optional<SDL_FRect> actorBounds(AssetCache& cache, const ActorPose& pose) {
    std::optional<SDL_FRect> box;
    visitSprites(cache, pose, [&](SDL_Texture*, const SDL_FRect&, db::Point tl, db::Point tr, db::Point bl, Uint8) {
        const db::Point br{tr.x + bl.x - tl.x, tr.y + bl.y - tl.y};
        const float left = std::min({tl.x, tr.x, bl.x, br.x});
        const float right = std::max({tl.x, tr.x, bl.x, br.x});
        const float top = std::min({tl.y, tr.y, bl.y, br.y});
        const float bottom = std::max({tl.y, tr.y, bl.y, br.y});
        if (!box) {
            box = SDL_FRect{left, top, right - left, bottom - top};
        } else {
            const float x = std::min(box->x, left), y = std::min(box->y, top);
            box = SDL_FRect{x, y, std::max(box->x + box->w, right) - x, std::max(box->y + box->h, bottom) - y};
        }
    });
    return box;
}
float actorHeight(AssetCache& cache, const ActorPose& pose) {
    if (pose.model.empty())
        return 0;
    const auto asset = cache.tryModel(pose.model, pose.armature);
    if (asset.model == nullptr || asset.model->unassembledAtlas)
        return 0;
    return asset.model->armature.bounds.height * pose.scale;
}
bool actorBonePosition(AssetCache& cache, const ActorPose& pose, const std::string& bone, float& x,
                       float& y) {
    if (pose.model.empty())
        return false;
    const auto asset = cache.tryModel(pose.model, pose.armature);
    if (asset.model == nullptr || asset.model->unassembledAtlas)
        return false;
    const db::Pose posed = evaluateActor(*asset.model, pose);
    const int index = posed.indexOfBone(asset.model->armature, bone);
    if (index < 0)
        return false;
    const db::Point point = db::apply(placement(pose) * posed.bones[static_cast<std::size_t>(index)],
                                      {0.0f, 0.0f});
    x = point.x;
    y = point.y;
    return true;
}
} // namespace pvz
