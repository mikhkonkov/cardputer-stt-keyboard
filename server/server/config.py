"""Server configuration: CLI flags + optional YAML file.

CLI flags take precedence over YAML. Token is mandatory and must be >= 32 chars.
"""

from __future__ import annotations

import argparse
import os
from dataclasses import dataclass, field
from pathlib import Path
from typing import Literal

import yaml

ModelName = Literal[
    "tiny",
    "base",
    "small",
    "medium",
    "large-v3",
    "large-v3-turbo",
    "large-v3-turbo-q4",
]

MODEL_CHOICES: list[str] = [
    "tiny",
    "base",
    "small",
    "medium",
    "large-v3",
    "large-v3-turbo",
    "large-v3-turbo-q4",
]

MIN_TOKEN_LEN = 32


@dataclass(frozen=True)
class ServerConfig:
    """Resolved server configuration."""

    model: ModelName = "large-v3-turbo-q4"
    token: str = ""
    host: str = "0.0.0.0"
    port: int = 9000
    vad_filter: bool = True
    mdns: bool = True
    log_level: str = "info"
    cors_origins: list[str] = field(default_factory=list)

    def validate(self) -> None:
        if len(self.token) < MIN_TOKEN_LEN:
            raise ValueError(
                f"--token must be at least {MIN_TOKEN_LEN} characters; "
                f"got {len(self.token)}. Use `openssl rand -hex 24` to generate one."
            )
        if not (1 <= self.port <= 65535):
            raise ValueError(f"--port out of range: {self.port}")


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="cardputer-stt-server",
        description="Local Whisper STT server for the Cardputer STT keyboard.",
    )
    parser.add_argument("--config", type=Path, help="Path to YAML config file.")
    parser.add_argument(
        "--model",
        choices=MODEL_CHOICES,
        help="Whisper model. Default: large-v3-turbo-q4.",
    )
    parser.add_argument(
        "--token",
        help="Bearer token clients must present. Min 32 chars. "
        "Falls back to CARDPUTER_STT_TOKEN env var.",
    )
    parser.add_argument("--host", default=None)
    parser.add_argument("--port", type=int, default=None)
    parser.add_argument("--no-vad", action="store_true", help="Disable silero-vad pre-filter.")
    parser.add_argument("--no-mdns", action="store_true", help="Disable mDNS announce.")
    parser.add_argument(
        "--log-level",
        default=None,
        choices=["debug", "info", "warning", "error"],
    )
    return parser


def load_config(argv: list[str] | None = None) -> ServerConfig:
    parser = _build_parser()
    args = parser.parse_args(argv)

    base: dict = {}
    if args.config is not None:
        with args.config.open("r", encoding="utf-8") as fh:
            base = yaml.safe_load(fh) or {}

    token = args.token or os.environ.get("CARDPUTER_STT_TOKEN") or base.get("token", "")

    cfg = ServerConfig(
        model=args.model or base.get("model", "large-v3-turbo-q4"),
        token=token,
        host=args.host or base.get("host", "0.0.0.0"),
        port=args.port or base.get("port", 9000),
        vad_filter=(not args.no_vad) and base.get("vad_filter", True),
        mdns=(not args.no_mdns) and base.get("mdns", True),
        log_level=args.log_level or base.get("log_level", "info"),
        cors_origins=list(base.get("cors_origins", [])),
    )
    cfg.validate()
    return cfg
