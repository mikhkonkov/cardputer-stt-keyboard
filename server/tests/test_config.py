"""Config loading + validation tests."""

from __future__ import annotations

import pytest

from server.config import ServerConfig, load_config


def test_rejects_short_token() -> None:
    cfg = ServerConfig(token="too-short")
    with pytest.raises(ValueError, match="at least 32"):
        cfg.validate()


def test_accepts_long_token() -> None:
    cfg = ServerConfig(token="a" * 32)
    cfg.validate()  # no raise


def test_rejects_invalid_port() -> None:
    cfg = ServerConfig(token="a" * 32, port=70000)
    with pytest.raises(ValueError, match="port"):
        cfg.validate()


def test_cli_token() -> None:
    cfg = load_config(["--token", "a" * 32, "--no-mdns"])
    assert cfg.token == "a" * 32
    assert cfg.mdns is False


def test_env_token(monkeypatch) -> None:
    monkeypatch.setenv("CARDPUTER_STT_TOKEN", "b" * 40)
    cfg = load_config([])
    assert cfg.token == "b" * 40


def test_yaml_config(tmp_path, monkeypatch) -> None:
    monkeypatch.delenv("CARDPUTER_STT_TOKEN", raising=False)
    yml = tmp_path / "cfg.yaml"
    yml.write_text(
        "model: base\n"
        "device: cpu\n"
        f"token: {'c' * 36}\n"
        "port: 9100\n",
        encoding="utf-8",
    )
    cfg = load_config(["--config", str(yml)])
    assert cfg.model == "base"
    assert cfg.device == "cpu"
    assert cfg.port == 9100
    assert cfg.token == "c" * 36


def test_cli_overrides_yaml(tmp_path, monkeypatch) -> None:
    monkeypatch.delenv("CARDPUTER_STT_TOKEN", raising=False)
    yml = tmp_path / "cfg.yaml"
    yml.write_text(f"model: base\ntoken: {'c' * 36}\n", encoding="utf-8")
    cfg = load_config(["--config", str(yml), "--model", "small"])
    assert cfg.model == "small"
