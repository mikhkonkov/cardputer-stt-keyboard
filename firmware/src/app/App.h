// App.h — single owner for every subsystem in the firmware.

#pragma once

#include <M5GFX.h>

#include "app/State.h"
#include "audio/I2SMic.h"
#include "audio/RingBuffer.h"
#include "ble/HidKeyboard.h"
#include "ble/Provisioner.h"
#include "config/NvsStore.h"
#include "layout/Layout.h"
#include "net/MdnsResolver.h"
#include "net/SttClient.h"
#include "net/WifiManager.h"

namespace app {

class App {
public:
    App() = default;
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void begin();
    void tick();

    State state() const { return state_; }

private:
    void enter(State s);

    // State handlers
    void tickBoot();
    void tickWifiConnecting();
    void tickConfigAp();
    void tickIdle();
    void tickRecording();
    void tickUploading();
    void tickError();
    void tickTranscriptShow();
    void tickSettings();

    // Rendering
    void renderHeader();
    void renderBattery();
    void renderBoot();
    void renderConfigAp();
    void renderIdle();
    void renderRecording();
    void renderUploading();
    void renderTranscript();
    void renderError();
    void renderSettings();

    // Input
    bool pttHeld() const;
    char pttChar() const;

    // Pipeline
    bool ensureRingAllocated();
    bool drainRingToServer();
    void onTranscriptReady(const net::SttResult& result);
    void showError(const String& detail);

    State state_ = State::Boot;

    M5Canvas* canvas_ = nullptr;
    uint32_t  lastTickMs_ = 0;
    uint32_t  stateEnteredMs_ = 0;
    uint32_t  recStartedMs_ = 0;

    config::NvsStore nvs_;
    config::UserConfig cfg_;
    net::WifiManager wifi_;
    net::MdnsResolver mdns_;
    audio::RingBuffer ring_;
    audio::I2SMic mic_;
    net::SttClient stt_;
    ble::HidKeyboard kbd_;
    ble::Provisioner prov_;
    bool bleInited_ = false;

    String lastText_;
    String lastError_;
    float  lastVuLevel_ = 0.0f;
    bool   typedThisCycle_ = false;

    // Battery readout — polled on a slow cadence, not every frame, since the
    // ADC/PMIC read is comparatively expensive against the 60 FPS tick.
    uint32_t batteryReadMs_  = 0;
    int      batteryLevel_   = -1;
    bool     batteryCharging_ = false;

    // Settings menu / Esc-hold detection
    uint32_t escDownAt_ = 0;
    bool     escWasDown_ = false;
    int      settingsCursor_ = 0;

    // Enter re-types the last transcript (recover from a wrong host layout).
    bool     enterWasDown_ = false;
};

}  // namespace app
