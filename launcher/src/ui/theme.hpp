#pragma once

// The launcher's palette, shared by the native renderer and the platform window hosts.
// Keep the surface values in sync with launcher/ui/src/styles.css. These are variables (rather than constants) because the native
// renderer rebuilds its nodes when the saved dark-theme setting changes.

#include <cstdint>

namespace launcher::ui {

using Color = std::uint32_t;  // 0xAARRGGBB
constexpr Color rgb(std::uint32_t v) { return 0xff000000u | v; }
constexpr Color rgba(int r, int g, int b, float a) {
    return (static_cast<Color>(a * 255.0f + 0.5f) << 24) | (static_cast<Color>(r) << 16) | (static_cast<Color>(g) << 8) | static_cast<Color>(b);
}

inline Color kBg = rgb(0xf7f4f5);
inline Color kRail = rgb(0xeee7e9);
inline Color kPanel = rgb(0xffffff);
inline Color kPanel2 = rgb(0xf3edef);
inline Color kPanel3 = rgb(0xe9dfe2);
inline Color kInset = rgb(0xfaf7f8);
inline Color kOff = rgb(0xd8c4c8);

inline Color kLine = rgba(143, 26, 38, 0.14f);
inline Color kLine2 = rgba(143, 26, 38, 0.24f);
inline Color kLine3 = rgba(143, 26, 38, 0.38f);
inline Color kText = rgb(0x2b1519);
inline Color kText2 = rgb(0x5f4046);
inline Color kMuted = rgb(0x785a61);
inline Color kKnob = rgb(0xffffff);

inline Color kCrimson = rgb(0x8f1a26);
inline Color kCrimsonDeep = rgb(0x74121c);
inline Color kCrimsonText = rgb(0xf6cdd1);
inline Color kBrand = rgb(0xc92534);
inline Color kBrandHover = rgb(0xb91f2d);
inline Color kBrandDark = rgb(0x74121c);
inline Color kPink = rgb(0xb42332);
inline Color kWhite = rgb(0xffffff);

inline Color kGreen = rgb(0x18794e);
inline Color kAmber = rgb(0x8a5300);
inline Color kRed = rgb(0xb42332);
inline Color kSoftRedBg = rgb(0xf8e2e5);
inline Color kErrorBg = rgb(0xfdebec);
inline Color kErrorBorder = rgb(0xefb8be);
inline Color kWarningBg = rgb(0xfff4df);
inline Color kWarningBorder = rgb(0xe7c27a);
inline Color kSuccessBg = rgb(0xe7f5ed);
inline Color kSuccessBorder = rgb(0xb7dfc8);
inline Color kSuccessText = rgb(0x18794e);
inline Color kChipBg = rgb(0xf3e7e9);
inline Color kChipText = rgb(0x6b3038);
inline Color kBlockedBg = rgb(0xf5eeee);
inline Color kIrisBg = rgb(0xeaf1fb);
inline Color kIrisBorder = rgb(0xb8cdea);
inline Color kIrisText = rgb(0x285b91);
inline Color kLogoTile = rgb(0xf3edef);
inline Color kLogoBorder = rgba(143, 26, 38, 0.18f);
inline Color kShadow = rgba(43, 21, 25, 0.16f);
inline Color kAppOutline = rgba(43, 21, 25, 0.08f);
inline Color kScrollbar = rgb(0xd8c4c8);
inline Color kScrollbarHover = rgb(0xc5a8ae);
inline bool kDarkTheme = false;

inline void setTheme(bool dark) {
    kDarkTheme = dark;
    if (!dark) {
        kBg = rgb(0xf7f4f5); kRail = rgb(0xeee7e9); kPanel = rgb(0xffffff); kPanel2 = rgb(0xf3edef); kPanel3 = rgb(0xe9dfe2); kInset = rgb(0xfaf7f8); kOff = rgb(0xd8c4c8);
        kLine = rgba(143, 26, 38, 0.14f); kLine2 = rgba(143, 26, 38, 0.24f); kLine3 = rgba(143, 26, 38, 0.38f);
        kText = rgb(0x2b1519); kText2 = rgb(0x5f4046); kMuted = rgb(0x785a61); kKnob = rgb(0xffffff);
        kCrimson = rgb(0x8f1a26); kCrimsonDeep = rgb(0x74121c); kCrimsonText = rgb(0xf6cdd1); kBrand = rgb(0xc92534); kBrandHover = rgb(0xb91f2d); kBrandDark = rgb(0x74121c); kPink = rgb(0xb42332);
        kGreen = rgb(0x18794e); kAmber = rgb(0x8a5300); kRed = rgb(0xb42332); kSoftRedBg = rgb(0xf8e2e5);
        kErrorBg = rgb(0xfdebec); kErrorBorder = rgb(0xefb8be); kWarningBg = rgb(0xfff4df); kWarningBorder = rgb(0xe7c27a);
        kSuccessBg = rgb(0xe7f5ed); kSuccessBorder = rgb(0xb7dfc8); kSuccessText = rgb(0x18794e); kChipBg = rgb(0xf3e7e9); kChipText = rgb(0x6b3038); kBlockedBg = rgb(0xf5eeee);
        kIrisBg = rgb(0xeaf1fb); kIrisBorder = rgb(0xb8cdea); kIrisText = rgb(0x285b91); kLogoTile = rgb(0xf3edef); kLogoBorder = rgba(143, 26, 38, 0.18f);
        kShadow = rgba(43, 21, 25, 0.16f); kAppOutline = rgba(43, 21, 25, 0.08f); kScrollbar = rgb(0xd8c4c8); kScrollbarHover = rgb(0xc5a8ae);
        return;
    }
    kBg = rgb(0x121014); kRail = rgb(0x1d1920); kPanel = rgb(0x242029); kPanel2 = rgb(0x2d2733); kPanel3 = rgb(0x3a3140); kInset = rgb(0x1b1720); kOff = rgb(0x5b4752);
    kLine = rgba(255, 190, 200, 0.14f); kLine2 = rgba(255, 190, 200, 0.24f); kLine3 = rgba(255, 190, 200, 0.38f);
    kText = rgb(0xf4ecef); kText2 = rgb(0xd4c3ca); kMuted = rgb(0xaa929c); kKnob = rgb(0xffffff);
    kCrimson = rgb(0xa62635); kCrimsonDeep = rgb(0x7f1823); kCrimsonText = rgb(0xf6cdd1); kBrand = rgb(0xe04452); kBrandHover = rgb(0xed5963); kBrandDark = rgb(0x7f1823); kPink = rgb(0xff7a84);
    kGreen = rgb(0x55c78d); kAmber = rgb(0xf0b35b); kRed = rgb(0xff7a84); kSoftRedBg = rgb(0x3b2028);
    kErrorBg = rgb(0x3a2027); kErrorBorder = rgb(0x7e3d49); kWarningBg = rgb(0x3a3020); kWarningBorder = rgb(0x8a6a35);
    kSuccessBg = rgb(0x1e352b); kSuccessBorder = rgb(0x3f7257); kSuccessText = rgb(0x70d6a0); kChipBg = rgb(0x382832); kChipText = rgb(0xe7b7c1); kBlockedBg = rgb(0x2b2229);
    kIrisBg = rgb(0x202b3d); kIrisBorder = rgb(0x4d6d96); kIrisText = rgb(0x9dc5f2); kLogoTile = rgb(0x2d2733); kLogoBorder = rgba(255, 190, 200, 0.18f);
    kShadow = rgba(0, 0, 0, 0.35f); kAppOutline = rgba(255, 255, 255, 0.08f); kScrollbar = rgb(0x5b4752); kScrollbarHover = rgb(0x80606d);
}

}  // namespace launcher::ui
