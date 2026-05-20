#include "layout/Layout.h"

#include "ble/HidKeyboard.h"

namespace layout {

// Per-layout tables defined in their own .cpp files.
bool lookupRuWin(uint32_t cp, ble::HidReport& out);
bool lookupRuMac(uint32_t cp, ble::HidReport& out);

namespace {

// Decode a single UTF-8 codepoint from `s` starting at `i`. Advances `i`
// past the bytes consumed. Returns 0 on malformed input.
uint32_t decodeUtf8(const char* s, size_t len, size_t& i) {
    if (i >= len) return 0;
    const uint8_t b0 = (uint8_t)s[i];
    if (b0 < 0x80) {
        ++i;
        return b0;
    }
    if ((b0 & 0xE0) == 0xC0 && i + 1 < len) {
        const uint8_t b1 = (uint8_t)s[i + 1];
        if ((b1 & 0xC0) != 0x80) { ++i; return 0; }
        i += 2;
        return ((b0 & 0x1F) << 6) | (b1 & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && i + 2 < len) {
        const uint8_t b1 = (uint8_t)s[i + 1];
        const uint8_t b2 = (uint8_t)s[i + 2];
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) { ++i; return 0; }
        i += 3;
        return ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && i + 3 < len) {
        const uint8_t b1 = (uint8_t)s[i + 1];
        const uint8_t b2 = (uint8_t)s[i + 2];
        const uint8_t b3 = (uint8_t)s[i + 3];
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) {
            ++i;
            return 0;
        }
        i += 4;
        return ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12)
             | ((b2 & 0x3F) << 6)  | (b3 & 0x3F);
    }
    ++i;
    return 0;
}

}  // namespace

Id parse(const String& name) {
    if (name == "mac" || name == "macos-ru") return Id::RuJcukenMac;
    if (name == "win" || name == "windows-ru") return Id::RuJcukenWin;
    return Id::Us;
}

size_t typeString(ble::HidKeyboard& kbd, Id layout_id, const String& text) {
    size_t emitted = 0;
    const char* s = text.c_str();
    const size_t len = text.length();
    size_t i = 0;

    while (i < len) {
        const uint32_t cp = decodeUtf8(s, len, i);
        if (cp == 0) continue;

        // Consult the layout table first — for RU layouts it also maps
        // ASCII punctuation, which differs from US (the host has the
        // Russian layout active, so a US comma keycode would type 'б').
        ble::HidReport r;
        bool ok = false;
        switch (layout_id) {
            case Id::RuJcukenWin: ok = lookupRuWin(cp, r); break;
            case Id::RuJcukenMac: ok = lookupRuMac(cp, r); break;
            case Id::Us:          ok = false; break;
        }
        if (ok) {
            kbd.sendReport(r);
            ++emitted;
        } else if (cp < 0x80) {
            // Not in the layout table — digits, space, latin: their HID
            // codes are layout-independent, so the US ASCII map is correct.
            if (kbd.sendAscii((char)cp)) ++emitted;
        }
        // Non-ASCII codepoints with no layout mapping are skipped.
    }
    // Belt: emit a final all-keys-up frame so a dropped key-up earlier
    // can't leave the host auto-repeating the last character.
    kbd.sendReport(ble::HidReport{});
    return emitted;
}

}  // namespace layout
