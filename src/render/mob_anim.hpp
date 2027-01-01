#pragma once

// The moving parts of the models that are not a biped's or a quadruped's (the game's setupAnim of each, in short).

#include "falcon/render/entity_model.hpp"
#include "falcon/render/mob_renderer.hpp"

#include <string>

namespace falcon {

void animateMobModel(const std::string& type, EntityPart& model, const MobPose& pose);

}  // namespace falcon
