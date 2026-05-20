// config.h — all tunable constants in one place.
//
// Anything you might want to tweak per build (pins, timings, sizes, default
// strings) lives here. Do not sprinkle magic numbers in src/.

#pragma once

#include <Arduino.h>

namespace config {

// --- Display ------------------------------------------------------------

inline constexpr int     kScreenWidth   = 240;
inline constexpr int     kScreenHeight  = 135;
inline constexpr int     kCanvasDepth   = 16;  // bpp for M5Canvas sprite

// --- Audio --------------------------------------------------------------
//
// Base M5Stack Cardputer (StampS3) uses an on-board SPM1423HM4H PDM digital
// MEMS microphone. PDM differs from standard I2S: it has only CLK + DATA,
// no BCK / WS / MCLK. The ESP32-S3 I2S driver supports PDM RX natively, so
// we still use it — `ws_io_num` carries the PDM CLK and `data_in_num`
// receives PDM DATA. `bck_io_num` is unused (set to I2S_PIN_NO_CHANGE).
//
// Pin numbers come from the M5Stack official Cardputer schematic:
//   https://docs.m5stack.com/en/core/Cardputer
inline constexpr int     kI2sMicSckPin  = -1;  // unused (PDM has no BCK)
inline constexpr int     kI2sMicWsPin   = 43;  // PDM CLK
inline constexpr int     kI2sMicSdPin   = 46;  // PDM DATA

inline constexpr int     kAudioSampleRate = 16000;
inline constexpr int     kAudioBitsPerSample = 16;
inline constexpr int     kAudioChannels      = 1;
inline constexpr int     kAudioPreRollMs     = 200;
// Target 60 s for PSRAM-equipped boards. On PSRAM-less Cardputers the
// RingBuffer allocator falls back to internal SRAM and App::begin halves
// the requested size until it fits — yielding a few-seconds ring with
// enough heap left for NimBLE pairing.
inline constexpr int     kAudioMaxClipMs     = 60000;
inline constexpr int     kAudioMinClipMs     = 300;

// Bytes needed for the worst-case ring buffer (PSRAM first, internal fallback).
inline constexpr size_t  kAudioRingBytes =
    (size_t)kAudioSampleRate
    * (kAudioMaxClipMs + kAudioPreRollMs) / 1000
    * (kAudioBitsPerSample / 8)
    * kAudioChannels;

// --- WiFi / HTTP --------------------------------------------------------

inline constexpr uint32_t kWifiConnectTimeoutMs = 15000;
// Must exceed the whole streaming POST: max clip recording + server
// inference + network. A 60 s clip keeps the request open >60 s, so a
// 30 s timeout would kill it mid-recording.
inline constexpr uint32_t kHttpTimeoutMs        = 90000;

// Insecure TLS on by default for self-signed local servers. Document as a
// deliberate trade-off in docs/server-setup.md.
inline constexpr bool    kHttpAllowInsecure     = true;

// --- BLE HID ------------------------------------------------------------

// Delay around each HID report. Must comfortably exceed the BLE connection
// interval (macOS negotiates ~15 ms) so notifications are not queued faster
// than the radio drains them — a dropped key-up notification leaves the host
// auto-repeating that key forever.
inline constexpr uint32_t kBleInterCharDelayMs  = 20;  // between HID reports

// Time the host needs to process a layout-switch hotkey before the next
// keypress is interpreted under the new layout. Conservative — a too-short
// delay types the first latin letter under the old Cyrillic layout
// (observed: 150 ms dropped the first char of a run).
inline constexpr uint32_t kLayoutSwitchDelayMs  = 400;

// --- NVS keys (Preferences) --------------------------------------------

inline constexpr const char* kNvsNamespace      = "cardstt";
inline constexpr const char* kNvsKeyWifiSsid    = "wifi_ssid";
inline constexpr const char* kNvsKeyWifiPass    = "wifi_pass";
inline constexpr const char* kNvsKeyServerUrl   = "srv_url";
inline constexpr const char* kNvsKeyAuthToken   = "auth_tok";
inline constexpr const char* kNvsKeyBleName     = "ble_name";
inline constexpr const char* kNvsKeyPttKey      = "ptt_key";
inline constexpr const char* kNvsKeyLanguage    = "lang";
inline constexpr const char* kNvsKeyLayout      = "layout";
inline constexpr const char* kNvsKeySwitchKey   = "switch_key";

// --- Defaults -----------------------------------------------------------

inline constexpr const char* kDefaultBleName    = "Cardputer STT Keyboard";
inline constexpr const char* kDefaultPttKey     = " ";   // Space
inline constexpr const char* kDefaultLanguage   = "ru";
inline constexpr const char* kDefaultLayout     = "win"; // win | mac
// Host RU<->US layout-switch hotkey. "none" disables mixed-script typing.
// none | ctrl-space | alt-shift | ctrl-shift | win-space
inline constexpr const char* kDefaultSwitchKey  = "none";
inline constexpr const char* kApSsid            = "Cardputer-STT-Setup";

// --- UI timings ---------------------------------------------------------

inline constexpr uint32_t kTranscriptShowMs     = 3000;
inline constexpr uint32_t kSettingsHoldMs       = 2000;

}  // namespace config
