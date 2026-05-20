"""WAV validation tests."""

from __future__ import annotations

import struct

import pytest

from server.wav import WavValidationError, parse_wav, validate_wav


def test_accepts_valid_mono_16k_16bit(valid_wav: bytes) -> None:
    validate_wav(valid_wav)


def test_rejects_too_short(make_wav) -> None:
    with pytest.raises(WavValidationError, match="too short"):
        validate_wav(make_wav(duration_s=0.1))


def test_rejects_too_long(make_wav) -> None:
    with pytest.raises(WavValidationError, match="too long"):
        validate_wav(make_wav(duration_s=63.0))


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


def _streaming_wav(pcm: bytes) -> bytes:
    """A WAV whose RIFF and data sizes are 0xFFFFFFFF placeholders, as the
    firmware emits when streaming over a chunked request."""
    rate, channels, bits = 16000, 1, 16
    byte_rate = rate * channels * bits // 8
    block_align = channels * bits // 8
    header = (
        b"RIFF"
        + struct.pack("<I", 0xFFFFFFFF)
        + b"WAVE"
        + b"fmt "
        + struct.pack("<IHHIIHH", 16, 1, channels, rate, byte_rate, block_align, bits)
        + b"data"
        + struct.pack("<I", 0xFFFFFFFF)
    )
    return header + pcm


def test_accepts_streaming_placeholder_header() -> None:
    pcm = b"\x00\x00" * 16000  # 1 s of silence
    validate_wav(_streaming_wav(pcm))
    assert parse_wav(_streaming_wav(pcm)) == pcm


def test_streaming_duration_from_actual_bytes() -> None:
    pcm = b"\x00\x00" * 1600  # 0.1 s — below MIN_DURATION_S
    with pytest.raises(WavValidationError, match="too short"):
        validate_wav(_streaming_wav(pcm))
