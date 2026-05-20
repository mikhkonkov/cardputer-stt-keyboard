// I2SMic.cpp — pulls samples from the Cardputer's on-board PDM microphone
// (SPM1423HM4H on base Cardputer) into our RingBuffer.
//
// We delegate the actual PDM RX driver to M5Unified's Mic class — its
// config knows the right oversampling / decimation / magnification values
// for this specific board. Raw IDF I2S PDM produced a near-DC bitstream
// on this rev (peak ~270 above DC; faster-whisper VAD removed all clips).
//
// M5Unified's Mic_Class only captures PDM data while a destination buffer
// is queued; its capture task parks (and the IDF DMA ring, ~tens of ms,
// quickly overflows) whenever the 2-deep queue drains. A single-buffered
// record() loop therefore drops every sample that arrives between a
// buffer completing and the next record() call — measured ~20% loss, so
// audio played back ~1.25x too fast and STT produced garbage. We keep
// both queue slots armed at all times (ping-pong) so the queue never
// empties and the capture task never parks.

#include "audio/I2SMic.h"

#include <M5Cardputer.h>
#include <M5Unified.h>

#include "audio/RingBuffer.h"
#include "config.h"

namespace audio {

namespace {

constexpr size_t kReadFrames = 512;
int16_t          g_buf[2][kReadFrames];  // ping-pong capture buffers

}  // namespace

bool I2SMic::begin(RingBuffer& sink) {
    sink_ = &sink;
    auto cfg = M5Cardputer.Mic.config();
    cfg.sample_rate     = config::kAudioSampleRate;
    cfg.stereo          = false;
    cfg.magnification   = 32;   // boost PDM samples up to useful PCM range
    cfg.noise_filter_level = 0;
    // More DMA headroom + a higher-priority capture task so WiFi streaming
    // can't starve the mic into dropping samples.
    cfg.dma_buf_count   = 16;
    cfg.task_priority   = 5;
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
    // Prime both queue slots: the mic now captures continuously and never
    // parks. As each buffer fills we consume it and immediately re-arm the
    // same buffer, so the queue stays full (depth 2 -> 1 -> 2 -> ...).
    M5Cardputer.Mic.record(g_buf[0], kReadFrames, config::kAudioSampleRate);
    M5Cardputer.Mic.record(g_buf[1], kReadFrames, config::kAudioSampleRate);

    size_t cur = 0;  // buffer that finishes next (FIFO order)
    while (running_) {
        // Wait until the oldest queued buffer is done (queue drops 2 -> 1).
        while (M5Cardputer.Mic.isRecording() >= 2 && running_) {
            delay(1);
        }
        if (!running_) break;

        int16_t* done = g_buf[cur];

        int16_t peak = peakAbs_;
        for (size_t i = 0; i < kReadFrames; ++i) {
            const int16_t v = done[i];
            const int16_t a = v < 0 ? -v : v;
            if (a > peak) peak = a;
        }
        peakAbs_ = peak;

        if (sink_) {
            sink_->write(reinterpret_cast<const uint8_t*>(done),
                         kReadFrames * sizeof(int16_t));
            captured_ += kReadFrames * sizeof(int16_t);
        }

        // Re-arm this buffer before the other one drains — keeps the queue
        // full so the capture task never parks and never drops samples.
        M5Cardputer.Mic.record(done, kReadFrames, config::kAudioSampleRate);
        cur ^= 1;
    }
    TaskHandle_t self = task_;
    task_ = nullptr;
    vTaskDelete(self);
}

}  // namespace audio
