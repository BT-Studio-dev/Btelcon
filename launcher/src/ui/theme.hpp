#pragma once

// The launcher's light theme, shared by the native renderer and the platform
// window hosts. Keep the surface values in sync with launcher/ui/src/styles.css.

#include <cstdint>

namespace launcher::ui {

using Color = std::uint32_t;  // 0xAARRGGBB
constexpr Color rgb(std::uint32_t v) { return 0xff000000u | v; }
constexpr Color rgba(int r, int g, int b, float a) {
    return (static_cast<Color>(a * 255.0f + 0.5f) << 24) | (static_cast<Color>(r) << 16) | (static_cast<Color>(g) << 8) | static_cast<Color>(b);
}

inline constexpr Color kBg = rgb(0xf7f4f5);
inline constexpr Color kRail = rgb(0xeee7e9);
inline constexpr Color kPanel = rgb(0xffffff);
inline constexpr Color kPanel2 = rgb(0xf3edef);
inline constexpr Color kPanel3 = rgb(0xe9dfe2);
inline constexpr Color kInset = rgb(0xfaf7f8);
inline constexpr Color kOff = rgb(0xd8c4c8);

inline constexpr Color kLine = rgba(143, 26, 38, 0.14f);
inline constexpr Color kLine2 = rgba(143, 26, 38, 0.24f);
inline constexpr Color kLine3 = rgba(143, 26, 38, 0.38f);
inline constexpr Color kText = rgb(0x2b1519);
inline constexpr Color kText2 = rgb(0x5f4046);
inline constexpr Color kMuted = rgb(0x785a61);
inline constexpr Color kKnob = rgb(0xffffff);

inline constexpr Color kCrimson = rgb(0x8f1a26);
inline constexpr Color kCrimsonDeep = rgb(0x74121c);
inline constexpr Color kCrimsonText = rgb(0xf6cdd1);
inline constexpr Color kBrand = rgb(0xc92534);
inline constexpr Color kBrandHover = rgb(0xb91f2d);
inline constexpr Color kBrandDark = rgb(0x74121c);
inline constexpr Color kPink = rgb(0xb42332);
inline constexpr Color kWhite = rgb(0xffffff);

inline constexpr Color kGreen = rgb(0x18794e);
inline constexpr Color kAmber = rgb(0x8a5300);
inline constexpr Color kRed = rgb(0xb42332);
inline constexpr Color kSoftRedBg = rgb(0xf8e2e5);
inline constexpr Color kErrorBg = rgb(0xfdebec);
inline constexpr Color kErrorBorder = rgb(0xefb8be);
inline constexpr Color kWarningBg = rgb(0xfff4df);
inline constexpr Color kWarningBorder = rgb(0xe7c27a);
inline constexpr Color kSuccessBg = rgb(0xe7f5ed);
inline constexpr Color kSuccessBorder = rgb(0xb7dfc8);
inline constexpr Color kSuccessText = rgb(0x18794e);
inline constexpr Color kChipBg = rgb(0xf3e7e9);
inline constexpr Color kChipText = rgb(0x6b3038);
inline constexpr Color kBlockedBg = rgb(0xf5eeee);
inline constexpr Color kIrisBg = rgb(0xeaf1fb);
inline constexpr Color kIrisBorder = rgb(0xb8cdea);
inline constexpr Color kIrisText = rgb(0x285b91);
inline constexpr Color kLogoTile = rgb(0xf3edef);
inline constexpr Color kLogoBorder = rgba(143, 26, 38, 0.18f);
inline constexpr Color kShadow = rgba(43, 21, 25, 0.16f);
inline constexpr Color kAppOutline = rgba(43, 21, 25, 0.08f);
inline constexpr Color kScrollbar = rgb(0xd8c4c8);
inline constexpr Color kScrollbarHover = rgb(0xc5a8ae);

}  // namespace launcher::ui
