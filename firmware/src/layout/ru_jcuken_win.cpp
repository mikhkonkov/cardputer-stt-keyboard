// ru_jcuken_win.cpp — codepoint -> HID report mapping for Windows JCUKEN.
//
// The host has the Russian layout active. We send the HID usage ID of the
// physical key whose US-QWERTY label coincides with the JCUKEN letter we
// want; Windows then types the cyrillic equivalent.
//
// Layout reference: docs/ru-layout.md.

#include "ble/HidKeyboard.h"

namespace {

struct Map { uint32_t cp; uint8_t mod; uint8_t usage; };

// Lowercase row. Uppercase row maps to the same usage with shift modifier.
constexpr Map kLower[] = {
    {0x0439, 0,    0x14},  // й  - q
    {0x0446, 0,    0x1A},  // ц  - w
    {0x0443, 0,    0x08},  // у  - e
    {0x043A, 0,    0x15},  // к  - r
    {0x0435, 0,    0x17},  // е  - t
    {0x043D, 0,    0x1C},  // н  - y
    {0x0433, 0,    0x18},  // г  - u
    {0x0448, 0,    0x0C},  // ш  - i
    {0x0449, 0,    0x12},  // щ  - o
    {0x0437, 0,    0x13},  // з  - p
    {0x0445, 0,    0x2F},  // х  - [
    {0x044A, 0,    0x30},  // ъ  - ]
    {0x0444, 0,    0x04},  // ф  - a
    {0x044B, 0,    0x16},  // ы  - s
    {0x0432, 0,    0x07},  // в  - d
    {0x0430, 0,    0x09},  // а  - f
    {0x043F, 0,    0x0A},  // п  - g
    {0x0440, 0,    0x0B},  // р  - h
    {0x043E, 0,    0x0D},  // о  - j
    {0x043B, 0,    0x0E},  // л  - k
    {0x0434, 0,    0x0F},  // д  - l
    {0x0436, 0,    0x33},  // ж  - ;
    {0x044D, 0,    0x34},  // э  - '
    {0x044F, 0,    0x1D},  // я  - z
    {0x0447, 0,    0x1B},  // ч  - x
    {0x0441, 0,    0x06},  // с  - c
    {0x043C, 0,    0x19},  // м  - v
    {0x0438, 0,    0x05},  // и  - b
    {0x0442, 0,    0x11},  // т  - n
    {0x044C, 0,    0x10},  // ь  - m
    {0x0431, 0,    0x36},  // б  - ,
    {0x044E, 0,    0x37},  // ю  - .
    {0x0451, 0,    0x35},  // ё  - `
};

// Punctuation: cyrillic uses different shifted symbols than US.
// On Windows JCUKEN the digit row has different shifted glyphs but the
// digits themselves (0-9) emit the same HID codes; we send unshifted digits
// directly. Special chars handled here.
constexpr Map kPunct[] = {
    {0x002E, 0x02, 0x37},  // .  shift + /  -> emits . on JCUKEN (because . is on shift+/)
    // Note: most ASCII punctuation maps differently under JCUKEN. We let
    // the Transcriber's "."/","/"-" punctuation pass through via the US ASCII
    // helper instead; this table is only for cyrillic-specific glyphs.
};

bool tryLower(uint32_t cp, ble::HidReport& out) {
    for (const auto& m : kLower) {
        if (m.cp == cp) {
            out.modifiers = m.mod;
            out.keys[0]   = m.usage;
            return true;
        }
    }
    return false;
}

bool tryUpper(uint32_t cp, ble::HidReport& out) {
    // Uppercase range: А (0x0410) .. Я (0x042F). Lowercase = uppercase + 0x20.
    if (cp >= 0x0410 && cp <= 0x042F) {
        return tryLower(cp + 0x20, out) ? (out.modifiers |= 0x02, true) : false;
    }
    if (cp == 0x0401) {  // Ё
        if (tryLower(0x0451, out)) { out.modifiers |= 0x02; return true; }
    }
    return false;
}

bool tryPunct(uint32_t cp, ble::HidReport& out) {
    for (const auto& m : kPunct) {
        if (m.cp == cp) {
            out.modifiers = m.mod;
            out.keys[0]   = m.usage;
            return true;
        }
    }
    return false;
}

}  // namespace

namespace layout {

bool lookupRuWin(uint32_t cp, ble::HidReport& out) {
    if (tryLower(cp, out)) return true;
    if (tryUpper(cp, out)) return true;
    if (tryPunct(cp, out)) return true;
    return false;
}

}  // namespace layout
