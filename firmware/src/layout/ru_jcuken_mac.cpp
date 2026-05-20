// ru_jcuken_mac.cpp — codepoint -> HID report mapping for the macOS
// "Russian" (Apple) layout.
//
// Cyrillic letter positions are identical to Windows JCUKEN, so letters
// delegate to lookupRuWin. Punctuation differs: the Apple layout puts
// comma and period on the SHIFTED number row (Shift+6 / Shift+7), whereas
// Windows puts them on the `/` key. macOS "Russian – PC" matches Windows
// instead — pick the "win" layout for that variant.
//
// Layout reference: docs/ru-layout.md.

#include "ble/HidKeyboard.h"

namespace layout {
// Cyrillic letter table lives in ru_jcuken_win.cpp.
bool lookupRuWin(uint32_t cp, ble::HidReport& out);
}

namespace {

struct Map { uint32_t cp; uint8_t mod; uint8_t usage; };

// ASCII punctuation under macOS "Russian". Shifted number row glyphs:
// ! " № % : , . ; ( ). Digits / space match US codes (handled by the US
// ASCII fallback in typeString).
constexpr Map kMacPunct[] = {
    {0x0021, 0x02, 0x1E},  // !  -> shift + 1
    {0x0022, 0x02, 0x1F},  // "  -> shift + 2
    {0x0025, 0x02, 0x21},  // %  -> shift + 4
    {0x003A, 0x02, 0x22},  // :  -> shift + 5
    {0x002C, 0x02, 0x23},  // ,  -> shift + 6
    {0x002E, 0x02, 0x24},  // .  -> shift + 7
    {0x003B, 0x02, 0x25},  // ;  -> shift + 8
    {0x0028, 0x02, 0x26},  // (  -> shift + 9
    {0x0029, 0x02, 0x27},  // )  -> shift + 0
    {0x002D, 0,    0x2D},  // -  -> - key
};

}  // namespace

namespace layout {

bool lookupRuMac(uint32_t cp, ble::HidReport& out) {
    if (cp >= 0x80) {
        return lookupRuWin(cp, out);  // cyrillic letters share Windows keys
    }
    for (const auto& m : kMacPunct) {
        if (m.cp == cp) {
            out.modifiers = m.mod;
            out.keys[0]   = m.usage;
            return true;
        }
    }
    return false;
}

}  // namespace layout
