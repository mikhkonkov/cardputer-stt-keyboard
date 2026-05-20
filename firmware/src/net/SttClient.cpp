#include "net/SttClient.h"

#include <ArduinoJson.h>
#include <WiFi.h>

#include "audio/WavBuilder.h"
#include "config.h"

namespace net {

namespace {

constexpr const char* kBoundary = "----CardputerSTT9b1d8e2f";

struct ParsedUrl {
    bool     secure = false;
    String   host;
    uint16_t port = 0;
    String   path;
};

bool parseUrl(const String& url, ParsedUrl& out) {
    int schemeLen;
    if (url.startsWith("https://")) {
        out.secure = true;  out.port = 443;  schemeLen = 8;
    } else if (url.startsWith("http://")) {
        out.secure = false; out.port = 80;   schemeLen = 7;
    } else {
        return false;
    }
    const int slash = url.indexOf('/', schemeLen);
    const String authority =
        (slash < 0) ? url.substring(schemeLen) : url.substring(schemeLen, slash);
    out.path = (slash < 0) ? "/" : url.substring(slash);
    const int colon = authority.indexOf(':');
    if (colon < 0) {
        out.host = authority;
    } else {
        out.host = authority.substring(0, colon);
        out.port = (uint16_t)authority.substring(colon + 1).toInt();
    }
    return out.host.length() > 0 && out.port > 0;
}

// Strip HTTP/1.1 chunked transfer-encoding from a response body.
String dechunk(const String& in) {
    String out;
    out.reserve(in.length());
    size_t i = 0;
    while (i < in.length()) {
        const int nl = in.indexOf("\r\n", i);
        if (nl < 0) break;
        const long size = strtol(in.substring(i, nl).c_str(), nullptr, 16);
        if (size <= 0) break;
        i = nl + 2;
        out += in.substring(i, i + size);
        i += size + 2;  // skip the chunk's trailing CRLF
    }
    return out;
}

}  // namespace

const char* sttErrorName(SttError e) {
    switch (e) {
        case SttError::None:            return "ok";
        case SttError::NoWifi:          return "no-wifi";
        case SttError::HttpFail:        return "http-fail";
        case SttError::StreamWriteFail: return "stream-fail";
        case SttError::BadStatus:       return "bad-status";
        case SttError::ParseFail:       return "parse-fail";
    }
    return "?";
}

bool SttClient::begin(const String& url,
                      const String& token,
                      const String& language) {
    abort();  // drop any stale connection

    if (WiFi.status() != WL_CONNECTED) return false;

    ParsedUrl u;
    if (!parseUrl(url, u)) return false;

    if (u.secure) {
        if (config::kHttpAllowInsecure) secure_.setInsecure();
        client_ = &secure_;
    } else {
        client_ = &plain_;
    }
    if (!client_->connect(u.host.c_str(), u.port, config::kHttpTimeoutMs)) {
        client_ = nullptr;
        return false;
    }

    // Request line + headers. Transfer-Encoding: chunked lets us stream a
    // body of unknown length; Connection: close makes the server signal
    // end-of-response by closing the socket.
    String req;
    req.reserve(320);
    req += "POST ";  req += u.path;  req += " HTTP/1.1\r\n";
    req += "Host: "; req += u.host;  req += ":";  req += u.port;  req += "\r\n";
    req += "Authorization: Bearer "; req += token; req += "\r\n";
    req += "Content-Type: multipart/form-data; boundary="; req += kBoundary;
    req += "\r\n";
    req += "Accept: application/json\r\n";
    req += "Transfer-Encoding: chunked\r\n";
    req += "Connection: close\r\n";
    req += "\r\n";
    if (client_->print(req) != (int)req.length()) {
        abort();
        return false;
    }

    // Multipart prelude: the language field, then the audio field's part
    // headers. Sent as the first body chunk.
    String prelude;
    prelude.reserve(320);
    prelude += "--"; prelude += kBoundary; prelude += "\r\n";
    prelude += "Content-Disposition: form-data; name=\"language\"\r\n\r\n";
    prelude += language;
    prelude += "\r\n--"; prelude += kBoundary; prelude += "\r\n";
    prelude += "Content-Disposition: form-data; name=\"audio\"; "
               "filename=\"rec.wav\"\r\n";
    prelude += "Content-Type: audio/wav\r\n\r\n";

    uint8_t header[44];
    audio::writeWavHeaderStreaming(header,
                                   (uint32_t)config::kAudioSampleRate,
                                   (uint16_t)config::kAudioBitsPerSample,
                                   (uint16_t)config::kAudioChannels);

    if (!writeChunk(reinterpret_cast<const uint8_t*>(prelude.c_str()),
                    prelude.length()) ||
        !writeChunk(header, sizeof(header))) {
        abort();
        return false;
    }

    active_ = true;
    writeFailed_ = false;
    return true;
}

bool SttClient::writePcm(const uint8_t* data, size_t len) {
    if (!active_ || writeFailed_) return false;
    if (len == 0) return true;
    if (!writeChunk(data, len)) {
        writeFailed_ = true;
        return false;
    }
    return true;
}

SttResult SttClient::finish() {
    SttResult result;

    if (!active_) {
        result.error = SttError::HttpFail;
        return result;
    }
    if (writeFailed_) {
        result.error = SttError::StreamWriteFail;
        abort();
        return result;
    }

    // Final body chunk: the multipart epilogue, then the terminating
    // zero-length chunk that ends the chunked request body.
    String tail;
    tail += "\r\n--"; tail += kBoundary; tail += "--\r\n";
    if (!writeChunk(reinterpret_cast<const uint8_t*>(tail.c_str()),
                    tail.length()) ||
        client_->print("0\r\n\r\n") != 5) {
        result.error = SttError::StreamWriteFail;
        abort();
        return result;
    }

    const String resp = readResponse();
    abort();

    if (resp.length() == 0) {
        result.error = SttError::HttpFail;
        return result;
    }

    // Status line: "HTTP/1.1 200 OK".
    const int sp = resp.indexOf(' ');
    result.httpStatus =
        (sp > 0) ? resp.substring(sp + 1, sp + 4).toInt() : 0;

    const int hdrEnd = resp.indexOf("\r\n\r\n");
    String headers = (hdrEnd >= 0) ? resp.substring(0, hdrEnd) : resp;
    String body = (hdrEnd >= 0) ? resp.substring(hdrEnd + 4) : String();
    headers.toLowerCase();
    if (headers.indexOf("transfer-encoding: chunked") >= 0) {
        body = dechunk(body);
    }

    if (result.httpStatus / 100 != 2) {
        result.error = SttError::BadStatus;
        result.errorDetail = body;
        return result;
    }

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, body);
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

void SttClient::abort() {
    if (client_) {
        client_->stop();
        client_ = nullptr;
    }
    active_ = false;
    writeFailed_ = false;
}

bool SttClient::writeChunk(const uint8_t* data, size_t len) {
    if (!client_ || !client_->connected() || len == 0) return false;

    char head[16];
    const int hn = snprintf(head, sizeof(head), "%X\r\n", (unsigned)len);
    if (client_->write(reinterpret_cast<const uint8_t*>(head), hn) != (size_t)hn) {
        return false;
    }
    size_t written = 0;
    while (written < len) {
        const size_t n = client_->write(data + written, len - written);
        if (n == 0) return false;
        written += n;
    }
    return client_->write(reinterpret_cast<const uint8_t*>("\r\n"), 2) == 2;
}

String SttClient::readResponse() {
    String out;
    out.reserve(512);
    // The server may be silent for several seconds while it runs STT
    // inference before replying, so there is no idle-gap bail-out: wait
    // until the server closes the connection (Connection: close) or the
    // overall timeout elapses.
    const uint32_t start = millis();
    while (millis() - start < config::kHttpTimeoutMs) {
        while (client_->available()) {
            out += (char)client_->read();
        }
        if (!client_->connected() && !client_->available()) break;
        delay(5);
    }
    return out;
}

}  // namespace net
