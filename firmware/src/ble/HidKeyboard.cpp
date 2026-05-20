// HidKeyboard.cpp — NimBLE-Arduino-based HID keyboard.
//
// The HID descriptor below is the standard 8-byte boot keyboard report:
//   byte 0   modifier bitmap
//   byte 1   reserved (0)
//   bytes 2-7 up to six pressed Usage IDs
//
// We expose the standard HID Information / HID Report Map / HID Report
// characteristics plus a Battery Service and a Device Information service so
// hosts treat the device as a normal BLE keyboard.

#include "ble/HidKeyboard.h"

#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <NimBLEServer.h>

#include "config.h"

namespace ble {

namespace {

// Standard boot keyboard report descriptor.
const uint8_t kHidReportDescriptor[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)
    0x05, 0x07,        //   Usage Page (Keyboard/Keypad)
    0x19, 0xE0,        //   Usage Minimum (Left Control)
    0x29, 0xE7,        //   Usage Maximum (Right GUI)
    0x15, 0x00,        //   Logical Min 0
    0x25, 0x01,        //   Logical Max 1
    0x75, 0x01,        //   Report Size 1
    0x95, 0x08,        //   Report Count 8
    0x81, 0x02,        //   Input (Data,Var,Abs) - modifier byte
    0x95, 0x01,        //   Report Count 1
    0x75, 0x08,        //   Report Size 8
    0x81, 0x01,        //   Input (Const) - reserved byte
    0x95, 0x06,        //   Report Count 6
    0x75, 0x08,        //   Report Size 8
    0x15, 0x00,        //   Logical Min 0
    0x25, 0x65,        //   Logical Max 101
    0x05, 0x07,        //   Usage Page (Keyboard/Keypad)
    0x19, 0x00,        //   Usage Min 0
    0x29, 0x65,        //   Usage Max 101
    0x81, 0x00,        //   Input (Data,Array)
    0xC0               // End Collection
};

NimBLEHIDDevice*       g_hid = nullptr;
NimBLECharacteristic*  g_input = nullptr;
NimBLEServer*          g_server = nullptr;
bool                   g_connected = false;
String                 g_deviceName;

class ServerCb : public NimBLEServerCallbacks {
public:
    void onConnect(NimBLEServer*) override     { g_connected = true; }
    void onDisconnect(NimBLEServer* s) override {
        g_connected = false;
        if (s) s->startAdvertising();
    }
};
ServerCb g_serverCb;

// ASCII -> (modifier, usageId). 0 usageId = unmappable.
struct AsciiMap { uint8_t mod; uint8_t usage; };

AsciiMap asciiMap(char ch) {
    // Letters
    if (ch >= 'a' && ch <= 'z') return { 0,            (uint8_t)(0x04 + (ch - 'a')) };
    if (ch >= 'A' && ch <= 'Z') return { 0x02,         (uint8_t)(0x04 + (ch - 'A')) };
    // Digits row
    if (ch == '0') return { 0, 0x27 };
    if (ch >= '1' && ch <= '9') return { 0, (uint8_t)(0x1E + (ch - '1')) };
    // Punctuation / control
    switch (ch) {
        case '\n': return { 0,    0x28 };  // Enter
        case '\r': return { 0,    0x28 };
        case '\t': return { 0,    0x2B };  // Tab
        case ' ':  return { 0,    0x2C };  // Space
        case '-':  return { 0,    0x2D };
        case '_':  return { 0x02, 0x2D };
        case '=':  return { 0,    0x2E };
        case '+':  return { 0x02, 0x2E };
        case '[':  return { 0,    0x2F };
        case '{':  return { 0x02, 0x2F };
        case ']':  return { 0,    0x30 };
        case '}':  return { 0x02, 0x30 };
        case '\\': return { 0,    0x31 };
        case '|':  return { 0x02, 0x31 };
        case ';':  return { 0,    0x33 };
        case ':':  return { 0x02, 0x33 };
        case '\'': return { 0,    0x34 };
        case '"':  return { 0x02, 0x34 };
        case '`':  return { 0,    0x35 };
        case '~':  return { 0x02, 0x35 };
        case ',':  return { 0,    0x36 };
        case '<':  return { 0x02, 0x36 };
        case '.':  return { 0,    0x37 };
        case '>':  return { 0x02, 0x37 };
        case '/':  return { 0,    0x38 };
        case '?':  return { 0x02, 0x38 };
        case '!':  return { 0x02, 0x1E };
        case '@':  return { 0x02, 0x1F };
        case '#':  return { 0x02, 0x20 };
        case '$':  return { 0x02, 0x21 };
        case '%':  return { 0x02, 0x22 };
        case '^':  return { 0x02, 0x23 };
        case '&':  return { 0x02, 0x24 };
        case '*':  return { 0x02, 0x25 };
        case '(':  return { 0x02, 0x26 };
        case ')':  return { 0x02, 0x27 };
    }
    return { 0, 0 };
}

}  // namespace

bool HidKeyboard::initStack(const String& deviceName) {
    g_deviceName = deviceName;
    Serial.printf("[hid] initStack name='%s' heap=%u\n",
                  deviceName.c_str(), (unsigned)ESP.getFreeHeap());
    // Self-init NimBLE here. On ESP32-S3 we deliberately defer BLE bring-up
    // until AFTER WiFi has connected, because an idle BT controller blocks
    // WiFi.begin from progressing past WL_IDLE for the full connect timeout.
    if (!NimBLEDevice::getInitialized()) {
        NimBLEDevice::init(deviceName.c_str());
        NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    }
    // HID hosts (macOS, iOS, Windows) require bonding to treat the device
    // as a paired keyboard. Just Works pairing: bonding=true, mitm=false,
    // secure connections=true.
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    g_server = NimBLEDevice::createServer();
    g_server->setCallbacks(&g_serverCb);

    g_hid = new NimBLEHIDDevice(g_server);
    g_input = g_hid->inputReport(1);

    g_hid->manufacturer()->setValue("M5Stack");
    g_hid->pnp(0x02, 0x05ac, 0x820a, 0x0001);
    g_hid->hidInfo(0x00, 0x01);
    g_hid->reportMap(const_cast<uint8_t*>(kHidReportDescriptor),
                     sizeof(kHidReportDescriptor));
    return true;
}

void HidKeyboard::startStack() {
    if (!g_hid) return;
    g_hid->startServices();

    // Main advert: flags + appearance + HID service UUID. Appearance
    // (0x03C1 = HID Keyboard) is what macOS / iOS use to classify the
    // device as a keyboard in the system pairing UI. Name goes into the
    // scan response so the 31-byte main payload stays under budget.
    NimBLEAdvertisementData advData;
    advData.setFlags(0x06);  // LE General Discoverable + BR/EDR Not Supported
    advData.setAppearance(0x03C1);
    advData.setCompleteServices(g_hid->hidService()->getUUID());

    NimBLEAdvertisementData scanResp;
    scanResp.setName(g_deviceName.c_str());

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(0x03C1);  // also on GAP characteristic
    adv->setAdvertisementData(advData);
    adv->setScanResponseData(scanResp);
    adv->setScanResponse(true);
    adv->start();
    Serial.printf("[hid] advert started name='%s' heap=%u\n",
                  g_deviceName.c_str(), (unsigned)ESP.getFreeHeap());
}

bool HidKeyboard::begin(const String& deviceName) {
    if (!initStack(deviceName)) return false;
    startStack();
    return true;
}

void HidKeyboard::end() {
    if (g_server) NimBLEDevice::deinit(true);
    g_server = nullptr;
    g_hid = nullptr;
    g_input = nullptr;
    g_connected = false;
}

bool HidKeyboard::isConnected() const {
    return g_connected;
}

void HidKeyboard::sendReport(const HidReport& r) {
    if (!g_input || !g_connected) return;
    uint8_t buf[8] = {0};
    buf[0] = r.modifiers;
    buf[1] = 0;
    for (int i = 0; i < 6; ++i) buf[2 + i] = r.keys[i];
    g_input->setValue(buf, sizeof(buf));
    g_input->notify();
    delay(config::kBleInterCharDelayMs);   // hold the key
    sendClear();
    delay(config::kBleInterCharDelayMs);   // let the key-up flush before the
                                           // next key — a dropped key-up
                                           // makes the host auto-repeat
}

void HidKeyboard::sendModifiers(uint8_t modifiers) {
    if (!g_input || !g_connected) return;
    uint8_t buf[8] = {0};
    buf[0] = modifiers;
    g_input->setValue(buf, sizeof(buf));
    g_input->notify();
    delay(config::kBleInterCharDelayMs);
}

void HidKeyboard::sendClear() {
    if (!g_input || !g_connected) return;
    uint8_t buf[8] = {0};
    g_input->setValue(buf, sizeof(buf));
    g_input->notify();
}

bool HidKeyboard::sendAscii(char ch) {
    const AsciiMap m = asciiMap(ch);
    if (m.usage == 0) return false;
    HidReport r;
    r.modifiers = m.mod;
    r.keys[0] = m.usage;
    sendReport(r);
    return true;
}

}  // namespace ble
