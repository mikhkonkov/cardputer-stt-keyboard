// SttClient.h — streaming multipart upload of audio to the STT server.
//
// This board has no PSRAM and cannot buffer a whole clip, so audio is
// streamed over a chunked HTTP request:
//   begin()    opens the request and emits the multipart prelude + a
//              streaming WAV header (placeholder sizes),
//   writePcm() streams PCM samples as they are captured,
//   finish()   closes the body and parses the JSON response.

#pragma once

#include <Arduino.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

namespace net {

enum class SttError {
    None = 0,
    NoWifi,
    HttpFail,         // connect / request write failed
    StreamWriteFail,  // a chunk write failed mid-stream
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

class SttClient {
public:
    // Open a chunked POST and send the multipart prelude + WAV header.
    // Returns false if WiFi is down, the URL is bad, or the connect fails.
    bool begin(const String& url, const String& token, const String& language);

    // Stream a block of raw PCM as one HTTP chunk. Returns false (and
    // latches an internal failure) if the socket write fails.
    bool writePcm(const uint8_t* data, size_t len);

    // Close the request body and read + parse the response.
    SttResult finish();

    // Tear down the connection without finishing (error paths).
    void abort();

    bool active() const { return active_; }

private:
    bool   writeChunk(const uint8_t* data, size_t len);
    String readResponse();

    WiFiClient        plain_;
    WiFiClientSecure  secure_;
    WiFiClient*       client_ = nullptr;
    bool              active_ = false;
    bool              writeFailed_ = false;
};

const char* sttErrorName(SttError e);

}  // namespace net
