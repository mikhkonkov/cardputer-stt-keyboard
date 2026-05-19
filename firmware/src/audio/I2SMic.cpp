// I2SMic.cpp — pulls samples from the Cardputer's on-board PDM microphone
// (SPM1423HM4H on base Cardputer) into our RingBuffer.
//
// We delegate the actual PDM RX driver to M5Unified's Mic class — its
// config knows the right oversampling / decimation / magnification values
// for this specific board. Raw IDF I2S PDM produced a near-DC bitstream
// on this rev (peak ~270 above DC; faster-whisper VAD removed all clips).

#include "audio/I2SMic.h"

#include <M5Cardputer.h>
#include <M5Unified.h>

#include "audio/RingBuffer.h"
#include "config.h"

namespace audio {

namespace {

constexpr size_t kReadFrames = 512;
int16_t          g_readBuf[kReadFrames];

}  // namespace

bool I2SMic::begin(RingBuffer& sink) {
    sink_ = &sink;
    auto cfg = M5Cardputer.Mic.config();
    cfg.sample_rate     = config::kAudioSampleRate;
    cfg.stereo          = false;
    cfg.magnification   = 32;   // boost PDM samples up to useful PCM range
    cfg.noise_filter_level = 0;
    M5Cardputer.Mic.config(cfg);
    return M5Cardputer.Mic.begin();
}

void I2SMic::end() {
    stop();
    M5Cardputer.Mic.end();
    sink_ = nullptr;
}

void I2SMic::start() {
    if (running_ || !sink_) return;
    captured_ = 0;
    peakAbs_ = 0;
    running_ = true;
    xTaskCreatePinnedToCore(
        &I2SMic::taskTrampoline, "i2s_mic",
        4096, this, 5, &task_, 1);
}

void I2SMic::stop() {
    if (!running_) return;
    running_ = false;
    if (task_) {
        for (int i = 0; i < 20 && task_; ++i) delay(5);
    }
}

float I2SMic::peakLevel() {
    const int16_t p = peakAbs_;
    peakAbs_ = 0;
    return (float)p / 32767.0f;
}

void I2SMic::taskTrampoline(void* arg) {
    static_cast<I2SMic*>(arg)->taskLoop();
}

void I2SMic::taskLoop() {
    while (running_) {
        if (!M5Cardputer.Mic.record(g_readBuf, kReadFrames,
                                    config::kAudioSampleRate)) {
            delay(2);
            continue;
        }
        // Wait for capture buffer to actually fill. M5Unified Mic.record is
        // non-blocking; isRecording() returns true while DMA is still going.
        while (M5Cardputer.Mic.isRecording() && running_) {
            delay(1);
        }
        if (!running_) break;

        int16_t peak = peakAbs_;
        for (size_t i = 0; i < kReadFrames; ++i) {
            const int16_t v = g_readBuf[i];
            const int16_t a = v < 0 ? -v : v;
            if (a > peak) peak = a;
        }
        peakAbs_ = peak;

        if (sink_) {
            sink_->write(reinterpret_cast<const uint8_t*>(g_readBuf),
                         kReadFrames * sizeof(int16_t));
            captured_ += kReadFrames * sizeof(int16_t);
        }
    }
    TaskHandle_t self = task_;
    task_ = nullptr;
    vTaskDelete(self);
}

}  // namespace audio
