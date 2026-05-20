// State.h — top-level state machine values for the app.
//
// Phases are strictly sequential to keep WiFi TX and BLE TX from overlapping
// (see SPEC.md § 10). The active state determines which subsystem holds the
// radios.

#pragma once

namespace app {

enum class State {
    Boot,           // splash + dependency init
    ConfigAp,       // SoftAP + web form, no client networking
    WifiConnecting, // WiFi associating, BLE idle
    Idle,           // WiFi up, BLE advertising / connected, awaiting PTT
    Recording,      // capturing I2S audio into ring buffer
    Uploading,      // HTTP POST in flight; BLE held off
    Receiving,      // reading response body
    Typing,         // BLE HID typing transcript to host
    Settings,       // simple in-device menu (lang / reconfigure / restart)
    Error,          // showing an error to the user
};

constexpr const char* stateName(State s) {
    switch (s) {
        case State::Boot:           return "boot";
        case State::ConfigAp:       return "config-ap";
        case State::WifiConnecting: return "wifi-connecting";
        case State::Idle:           return "idle";
        case State::Recording:      return "recording";
        case State::Uploading:      return "uploading";
        case State::Receiving:      return "receiving";
        case State::Typing:         return "typing";
        case State::Settings:       return "settings";
        case State::Error:          return "error";
    }
    return "?";
}

}  // namespace app
