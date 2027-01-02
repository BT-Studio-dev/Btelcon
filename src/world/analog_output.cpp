#include "falcon/world/analog_output.hpp"

#include <cstdlib>
#include <string>

namespace falcon {
namespace {

int number(const BlockRegistry& registry, Block block, const char* property) {
    return std::atoi(std::string(registry.get(block, property)).c_str());
}

}  // namespace

int stateAnalogSignal(const BlockRegistry& registry, Block block) {
    const std::string& name = registry.type(block).name;
    if (name == "cake") return (7 - number(registry, block, "bites")) * 2;  // CakeBlock.getOutputSignal: what is left of it
    if (name == "composter") return number(registry, block, "level");        // ComposterBlock: 0 empty to 8 ready
    // AbstractCauldronBlock: a LayeredCauldronBlock gives its level of water or powder snow, a lava cauldron three, an empty one nothing.
    if (name == "water_cauldron" || name == "powder_snow_cauldron") return number(registry, block, "level");
    if (name == "lava_cauldron") return 3;
    if (name == "cauldron") return 0;
    if (name == "beehive" || name == "bee_nest") return number(registry, block, "honey_level");  // BeehiveBlock
    // RespawnAnchorBlock.getScaledChargeLevel(state, 15): floor(charges / 4 * 15). EndPortalFrameBlock: fifteen with its eye in.
    if (name == "respawn_anchor") return number(registry, block, "charges") * 15 / 4;
    if (name == "end_portal_frame") return registry.get(block, "eye") == "true" ? 15 : 0;
    // CopperGolemStatueBlock: the pose it was turned to (standing, sitting, running, star), counted from one.
    if (name.ends_with("copper_golem_statue")) {
        const std::string_view pose = registry.get(block, "copper_golem_pose");
        return pose == "sitting" ? 2 : pose == "running" ? 3 : pose == "star" ? 4 : 1;
    }
    return -1;
}

}  // namespace falcon
