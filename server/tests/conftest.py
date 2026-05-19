"""Shared test fixtures.

The real ``Transcriber`` loads a multi-hundred-MB Whisper model which is
unacceptable in CI. ``FakeTranscriber`` mimics the public interface so we
can exercise the FastAPI surface independently from the STT engine.
"""

from __future__ import annotations

import io
import math
import struct
import wave
from dataclasses import dataclass

import pytest
from fastapi.testclient import TestClient

from server.config import ServerConfig
from server.main import create_app
from server.transcribe import TranscriptionResult

TEST_TOKEN = "x" * 32  # min length per ServerConfig.validate()


@dataclass
class FakeTranscriber:
    model_name: str = "tiny"
    device: str = "metal"
    canned_text: str = "привет, это тест"
    canned_language: str = "ru"

    def transcribe(self, wav_bytes: bytes, language: str | None) -> TranscriptionResult:
        # Compute the duration from the WAV header so duration_ms is realistic.
        with wave.open(io.BytesIO(wav_bytes), "rb") as w:
            frames = w.getnframes()
            rate = w.getframerate()
        duration_ms = int((frames / float(rate)) * 1000)
        return TranscriptionResult(
            text=self.canned_text,
            language=language if language and language != "auto" else self.canned_language,
            duration_ms=duration_ms,
            inference_ms=10,
            model=self.model_name,
        )


def _build_wav(
    duration_s: float = 1.0,
    rate: int = 16000,
    channels: int = 1,
    sample_width: int = 2,
    tone_hz: float | None = 440.0,
) -> bytes:
    n_frames = int(duration_s * rate)
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(sample_width)
        w.setframerate(rate)
        if tone_hz is None:
            w.writeframes(b"\x00\x00" * n_frames * channels)
        else:
            amp = 0.2 * (2 ** (sample_width * 8 - 1) - 1)
            samples = bytearray()
            for n in range(n_frames):
                v = int(amp * math.sin(2 * math.pi * tone_hz * n / rate))
                packed = struct.pack("<h", v)
                samples.extend(packed * channels)
            w.writeframes(bytes(samples))
    return buf.getvalue()


@pytest.fixture
def make_wav():
    """Return a builder so tests can request specific shapes."""
    return _build_wav


@pytest.fixture
def valid_wav(make_wav) -> bytes:
    return make_wav(duration_s=1.0)


@pytest.fixture
def fake_transcriber() -> FakeTranscriber:
    return FakeTranscriber()


@pytest.fixture
def config() -> ServerConfig:
    return ServerConfig(token=TEST_TOKEN, mdns=False)


@pytest.fixture
def client(config, fake_transcriber):
    app = create_app(config, transcriber=fake_transcriber)
    with TestClient(app) as c:
        yield c
