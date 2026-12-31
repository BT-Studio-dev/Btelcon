#pragma once

// Blocks that take more of themselves into one cell (Block.canBeReplaced with the same item): candles, sea pickles, turtle eggs,
// petals, leaf litter, snow layers and the second half of a slab.

#include "falcon/world/block_registry.hpp"

#include <optional>

namespace falcon {

struct StackingClick {
    int face = 2;           // the face of the block that was clicked (see Face)
    double cursorY = 0.5;   // how high on it, 0..1
    bool direct = false;    // the cell asked about is the clicked block itself (not the cell beside the clicked face)
    bool sneaking = false;
};

// What the block `there` turns into when the item of block `heldBlock` is used on its cell; nothing when it takes no more.
[[nodiscard]] std::optional<Block> stackedBlock(const BlockRegistry& registry, Block there, int heldBlock, const StackingClick& click);

}  // namespace falcon
