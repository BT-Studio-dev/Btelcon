#pragma once

#include <cstddef>

namespace falcon {

// The visible in-game mark (the transparent Btelcon artwork in resources/falcon_mark.png), packed into the
// program at build time by tools/make_blob.cpp: every screen that draws it gets it from here, so no loose file
// is needed beside the executable. The legacy symbol name is retained for native compatibility. Decode it with
// falcon::decodePng.
extern const unsigned char kFalconMarkPng[];
extern const std::size_t kFalconMarkPngSize;

}  // namespace falcon
