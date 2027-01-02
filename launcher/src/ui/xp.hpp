#pragma once

// Windows XP x64. The current Skia needs Vista, so XP gets the 2019 release (SkiaSharp 1.68), made to load there: a stand-in for the few
// newer functions, and the per-thread storage XP does not set up for a library loaded while the program runs.

#include <windows.h>

#include <filesystem>

namespace launcher::ui::xp {

// XP, or FALCON_XP=1 to try its drawing on a newer Windows.
[[nodiscard]] bool wanted();
// Writes the stand-in to `bin` and loads it. False when it cannot.
bool loadStandIn(const unsigned char* bytes, std::size_t size, const std::filesystem::path& bin);
// A copy of the library beside it that takes its kernel32 functions from the stand-in. Empty when it cannot be made.
[[nodiscard]] std::filesystem::path redirected(const std::filesystem::path& library);
// After LoadLibrary, on the thread that will draw (real XP only; newer Windows has done it already).
void setUpThreadStorage(HMODULE library);

}  // namespace launcher::ui::xp
