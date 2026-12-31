#pragma once

// The design's pictures (launcher/assets/*.svg: flat paths only) and fonts, carried in the program. tools/make_blob.cpp turns each file into
// the arrays declared here (launcher/CMakeLists.txt).

#include "paint.hpp"

#include <cstddef>

namespace launcher::ui {

#define FALCON_ASSET(name)                 \
    extern const unsigned char name[];     \
    extern const std::size_t name##Size;
FALCON_ASSET(kIconSvg)
FALCON_ASSET(kWordmarkSvg)
FALCON_ASSET(kLandscapeSvg)
FALCON_ASSET(kLandscapeSideSvg)
FALCON_ASSET(kInterRegular)
FALCON_ASSET(kInterSemiBold)
FALCON_ASSET(kInterBold)
FALCON_ASSET(kMontserratExtraBold)
#undef FALCON_ASSET

enum class Picture { Icon, Wordmark, Landscape, LandscapeSide };

// Width over height of the picture's viewBox.
float aspect(Picture picture);
// Draws the picture to fill `box`, cropped where the shapes differ; (ax, ay) says which part is kept (0 left/top, 1 right/bottom).
void drawPicture(Painter& painter, Picture picture, const Box& box, float ax = 0.5f, float ay = 0.5f);

}  // namespace launcher::ui
