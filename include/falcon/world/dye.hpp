#pragma once

#include "falcon/world/components.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace falcon::dye {

// DyeColor, in the game's order.
inline constexpr const char* kNames[16] = {"white", "orange", "magenta", "light_blue", "yellow", "lime",  "pink", "gray",
                                           "light_gray", "cyan", "purple", "blue", "brown", "green", "red",  "black"};
// DyeColor.getTextureDiffuseColor: what dyes leather and the like.
inline constexpr std::uint32_t kTextureColor[16] = {0xF9FFFE, 0xF9801D, 0xC74EBD, 0x3AB3DA, 0xFED83D, 0x80C71F, 0xF38BAA, 0x474F52,
                                                    0x9D9D97, 0x169C9C, 0x8932B8, 0x3C44AA, 0x835432, 0x5E7C16, 0xB02E26, 0x1D1D21};
// DyeColor.getFireworkColor: what a firework star is made with.
inline constexpr std::uint32_t kFireworkColor[16] = {0xF0F0F0, 0xEB8844, 0xC354CD, 0x6689D3, 0xDECF2A, 0x41CD34, 0xD88198, 0x434343,
                                                     0xABABAB, 0x287697, 0x7B2FBE, 0x253192, 0x51301A, 0x3B511A, 0xB3312C, 0x1E1B1B};

// The index of the colour of a dye item ("light_blue_dye"), or -1.
[[nodiscard]] inline int indexOfItem(std::string_view item) {
    if (!item.ends_with("_dye")) return -1;
    item.remove_suffix(4);
    for (int i = 0; i < 16; ++i) {
        if (item == kNames[i]) return i;
    }
    return -1;
}

// The dyed_color component of a stack's components, or -1.
[[nodiscard]] inline int dyedColor(std::string_view components) {
    const std::string_view value = componentValue(components, "dyed_color");
    if (value.empty()) return -1;
    return static_cast<int>(std::strtol(std::string(value).c_str(), nullptr, 10) & 0xFFFFFF);
}

// DyedItemColor.applyDyes: the average of the colours, scaled so its brightest channel is the average of theirs.
[[nodiscard]] inline std::uint32_t mix(const std::vector<std::uint32_t>& colors) {
    int red = 0, green = 0, blue = 0, brightest = 0;
    for (const std::uint32_t c : colors) {
        const int r = static_cast<int>((c >> 16) & 0xFF), g = static_cast<int>((c >> 8) & 0xFF), b = static_cast<int>(c & 0xFF);
        red += r;
        green += g;
        blue += b;
        brightest += std::max(r, std::max(g, b));
    }
    const int n = static_cast<int>(colors.size());
    if (n == 0) return 0;
    red /= n;
    green /= n;
    blue /= n;
    const float wanted = static_cast<float>(brightest) / static_cast<float>(n);
    const float has = static_cast<float>(std::max(red, std::max(green, blue)));
    const float scale = has > 0.0f ? wanted / has : 0.0f;
    const auto channel = [scale](int v) { return static_cast<std::uint32_t>(std::min(255, static_cast<int>(static_cast<float>(v) * scale))); };
    return channel(red) << 16 | channel(green) << 8 | channel(blue);
}

}  // namespace falcon::dye
