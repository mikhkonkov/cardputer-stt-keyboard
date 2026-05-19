// HidKeyboard.h — minimal BLE HID Keyboard over NimBLE-Arduino.
//
// Public API is intentionally narrow: begin/end, isConnected, and
// `sendReport()` which lets higher layers (the layout module) drive raw HID
// usage IDs + modifiers. Latin convenience helpers wrap `sendReport` for
// typing ASCII through the standard US layout.

#pragma once

#include <Arduino.h>

namespace ble {

struct HidReport {
    uint8_t modifiers = 0;   // bitmask: 0x01=Ctrl, 0x02=Shift, 0x04=Alt, 0x08=GUI (left), shift 4 for right
    uint8_t keys[6] = {0};   // up to 6 simultaneously-pressed usage IDs
};

class HidKeyboard {
public:
    // Two-phase init so other services (e.g. provisioning) can be added to
    // the same NimBLE server before advertising starts.
    bool initStack(const String& deviceName);  // init + HID definition
    void startStack();                          // start services + advertise

    // Convenience wrapper for callers that don't need to add other services.
    bool begin(const String& deviceName);
    void end();

    bool isConnected() const;

    // Press + release: emits one report with `r` keys held, then a clear.
    void sendReport(const HidReport& r);

    // ASCII helper. Returns false if ch is non-ASCII or unmappable.
    bool sendAscii(char ch);

    // Convenience for the layout module: press a modifier-only frame (no keys),
    // useful for sequences like "press AltGr, then key".
    void sendModifiers(uint8_t modifiers);

private:
    void sendClear();
};

}  // namespace ble
