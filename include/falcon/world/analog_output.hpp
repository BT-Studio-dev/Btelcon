#pragma once

#include "falcon/world/block_registry.hpp"

namespace falcon {

// BlockBehaviour.getAnalogOutputSignal for the blocks whose answer is in their state alone (a block entity's fill is the session's to
// read): what a comparator behind the block gets, 0..15, or -1 when the block has no such answer.
[[nodiscard]] int stateAnalogSignal(const BlockRegistry& registry, Block block);

}  // namespace falcon
