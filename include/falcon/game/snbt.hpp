#pragma once

// SNBT, the text form of NBT that commands take and print (TagParser and StringTagVisitor), and NBT paths ("Pos[0]", "a.b{c:1}").

#include "falcon/assets/nbt.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace falcon {

// Nullopt when the text is not one whole SNBT value.
[[nodiscard]] std::optional<NbtTag> parseSnbt(std::string_view text);
// "{Health: 20.0f, Pos: [1.0d, 2.0d, 3.0d]}".
[[nodiscard]] std::string toSnbt(const NbtTag& tag);

// An NBT path (NbtPathArgument): keys, "quoted keys", [index], [], [{filter}] and key{filter}.
struct NbtStep {
    enum class Kind { Key, Index, All, Match };
    Kind kind = Kind::Key;
    std::string key;    // Key
    int index = 0;      // Index (negative counts from the end)
    NbtTag filter;      // Match, and a Key's own {filter} (Type::End for none)
};
using NbtPath = std::vector<NbtStep>;
[[nodiscard]] std::optional<NbtPath> parseNbtPath(std::string_view text);
// Every tag the path reaches.
[[nodiscard]] std::vector<const NbtTag*> selectNbt(const NbtTag& root, const NbtPath& path);
// Puts `value` at the end of the path, making the compounds on the way; how many places it changed.
int setNbt(NbtTag& root, const NbtPath& path, const NbtTag& value);
// The tags the path reaches, to be changed in place; compounds and a last list are made on the way when `makeList`.
[[nodiscard]] std::vector<NbtTag*> reachNbt(NbtTag& root, const NbtPath& path, bool makeList);
int removeNbt(NbtTag& root, const NbtPath& path);
// NbtUtils.compareNbt: a compound needs every key of the filter, a list every element of it somewhere.
[[nodiscard]] bool nbtMatches(const NbtTag& filter, const NbtTag& tag);
[[nodiscard]] bool sameNbt(const NbtTag& a, const NbtTag& b);

}  // namespace falcon
