#include "layout/Layout.h"

#include "ble/HidKeyboard.h"
#include "config.h"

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

// Maps a single key token to its HID usage ID. 0 = unrecognised.
uint8_t keyUsage(const String& tok) {
    if (tok == "space")  return 0x2C;
    if (tok == "tab")    return 0x2B;
    if (tok == "enter" || tok == "return") return 0x28;
    if (tok.length() == 1) {
        const char c = tok[0];
        if (c >= 'a' && c <= 'z') return 0x04 + (c - 'a');
        if (c >= '1' && c <= '9') return 0x1E + (c - '1');
        if (c == '0')             return 0x27;
    }
    return 0;
}

// Press the host's layout-switch hotkey, then wait long enough for the
// host to apply the new layout before the next keypress is sent.
void sendSwitch(ble::HidKeyboard& kbd, const SwitchKey& sw) {
    ble::HidReport r;
    r.modifiers = sw.modifiers;
    if (sw.key) r.keys[0] = sw.key;
    kbd.sendReport(r);
    delay(config::kLayoutSwitchDelayMs);
}

}  // namespace

Id parse(const String& name) {
    if (name == "mac" || name == "macos-ru") return Id::RuJcukenMac;
    if (name == "win" || name == "windows-ru") return Id::RuJcukenWin;
    return Id::Us;
}

SwitchKey parseSwitchKey(const String& spec) {
    SwitchKey out;
    String s = spec;
    s.toLowerCase();
    s.trim();
    if (s.isEmpty() || s == "none") return out;

    // Split on '+' (also accept '-' so "ctrl-space" still parses).
    s.replace('-', '+');
    int start = 0;
    while (start <= (int)s.length()) {
        const int plus = s.indexOf('+', start);
        String tok = (plus < 0) ? s.substring(start) : s.substring(start, plus);
        start = (plus < 0) ? s.length() + 1 : plus + 1;
        tok.trim();
        if (tok.isEmpty()) continue;

        if (tok == "ctrl" || tok == "control")          out.modifiers |= 0x01;
        else if (tok == "shift")                        out.modifiers |= 0x02;
        else if (tok == "alt" || tok == "opt" || tok == "option")
                                                        out.modifiers |= 0x04;
        else if (tok == "cmd" || tok == "win" || tok == "gui"
              || tok == "meta" || tok == "super")       out.modifiers |= 0x08;
        else                                            out.key = keyUsage(tok);
    }
    // A combo with no modifier can't be a layout-switch hotkey -> disabled.
    if (out.modifiers == 0) return SwitchKey{};
    return out;
}

size_t typeString(ble::HidKeyboard& kbd, Id layout_id,
                  const SwitchKey& switchKey, const String& text) {
    size_t emitted = 0;
    const char* s = text.c_str();
    const size_t len = text.length();
    size_t i = 0;

    // Determine the script of the first letter. The switch logic assumes the
    // host starts on the Cyrillic layout; if the text starts with a latin
    // letter the host is already on its latin layout, so switching would
    // garble the output. In that case type everything as latin and never
    // switch.
    bool startsLatin = false;
    {
        size_t p = 0;
        while (p < len) {
            const uint32_t cp = decodeUtf8(s, len, p);
            if (cp == 0) continue;
            const bool isLatin =
                (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
            const bool isCyrillic = cp >= 0x0400 && cp <= 0x04FF;
            if (isLatin)   { startsLatin = true;  break; }
            if (isCyrillic) { startsLatin = false; break; }
        }
    }

    // Mixed-script typing only applies to a Cyrillic host layout — for Us
    // latin already types and Cyrillic is unmappable regardless.
    const bool canSwitch =
        switchKey.enabled() && layout_id != Id::Us && !startsLatin;
    bool hostLatin = startsLatin;  // false = host on the Cyrillic layout

    while (i < len) {
        const uint32_t cp = decodeUtf8(s, len, i);
        if (cp == 0) continue;

        // Toggle the host layout only at a letter that belongs to the other
        // script — digits, spaces and punctuation are neutral and type
        // correctly under whichever layout is currently active.
        if (canSwitch) {
            const bool isLatin =
                (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
            const bool isCyrillic = cp >= 0x0400 && cp <= 0x04FF;
            if (isLatin && !hostLatin) {
                sendSwitch(kbd, switchKey);
                hostLatin = true;
            } else if (isCyrillic && hostLatin) {
                sendSwitch(kbd, switchKey);
                hostLatin = false;
            }
        }

        if (hostLatin) {
            // Host is on its latin layout — every codepoint (letters and
            // punctuation) is correct through the US ASCII map.
            if (cp < 0x80 && kbd.sendAscii((char)cp)) ++emitted;
            continue;
        }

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

    // Restore the host to the Cyrillic layout for the next dictation.
    if (canSwitch && hostLatin) sendSwitch(kbd, switchKey);
    // Belt: emit a final all-keys-up frame so a dropped key-up earlier
    // can't leave the host auto-repeating the last character.
    kbd.sendReport(ble::HidReport{});
    return emitted;
}

}  // namespace layout
