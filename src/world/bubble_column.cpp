#include "falcon/world/block_physics.hpp"

#include <string>

// BubbleColumnBlock: still water over soul sand or magma turns into a column of bubbles, all the way up.

namespace falcon {

void BlockPhysics::updateBubbleColumn(int x, int y, int z) {
    const auto column = registry_.find("bubble_column");
    const auto water = registry_.find("water");
    if (!column || !water || !host_.setBlock) return;
    // updateColumn: what the block at the bottom makes of the cell above it, carried up while the cells are water sources or columns.
    const Block below = block(x, y - 1, z);
    const std::string& base = registry_.type(below).name;
    Block wanted = Block::Air;
    if (base == "bubble_column") wanted = below;
    else if (base == "soul_sand") wanted = registry_.with(*column, "drag", "false");
    else if (base == "magma_block") wanted = registry_.with(*column, "drag", "true");
    for (int up = y; up < kMaxY; ++up) {
        const Block here = block(x, up, z);
        const std::string& name = registry_.type(here).name;
        const bool isColumn = name == "bubble_column";
        if (!isColumn && !(name == "water" && registry_.state(here).fluidLevel == 0)) return;
        const Block next = wanted != Block::Air ? wanted : (isColumn ? registry_.defaultState(static_cast<int>(registry_.state(*water).block)) : here);
        if (next != here) host_.setBlock(x, up, z, next);
    }
}

}  // namespace falcon
