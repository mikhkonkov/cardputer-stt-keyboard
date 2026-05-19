// MdnsResolver.h — resolve `_cardputer-stt._tcp.local.` to a URL.
//
// Used after WiFi is up to (optionally) override the manually-configured
// server URL with whatever is currently advertising on the local network.

#pragma once

#include <Arduino.h>

namespace net {

class MdnsResolver {
public:
    // Returns the discovered URL (e.g. "http://192.168.1.50:9000/transcribe")
    // or an empty string if no instance was found within `timeoutMs`.
    String discover(uint32_t timeoutMs);
};

}  // namespace net
