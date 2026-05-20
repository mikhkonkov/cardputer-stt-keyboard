// NvsStore.h — typed wrapper around the ESP32 Preferences (NVS) blob.
//
// Stores user configuration that survives reboot:
//   - WiFi SSID / password
//   - STT server URL + bearer token
//   - BLE advertised name
//   - PTT key (single character)
//   - language ("ru" | "en" | "auto")
//   - HID layout ("win" | "mac")
//   - host layout-switch hotkey ("none" | "ctrl-space" | ...)
//
// Empty SSID is the signal to enter ConfigAp mode.

#pragma once

#include <Arduino.h>

namespace config {

struct UserConfig {
    String wifiSsid;
    String wifiPass;
    String serverUrl;
    String authToken;
    String bleName;
    String pttKey;
    String language;
    String layout;
    String switchKey;

    bool hasWifi() const { return !wifiSsid.isEmpty(); }
    bool hasServer() const { return !serverUrl.isEmpty() && !authToken.isEmpty(); }
};

class NvsStore {
public:
    void begin();
    UserConfig load();
    void save(const UserConfig& cfg);
    void clear();
};

}  // namespace config
