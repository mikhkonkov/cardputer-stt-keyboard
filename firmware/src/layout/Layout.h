// Layout.h — UTF-8 to HID translation.
//
// The trick: HID keyboards send physical key positions, not characters. To
// type Cyrillic we send the same usage IDs as the US-QWERTY position of the
// physical key the JCUKEN layout maps that letter to, and rely on the host
// having the Russian layout active.
//
// `typeString` walks UTF-8, decodes one codepoint at a time, and dispatches
// to the chosen layout table. Latin ASCII always falls back to the US table.

#pragma once

#include <Arduino.h>

namespace ble { class HidKeyboard; }

namespace layout {

enum class Id {
    Us,           // latin only, no cyrillic
    RuJcukenWin,  // Windows JCUKEN (acts as US for latin)
    RuJcukenMac,  // macOS RU "PC" layout (= JCUKEN)
};

Id parse(const String& name);

// Host RU<->US layout-switch hotkey. Lets `typeString` type latin words
// embedded in Cyrillic text: it toggles the host layout around each latin
// run. Assumes the host has exactly two layouts and the hotkey toggles
// between them — 3+ installed layouts break the round-trip.
//
// A zero combo (`enabled()` false) means disabled — latin inside Cyrillic
// text stays garbled.
struct SwitchKey {
    uint8_t modifiers = 0;  // HID modifier bitmask: Ctrl/Shift/Alt/GUI
    uint8_t key = 0;        // HID usage ID, 0 = modifier-only chord
    bool enabled() const { return modifiers != 0; }
};

// Parses a user-defined combo like "ctrl+space", "alt+shift", "cmd+l".
// Modifier tokens: ctrl, shift, alt (opt/option), cmd (win/gui/meta/super).
// Key tokens: space, tab, enter, a single letter or digit. "none" / empty
// / a combo with no modifier -> disabled.
SwitchKey parseSwitchKey(const String& spec);

// Types `text` (UTF-8) over the given layout. Unmappable codepoints are
// skipped silently. Returns the number of codepoints actually emitted.
//
// When `layout` is a Cyrillic layout and `switchKey` is not None, runs of
// latin letters are typed under the host's US layout, toggled in via the
// switch hotkey and toggled back out afterwards.
size_t typeString(ble::HidKeyboard& kbd, Id layout, const SwitchKey& switchKey,
                  const String& text);

}  // namespace layout
