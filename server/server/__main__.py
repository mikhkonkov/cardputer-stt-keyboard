"""Entry point: ``python -m server`` or ``cardputer-stt-server``."""

from __future__ import annotations

import logging
import sys

import uvicorn

from . import __version__
from .config import load_config
from .main import create_app
from .mdns import announce


def _configure_logging(level: str) -> None:
    logging.basicConfig(
        level=getattr(logging, level.upper(), logging.INFO),
        format="%(asctime)s %(levelname)s %(name)s :: %(message)s",
    )


def main() -> int:
    cfg = load_config()
    _configure_logging(cfg.log_level)
    log = logging.getLogger("server")
    log.info(
        "Cardputer STT server v%s | model=%s device=%s port=%d",
        __version__,
        cfg.model,
        cfg.device,
        cfg.port,
    )

    app = create_app(cfg)
    cm = announce(cfg.port, __version__) if cfg.mdns else _null_ctx()
    with cm:
        uvicorn.run(
            app,
            host=cfg.host,
            port=cfg.port,
            log_level=cfg.log_level,
            access_log=False,
        )
    return 0


class _null_ctx:
    def __enter__(self):
        return None

    def __exit__(self, *_exc):
        return False


if __name__ == "__main__":
    sys.exit(main())
