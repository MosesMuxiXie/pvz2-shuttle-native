#include "assets.hpp"
#include "dragonbones.hpp"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
namespace {
void require(bool ok, const std::string& message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool finite(const pvz::db::Matrix& matrix) {
    return std::isfinite(matrix.a) && std::isfinite(matrix.b) && std::isfinite(matrix.c) &&
           std::isfinite(matrix.d) && std::isfinite(matrix.tx) && std::isfinite(matrix.ty);
}

void verifyLocalPoseBlend() {
    using namespace pvz::db;
    Model model;
    auto& armature = model.armature;
    armature.bones.resize(2);
    armature.bones[0].name = "head";
    armature.bones[0].parent = 1;
    armature.bones[0].transform.x = 6;
    armature.bones[1].name = "body";
    armature.slots.resize(2);
    for (auto& slot : armature.slots) {
        slot.bone = 0;
        slot.displays.resize(2);
        slot.displays[0].transform.x = 2;
        slot.displays[1].transform.x = 4;
    }

    auto& rest = armature.animations["Walk"];
    rest.frameRate = 2;
    rest.duration = 2;
    BoneTimeline body;
    body.bone = 1;
    body.translate = {true, {{.duration = 1}, {.start = 1, .x = 2}}};
    body.rotate = {true, {{.rotation = 170}}};
    rest.bones.push_back(body);
    auto& attack = armature.animations["Eat"];
    attack.frameRate = 2;
    attack.duration = 2;
    body.translate = {true, {{.duration = 1}, {.start = 1, .x = 10}}};
    body.rotate = {true, {{.rotation = -170}}};
    attack.bones.push_back(body);
    BoneTimeline head;
    head.bone = 0;
    head.translate = {true, {{.x = 4}}};
    attack.bones.push_back(head);
    attack.slots.push_back({0, {{0, 1}}, {{0, .5f}}});
    attack.slots.push_back({1, {{0, -1}}, {}});
    attack.drawOrder.push_back({0, {1, 0}});

    const auto blended = evaluate(model, armature, "Walk", .5f, {"Eat", 1.f, .5f, false});
    const auto close = [](float a, float b) { return std::abs(a - b) < .001f; };
    require(close(blended.bones[1].a, -1.f) && close(blended.bones[1].b, 0.f) &&
            close(blended.bones[1].d, -1.f), "blend did not take the shortest angular arc");
    require(close(blended.bones[0].tx, -2.f) && close(blended.bones[0].ty, 0.f),
            "attachment bone lost its blended parent transform");
    require(blended.drawOrder == std::vector<std::size_t>{1, 0} &&
            blended.display[0] == 1 && close(blended.slots[0].tx, -6.f) && close(blended.alpha[0], .75f),
            "blended slot lost its display, opacity, layering, or attachment transform");
    require(blended.display[1] == 0 && close(blended.alpha[1], .5f),
            "an action-only visibility change should fade the outgoing display");
    const auto unblended = evaluate(model, armature, "Walk", .5f, {"Eat", 1.f, 0.f, false});
    const auto original = evaluate(model, "Walk", .5f);
    require(unblended.bones[0].tx == original.bones[0].tx && unblended.display == original.display &&
            unblended.alpha == original.alpha && unblended.drawOrder == original.drawOrder,
            "zero blend weight changed the unblended pose");
    const auto loopEnd = evaluate(model, armature, "Walk", .5f, {"Eat", 1.f, 1.f});
    const auto finiteEnd = evaluate(model, armature, "Walk", .5f, {"Eat", 1.f, 1.f, false});
    require(close(loopEnd.bones[1].tx, 0.f) && close(finiteEnd.bones[1].tx, 10.f),
            "a finite action wrapped to its opening frame");
}
} // namespace
int main(int argc, char** argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("expected the assets directory");
        verifyLocalPoseBlend();
        const fs::path assets = argv[1];
        const auto plant = pvz::db::loadModel(assets / "db/plants/PeashooterPLANT");
        require(plant.armature.name == "Peashooter", "unexpected armature name " + plant.armature.name);
        require(plant.atlas.sprites.size() >= 20, "atlas lost subtextures");
        require(pvz::db::findAnimation(plant.armature, "Idle") != nullptr, "missing Idle animation");
        const auto* shoot = pvz::db::findAnimation(plant.armature, "Shoot");
        require(shoot != nullptr, "missing Shoot animation");
        const auto release = shoot->eventFrames.find("Shoot");
        require(release != shoot->eventFrames.end() && release->second == 15,
                "the authored Peashooter release cue was lost");
        require(fs::is_regular_file(plant.texture), "model texture does not exist");
        require(plant.armature.bones.size() >= 4, "peashooter skeleton lost bones: " +
                                                      std::to_string(plant.armature.bones.size()));
        const auto first = pvz::db::evaluate(plant, "Idle", 0.0f);
        const auto later = pvz::db::evaluate(plant, "Idle", 0.6f);
        require(first.bones.size() == plant.armature.bones.size(), "pose bone count mismatch");
        require(first.slots.size() == plant.armature.slots.size(), "pose slot count mismatch");
        require(first.display.size() == plant.armature.slots.size(), "pose display count mismatch");
        for (const auto& matrix : first.bones)
            require(finite(matrix), "non-finite bone matrix");
        bool animated = false;
        for (std::size_t index = 0; index < first.bones.size(); ++index)
            if (std::abs(first.bones[index].tx - later.bones[index].tx) > 1e-4f ||
                std::abs(first.bones[index].ty - later.bones[index].ty) > 1e-4f)
                animated = true;
        require(animated, "Idle animation did not move any bone");
        std::size_t visible = 0;
        for (const int display : first.display)
            if (display >= 0)
                ++visible;
        require(visible > 0, "idle pose hides every slot");
        for (std::size_t index = 0; index < first.display.size(); ++index) {
            const int display = first.display[index];
            require(display < static_cast<int>(plant.armature.slots[index].displays.size()),
                    "display index outside the skin");
        }

        const auto zombie = pvz::db::loadModel(assets / "db/zombies/BasicZOMBIE");
        require(zombie.armature.name == "BasicZombie", "unexpected zombie armature");
        require(zombie.armatures.size() >= 12, "shared zombie skeleton lost armatures");
        require(zombie.findArmature("Cone") != nullptr, "missing Cone armature");
        require(zombie.findArmature("Bucket") != nullptr, "missing Bucket armature");
        require(pvz::db::findAnimation(zombie.armature, "Walk") != nullptr, "missing Walk animation");
        const auto cone = pvz::db::loadModel(assets / "db/zombies/BasicZOMBIE", "Cone");
        require(cone.armature.name == "Cone", "preferred armature was not selected");
        require(!cone.armature.slots.empty(), "Cone armature has no slots");
        require(!cone.armature.slots[0].displays.empty(), "Cone armature has no displays");
        std::size_t resolved = 0;
        for (const auto& slot : cone.armature.slots)
            for (const auto& display : slot.displays)
                if (pvz::findSprite(cone.atlas, display) != nullptr)
                    ++resolved;
        require(resolved > 0, "no Cone armor display resolves into the atlas");
        const auto walking = pvz::db::evaluate(zombie, "Walk", 0.35f);
        require(walking.bones.size() == zombie.armature.bones.size(), "zombie pose bone count mismatch");
        for (const auto& matrix : walking.bones)
            require(finite(matrix), "non-finite zombie bone matrix");
        const auto punch = pvz::db::loadModel(assets / "db/plants/BonkChoyPLANT");
        const auto entry = pvz::db::evaluate(punch, "Attack", 0.0f);
        const auto extension = pvz::db::evaluate(punch, "Attack", 0.20f);
        const auto retraction = pvz::db::evaluate(punch, "Attack", 0.47f);
        require(extension.drawOrder.size() == punch.armature.slots.size() &&
                extension.drawOrder[26] == 5 && extension.drawOrder[5] == 24,
                "Bonk Choy's punch must move the authored slots in front of the body");
        require(entry.drawOrder == retraction.drawOrder && entry.drawOrder != extension.drawOrder,
                "the authored Z-order must reset when the strike retracts");
        std::cout << "PASS dragonbones plant=" << plant.armature.name << " bones=" << plant.armature.bones.size()
                  << " sprites=" << plant.atlas.sprites.size() << " zombieArmatures=" << zombie.armatures.size()
                  << " armorDisplays=" << cone.armature.slots[0].displays.size() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
