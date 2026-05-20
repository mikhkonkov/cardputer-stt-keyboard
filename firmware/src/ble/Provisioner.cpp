// Provisioner.cpp — adds a second GATT service to the running NimBLE
// server (the HID keyboard service was created by HidKeyboard::begin).
//
// We accept up to 512 bytes of JSON via the config characteristic, parse
// into a UserConfig snapshot, and persist only when the commit char is
// written.

#include "ble/Provisioner.h"

#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>

#include "config.h"

namespace ble {

namespace {

// Short 16-bit UUIDs so NimBLE handles them natively (full 128-bit UUIDs
// hit a known discovery bug in NimBLE-Arduino 1.4). 0xC4D4..0xC4D6 are
// outside SIG assignments. The browser side uses the matching `0xC4D4`
// numeric literal which Web Bluetooth resolves via the BT base UUID.
constexpr const char* kSvcUuid       = "c4d4";
constexpr const char* kCfgUuid       = "c4d5";
constexpr const char* kCommitUuid    = "c4d6";
constexpr const char* kStatusUuid    = "c4d7";

NimBLECharacteristic* g_status   = nullptr;
config::UserConfig    g_staged;
volatile bool         g_commit = false;

void copyDefaults(config::UserConfig& c) {
    if (c.bleName.isEmpty())  c.bleName  = config::kDefaultBleName;
    if (c.pttKey.isEmpty())   c.pttKey   = config::kDefaultPttKey;
    if (c.language.isEmpty()) c.language = config::kDefaultLanguage;
    if (c.layout.isEmpty())   c.layout   = config::kDefaultLayout;
    if (c.switchKey.isEmpty()) c.switchKey = config::kDefaultSwitchKey;
}

class ConfigCb : public NimBLECharacteristicCallbacks {
public:
    void onWrite(NimBLECharacteristic* ch) override {
        const std::string v = ch->getValue();
        JsonDocument doc;
        const DeserializationError err = deserializeJson(doc, v);
        if (err) {
            if (g_status) g_status->setValue(
                std::string("parse-error: ") + err.c_str());
            return;
        }
        config::UserConfig c;
        c.wifiSsid  = (const char*)(doc["wifi_ssid"] | "");
        c.wifiPass  = (const char*)(doc["wifi_pass"] | "");
        c.serverUrl = (const char*)(doc["server_url"] | "");
        c.authToken = (const char*)(doc["auth_token"] | "");
        c.bleName   = (const char*)(doc["ble_name"]   | "");
        c.pttKey    = (const char*)(doc["ptt_key"]    | "");
        c.language  = (const char*)(doc["language"]   | "");
        c.layout    = (const char*)(doc["layout"]     | "");
        c.switchKey = (const char*)(doc["switch_key"] | "");
        g_staged = c;
        if (g_status) g_status->setValue(std::string("staged"));
    }
};

class CommitCb : public NimBLECharacteristicCallbacks {
public:
    void onWrite(NimBLECharacteristic* ch) override {
        const std::string v = ch->getValue();
        if (v.size() > 0 && v[0] == 0x01) {
            // Validate the minimum-required fields before scheduling commit.
            if (g_staged.wifiSsid.isEmpty()
                || g_staged.serverUrl.isEmpty()
                || g_staged.authToken.isEmpty()) {
                if (g_status) g_status->setValue(
                    std::string("missing-required"));
                return;
            }
            copyDefaults(g_staged);
            g_commit = true;
            if (g_status) g_status->setValue(std::string("committed"));
        }
    }
};

ConfigCb g_configCb;
CommitCb g_commitCb;

}  // namespace

void Provisioner::begin() {
    NimBLEServer* server = NimBLEDevice::getServer();
    if (!server) return;

    NimBLEService* svc = server->createService(kSvcUuid);

    auto* cfgChar = svc->createCharacteristic(
        kCfgUuid,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    cfgChar->setCallbacks(&g_configCb);

    auto* commitChar = svc->createCharacteristic(
        kCommitUuid,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    commitChar->setCallbacks(&g_commitCb);

    g_status = svc->createCharacteristic(
        kStatusUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    g_status->setValue(std::string("idle"));

    svc->start();
}

namespace {
class ProvServerCb : public NimBLEServerCallbacks {
public:
    void onConnect(NimBLEServer*) override {}
    void onDisconnect(NimBLEServer* s) override {
        if (s) s->startAdvertising();
    }
};
ProvServerCb g_provServerCb;
}  // namespace

void Provisioner::beginStandalone(const String& deviceName) {
    // Self-init NimBLE. Only the ConfigAp boot path enters here (no WiFi
    // creds in NVS), so the BT controller and WiFi never co-exist on this
    // boot — no coex starvation risk.
    if (!NimBLEDevice::getInitialized()) {
        NimBLEDevice::init(deviceName.c_str());
        NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    }
    NimBLEServer* server = NimBLEDevice::getServer();
    if (!server) server = NimBLEDevice::createServer();
    server->setCallbacks(&g_provServerCb);

    // begin() reads NimBLEDevice::getServer() and adds the prov service.
    begin();

    // Commit the GATT db to the host stack. Without this, a client can
    // open an L2CAP connection but ATT discovery responses never arrive
    // (this is what NimBLEHIDDevice::startServices does internally; in
    // standalone mode we have to call it ourselves).
    server->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(kSvcUuid);
    adv->setScanResponse(true);
    adv->start();
}

bool Provisioner::tick(config::NvsStore& nvs) {
    if (!g_commit) return false;
    g_commit = false;
    nvs.save(g_staged);
    if (g_status) g_status->setValue(std::string("saved"));
    return true;
}

void Provisioner::publishStatus(const String& s) {
    if (g_status) g_status->setValue(std::string(s.c_str(), s.length()));
}

}  // namespace ble
