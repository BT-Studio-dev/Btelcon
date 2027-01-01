// ScaffoldingBlock: how far a length is from what holds it up, and what happens when that is too far.
#include "falcon/world/block_physics.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace falcon {

void BlockPhysics::updateScaffolding(int x, int y, int z) {
    const Block b = block(x, y, z);
    const int self = registry_.state(b).block;
    if (!host_.setBlock) return;
    const auto distanceOf = [this](Block at) { return std::atoi(std::string(registry_.get(at, "distance")).c_str()); };
    // ScaffoldingBlock.getDistance: nothing from a length below or a floor, one more from a length beside, seven at most.
    const Block below = block(x, y - 1, z);
    const bool onScaffold = registry_.state(below).block == self;
    const StateInfo& under = registry_.state(below);
    int distance = onScaffold ? distanceOf(below) : under.has(kStateFullCollision) || under.has(kStateOpaqueCube) ? 0 : 7;
    static constexpr int kSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& side : kSides) {
        const Block beside = block(x + side[0], y, z + side[1]);
        if (registry_.state(beside).block == self) distance = std::min(distance, distanceOf(beside) + 1);
    }
    distance = std::min(distance, 7);
    const bool bottom = distance > 0 && !onScaffold;
    const Block now = registry_.with(registry_.with(b, "distance", std::to_string(distance)), "bottom", bottom ? "true" : "false");
    if (distance < 7) {
        if (now != b) host_.setBlock(x, y, z, now);
        return;
    }
    // ScaffoldingBlock.tick: one that was already hanging falls as it is; one that has just lost its hold breaks into its item.
    const bool falls = distanceOf(b) == 7;
    host_.setBlock(x, y, z, Block::Air);
    if (falls) {
        spawnFalling(now, x + 0.5, y, z + 0.5);
    } else if (const Item item = itemRegistry().itemOfBlock(self); item != Item::Air) {
        items_.spawn(ItemStack(item, 1), x + 0.5, y + 0.25, z + 0.5, 0.0, 0.1, 0.0, 10, nextFloat() * 6.2831855f);
    }
}

}  // namespace falcon
