#include "falcon/world/bundle.hpp"

#include <algorithm>
#include <string>

namespace falcon::bundle {

bool isBundle(const ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const std::string& name = stack.type().name;
    return name == "bundle" || name.ends_with("_bundle");
}

int weightOf(const ItemStack& stack) {
    if (stack.isEmpty()) return 0;
    if (isBundle(stack)) return kFull / 16 + contentWeight(stack);  // (BUNDLE_IN_BUNDLE_WEIGHT)
    return std::max(1, kFull / std::max(1, stack.maxStackSize()));
}

int contentWeight(const ItemStack& bundle) {
    int weight = 0;
    for (const ItemStack& held : bundle.contents) weight += weightOf(held) * std::max(held.count, 0);
    return weight;
}

int insert(ItemStack& bundle, ItemStack& from) {
    if (!isBundle(bundle) || from.isEmpty() || from.type().name.ends_with("shulker_box")) return 0;
    const int moved = std::min(from.count, std::max(0, kFull - contentWeight(bundle)) / weightOf(from));
    if (moved <= 0) return 0;
    ItemStack put = from.copyWithCount(moved);
    // A stack like it that is there already takes it and comes to the top.
    for (auto it = bundle.contents.begin(); it != bundle.contents.end(); ++it) {
        if (it->isStackable() && isSameItemSameComponents(*it, put) && it->count + put.count <= it->maxStackSize()) {
            put.count += it->count;
            bundle.contents.erase(it);
            break;
        }
    }
    bundle.contents.insert(bundle.contents.begin(), std::move(put));
    from.shrink(moved);
    if (from.isEmpty()) from = ItemStack();
    return moved;
}

ItemStack takeOne(ItemStack& bundle) {
    if (bundle.contents.empty()) return ItemStack();
    ItemStack out = std::move(bundle.contents.front());
    bundle.contents.erase(bundle.contents.begin());
    return out;
}

}  // namespace falcon::bundle
