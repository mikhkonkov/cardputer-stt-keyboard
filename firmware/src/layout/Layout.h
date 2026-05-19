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

// Types `text` (UTF-8) over the given layout. Unmappable codepoints are
// skipped silently. Returns the number of codepoints actually emitted.
size_t typeString(ble::HidKeyboard& kbd, Id layout, const String& text);

}  // namespace layout
