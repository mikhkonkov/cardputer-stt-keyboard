// RingBuffer.h — single-producer, single-consumer ring buffer in PSRAM.
//
// Capacity is set at construction. Used to hold the 30 s clip + 200 ms
// pre-roll of 16 kHz / 16-bit / mono audio samples.

#pragma once

#include <Arduino.h>

namespace audio {

class RingBuffer {
public:
    RingBuffer() = default;
    ~RingBuffer();

    // Allocates `capacityBytes` in PSRAM, falling back to internal SRAM
    // if PSRAM is absent or full. Returns false on total failure.
    bool allocate(size_t capacityBytes);

    // PSRAM-only allocation. Returns false if PSRAM is unavailable or
    // the request doesn't fit; the caller can then retry with a smaller
    // internal-SRAM allocation.
    bool allocatePsram(size_t capacityBytes);

    // Internal-SRAM allocation. Use for the fallback path so the caller
    // can pick a smaller cap (keeping room for NimBLE pairing).
    bool allocateInternal(size_t capacityBytes);

    void free();

    // Reset write pointer; existing capacity preserved.
    void reset();

    // Append samples; oldest samples are overwritten if the buffer fills.
    void write(const uint8_t* data, size_t len);

    // Copy out a contiguous snapshot of up to `maxBytes` of the most-recent
    // samples (newest at the end). Returns number of bytes actually copied.
    size_t snapshot(uint8_t* out, size_t maxBytes) const;

    size_t capacity() const { return capacity_; }
    size_t size() const     { return wrapped_ ? capacity_ : writePos_; }

private:
    uint8_t* buf_ = nullptr;
    size_t   capacity_ = 0;
    size_t   writePos_ = 0;
    bool     wrapped_ = false;
};

}  // namespace audio
