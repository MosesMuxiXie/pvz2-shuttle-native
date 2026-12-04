#include "dragonbones.hpp"
#include "catalog.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <numeric>
#include <stdexcept>
namespace pvz::db {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegrees = kPi / 180.0f;
Json readJson(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        throw std::runtime_error(pathUtf8(file) + ": cannot open DragonBones data");
    try {
        Json data;
        in >> data;
        return data;
    } catch (const std::exception& error) {
        throw std::runtime_error(pathUtf8(file) + ": invalid DragonBones JSON (" + error.what() + ")");
    }
}
float number(const Json& object, const char* key, float fallback) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number())
        return fallback;
    return it->get<float>();
}
int integer(const Json& object, const char* key, int fallback) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number())
        return fallback;
    return it->get<int>();
}
Transform readTransform(const Json& object) {
    Transform out;
    out.x = number(object, "x", 0.0f);
    out.y = number(object, "y", 0.0f);
    out.rotation = number(object, "skY", 0.0f);
    out.skewX = number(object, "skX", 0.0f);
    out.scaleX = number(object, "scX", 1.0f);
    out.scaleY = number(object, "scY", 1.0f);
    return out;
}
enum class Channel { translate, rotate, scale };
void readKeys(Keys& keys, const Json& frames, Channel channel) {
    keys.present = true;
    int start = 0;
    for (const auto& frame : frames) {
        Frame out;
        out.start = start;
        out.duration = integer(frame, "duration", 0);
        start += out.duration;
        out.step = number(frame, "tweenEasing", -2.0f) == -2.0f;
        if (const auto curve = frame.find("curve"); curve != frame.end() && curve->is_array() && curve->size() == 4) {
            out.curve = true;
            out.step = false;
            out.curveX1 = (*curve)[0].get<float>();
            out.curveY1 = (*curve)[1].get<float>();
            out.curveX2 = (*curve)[2].get<float>();
            out.curveY2 = (*curve)[3].get<float>();
        }
        switch (channel) {
        case Channel::translate:
            out.x = number(frame, "x", 0.0f);
            out.y = number(frame, "y", 0.0f);
            break;
        case Channel::rotate:
            out.rotation = number(frame, "rotate", 0.0f);
            break;
        case Channel::scale:
            out.scaleX = number(frame, "x", 1.0f);
            out.scaleY = number(frame, "y", 1.0f);
            break;
        }
        keys.frames.push_back(out);
    }
}
struct Sampled {
    float x = 0, y = 0, rotation = 0, scaleX = 1, scaleY = 1;
};
float bezier(float x, const Frame& frame) {
    const float x1 = frame.curveX1, y1 = frame.curveY1, x2 = frame.curveX2, y2 = frame.curveY2;
    const auto bezierX = [x1, x2](float t) {
        const float u = 1.0f - t;
        return 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t;
    };
    const auto bezierY = [y1, y2](float t) {
        const float u = 1.0f - t;
        return 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t;
    };
    float low = 0.0f, high = 1.0f, t = std::clamp(x, 0.0f, 1.0f);
    for (int i = 0; i < 26; ++i) {
        const float value = bezierX(t);
        if (std::abs(value - x) < 1e-4f)
            break;
        if (value < x)
            low = t;
        else
            high = t;
        t = (low + high) * 0.5f;
    }
    return bezierY(t);
}
Sampled sample(const Keys& keys, float frame) {
    Sampled out;
    const auto& frames = keys.frames;
    if (frames.empty())
        return out;
    std::size_t index = 0;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (frame >= static_cast<float>(frames[i].start))
            index = i;
        else
            break;
    }
    const Frame& first = frames[index];
    out = {first.x, first.y, first.rotation, first.scaleX, first.scaleY};
    if (first.duration <= 0 || index + 1 >= frames.size())
        return out;
    const Frame& next = frames[index + 1];
    float blend = (frame - static_cast<float>(first.start)) / static_cast<float>(first.duration);
    blend = std::clamp(blend, 0.0f, 1.0f);
    if (first.step)
        blend = 0.0f;
    else if (first.curve)
        blend = bezier(blend, first);
    out.x = first.x + (next.x - first.x) * blend;
    out.y = first.y + (next.y - first.y) * blend;
    out.rotation = first.rotation + (next.rotation - first.rotation) * blend;
    out.scaleX = first.scaleX + (next.scaleX - first.scaleX) * blend;
    out.scaleY = first.scaleY + (next.scaleY - first.scaleY) * blend;
    return out;
}
int boneIndex(const std::map<std::string, int>& lookup, const std::string& name) {
    const auto it = lookup.find(name);
    return it == lookup.end() ? -1 : it->second;
}

std::vector<std::size_t> drawOrderOf(const Json& offsets, std::size_t slots) {
    if (!offsets.is_array() || offsets.empty() || offsets.size() % 2 != 0) return {};
    std::vector<std::size_t> order(slots, slots);
    std::vector<bool> moved(slots, false);
    for (std::size_t i = 0; i < offsets.size(); i += 2) {
        if (!offsets[i].is_number_integer() || !offsets[i + 1].is_number_integer()) return {};
        const auto slot = offsets[i].get<int>();
        const auto destination = static_cast<std::int64_t>(slot) + offsets[i + 1].get<int>();
        if (slot < 0 || static_cast<std::size_t>(slot) >= slots || destination < 0 ||
            static_cast<std::size_t>(destination) >= slots) return {};
        const auto index = static_cast<std::size_t>(slot);
        auto& target = order[static_cast<std::size_t>(destination)];
        if (moved[index] || target != slots) return {};
        moved[index] = true;
        target = index;
    }
    std::size_t next = 0;
    for (auto& index : order) {
        if (index != slots) continue;
        while (moved[next]) ++next;
        index = next++;
    }
    return order;
}

void readAnimation(Animation& out, const Json& json, const std::map<std::string, int>& bones,
                   const std::map<std::string, int>& slots, float armatureFrameRate) {
    out.name = json.value("name", std::string{});
    out.frameRate = number(json, "frameRate", armatureFrameRate);
    out.duration = integer(json, "duration", 0);
    if (const auto frames = json.find("frame"); frames != json.end() && frames->is_array()) {
        int start = 0;
        for (const auto& key : *frames) {
            if (!key.is_object()) continue;
            const auto remember = [&](const Json& value) {
                if (value.is_string() && !value.get_ref<const std::string&>().empty())
                    out.eventFrames.try_emplace(value.get_ref<const std::string&>(), start);
            };
            if (const auto event = key.find("event"); event != key.end()) remember(*event);
            if (const auto events = key.find("events"); events != key.end() && events->is_array()) {
                for (const auto& event : *events) {
                    if (event.is_object()) {
                        if (const auto name = event.find("name"); name != event.end()) remember(*name);
                    } else {
                        remember(event);
                    }
                }
            }
            start += std::max(0, integer(key, "duration", 0));
        }
    }
    if (const auto layer = json.find("zOrder"); layer != json.end() && layer->is_object()) {
        if (const auto frames = layer->find("frame"); frames != layer->end() && frames->is_array()) {
            int start = 0;
            for (const auto& key : *frames) {
                if (!key.is_object()) continue;
                const auto offsets = key.find("zOrder");
                out.drawOrder.emplace_back(start, offsets == key.end() ?
                    std::vector<std::size_t>{} : drawOrderOf(*offsets, slots.size()));
                start += std::max(1, integer(key, "duration", 1));
            }
        }
    }
    if (const auto list = json.find("bone"); list != json.end()) {
        for (const auto& entry : *list) {
            BoneTimeline timeline;
            timeline.bone = boneIndex(bones, entry.value("name", std::string{}));
            if (timeline.bone < 0)
                continue;
            if (const auto frames = entry.find("translateFrame"); frames != entry.end())
                readKeys(timeline.translate, *frames, Channel::translate);
            if (const auto frames = entry.find("rotateFrame"); frames != entry.end())
                readKeys(timeline.rotate, *frames, Channel::rotate);
            if (const auto frames = entry.find("scaleFrame"); frames != entry.end())
                readKeys(timeline.scale, *frames, Channel::scale);
            if (timeline.translate.present || timeline.rotate.present || timeline.scale.present)
                out.bones.push_back(std::move(timeline));
        }
    }
    if (const auto list = json.find("slot"); list != json.end()) {
        for (const auto& entry : *list) {
            SlotTimeline timeline;
            timeline.slot = slots.count(entry.value("name", std::string{})) != 0
                                ? slots.at(entry.value("name", std::string{}))
                                : -1;
            if (timeline.slot < 0)
                continue;
            if (const auto frames = entry.find("displayFrame"); frames != entry.end()) {
                int start = 0;
                for (const auto& frame : *frames) {
                    const auto value = frame.find("value");
                    timeline.display.emplace_back(start, value != frame.end() && value->is_number()
                                                             ? value->get<int>()
                                                             : -2); // -2 keeps the previous display
                    start += integer(frame, "duration", 0);
                }
            }
            if (const auto frames = entry.find("colorFrame"); frames != entry.end()) {
                int start = 0;
                for (const auto& frame : *frames) {
                    float alphaValue = -1.0f;
                    if (const auto value = frame.find("value"); value != frame.end() && value->is_object())
                        alphaValue = number(*value, "aM", -1.0f) / 100.0f;
                    timeline.alpha.emplace_back(start, alphaValue);
                    start += integer(frame, "duration", 0);
                }
            }
            if (!timeline.display.empty() || !timeline.alpha.empty())
                out.slots.push_back(std::move(timeline));
        }
    }
}
Armature readArmature(const Json& json, float skeletonFrameRate) {
    Armature out;
    out.name = json.value("name", std::string{});
    out.frameRate = number(json, "frameRate", skeletonFrameRate);
    if (const auto aabb = json.find("aabb"); aabb != json.end() && aabb->is_object()) {
        out.bounds.x = number(*aabb, "x", 0.0f);
        out.bounds.y = number(*aabb, "y", 0.0f);
        out.bounds.width = number(*aabb, "width", 0.0f);
        out.bounds.height = number(*aabb, "height", 0.0f);
    }
    std::map<std::string, int> bones;
    std::map<std::string, int> slots;
    if (const auto list = json.find("bone"); list != json.end()) {
        for (const auto& entry : *list) {
            Bone bone;
            bone.name = entry.value("name", std::string{});
            bone.parentName = entry.value("parent", std::string{});
            bone.inheritScale = entry.value("inheritScale", true);
            bone.inheritRotation = entry.value("inheritRotation", true);
            if (const auto transform = entry.find("transform"); transform != entry.end())
                bone.transform = readTransform(*transform);
            bones[bone.name] = static_cast<int>(out.bones.size());
            out.bones.push_back(std::move(bone));
        }
        for (auto& bone : out.bones) {
            bone.parent = bone.parentName.empty() ? -1 : boneIndex(bones, bone.parentName);
        }
    }
    if (const auto list = json.find("slot"); list != json.end()) {
        for (const auto& entry : *list) {
            Slot slot;
            slot.name = entry.value("name", std::string{});
            slot.boneName = entry.value("parent", std::string{});
            slot.bone = boneIndex(bones, slot.boneName);
            slot.displayIndex = integer(entry, "displayIndex", 0);
            if (const auto color = entry.find("color"); color != entry.end())
                slot.alpha = number(*color, "aM", 100.0f) * 2.55f;
            slots[slot.name] = static_cast<int>(out.slots.size());
            out.slots.push_back(std::move(slot));
        }
    }
    if (const auto skins = json.find("skin"); skins != json.end()) {
        for (const auto& skin : *skins) {
            const auto list = skin.find("slot");
            if (list == skin.end())
                continue;
            for (const auto& entry : *list) {
                const auto name = entry.value("name", std::string{});
                const auto index = slots.find(name);
                if (index == slots.end())
                    continue;
                auto& slot = out.slots[static_cast<std::size_t>(index->second)];
                const auto displays = entry.find("display");
                if (displays == entry.end())
                    continue;
                for (const auto& displayJson : *displays) {
                    Display display;
                    display.name = displayJson.value("name", std::string{});
                    display.path = displayJson.value("path", std::string{});
                    if (const auto transform = displayJson.find("transform"); transform != displayJson.end())
                        display.transform = readTransform(*transform);
                    if (const auto pivot = displayJson.find("pivot"); pivot != displayJson.end())
                        display.pivot = {number(*pivot, "x", 0.0f), number(*pivot, "y", 0.0f)};
                    slot.displays.push_back(std::move(display));
                }
            }
        }
    }
    if (const auto list = json.find("animation"); list != json.end()) {
        for (const auto& entry : *list) {
            Animation animation;
            readAnimation(animation, entry, bones, slots, out.frameRate);
            out.animations[animation.name] = std::move(animation);
        }
    }
    if (const auto actions = json.find("defaultActions"); actions != json.end() && actions->is_array() &&
                                                             !actions->empty()) {
        out.defaultAnimation = (*actions)[0].value("gotoAndPlay", std::string{});
    }
    if (out.defaultAnimation.empty() && !out.animations.empty())
        out.defaultAnimation = out.animations.begin()->first;
    return out;
}
Atlas readAtlas(const Json& json) {
    Atlas out;
    out.image = json.value("imagePath", std::string{});
    out.width = integer(json, "width", 0);
    out.height = integer(json, "height", 0);
    const auto list = json.find("SubTexture");
    if (list == json.end())
        return out;
    for (const auto& entry : *list) {
        Sprite sprite;
        sprite.x = number(entry, "x", 0.0f);
        sprite.y = number(entry, "y", 0.0f);
        sprite.width = number(entry, "width", 0.0f);
        sprite.height = number(entry, "height", 0.0f);
        sprite.frameWidth = number(entry, "frameWidth", 0.0f);
        sprite.frameHeight = number(entry, "frameHeight", 0.0f);
        sprite.offsetX = -number(entry, "frameX", 0.0f);
        sprite.offsetY = -number(entry, "frameY", 0.0f);
        out.sprites[entry.value("name", std::string{})] = sprite;
    }
    return out;
}
} // namespace
Matrix matrixOf(const Transform& transform) {
    // skY is the angle of the x axis, skX the angle of the y axis; equal values are a plain
    // rotation, which is what the exported PvZ2 skeletons use.
    const float xAxis = transform.rotation * kDegrees;
    const float yAxis = transform.skewX * kDegrees;
    Matrix out;
    out.a = std::cos(xAxis) * transform.scaleX;
    out.b = std::sin(xAxis) * transform.scaleX;
    out.c = -std::sin(yAxis) * transform.scaleY;
    out.d = std::cos(yAxis) * transform.scaleY;
    out.tx = transform.x;
    out.ty = transform.y;
    return out;
}
Matrix operator*(const Matrix& parent, const Matrix& child) {
    Matrix out;
    out.a = parent.a * child.a + parent.c * child.b;
    out.b = parent.b * child.a + parent.d * child.b;
    out.c = parent.a * child.c + parent.c * child.d;
    out.d = parent.b * child.c + parent.d * child.d;
    out.tx = parent.a * child.tx + parent.c * child.ty + parent.tx;
    out.ty = parent.b * child.tx + parent.d * child.ty + parent.ty;
    return out;
}
Point apply(const Matrix& matrix, Point point) {
    return {matrix.a * point.x + matrix.c * point.y + matrix.tx,
            matrix.b * point.x + matrix.d * point.y + matrix.ty};
}
static Matrix composeBone(const Matrix& parent, const Matrix& local, const Bone& bone) {
    if (bone.inheritScale && bone.inheritRotation) return parent * local;

    const float angle = std::atan2(parent.b, parent.a);
    const float c = std::cos(angle), s = std::sin(angle);
    Matrix rotation{c, s, -s, c, 0, 0};
    Matrix linear;
    if (bone.inheritScale) {
        const Matrix inverseRotation{c, -s, s, c, 0, 0};
        linear = inverseRotation * parent;
    } else if (bone.inheritRotation) {
        linear = rotation;
    }
    const auto origin = apply(parent, {local.tx, local.ty});
    Matrix result = linear * local;
    result.tx = origin.x;
    result.ty = origin.y;
    return result;
}
const Armature* Model::findArmature(const std::string& name) const {
    const auto it = armatures.find(name);
    return it == armatures.end() ? nullptr : &it->second;
}
const Animation* findAnimation(const Armature& armature, const std::string& name) {
    const auto it = armature.animations.find(name);
    return it == armature.animations.end() ? nullptr : &it->second;
}
const Animation* Model::findAnimation(const std::string& animation) const {
    return db::findAnimation(armature, animation);
}
Model loadModel(const std::filesystem::path& directory, const std::string& preferredArmature) {
    Model model;
    model.root = directory;
    const auto skeleton = readJson(directory / "skeleton.json");
    model.atlas = readAtlas(readJson(directory / "atlas.json"));
    model.armature.name = preferredArmature;
    if (std::filesystem::is_regular_file(directory / "meta.json")) {
        const auto meta = readJson(directory / "meta.json");
        model.key = meta.value("key", std::string{});
        if (preferredArmature.empty())
            model.armature.name = meta.value("armature", std::string{});
    }
    const float skeletonFrameRate = number(skeleton, "frameRate", 24.0f);
    const auto list = skeleton.find("armature");
    if (list == skeleton.end() || !list->is_array() || list->empty())
        throw std::runtime_error(pathUtf8(directory) + ": skeleton.json has no armature");
    for (const auto& entry : *list) {
        Armature armature = readArmature(entry, skeletonFrameRate);
        if (model.armature.name == armature.name)
            model.armature = armature;
        model.armatures[armature.name] = std::move(armature);
    }
    const auto preferred = model.armatures.find(model.armature.name);
    if (preferred == model.armatures.end()) {
        model.armature = model.armatures.begin()->second;
    } else {
        model.armature = preferred->second;
    }
    if (model.armature.name.empty())
        throw std::runtime_error(pathUtf8(directory) + ": empty armature");
    // These export previews put every atlas part at the same origin and have no body rig.
    model.unassembledAtlas = model.key.starts_with("shuttle_") && model.armature.bones.size() == 1 &&
                             std::all_of(model.armature.slots.begin(), model.armature.slots.end(), [](const Slot& slot) {
                                 return std::all_of(slot.displays.begin(), slot.displays.end(), [](const Display& display) {
                                     return display.transform.x == 0 && display.transform.y == 0;
                                 });
                             });
    if (!model.atlas.image.empty() && std::filesystem::is_regular_file(directory / model.atlas.image))
        model.texture = directory / model.atlas.image;
    else if (std::filesystem::is_regular_file(directory / "texture.png"))
        model.texture = directory / "texture.png";
    else
        throw std::runtime_error(pathUtf8(directory / "texture.png") + ": missing DragonBones texture");
    return model;
}
std::vector<std::string> animationNames(const Armature& armature) {
    std::vector<std::string> names;
    names.reserve(armature.animations.size());
    for (const auto& entry : armature.animations)
        names.push_back(entry.first);
    return names;
}
int Pose::indexOfBone(const Armature& armature, const std::string& name) const {
    for (std::size_t i = 0; i < armature.bones.size(); ++i)
        if (armature.bones[i].name == name)
            return static_cast<int>(i);
    return -1;
}
namespace {
struct LocalPose {
    std::vector<Transform> bones;
    Pose pose;
};

const Animation* baseAnimation(const Armature& armature, const std::string& name) {
    const auto* animation = findAnimation(armature, name);
    if (animation == nullptr)
        animation = findAnimation(armature, armature.defaultAnimation);
    if (animation == nullptr && !armature.animations.empty())
        animation = &armature.animations.begin()->second;
    return animation;
}

LocalPose sampleLocal(const Armature& armature, const Animation* animation, float seconds, bool loop) {
    LocalPose local;
    local.bones.reserve(armature.bones.size());
    for (const auto& bone : armature.bones)
        local.bones.push_back(bone.transform);
    auto& pose = local.pose;
    pose.display.resize(armature.slots.size(), -1);
    pose.alpha.resize(armature.slots.size(), 1.0f);
    for (std::size_t i = 0; i < armature.slots.size(); ++i) {
        pose.display[i] = armature.slots[i].displayIndex;
        pose.alpha[i] = armature.slots[i].alpha / 255.0f;
    }
    if (animation != nullptr) {
        const float frameRate = animation->frameRate > 0 ? animation->frameRate : armature.frameRate;
        float frame = seconds * frameRate;
        if (animation->duration > 0) {
            const float duration = static_cast<float>(animation->duration);
            if (loop) {
                frame = std::fmod(frame, duration);
                if (frame < 0)
                    frame += duration;
            } else {
                frame = std::clamp(frame, 0.f, duration);
            }
        }
        for (const auto& timeline : animation->bones) {
            const auto index = static_cast<std::size_t>(timeline.bone);
            Transform& transform = local.bones[index];
            if (timeline.translate.present) {
                const Sampled value = sample(timeline.translate, frame);
                transform.x += value.x;
                transform.y += value.y;
            }
            if (timeline.rotate.present) {
                const Sampled value = sample(timeline.rotate, frame);
                transform.rotation += value.rotation;
                transform.skewX += value.rotation;
            }
            if (timeline.scale.present) {
                const Sampled value = sample(timeline.scale, frame);
                transform.scaleX *= value.scaleX;
                transform.scaleY *= value.scaleY;
            }
        }
        for (const auto& timeline : animation->slots) {
            const auto index = static_cast<std::size_t>(timeline.slot);
            int displayIndex = -2;
            for (const auto& entry : timeline.display)
                if (frame >= static_cast<float>(entry.first) && entry.second != -2)
                    displayIndex = entry.second;
            if (displayIndex != -2)
                pose.display[index] = displayIndex;
            float alphaValue = -1.0f;
            for (const auto& entry : timeline.alpha) {
                if (frame >= static_cast<float>(entry.first) && entry.second >= 0.0f)
                    alphaValue = entry.second;
            }
            if (alphaValue >= 0.0f)
                pose.alpha[index] *= alphaValue;
        }
        for (const auto& [start, order] : animation->drawOrder) {
            if (frame < static_cast<float>(start)) break;
            pose.drawOrder = order;
        }
    }
    if (pose.drawOrder.empty()) {
        pose.drawOrder.resize(armature.slots.size());
        std::iota(pose.drawOrder.begin(), pose.drawOrder.end(), std::size_t{});
    }
    return local;
}

Pose composePose(const Armature& armature, LocalPose local) {
    auto& pose = local.pose;
    const auto& bones = armature.bones;
    std::vector<int> depth(bones.size(), 0);
    for (std::size_t i = 0; i < bones.size(); ++i) {
        int current = static_cast<int>(i), steps = 0;
        while (current >= 0 && steps < static_cast<int>(bones.size())) {
            const int parent = bones[static_cast<std::size_t>(current)].parent;
            if (parent < 0)
                break;
            depth[i] += 1;
            current = parent;
            steps += 1;
        }
    }
    std::vector<std::size_t> order(bones.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&depth](std::size_t left, std::size_t right) { return depth[left] < depth[right]; });
    pose.bones.assign(bones.size(), Matrix{});
    for (const auto index : order) {
        const Matrix localMatrix = matrixOf(local.bones[index]);
        const int parent = bones[index].parent;
        if (parent >= 0 && static_cast<std::size_t>(parent) < pose.bones.size() && parent != static_cast<int>(index))
            pose.bones[index] = composeBone(pose.bones[static_cast<std::size_t>(parent)], localMatrix, bones[index]);
        else
            pose.bones[index] = localMatrix;
    }
    pose.slots.assign(armature.slots.size(), Matrix{});
    for (std::size_t i = 0; i < armature.slots.size(); ++i) {
        const auto& slot = armature.slots[i];
        Matrix base;
        if (slot.bone >= 0 && static_cast<std::size_t>(slot.bone) < pose.bones.size())
            base = pose.bones[static_cast<std::size_t>(slot.bone)];
        const int display = pose.display[i];
        if (display >= 0 && static_cast<std::size_t>(display) < slot.displays.size())
            pose.slots[i] = base * matrixOf(slot.displays[static_cast<std::size_t>(display)].transform);
        else
            pose.slots[i] = base;
    }
    return std::move(pose);
}

void blendLocal(LocalPose& base, LocalPose target, float weight) {
    const auto angle = [weight](float from, float to) {
        return from + std::remainder(to - from, 360.f) * weight;
    };
    for (std::size_t i = 0; i < base.bones.size(); ++i) {
        auto& from = base.bones[i];
        const auto& to = target.bones[i];
        from.x = std::lerp(from.x, to.x, weight);
        from.y = std::lerp(from.y, to.y, weight);
        from.rotation = angle(from.rotation, to.rotation);
        from.skewX = angle(from.skewX, to.skewX);
        from.skewY = angle(from.skewY, to.skewY);
        from.scaleX = std::lerp(from.scaleX, to.scaleX, weight);
        from.scaleY = std::lerp(from.scaleY, to.scaleY, weight);
    }
    for (std::size_t i = 0; i < base.pose.display.size(); ++i) {
        const bool baseVisible = base.pose.display[i] >= 0;
        const bool targetVisible = target.pose.display[i] >= 0;
        base.pose.alpha[i] = std::lerp(baseVisible ? base.pose.alpha[i] : 0.f,
                                      targetVisible ? target.pose.alpha[i] : 0.f, weight);
        // A slot contributes at most one sprite, even when the clips key different displays.
        if (targetVisible && (!baseVisible || weight >= .5f))
            base.pose.display[i] = target.pose.display[i];
    }
    if (weight >= .5f)
        base.pose.drawOrder = std::move(target.pose.drawOrder);
}
} // namespace

Pose evaluate(const Model&, const Armature& armature, const std::string& animation, float seconds) {
    return composePose(armature, sampleLocal(armature, baseAnimation(armature, animation), seconds, true));
}

Pose evaluate(const Model& model, const Armature& armature, const std::string& animation,
              float seconds, const PoseBlend& blend) {
    const auto* target = findAnimation(armature, blend.animation);
    if (target == nullptr || !(blend.weight > 0))
        return evaluate(model, armature, animation, seconds);

    auto incoming = sampleLocal(armature, target, blend.seconds, blend.loop);
    if (blend.weight >= 1.f)
        return composePose(armature, std::move(incoming));
    auto local = sampleLocal(armature, baseAnimation(armature, animation), seconds, true);
    blendLocal(local, std::move(incoming), blend.weight);
    return composePose(armature, std::move(local));
}
} // namespace pvz::db
