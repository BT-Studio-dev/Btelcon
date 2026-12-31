#include "falcon/world/block_stacking.hpp"

#include "falcon/world/block_render.hpp"

#include <cstdlib>
#include <string>

namespace falcon {

namespace {

int numberOf(const BlockRegistry& registry, Block b, const char* property) { return std::atoi(std::string(registry.get(b, property)).c_str()); }

}  // namespace

std::optional<Block> stackedBlock(const BlockRegistry& registry, Block there, int heldBlock, const StackingClick& click) {
    if (heldBlock < 0 || static_cast<int>(registry.state(there).block) != heldBlock) return std::nullopt;
    const std::string& name = registry.type(heldBlock).name;
    // SlabBlock.canBeReplaced: the other half of the same slab makes a double one, which holds no water.
    if (name.ends_with("_slab")) {
        const std::string_view type = registry.get(there, "type");
        if (type != "bottom" && type != "top") return std::nullopt;
        if (click.direct) {
            const bool side = click.face != kUp && click.face != kDown;
            const bool open = type == "bottom" ? click.face == kUp || (side && click.cursorY > 0.5) : click.face == kDown || (side && click.cursorY <= 0.5);
            if (!open) return std::nullopt;
        }
        Block both = registry.with(there, "type", "double");
        if (!registry.get(both, "waterlogged").empty()) both = registry.with(both, "waterlogged", "false");
        return both;
    }
    // SnowLayerBlock.canBeReplaced: snow onto snow, up to the full block; on the block itself only from above.
    if (name == "snow") {
        const int layers = numberOf(registry, there, "layers");
        if (layers >= 8 || (click.direct && click.face != kUp)) return std::nullopt;
        return registry.with(there, "layers", std::to_string(layers + 1));
    }
    // VineBlock and MultifaceBlock.canBeReplaced: a cell takes another face of the same growth.
    if (!click.direct && (name == "vine" || name == "glow_lichen" || name == "sculk_vein" || name == "resin_clump")) {
        static constexpr const char* kFace[6] = {"east", "west", "up", "down", "south", "north"};
        const char* against = kFace[click.face ^ 1];  // (the pairs of Face are opposites)
        if (registry.get(there, against) != "false") return std::nullopt;
        return registry.with(there, against, "true");
    }
    if (click.sneaking) return std::nullopt;  // (the small ones: isSecondaryUseActive places beside instead)
    // CandleBlock, SeaPickleBlock, TurtleEggBlock, FlowerBedBlock (petals, wildflowers), LeafLitterBlock: four in a cell.
    for (const char* property : {"candles", "pickles", "eggs", "flower_amount", "segment_amount"}) {
        if (registry.get(there, property).empty()) continue;
        const int count = numberOf(registry, there, property);
        if (count >= 4) return std::nullopt;
        return registry.with(there, property, std::to_string(count + 1));
    }
    return std::nullopt;
}

}  // namespace falcon
