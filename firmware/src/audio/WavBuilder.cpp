#include "audio/WavBuilder.h"

#include <string.h>

namespace audio {

namespace {

inline void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

inline void put16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

}  // namespace

size_t writeWavHeader(uint8_t* out,
                      size_t pcmBytes,
                      uint32_t sampleRate,
                      uint16_t bitsPerSample,
                      uint16_t channels) {
    const uint32_t byteRate = sampleRate * channels * (bitsPerSample / 8);
    const uint16_t blockAlign = channels * (bitsPerSample / 8);

    memcpy(out + 0, "RIFF", 4);
    put32(out + 4, (uint32_t)(36 + pcmBytes));
    memcpy(out + 8, "WAVE", 4);
    memcpy(out + 12, "fmt ", 4);
    put32(out + 16, 16);             // subchunk1 size
    put16(out + 20, 1);              // PCM
    put16(out + 22, channels);
    put32(out + 24, sampleRate);
    put32(out + 28, byteRate);
    put16(out + 32, blockAlign);
    put16(out + 34, bitsPerSample);
    memcpy(out + 36, "data", 4);
    put32(out + 40, (uint32_t)pcmBytes);
    return 44;
}

size_t writeWavHeaderStreaming(uint8_t* out,
                               uint32_t sampleRate,
                               uint16_t bitsPerSample,
                               uint16_t channels) {
    // Write a normal header, then overwrite the two size fields with the
    // streaming placeholder. pcmBytes=0 keeps writeWavHeader's arithmetic
    // well-defined; the fields are clobbered immediately after.
    writeWavHeader(out, 0, sampleRate, bitsPerSample, channels);
    put32(out + 4, 0xFFFFFFFFu);   // RIFF chunk size
    put32(out + 40, 0xFFFFFFFFu);  // data chunk size
    return 44;
}

}  // namespace audio
