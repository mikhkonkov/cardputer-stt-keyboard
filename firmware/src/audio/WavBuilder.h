// WavBuilder.h — assemble a RIFF/WAVE byte array around a raw PCM buffer.
//
// Writes a 44-byte header followed by the raw samples. PCM signed 16-bit
// little-endian, mono, 16 kHz — the only format the server accepts.

#pragma once

#include <Arduino.h>

namespace audio {

// Total size of the WAV file given `pcmBytes` of PCM data.
constexpr size_t wavSizeForPcm(size_t pcmBytes) { return 44 + pcmBytes; }

// Writes the WAV header to `out` (must be at least 44 bytes). Returns the
// number of header bytes written (always 44).
size_t writeWavHeader(uint8_t* out,
                      size_t pcmBytes,
                      uint32_t sampleRate,
                      uint16_t bitsPerSample,
                      uint16_t channels);

}  // namespace audio
