// WifiManager.h — station-mode WiFi connect with a hard deadline.
//
// Single-shot `connect(ssid, pass, timeoutMs)` returns one of three outcomes.
// The caller (App state machine) decides what to do on each.

#pragma once

#include <Arduino.h>

namespace net {

enum class WifiResult {
    Ok,
    Failed,
    TimedOut,
};

class WifiManager {
public:
    WifiResult connect(const String& ssid,
                       const String& pass,
                       uint32_t timeoutMs);
    void disconnect();
    bool isConnected() const;
    String localIp() const;
    int32_t rssi() const;
};

}  // namespace net
