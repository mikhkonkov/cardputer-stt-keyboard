// Theme.h — single source of truth for colors and font sizes.
//
// Keep the palette small. The Cardputer display is 240x135 and looks crowded
// fast.

#pragma once

#include <M5GFX.h>

namespace ui {

inline constexpr uint16_t kBgColor    = 0x0000;  // black
inline constexpr uint16_t kFgColor    = 0xFFFF;  // white
inline constexpr uint16_t kDimColor   = 0x7BEF;  // medium grey
inline constexpr uint16_t kAccentColor = 0xFD20; // amber
inline constexpr uint16_t kErrorColor = 0xF800;  // red
inline constexpr uint16_t kOkColor     = 0x07E0; // green

}  // namespace ui
