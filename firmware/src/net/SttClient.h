// SttClient.h — multipart POST of a WAV blob to the STT server.
//
// Allocates a temporary multipart body in PSRAM, fires a single POST, and
// returns either the recognised text or a structured error code.

#pragma once

#include <Arduino.h>

namespace net {

enum class SttError {
    None = 0,
    NoWifi,
    BuildBodyOom,
    HttpFail,
    BadStatus,        // non-2xx
    ParseFail,
};

struct SttResult {
    SttError error = SttError::None;
    int      httpStatus = 0;
    String   text;
    String   language;
    uint32_t durationMs = 0;
    String   errorDetail;
};

}  // namespace net

namespace audio { class RingBuffer; }

namespace net {

class SttClient {
public:
    // Build a WAV from the PCM samples currently in `ring` and POST it as
    // multipart/form-data. The WAV header is written inline into the
    // multipart body — there is no separate `uint8_t* wav` buffer, which
    // halves peak memory on PSRAM-less boards.
    SttResult transcribe(const String& url,
                         const String& token,
                         const String& language,
                         audio::RingBuffer& ring);
};

const char* sttErrorName(SttError e);

}  // namespace net

