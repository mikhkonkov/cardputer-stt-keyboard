// Provisioner.h — BLE GATT provisioning service for first-run setup.
//
// Coexists with the HID keyboard on the same NimBLE server (different
// service UUID). A web page using Web Bluetooth writes a JSON document
// into the `config` characteristic, then writes 0x01 into `commit` to
// trigger persistence + reboot.
//
// Service UUID:  c4d40000-3a1f-4d8a-9c1f-1234567890ab
//   Config char (write, long):       c4d40001-...
//   Commit char (write, 1 byte):     c4d40002-...
//   Status char (read + notify):     c4d40003-...

#pragma once

#include <Arduino.h>

#include "config/NvsStore.h"

namespace ble {

class Provisioner {
public:
    // Used together with HidKeyboard's two-phase init. Adds the
    // provisioning service to an already-initialised NimBLE server.
    void begin();

    // Self-contained variant for the standalone provisioning mode — does
    // its own NimBLEDevice::init and brings up advertising on its own.
    // Does NOT advertise an HID service, so macOS won't try to bond the
    // device as a keyboard during setup.
    void beginStandalone(const String& deviceName);

    // App calls each loop; returns true once a commit has been requested
    // and the staged config persisted to NVS. App should then reboot.
    bool tick(config::NvsStore& nvs);

    void publishStatus(const String& s);
};

}  // namespace ble
