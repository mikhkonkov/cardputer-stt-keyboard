"""mDNS announce for `_cardputer-stt._tcp.local.`.

The firmware uses this to discover the server without manual IP entry.
Service name pattern: `Cardputer STT <hostname>._cardputer-stt._tcp.local.`
"""

from __future__ import annotations

import logging
import socket
from collections.abc import Iterator
from contextlib import contextmanager

from zeroconf import IPVersion, ServiceInfo, Zeroconf

logger = logging.getLogger(__name__)

SERVICE_TYPE = "_cardputer-stt._tcp.local."


@contextmanager
def announce(port: int, version: str) -> Iterator[None]:
    hostname = socket.gethostname()
    short = hostname.split(".")[0] if hostname else "server"
    service_name = f"Cardputer STT {short}.{SERVICE_TYPE}"

    addresses: list[bytes] = []
    try:
        for fam, *_rest, sockaddr in socket.getaddrinfo(hostname, None):
            if fam == socket.AF_INET:
                addresses.append(socket.inet_aton(sockaddr[0]))
    except socket.gaierror:
        pass

    if not addresses:
        try:
            addresses.append(socket.inet_aton(_local_ipv4()))
        except OSError:
            logger.warning("mDNS: could not determine local IPv4; skipping announce.")
            yield
            return

    info = ServiceInfo(
        type_=SERVICE_TYPE,
        name=service_name,
        addresses=addresses,
        port=port,
        properties={"version": version, "path": "/transcribe"},
        server=f"{short}.local.",
    )

    zc = Zeroconf(ip_version=IPVersion.V4Only)
    try:
        # allow_name_change: a stale cached registration (e.g. a prior
        # process killed by SIGTERM, which skips the goodbye packet) would
        # otherwise raise NonUniqueNameException. Let zeroconf append -2 etc.
        zc.register_service(info, allow_name_change=True)
        logger.info("mDNS announce: %s on port %d", info.name, port)
        yield
    finally:
        try:
            zc.unregister_service(info)
        finally:
            zc.close()


def _local_ipv4() -> str:
    """Best-effort: connect a UDP socket to a public IP to learn our outbound IP."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("8.8.8.8", 80))
        return s.getsockname()[0]
    finally:
        s.close()
