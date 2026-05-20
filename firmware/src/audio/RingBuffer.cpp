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
    writeTotal_ = 0;
    readTotal_ = 0;
    overflow_ = false;
}

void RingBuffer::reset() {
    writeTotal_ = 0;
    readTotal_ = 0;
    overflow_ = false;
}

void RingBuffer::write(const uint8_t* data, size_t len) {
    if (!buf_ || capacity_ == 0 || len == 0) return;

    const size_t avail = writeTotal_ - readTotal_;
    const size_t room = capacity_ - avail;
    if (len > room) {
        overflow_ = true;
        len = room;  // drop the tail that doesn't fit; SPSC-safe (no read-cursor write)
    }
    if (len == 0) return;

    const size_t pos = writeTotal_ % capacity_;
    const size_t first = (len < capacity_ - pos) ? len : capacity_ - pos;
    memcpy(buf_ + pos, data, first);
    if (len > first) {
        memcpy(buf_, data + first, len - first);
    }
    writeTotal_ += len;  // publish only after the bytes are in place
}

size_t RingBuffer::read(uint8_t* out, size_t maxBytes) {
    if (!buf_ || capacity_ == 0 || maxBytes == 0) return 0;

    const size_t avail = writeTotal_ - readTotal_;
    const size_t take = (avail < maxBytes) ? avail : maxBytes;
    if (take == 0) return 0;

    const size_t pos = readTotal_ % capacity_;
    const size_t first = (take < capacity_ - pos) ? take : capacity_ - pos;
    memcpy(out, buf_ + pos, first);
    if (take > first) {
        memcpy(out + first, buf_, take - first);
    }
    readTotal_ += take;  // publish only after the bytes are consumed
    return take;
}

}  // namespace audio
