#include "net/MdnsResolver.h"

#include <ESPmDNS.h>

namespace net {

String MdnsResolver::discover(uint32_t timeoutMs) {
    if (!MDNS.begin("cardputer-stt-client")) return "";

    const int n = MDNS.queryService("cardputer-stt", "tcp");
    if (n <= 0) {
        MDNS.end();
        return "";
    }

    IPAddress ip = MDNS.IP(0);
    const uint16_t port = MDNS.port(0);

    // Some hosts publish a "path" TXT record; older zeroconf versions don't
    // surface TXT via ESPmDNS, so we default to /transcribe.
    String url = String("http://") + ip.toString() + ":" + String(port) + "/transcribe";
    MDNS.end();
    (void)timeoutMs;  // ESPmDNS::queryService has its own internal timeout
    return url;
}

}  // namespace net
