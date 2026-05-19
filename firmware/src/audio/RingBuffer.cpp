#include "audio/RingBuffer.h"

#include <esp_heap_caps.h>
#include <string.h>

namespace audio {

RingBuffer::~RingBuffer() {
    free();
}

bool RingBuffer::allocate(size_t capacityBytes) {
    if (allocatePsram(capacityBytes)) return true;
    return allocateInternal(capacityBytes);
}

bool RingBuffer::allocatePsram(size_t capacityBytes) {
    free();
    buf_ = static_cast<uint8_t*>(
        heap_caps_malloc(capacityBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buf_) return false;
    capacity_ = capacityBytes;
    reset();
    return true;
}

bool RingBuffer::allocateInternal(size_t capacityBytes) {
    free();
    buf_ = static_cast<uint8_t*>(
        heap_caps_malloc(capacityBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!buf_) return false;
    capacity_ = capacityBytes;
    reset();
    return true;
}

void RingBuffer::free() {
    if (buf_) {
        heap_caps_free(buf_);
        buf_ = nullptr;
    }
    capacity_ = 0;
    writePos_ = 0;
    wrapped_ = false;
}

void RingBuffer::reset() {
    writePos_ = 0;
    wrapped_ = false;
}

void RingBuffer::write(const uint8_t* data, size_t len) {
    if (!buf_ || capacity_ == 0) return;

    while (len > 0) {
        const size_t room = capacity_ - writePos_;
        const size_t chunk = (len < room) ? len : room;
        memcpy(buf_ + writePos_, data, chunk);
        writePos_ += chunk;
        data += chunk;
        len -= chunk;
        if (writePos_ >= capacity_) {
            writePos_ = 0;
            wrapped_ = true;
        }
    }
}

size_t RingBuffer::snapshot(uint8_t* out, size_t maxBytes) const {
    if (!buf_ || maxBytes == 0) return 0;

    const size_t avail = wrapped_ ? capacity_ : writePos_;
    const size_t want  = (maxBytes < avail) ? maxBytes : avail;

    if (!wrapped_) {
        memcpy(out, buf_, want);
        return want;
    }

    // Oldest sample is at writePos_; newest is at writePos_-1 (mod cap).
    // Copy the trailing `want` bytes ending at writePos_-1.
    const size_t start = (writePos_ + capacity_ - want) % capacity_;
    const size_t first = capacity_ - start;
    if (first >= want) {
        memcpy(out, buf_ + start, want);
    } else {
        memcpy(out, buf_ + start, first);
        memcpy(out + first, buf_, want - first);
    }
    return want;
}

}  // namespace audio
