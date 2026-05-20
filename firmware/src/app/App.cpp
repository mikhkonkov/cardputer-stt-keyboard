// App.cpp — top-level state machine.
//
// Phases are strictly sequential to keep WiFi TX and BLE TX from overlapping
// (SPEC.md § 10). Each tick() runs at most one transition + one render.

#include "app/App.h"

#include <vector>

#include <Arduino.h>
#include <M5Cardputer.h>
#include <NimBLEDevice.h>

#include "config.h"
#include "ui/Theme.h"

namespace app {

namespace {
constexpr uint32_t kFrameBudgetMs = 16;  // ~60 FPS cap

// Cardputer hardware revs disagree on whether Esc surfaces as a dedicated
// flag (`del`) or as 0x1B inside the `word` vector. Accept both.
bool escFromState_(const Keyboard_Class::KeysState& ks) {
    if (ks.del) return true;
    for (char c : ks.word) if (c == 0x1B) return true;
    return false;
}
}

void App::begin() {
    Serial.println("[app] canvas");
    canvas_ = new M5Canvas(&M5Cardputer.Display);
    canvas_->setColorDepth(config::kCanvasDepth);
    canvas_->createSprite(config::kScreenWidth, config::kScreenHeight);
    canvas_->setTextWrap(true);

    Serial.println("[app] nvs");
    nvs_.begin();
    cfg_ = nvs_.load();

    // Do NOT pre-init NimBLE here. Empirical result on this build
    // (Arduino-ESP32 2.0.16 + NimBLE-Arduino 1.4 + ESP32-S3): having the
    // BT controller up makes WiFi.begin stall on WL_IDLE for the full
    // timeout — the WiFi driver event loop never gets scheduled past
    // initial IDLE. Solution: only one stack up at a time. ConfigAp boot
    // path initialises NimBLE for provisioning (no WiFi); WifiConnecting
    // boot path connects WiFi first, then initialises NimBLE for HID.
    Serial.printf("[app] heap free=%u largest=%u\n",
                  (unsigned)ESP.getFreeHeap(),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));

    // Ring placement strategy:
    //   1. Try PSRAM at the full configured size (30 s clip + pre-roll).
    //   2. If PSRAM is absent / full, fall back to internal SRAM but cap
    //      the buffer so NimBLE pairing has ~50 KB of heap to play with
    //      after WiFi + HID stacks come up.
    {
        const size_t want = config::kAudioRingBytes;
        constexpr size_t kInternalRingCapBytes = 32 * 1024;  // ~1 s @ 16k/16/mono
        const size_t floor_bytes =
            (size_t)config::kAudioSampleRate * config::kAudioMinClipMs / 1000
            * (config::kAudioBitsPerSample / 8) * config::kAudioChannels;
        Serial.printf("[app] ring target=%u floor=%u psram_free=%u\n",
                      (unsigned)want, (unsigned)floor_bytes,
                      (unsigned)ESP.getFreePsram());

        if (ring_.allocatePsram(want)) {
            Serial.printf("[app] ring in PSRAM cap=%u\n",
                          (unsigned)ring_.capacity());
        } else {
            const size_t internalWant =
                want < kInternalRingCapBytes ? want : kInternalRingCapBytes;
            size_t tryBytes = internalWant;
            while (tryBytes >= floor_bytes && !ring_.allocateInternal(tryBytes)) {
                tryBytes /= 2;
            }
            Serial.printf("[app] ring in internal SRAM cap=%u\n",
                          (unsigned)ring_.capacity());
        }
        if (ring_.capacity() == 0) {
            showError(String("Audio buf alloc failed (free=")
                      + String(ESP.getFreeHeap()) + ")");
            enter(State::Error);
            return;
        }
    }
    Serial.println("[app] mic.begin");
    if (!mic_.begin(ring_)) {
        showError("I2S init failed");
        enter(State::Error);
        return;
    }
    Serial.printf("[app] mic.begin OK heap=%u\n", (unsigned)ESP.getFreeHeap());

    // BLE init is deferred until after WiFi-STA is up. On ESP32-S3 the
    // shared WiFi/BLE controller cannot run softAP + NimBLE simultaneously
    // — bringing up softAP after BLE-controller init null-derefs inside
    // `ieee80211_hostap_attach`. We init NimBLE only on the path that
    // leads to Idle (after successful STA connect), which is also where
    // BLE actually matters.

    enter(State::Boot);
}

void App::tick() {
    const uint32_t now = millis();
    if (now - lastTickMs_ < kFrameBudgetMs) return;
    lastTickMs_ = now;

    M5Cardputer.update();

    switch (state_) {
        case State::Boot:           tickBoot(); break;
        case State::WifiConnecting: tickWifiConnecting(); break;
        case State::ConfigAp:       tickConfigAp(); break;
        case State::Idle:           tickIdle(); break;
        case State::Recording:      tickRecording(); break;
        case State::Uploading:      tickUploading(); break;
        case State::Typing:         tickTranscriptShow(); break;
        case State::Settings:       tickSettings(); break;
        case State::Error:          tickError(); break;
        default:                    break;
    }

    canvas_->pushSprite(0, 0);
}

void App::enter(State s) {
    state_ = s;
    stateEnteredMs_ = millis();
}

// ----- State handlers ---------------------------------------------------

void App::tickBoot() {
    renderBoot();
    // 600 ms of splash, then transition.
    if (millis() - stateEnteredMs_ < 600) return;

    if (!cfg_.hasWifi() || !cfg_.hasServer()) {
        enter(State::ConfigAp);
        return;
    }
    enter(State::WifiConnecting);
}

void App::tickConfigAp() {
    if (!bleInited_) {
        Serial.println("[app] ble standalone provisioner");
        // No HID in this state: macOS doesn't try to bond as a keyboard
        // during setup, which avoids the GATT-discovery stall we hit when
        // HID + custom services coexisted in NimBLE-Arduino 1.4.
        prov_.beginStandalone(String(config::kDefaultBleName));
        bleInited_ = true;
        Serial.printf("[app] provisioning ready heap=%u\n",
                      (unsigned)ESP.getFreeHeap());
    }
    renderConfigAp();
    if (prov_.tick(nvs_)) {
        // Persisted; reboot so a clean boot picks up the new config.
        delay(500);
        ESP.restart();
    }
}

void App::tickWifiConnecting() {
    renderBoot();  // re-use splash with a connecting hint
    canvas_->setTextColor(ui::kDimColor);
    canvas_->setTextDatum(middle_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Connecting WiFi...",
                        config::kScreenWidth / 2,
                        config::kScreenHeight - 24);

    const auto rc = wifi_.connect(cfg_.wifiSsid,
                                  cfg_.wifiPass,
                                  config::kWifiConnectTimeoutMs);
    if (rc != net::WifiResult::Ok) {
        // ESP32-S3 WiFi/BLE coex doesn't survive an init-fail-deinit-init
        // sequence within the same boot — `esp_bt_controller_enable`
        // aborts in `coex_core_enable`. Cheapest fix: wipe the bad creds
        // and restart. The next clean boot goes straight to ConfigBle and
        // brings up NimBLE on a fresh radio.
        showError("WiFi failed - rebooting to setup");
        cfg_.wifiSsid = "";
        cfg_.wifiPass = "";
        nvs_.save(cfg_);
        renderError();
        canvas_->pushSprite(0, 0);
        delay(2000);
        ESP.restart();
    }
    {
        // Best-effort: if a server is advertising on the LAN, prefer that
        // URL over the manually-configured one. Doesn't persist; user's
        // saved URL stays in NVS as the fallback.
        const String discovered = mdns_.discover(1500);
        if (discovered.length()) cfg_.serverUrl = discovered;

        if (!bleInited_) {
            Serial.println("[app] ble.begin (post-wifi)");
            kbd_.begin(cfg_.bleName.length()
                       ? cfg_.bleName
                       : String(config::kDefaultBleName));
            bleInited_ = true;
            Serial.printf("[app] ble.begin OK heap=%u\n",
                          (unsigned)ESP.getFreeHeap());
        }

        enter(State::Idle);
    }
}

void App::tickIdle() {
    renderIdle();

    // Esc 2s hold opens Settings.
    const auto ks = M5Cardputer.Keyboard.keysState();
    if (escFromState_(ks)) {
        if (!escWasDown_) {
            escWasDown_ = true;
            escDownAt_ = millis();
        } else if (millis() - escDownAt_ >= config::kSettingsHoldMs) {
            escWasDown_ = false;
            settingsCursor_ = 0;
            enter(State::Settings);
            return;
        }
    } else {
        escWasDown_ = false;
    }

    // Enter re-types the last transcript. If the host was on the wrong
    // layout, the user deletes the garbled output and re-sends the same
    // text without dictating again.
    if (ks.enter) {
        if (!enterWasDown_) {
            enterWasDown_ = true;
            if (kbd_.isConnected() && lastText_.length()) {
                const layout::Id id = layout::parse(cfg_.layout);
                const layout::SwitchKey sw =
                    layout::parseSwitchKey(cfg_.switchKey);
                layout::typeString(kbd_, id, sw, lastText_);
            }
        }
    } else {
        enterWasDown_ = false;
    }

    if (pttHeld()) {
        if (!ensureRingAllocated()) {
            enter(State::Error);
            return;
        }
        ring_.reset();
        // Start the mic before opening the connection: audio captured
        // during the (network) connect is buffered in the ring, not lost.
        mic_.start();
        if (!stt_.begin(cfg_.serverUrl, cfg_.authToken, cfg_.language)) {
            mic_.stop();
            showError("Server connect failed");
            enter(State::Error);
            return;
        }
        recStartedMs_ = millis();
        enter(State::Recording);
    }
}

bool App::ensureRingAllocated() {
    if (ring_.capacity() > 0) return true;
    constexpr size_t kInternalRingCapBytes = 32 * 1024;
    const size_t want = config::kAudioRingBytes;
    const size_t floor_bytes =
        (size_t)config::kAudioSampleRate * config::kAudioMinClipMs / 1000
        * (config::kAudioBitsPerSample / 8) * config::kAudioChannels;
    if (!ring_.allocatePsram(want)) {
        size_t tryBytes = want < kInternalRingCapBytes ? want : kInternalRingCapBytes;
        while (tryBytes >= floor_bytes && !ring_.allocateInternal(tryBytes)) {
            tryBytes /= 2;
        }
    }
    if (ring_.capacity() == 0) {
        showError(String("Ring alloc fail free=") + String(ESP.getFreeHeap()));
        return false;
    }
    return true;
}

// Drain every unread byte the mic task has produced into the open chunked
// request. Returns false (and shows an error) if a socket write fails.
bool App::drainRingToServer() {
    uint8_t buf[1024];
    size_t n;
    while ((n = ring_.read(buf, sizeof(buf))) > 0) {
        if (!stt_.writePcm(buf, n)) {
            stt_.abort();
            showError("Upload stream failed");
            enter(State::Error);
            return false;
        }
    }
    return true;
}

void App::tickRecording() {
    lastVuLevel_ = mic_.peakLevel();
    renderRecording();

    // Stream captured audio as it arrives — the board can't buffer a
    // whole clip without PSRAM.
    if (!drainRingToServer()) {
        mic_.stop();
        return;
    }

    const uint32_t elapsed = millis() - recStartedMs_;
    const bool maxedOut = elapsed >= (uint32_t)config::kAudioMaxClipMs;
    if (!pttHeld() || maxedOut) {
        mic_.stop();
        // Flush whatever the mic task wrote between the last drain and stop.
        if (!drainRingToServer()) return;
        if (elapsed < (uint32_t)config::kAudioMinClipMs) {
            stt_.abort();
            showError("Recording too short");
            enter(State::Error);
            return;
        }
        enter(State::Uploading);
    }
}

void App::tickUploading() {
    renderUploading();
    // Close the request body and read the response (blocking) once on entry.
    if (millis() - stateEnteredMs_ < 50) return;

    const net::SttResult result = stt_.finish();
    if (result.error != net::SttError::None) {
        String detail = String(net::sttErrorName(result.error));
        if (result.httpStatus > 0) detail += " (" + String(result.httpStatus) + ")";
        if (result.errorDetail.length()) detail += ": " + result.errorDetail;
        showError(detail);
        enter(State::Error);
        return;
    }
    onTranscriptReady(result);
    enter(State::Typing);
}

void App::tickTranscriptShow() {
    renderTranscript();
    // On first tick after entering Typing, do the actual BLE HID burst.
    // This serialises BLE TX after WiFi POST has fully completed.
    if (!typedThisCycle_) {
        typedThisCycle_ = true;
        // typeString blocks for the whole BLE burst (~40 ms/char). Push the
        // transcript to the display first so the recognised text shows
        // immediately, not after typing finishes.
        canvas_->pushSprite(0, 0);
        if (kbd_.isConnected() && lastText_.length()) {
            const layout::Id id = layout::parse(cfg_.layout);
            const layout::SwitchKey sw = layout::parseSwitchKey(cfg_.switchKey);
            layout::typeString(kbd_, id, sw, lastText_);
        }
    }
    if (millis() - stateEnteredMs_ > config::kTranscriptShowMs) {
        typedThisCycle_ = false;
        enter(State::Idle);
    }
}

void App::tickError() {
    renderError();
    if (millis() - stateEnteredMs_ > 3000) {
        enter(State::Idle);
    }
}

void App::tickSettings() {
    renderSettings();
    if (!M5Cardputer.Keyboard.isChange()) return;
    if (!M5Cardputer.Keyboard.isPressed()) return;
    const auto ks = M5Cardputer.Keyboard.keysState();

    auto cycleLang = [&]() {
        if (cfg_.language == "ru")   cfg_.language = "en";
        else if (cfg_.language == "en") cfg_.language = "auto";
        else cfg_.language = "ru";
        nvs_.save(cfg_);
    };

    auto cycleLayout = [&]() {
        if (cfg_.layout == "mac")      cfg_.layout = "win";
        else if (cfg_.layout == "win") cfg_.layout = "us";
        else                           cfg_.layout = "mac";
        nvs_.save(cfg_);
    };

    for (char c : ks.word) {
        if (c == ';') { settingsCursor_ = (settingsCursor_ + 3) % 4; return; }
        if (c == '.') { settingsCursor_ = (settingsCursor_ + 1) % 4; return; }
    }
    if (ks.enter) {
        switch (settingsCursor_) {
            case 0: cycleLang(); break;
            case 1: cycleLayout(); break;
            case 2: nvs_.clear(); delay(200); ESP.restart(); break;
            case 3: ESP.restart(); break;
        }
        return;
    }
    if (escFromState_(ks)) {  // Esc closes
        enter(State::Idle);
    }
}

// ----- Pipeline ---------------------------------------------------------

void App::onTranscriptReady(const net::SttResult& result) {
    lastText_ = result.text;
    // Stage 3 will type via BLE here. For stage 2 we just display.
}

// ----- Rendering --------------------------------------------------------

void App::renderHeader() {
    canvas_->setTextColor(ui::kDimColor);
    canvas_->setTextDatum(top_left);
    canvas_->setFont(&fonts::Font0);
    String wifiLine = wifi_.isConnected()
        ? (String("WiFi ") + wifi_.localIp())
        : String("WiFi --");
    canvas_->drawString(wifiLine, 4, 4);

    // Battery sits in the top-right corner; BLE text is shifted left to
    // clear the gauge (24 px body+nub + 6 px gap).
    renderBattery();

    canvas_->setTextDatum(top_right);
    canvas_->setTextColor(ui::kDimColor);
    const String bleLine = kbd_.isConnected() ? "BLE paired" : "BLE --";
    canvas_->drawString(bleLine, config::kScreenWidth - 4 - 24 - 6, 4);
}

// Battery gauge in the top-right corner: an outlined cell whose fill width
// and colour track the charge level.
void App::renderBattery() {
    const uint32_t now = millis();
    if (batteryReadMs_ == 0 || now - batteryReadMs_ >= 5000) {
        batteryReadMs_   = now;
        batteryLevel_    = M5Cardputer.Power.getBatteryLevel();
        batteryCharging_ = M5Cardputer.Power.isCharging();
    }
    int lvl = batteryLevel_;
    if (lvl < 0)   lvl = 0;
    if (lvl > 100) lvl = 100;

    constexpr int kBodyW = 22, kBodyH = 10, kNubW = 2, kNubH = 4;
    const int x = config::kScreenWidth - 4 - (kBodyW + kNubW);
    const int y = 3;

    uint16_t c;
    if (batteryCharging_) c = ui::kOkColor;
    else if (lvl <= 15)   c = ui::kErrorColor;
    else if (lvl <= 40)   c = ui::kAccentColor;
    else                  c = ui::kFgColor;

    canvas_->drawRect(x, y, kBodyW, kBodyH, c);
    canvas_->fillRect(x + kBodyW, y + (kBodyH - kNubH) / 2, kNubW, kNubH, c);
    const int fillW = (kBodyW - 4) * lvl / 100;
    if (fillW > 0) canvas_->fillRect(x + 2, y + 2, fillW, kBodyH - 4, c);
}

void App::renderBoot() {
    canvas_->fillScreen(ui::kBgColor);
    canvas_->setTextColor(ui::kFgColor);
    canvas_->setTextDatum(middle_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Cardputer STT",
                        config::kScreenWidth / 2,
                        config::kScreenHeight / 2 - 8);
}

void App::renderConfigAp() {
    canvas_->fillScreen(ui::kBgColor);
    canvas_->setTextColor(ui::kAccentColor);
    canvas_->setTextDatum(top_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Bluetooth Setup", config::kScreenWidth / 2, 4);

    canvas_->setFont(&fonts::Font0);
    canvas_->setTextColor(ui::kFgColor);
    canvas_->setTextDatum(top_left);
    canvas_->drawString("Device:", 8, 32);
    canvas_->drawString(config::kDefaultBleName, 8, 46);
    canvas_->drawString("Open the provisioner page", 8, 72);
    canvas_->drawString("in Chrome/Edge, click", 8, 86);
    canvas_->drawString("Connect, select device.", 8, 100);
    canvas_->setTextColor(ui::kDimColor);
    canvas_->setTextDatum(bottom_center);
    canvas_->drawString("Web Bluetooth setup",
                        config::kScreenWidth / 2,
                        config::kScreenHeight - 2);
}

void App::renderIdle() {
    canvas_->fillScreen(ui::kBgColor);
    renderHeader();
    canvas_->setTextColor(ui::kFgColor);
    canvas_->setTextDatum(middle_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Hold SPACE to talk",
                        config::kScreenWidth / 2,
                        config::kScreenHeight / 2);
    canvas_->setTextColor(ui::kDimColor);
    canvas_->setFont(&fonts::Font0);
    String hint = String("lang ") + cfg_.language;
    if (lastText_.length()) hint += "  |  Enter: resend";
    canvas_->drawString(hint,
                        config::kScreenWidth / 2,
                        config::kScreenHeight - 12);
}

void App::renderRecording() {
    canvas_->fillScreen(ui::kBgColor);
    renderHeader();

    canvas_->setTextColor(ui::kErrorColor);
    canvas_->setTextDatum(middle_center);
    canvas_->setFont(&fonts::Font4);
    canvas_->drawString("● REC", config::kScreenWidth / 2, 56);

    // VU meter: 8 bars
    const int bars = 8;
    const int barW = 16;
    const int gap  = 4;
    const int totalW = bars * barW + (bars - 1) * gap;
    const int x0 = (config::kScreenWidth - totalW) / 2;
    const int y0 = 92;
    const int h  = 16;
    const int lit = (int)(lastVuLevel_ * bars + 0.5f);
    for (int i = 0; i < bars; ++i) {
        const int x = x0 + i * (barW + gap);
        const uint16_t c = (i < lit) ? ui::kOkColor : ui::kDimColor;
        canvas_->fillRect(x, y0, barW, h, c);
    }

    // Timer MM:SS
    const uint32_t s = (millis() - recStartedMs_) / 1000;
    char buf[8];
    snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
    canvas_->setTextColor(ui::kFgColor);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString(buf, config::kScreenWidth / 2, config::kScreenHeight - 14);
}

void App::renderUploading() {
    canvas_->fillScreen(ui::kBgColor);
    renderHeader();
    canvas_->setTextColor(ui::kAccentColor);
    canvas_->setTextDatum(middle_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Transcribing...",
                        config::kScreenWidth / 2,
                        config::kScreenHeight / 2);
}

// Greedily word-wrap UTF-8 text to fit maxW pixels at the current font.
// A word longer than maxW is broken on UTF-8 character boundaries so a
// single long token never overflows the screen.
static std::vector<String> wrapText(M5Canvas* c, const String& text, int maxW) {
    std::vector<String> lines;
    String line;
    int start = 0;
    const int len = text.length();
    while (start <= len) {
        int sp = text.indexOf(' ', start);
        if (sp < 0) sp = len;
        String word = text.substring(start, sp);
        start = sp + 1;
        if (!word.length() && sp == len) break;

        // Break an over-long word into chunks on UTF-8 boundaries.
        while (c->textWidth(word) > maxW) {
            String chunk;
            int i = 0;
            while (i < (int)word.length()) {
                int j = i + 1;
                while (j < (int)word.length() &&
                       ((uint8_t)word[j] & 0xC0) == 0x80) {
                    ++j;
                }
                if (c->textWidth(chunk + word.substring(i, j)) > maxW &&
                    chunk.length()) {
                    break;
                }
                chunk += word.substring(i, j);
                i = j;
            }
            if (line.length()) { lines.push_back(line); line = ""; }
            lines.push_back(chunk);
            word = word.substring(i);
        }

        String cand = line.length() ? line + " " + word : word;
        if (c->textWidth(cand) > maxW && line.length()) {
            lines.push_back(line);
            line = word;
        } else {
            line = cand;
        }
    }
    if (line.length()) lines.push_back(line);
    return lines;
}

void App::renderTranscript() {
    canvas_->fillScreen(ui::kBgColor);
    renderHeader();
    canvas_->setTextColor(ui::kFgColor);
    // efont has Cyrillic glyphs; Font2 is ASCII-only and renders the
    // recognised Russian text as tofu squares.
    canvas_->setFont(&fonts::efontJA_16);

    if (!lastText_.length()) {
        canvas_->setTextDatum(middle_center);
        canvas_->drawString("(empty)",
                            config::kScreenWidth / 2,
                            config::kScreenHeight / 2);
        return;
    }

    constexpr int kMarginX = 6;
    constexpr int kLineH = 18;
    constexpr int kTopY = 20;  // below the header
    const int maxW = config::kScreenWidth - 2 * kMarginX;
    std::vector<String> lines = wrapText(canvas_, lastText_, maxW);

    // Cap to the visible area; show the last lines if the text is taller.
    const int maxLines = (config::kScreenHeight - kTopY - 4) / kLineH;
    int first = 0;
    if ((int)lines.size() > maxLines) first = lines.size() - maxLines;

    canvas_->setTextDatum(top_left);
    int y = kTopY;
    for (int i = first; i < (int)lines.size(); ++i) {
        canvas_->drawString(lines[i], kMarginX, y);
        y += kLineH;
    }
}

void App::renderSettings() {
    canvas_->fillScreen(ui::kBgColor);
    canvas_->setTextColor(ui::kAccentColor);
    canvas_->setTextDatum(top_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Settings", config::kScreenWidth / 2, 4);

    const char* items[4] = {
        "Language",
        "Layout",
        "Wipe + reconfigure",
        "Restart",
    };
    canvas_->setTextDatum(top_left);
    canvas_->setFont(&fonts::Font2);
    for (int i = 0; i < 4; ++i) {
        const int y = 36 + i * 22;
        if (i == settingsCursor_) {
            canvas_->fillRect(0, y - 2, config::kScreenWidth, 22, ui::kAccentColor);
            canvas_->setTextColor(ui::kBgColor);
        } else {
            canvas_->setTextColor(ui::kFgColor);
        }
        String label = items[i];
        if (i == 0) label += String(": ") + cfg_.language;
        if (i == 1) label += String(": ") + cfg_.layout;
        canvas_->drawString(label, 8, y);
    }
    canvas_->setFont(&fonts::Font0);
    canvas_->setTextColor(ui::kDimColor);
    canvas_->setTextDatum(bottom_center);
    canvas_->drawString("; / .  move    Enter  pick    Esc  back",
                        config::kScreenWidth / 2, config::kScreenHeight - 2);
}

void App::renderError() {
    canvas_->fillScreen(ui::kBgColor);
    renderHeader();
    canvas_->setTextColor(ui::kErrorColor);
    canvas_->setTextDatum(middle_center);
    canvas_->setFont(&fonts::Font2);
    canvas_->drawString("Error",
                        config::kScreenWidth / 2,
                        config::kScreenHeight / 2 - 12);
    canvas_->setTextColor(ui::kFgColor);
    canvas_->setFont(&fonts::Font0);
    canvas_->drawString(lastError_,
                        config::kScreenWidth / 2,
                        config::kScreenHeight / 2 + 16);
}

// ----- Input ------------------------------------------------------------

bool App::pttHeld() const {
    const char ptt = pttChar();
    const auto state = M5Cardputer.Keyboard.keysState();
    for (char c : state.word) {
        if (c == ptt) return true;
    }
    return false;
}

char App::pttChar() const {
    if (cfg_.pttKey.length() == 0) return ' ';
    return cfg_.pttKey.charAt(0);
}

void App::showError(const String& detail) {
    lastError_ = detail;
}

}  // namespace app
