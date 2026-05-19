"""WAV validation tests."""

from __future__ import annotations

import pytest

from server.wav import WavValidationError, validate_wav


def test_accepts_valid_mono_16k_16bit(valid_wav: bytes) -> None:
    validate_wav(valid_wav)


def test_rejects_too_short(make_wav) -> None:
    with pytest.raises(WavValidationError, match="too short"):
        validate_wav(make_wav(duration_s=0.1))


def test_rejects_too_long(make_wav) -> None:
    with pytest.raises(WavValidationError, match="too long"):
        validate_wav(make_wav(duration_s=31.0))


def test_rejects_wrong_rate(make_wav) -> None:
    with pytest.raises(WavValidationError, match="Hz"):
        validate_wav(make_wav(rate=44100))


def test_rejects_stereo(make_wav) -> None:
    with pytest.raises(WavValidationError, match="mono"):
        validate_wav(make_wav(channels=2))


def test_rejects_8bit(make_wav) -> None:
    with pytest.raises(WavValidationError, match="16-bit"):
        validate_wav(make_wav(sample_width=1))


def test_rejects_truncated() -> None:
    with pytest.raises(WavValidationError):
        validate_wav(b"RIFF" + b"\x00" * 10)


def test_rejects_garbage() -> None:
    with pytest.raises(WavValidationError):
        validate_wav(b"not a wav file at all, no riff header here")
