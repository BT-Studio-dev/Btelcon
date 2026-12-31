#include "mob_anim.hpp"

#include <cmath>
#include <vector>

namespace falcon {

void animateMobModel(const std::string& type, EntityPart& model, const MobPose& pose) {
    const float age = static_cast<float>(pose.ageTicks);
    const auto turn = [&](const std::string& name, std::size_t axis, float radians) {
        if (EntityPart* part = model.find(name)) part->rotation[axis] += radians;
    };
    if (type == "squid" || type == "glow_squid") {  // SquidModel.setupAnim: the tentacles open and close together
        const float angle = std::abs(std::sin(age * 0.1f)) * 0.8f;
        for (int i = 0; i < 8; ++i) turn("tentacle" + std::to_string(i), 0, angle);
    } else if (type == "dolphin") {  // DolphinModel: the tail beats as it goes
        if (pose.walkSpeed > 0.05f) {
            turn("tail", 0, -0.1f - 0.1f * std::cos(age));
            turn("tail_fin", 0, -0.2f * std::cos(age));
        }
    } else if (type == "frog") {  // FrogModel: the legs go with its walk
        const float swing = std::cos(pose.walkPosition * 0.6662f) * pose.walkSpeed;
        turn("left_leg", 0, swing);
        turn("right_leg", 0, -swing);
        turn("left_arm", 0, -swing);
        turn("right_arm", 0, swing);
    } else if (type == "axolotl") {  // AxolotlModel: the tail sways and the legs paddle
        turn("tail", 1, 0.25f * std::sin(age * 0.2f));
        const float swing = std::cos(pose.walkPosition * 0.6662f) * pose.walkSpeed;
        turn("right_hind_leg", 0, swing);
        turn("left_front_leg", 0, swing);
        turn("left_hind_leg", 0, -swing);
        turn("right_front_leg", 0, -swing);
    } else if (type == "guardian" || type == "elder_guardian") {  // GuardianModel: the three parts of the tail swing
        const float swing = std::sin(age * 0.3f) * 0.2f;
        turn("tail0", 1, swing);
        turn("tail1", 1, swing);
        turn("tail2", 1, swing);
    } else if (type == "shulker") {  // ShulkerModel.setupAnim: the lid rises and turns as it peeks
        const float f = (0.5f + pose.action) * 3.1415927f;
        if (EntityPart* lid = model.find("lid")) {
            lid->offset[1] += (std::sin(f) - 1.0f) * 8.0f;
            if (f > 3.1415927f) lid->rotation[1] = std::pow(-1.0f + std::sin(f), 4.0f) * 3.1415927f * 0.125f;
        }
    } else if (type == "vex") {  // VexModel: the wings beat
        const float flap = std::cos(age * 1.2f) * 0.35f;
        turn("right_wing", 1, flap);
        turn("left_wing", 1, -flap);
    } else if (type == "wither") {  // WitherBossModel: the middle head looks, the other two nod
        turn("center_head", 1, pose.headYaw * 0.017453293f);
        turn("center_head", 0, pose.headPitch * 0.017453293f);
        turn("left_head", 0, std::sin(age * 0.05f) * 0.2f);
        turn("right_head", 0, std::cos(age * 0.05f) * 0.2f);
    } else if (type == "camel") {  // CamelAnimation's sit: the body comes down and the legs fold under it
        const float t = pose.action;
        if (EntityPart* body = model.find("body")) body->offset[1] += 17.0f * t;
        for (const char* leg : {"right_front_leg", "left_front_leg", "right_hind_leg", "left_hind_leg"}) {
            if (EntityPart* part = model.find(leg)) {
                part->offset[1] += 17.0f * t;
                part->rotation[0] = part->rotation[0] * (1.0f - t) - 1.5707964f * t;
            }
        }
    } else if (type == "armadillo") {  // ArmadilloModel: rolled up only the ball shows, otherwise everything but it
        const bool rolled = pose.action > 0.5f;
        std::erase_if(model.children, [rolled](const EntityPart& part) { return rolled ? part.name != "cube" : part.name == "cube"; });
    } else if (type == "sniffer") {  // SnifferModel: six legs walking, and the head down while it digs
        const float swing = std::cos(pose.walkPosition * 0.6662f) * pose.walkSpeed;
        turn("right_front_leg", 0, swing);
        turn("right_mid_leg", 0, -swing);
        turn("right_hind_leg", 0, swing);
        turn("left_front_leg", 0, -swing);
        turn("left_mid_leg", 0, swing);
        turn("left_hind_leg", 0, -swing);
        turn("head", 0, 0.9f * pose.action + std::sin(age * 0.5f) * 0.1f * pose.action);
    } else if (type == "allay") {  // AllayModel: the wings beat
        const float flap = std::cos(age * 1.0f) * 0.4f;
        turn("right_wing", 1, -flap);
        turn("left_wing", 1, flap);
    } else if (type == "breeze") {  // BreezeModel: the rods turn about it (the wind is a layer of its own)
        std::erase_if(model.children, [](const EntityPart& part) { return part.name == "wind_body"; });
        turn("rods", 1, age * 0.35f);
    } else if (type == "tadpole") {  // TadpoleModel: the tail wags
        turn("tail", 1, -0.25f * std::sin(age * 0.3f));
    }
}

}  // namespace falcon
