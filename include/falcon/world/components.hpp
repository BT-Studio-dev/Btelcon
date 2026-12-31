#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace falcon {

// Reading and writing an item's components in their text form (ItemStack::components, the SNBT the game writes:
// "{minecraft:dyed_color:255,minecraft:firework_explosion:{shape:\"burst\"}}"). Keys are given without the namespace.

// The text of a top-level component's value, or "" when the stack has none of that name.
[[nodiscard]] std::string_view componentValue(std::string_view components, std::string_view key);
// The same components with `key` set to `value`, or taken out; an empty set of components is the empty string.
[[nodiscard]] std::string withComponent(std::string_view components, std::string_view key, std::string_view value);
[[nodiscard]] std::string withoutComponent(std::string_view components, std::string_view key);

// The same readers for a compound's own field ("colors" of an explosion): "" when it has none.
[[nodiscard]] std::string_view compoundField(std::string_view compound, std::string_view key);

// The elements of a list of compounds, "[{...},{...}]".
[[nodiscard]] std::vector<std::string_view> compoundsOf(std::string_view list);

}  // namespace falcon
