// ru_jcuken_mac.cpp — codepoint -> HID report mapping for macOS "Russian"
// (a.k.a. "Russian - PC" / JCUKEN).
//
// The physical-key positions of cyrillic letters in macOS Russian are
// identical to Windows JCUKEN, so the cyrillic table is the same. The only
// differences relative to Windows live in punctuation / number-row shifted
// glyphs and the `ё` placement. macOS puts `ё` on the same physical key
// (US `` ` ``).

#include "ble/HidKeyboard.h"

namespace layout {
// Declared in ru_jcuken_win.cpp.
bool lookupRuWin(uint32_t cp, ble::HidReport& out);
}

namespace layout {

bool lookupRuMac(uint32_t cp, ble::HidReport& out) {
    // Today's table is identical. Keep the indirection so future macOS-only
    // tweaks (e.g. macOS-typographer layout) have a place to live.
    return lookupRuWin(cp, out);
}

}  // namespace layout
