// I2SMic.h — wraps the Cardputer ADV's built-in I2S PDM/MEMS microphone.
//
// Continuously feeds samples into a RingBuffer while `running()`. The
// `peakLevel()` accessor is used by the UI for the VU meter.
//
// I2S pin assignments come from `config::kI2sMic*Pin` (config.h). Those are
// placeholders until you verify them against the M5Stack official schematic.

#pragma once

#include <Arduino.h>

namespace audio {

class RingBuffer;

class I2SMic {
public:
    bool begin(RingBuffer& sink);
    void end();

    void start();
    void stop();
    bool running() const { return running_; }

    // Peak |amplitude| since the last call, normalised to 0.0..1.0.
    float peakLevel();

    // Bytes captured since the last `start()`.
    size_t capturedBytes() const { return captured_; }

private:
    void taskLoop();
    static void taskTrampoline(void* arg);

    RingBuffer*    sink_ = nullptr;
    volatile bool  running_ = false;
    TaskHandle_t   task_ = nullptr;
    size_t         captured_ = 0;
    volatile int16_t peakAbs_ = 0;
};

}  // namespace audio
