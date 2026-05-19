#include "net/WifiManager.h"

#include <WiFi.h>

namespace net {

namespace {
const char* statusName(wl_status_t s) {
    switch (s) {
        case WL_IDLE_STATUS:     return "IDLE";
        case WL_NO_SSID_AVAIL:   return "NO_SSID_AVAIL";
        case WL_SCAN_COMPLETED:  return "SCAN_COMPLETED";
        case WL_CONNECTED:       return "CONNECTED";
        case WL_CONNECT_FAILED:  return "CONNECT_FAILED";
        case WL_CONNECTION_LOST: return "CONNECTION_LOST";
        case WL_DISCONNECTED:    return "DISCONNECTED";
        case WL_NO_SHIELD:       return "NO_SHIELD";
        default:                 return "UNKNOWN";
    }
}
}  // namespace

WifiResult WifiManager::connect(const String& ssid,
                                const String& pass,
                                uint32_t timeoutMs) {
    if (ssid.isEmpty()) {
        Serial.println("[wifi] empty ssid -> fail");
        return WifiResult::Failed;
    }
    Serial.printf("[wifi] connect ssid='%s' pass_len=%u timeout=%ums\n",
                  ssid.c_str(), (unsigned)pass.length(), (unsigned)timeoutMs);

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    delay(100);
    // ESP32-S3 coex REQUIRES WiFi modem sleep when BLE is also active —
    // disabling sleep panics in `pm_set_sleep_type`. Enable min-modem
    // power save: the radio sleeps briefly between DTIM beacons while
    // remaining responsive to AP downlinks.
    WiFi.setSleep(WIFI_PS_MIN_MODEM);
    Serial.printf("[wifi] STA mac=%s\n", WiFi.macAddress().c_str());

    Serial.println("[wifi] begin");
    const auto beginRc = WiFi.begin(ssid.c_str(), pass.c_str());
    Serial.printf("[wifi] begin returned=%s\n", statusName(beginRc));

    const uint32_t start = millis();
    const uint32_t deadline = start + timeoutMs;
    wl_status_t lastStatus = WL_IDLE_STATUS;
    uint32_t lastLogMs = 0;
    while (millis() < deadline) {
        const auto status = WiFi.status();
        if (status != lastStatus) {
            Serial.printf("[wifi] t=%ums status=%s\n",
                          (unsigned)(millis() - start), statusName(status));
            lastStatus = status;
        } else if (millis() - lastLogMs > 1000) {
            Serial.printf("[wifi] t=%ums status=%s (waiting)\n",
                          (unsigned)(millis() - start), statusName(status));
            lastLogMs = millis();
        }
        if (status == WL_CONNECTED) {
            Serial.printf("[wifi] connected ip=%s rssi=%d ch=%d bssid=%s\n",
                          WiFi.localIP().toString().c_str(),
                          (int)WiFi.RSSI(),
                          (int)WiFi.channel(),
                          WiFi.BSSIDstr().c_str());
            return WifiResult::Ok;
        }
        if (status == WL_CONNECT_FAILED || status == WL_NO_SSID_AVAIL) {
            Serial.printf("[wifi] hard fail status=%s\n", statusName(status));
            // Tear the WiFi stack fully down so a subsequent NimBLE init
            // (e.g. transitioning back to ConfigBle) doesn't fight for the
            // radio.
            WiFi.disconnect(true, true);
            WiFi.mode(WIFI_OFF);
            return WifiResult::Failed;
        }
        delay(50);
    }
    Serial.printf("[wifi] timed out last_status=%s\n", statusName(lastStatus));
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    return WifiResult::TimedOut;
}

void WifiManager::disconnect() {
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
}

bool WifiManager::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

String WifiManager::localIp() const {
    return WiFi.localIP().toString();
}

int32_t WifiManager::rssi() const {
    return WiFi.RSSI();
}

}  // namespace net
