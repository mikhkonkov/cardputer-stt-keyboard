#include "net/SttClient.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>

#include "audio/RingBuffer.h"
#include "audio/WavBuilder.h"
#include "config.h"

namespace net {

namespace {

constexpr const char* kBoundary = "----CardputerSTT9b1d8e2f";

}  // namespace

const char* sttErrorName(SttError e) {
    switch (e) {
        case SttError::None:         return "ok";
        case SttError::NoWifi:       return "no-wifi";
        case SttError::BuildBodyOom: return "oom";
        case SttError::HttpFail:     return "http-fail";
        case SttError::BadStatus:    return "bad-status";
        case SttError::ParseFail:    return "parse-fail";
    }
    return "?";
}

SttResult SttClient::transcribe(const String& url,
                                const String& token,
                                const String& language,
                                audio::RingBuffer& ring) {
    SttResult result;

    if (WiFi.status() != WL_CONNECTED) {
        result.error = SttError::NoWifi;
        return result;
    }

    const size_t pcmBytes = ring.size();
    const size_t wavLen = audio::wavSizeForPcm(pcmBytes);

    // Build prelude + tail upfront so we know their length.
    String prelude;
    prelude.reserve(256);
    prelude += "--"; prelude += kBoundary; prelude += "\r\n";
    prelude += "Content-Disposition: form-data; name=\"language\"\r\n\r\n";
    prelude += language;
    prelude += "\r\n--"; prelude += kBoundary; prelude += "\r\n";
    prelude += "Content-Disposition: form-data; name=\"audio\"; filename=\"rec.wav\"\r\n";
    prelude += "Content-Type: audio/wav\r\n\r\n";

    String tail;
    tail.reserve(64);
    tail += "\r\n--"; tail += kBoundary; tail += "--\r\n";

    const size_t bodyLen = prelude.length() + wavLen + tail.length();
    uint8_t* body = static_cast<uint8_t*>(
        heap_caps_malloc(bodyLen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!body) {
        body = static_cast<uint8_t*>(heap_caps_malloc(bodyLen, MALLOC_CAP_8BIT));
    }
    if (!body) {
        result.error = SttError::BuildBodyOom;
        result.errorDetail = String("body_len=") + String(bodyLen)
                           + " free=" + String(ESP.getFreeHeap());
        return result;
    }

    // Compose: prelude → WAV header → PCM (snapshot from ring) → tail.
    size_t off = 0;
    memcpy(body + off, prelude.c_str(), prelude.length()); off += prelude.length();
    audio::writeWavHeader(body + off, pcmBytes,
                          (uint32_t)config::kAudioSampleRate,
                          (uint16_t)config::kAudioBitsPerSample,
                          (uint16_t)config::kAudioChannels);
    off += 44;
    ring.snapshot(body + off, pcmBytes); off += pcmBytes;
    memcpy(body + off, tail.c_str(), tail.length());

    // Free the ring's backing buffer now that its contents live in `body`.
    // Frees ~pcmBytes back to the heap, which gives WiFiClientSecure / TLS
    // breathing room during the POST. Ring is re-allocated on next press.
    ring.free();

    HTTPClient http;
    bool ok = false;
    WiFiClientSecure secure;
    WiFiClient plain;
    if (url.startsWith("https://")) {
        if (config::kHttpAllowInsecure) secure.setInsecure();
        ok = http.begin(secure, url);
    } else {
        ok = http.begin(plain, url);
    }
    if (!ok) {
        heap_caps_free(body);
        result.error = SttError::HttpFail;
        return result;
    }

    http.setTimeout(config::kHttpTimeoutMs);
    http.setConnectTimeout(config::kHttpTimeoutMs);
    http.addHeader("Authorization", String("Bearer ") + token);
    http.addHeader("Content-Type",
                   String("multipart/form-data; boundary=") + kBoundary);
    http.addHeader("Accept", "application/json");
    http.addHeader("Expect", "");

    const int status = http.POST(body, bodyLen);
    heap_caps_free(body);
    result.httpStatus = status;

    if (status <= 0) {
        result.error = SttError::HttpFail;
        result.errorDetail = http.errorToString(status);
        http.end();
        return result;
    }
    if (status / 100 != 2) {
        result.error = SttError::BadStatus;
        result.errorDetail = http.getString();
        http.end();
        return result;
    }

    const String payload = http.getString();
    http.end();

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, payload);
    if (err) {
        result.error = SttError::ParseFail;
        result.errorDetail = err.c_str();
        return result;
    }

    result.text = doc["text"] | "";
    result.language = doc["language"] | "";
    result.durationMs = doc["duration_ms"] | 0;
    return result;
}

}  // namespace net
