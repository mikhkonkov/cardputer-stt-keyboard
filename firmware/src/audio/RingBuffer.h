// RingBuffer.h — single-producer, single-consumer byte ring buffer.
//
// The mic capture task (producer) appends samples; App (consumer) drains
// them to the network during recording. Backed by internal SRAM — this
// board has no PSRAM, so capacity is small and the buffer is a transient
// transfer stage, not a place to hold the whole clip.
//
// Lock-free SPSC: the producer owns `writeTotal_`, the consumer owns
// `readTotal_`. Each side only writes its own counter and reads the
// other's. 32-bit aligned loads/stores are atomic on the ESP32-S3, so no
// mutex is needed as long as there is exactly one producer and one
// consumer.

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

    // PSRAM-only allocation. Returns false if PSRAM is unavailable or the
    // request doesn't fit.
    bool allocatePsram(size_t capacityBytes);

    // Internal-SRAM allocation.
    bool allocateInternal(size_t capacityBytes);

    void free();

    // Reset read/write cursors; capacity preserved. Call only while the
    // producer task is stopped.
    void reset();

    // Producer: append `len` bytes. If the consumer falls behind and the
    // buffer fills, the bytes that don't fit are dropped and overflowed()
    // latches true.
    void write(const uint8_t* data, size_t len);

    // Consumer: copy up to `maxBytes` of unread data into `out`, advancing
    // the read cursor. Returns the number of bytes copied.
    size_t read(uint8_t* out, size_t maxBytes);

    // Unread bytes available to the consumer.
    size_t available() const { return writeTotal_ - readTotal_; }

    size_t capacity() const   { return capacity_; }
    bool   overflowed() const { return overflow_; }

private:
    uint8_t* buf_ = nullptr;
    size_t   capacity_ = 0;
    volatile size_t writeTotal_ = 0;  // monotonic; written only by producer
    volatile size_t readTotal_  = 0;  // monotonic; written only by consumer
    volatile bool   overflow_   = false;
};

}  // namespace audio
