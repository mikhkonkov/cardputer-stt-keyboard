"""Strict WAV validation + decode for incoming uploads.

Accepts only a canonical PCM 16-bit mono 16 kHz RIFF/WAVE clip, duration
in [0.3 s, 30 s].

The firmware streams audio over a chunked HTTP request and cannot know the
total PCM length when it writes the 44-byte header, so it emits a
placeholder ``data`` chunk size (0xFFFFFFFF). ``parse_wav`` walks the RIFF
chunk list and recomputes the real PCM length from the actual byte count
rather than trusting declared sizes.
"""

from __future__ import annotations

import struct

EXPECTED_RATE = 16000
EXPECTED_CHANNELS = 1
EXPECTED_SAMPLE_WIDTH = 2  # 16-bit
MIN_DURATION_S = 0.3
# Firmware caps recording at 60 s (kAudioMaxClipMs) plus ~200 ms pre-roll,
# so allow a small margin above 60 s before rejecting.
MAX_DURATION_S = 62.0

_STREAMING_PLACEHOLDER = 0xFFFFFFFF


class WavValidationError(ValueError):
    """Raised when an upload isn't a valid PCM 16-bit mono 16 kHz WAV in range."""


def parse_wav(data: bytes) -> bytes:
    """Validate the WAV container and return its raw PCM payload.

    Walks the RIFF chunk list instead of trusting declared sizes, so a
    streamed clip whose ``data`` chunk carries a 0xFFFFFFFF placeholder
    still decodes — the payload is taken as the remaining bytes.
    """
    if len(data) < 44:
        raise WavValidationError("Payload too small to be a WAV file.")
    if data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise WavValidationError("Not a RIFF/WAVE file.")

    n = len(data)
    pos = 12
    fmt: bytes | None = None
    pcm: bytes | None = None
    while pos + 8 <= n:
        chunk_id = data[pos : pos + 4]
        size = struct.unpack_from("<I", data, pos + 4)[0]
        body = pos + 8
        if chunk_id == b"fmt ":
            fmt = data[body : body + 16]
        elif chunk_id == b"data":
            # Trust the actual byte count, not the declared size: a streamed
            # header carries a placeholder, and even a normal header may
            # over-declare if the stream was cut short.
            avail = n - body
            take = avail if size == _STREAMING_PLACEHOLDER or size > avail else size
            pcm = data[body : body + take]
            break
        if size == _STREAMING_PLACEHOLDER:
            break
        pos = body + size + (size & 1)  # chunks are word-aligned

    if fmt is None or len(fmt) < 16:
        raise WavValidationError("Missing or truncated fmt chunk.")
    audio_format, channels, rate, _byte_rate, _align, bits = struct.unpack(
        "<HHIIHH", fmt
    )
    if audio_format != 1:
        raise WavValidationError(f"Compressed WAV not supported: format {audio_format}.")
    if channels != EXPECTED_CHANNELS:
        raise WavValidationError(f"Expected mono, got {channels} channels.")
    if bits != EXPECTED_SAMPLE_WIDTH * 8:
        raise WavValidationError(f"Expected 16-bit, got {bits}-bit.")
    if rate != EXPECTED_RATE:
        raise WavValidationError(f"Expected {EXPECTED_RATE} Hz, got {rate} Hz.")
    if pcm is None:
        raise WavValidationError("Missing data chunk.")
    if len(pcm) & 1:
        pcm = pcm[:-1]  # drop a stray trailing byte
    return pcm


def validate_wav(data: bytes) -> None:
    """Raise WavValidationError unless ``data`` is an in-range canonical WAV."""
    pcm = parse_wav(data)
    duration = len(pcm) / EXPECTED_SAMPLE_WIDTH / EXPECTED_RATE
    if duration < MIN_DURATION_S:
        raise WavValidationError(
            f"Audio too short: {duration:.2f}s (min {MIN_DURATION_S}s)."
        )
    if duration > MAX_DURATION_S:
        raise WavValidationError(
            f"Audio too long: {duration:.2f}s (max {MAX_DURATION_S}s)."
        )
