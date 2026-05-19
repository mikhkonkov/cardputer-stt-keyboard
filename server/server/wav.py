"""Strict WAV validation for incoming uploads.

Rejects anything that isn't:
    - RIFF/WAVE container
    - PCM (format code 1)
    - 16 kHz sample rate
    - mono (1 channel)
    - 16-bit samples
    - duration in [0.3 s, 30 s]

Validation is the single boundary check: downstream code trusts the bytes.
"""

from __future__ import annotations

import io
import wave

EXPECTED_RATE = 16000
EXPECTED_CHANNELS = 1
EXPECTED_SAMPLE_WIDTH = 2  # 16-bit
MIN_DURATION_S = 0.3
MAX_DURATION_S = 30.0


class WavValidationError(ValueError):
    """Raised when an upload isn't a valid PCM 16-bit mono 16 kHz WAV in range."""


def validate_wav(data: bytes) -> None:
    if len(data) < 44:
        raise WavValidationError("Payload too small to be a WAV file.")

    try:
        with wave.open(io.BytesIO(data), "rb") as wav:
            channels = wav.getnchannels()
            sample_width = wav.getsampwidth()
            rate = wav.getframerate()
            frames = wav.getnframes()
            comp = wav.getcomptype()
    except wave.Error as exc:
        raise WavValidationError(f"Not a valid WAV file: {exc}") from exc

    if comp != "NONE":
        raise WavValidationError(f"Compressed WAV not supported: {comp}.")
    if channels != EXPECTED_CHANNELS:
        raise WavValidationError(f"Expected mono, got {channels} channels.")
    if sample_width != EXPECTED_SAMPLE_WIDTH:
        raise WavValidationError(f"Expected 16-bit, got {sample_width * 8}-bit.")
    if rate != EXPECTED_RATE:
        raise WavValidationError(f"Expected {EXPECTED_RATE} Hz, got {rate} Hz.")

    duration = frames / float(rate) if rate else 0.0
    if duration < MIN_DURATION_S:
        raise WavValidationError(
            f"Audio too short: {duration:.2f}s (min {MIN_DURATION_S}s)."
        )
    if duration > MAX_DURATION_S:
        raise WavValidationError(
            f"Audio too long: {duration:.2f}s (max {MAX_DURATION_S}s)."
        )
