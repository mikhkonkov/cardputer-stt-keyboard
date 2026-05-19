"""faster-whisper wrapper.

The Transcriber loads the model once at process start and serves requests
synchronously (faster-whisper is not thread-safe across the same model
instance; we run inference inside a worker thread per request — single
in-flight transcription guarded by an asyncio lock at the route layer).
"""

from __future__ import annotations

import io
import logging
import time
import wave
from dataclasses import dataclass

# faster_whisper is imported lazily inside Transcriber.__init__ so that
# unit tests using a FakeTranscriber don't need the heavy dep.

logger = logging.getLogger(__name__)


@dataclass(frozen=True)
class TranscriptionResult:
    text: str
    language: str
    duration_ms: int
    inference_ms: int
    model: str

    @property
    def rtf(self) -> float:
        if self.duration_ms == 0:
            return 0.0
        return self.inference_ms / self.duration_ms


class Transcriber:
    def __init__(
        self,
        *,
        model_name: str,
        device: str,
        compute_type: str | None,
        vad_filter: bool,
    ) -> None:
        from faster_whisper import WhisperModel  # lazy: heavy import

        resolved_device, resolved_compute = _resolve_device(device, compute_type)
        logger.info(
            "Loading faster-whisper model=%s device=%s compute=%s",
            model_name,
            resolved_device,
            resolved_compute,
        )
        self._model_name = model_name
        self._device = resolved_device
        self._compute_type = resolved_compute
        self._vad_filter = vad_filter
        self._model = WhisperModel(
            model_name,
            device=resolved_device,
            compute_type=resolved_compute,
        )
        logger.info("Model loaded.")

    @property
    def model_name(self) -> str:
        return self._model_name

    @property
    def device(self) -> str:
        return self._device

    def transcribe(self, wav_bytes: bytes, language: str | None) -> TranscriptionResult:
        audio_seconds = _wav_duration_seconds(wav_bytes)
        if language == "auto":
            language = None

        # DEBUG: dump every uploaded WAV to /tmp so we can inspect what the
        # chip is actually sending when VAD keeps removing the whole clip.
        import os, pathlib  # noqa: PLC0415
        debug_dir = pathlib.Path("/tmp/cardputer-wav")
        debug_dir.mkdir(parents=True, exist_ok=True)
        debug_path = debug_dir / f"{int(time.time() * 1000)}.wav"
        debug_path.write_bytes(wav_bytes)
        stats = _wav_stats(wav_bytes)
        logger.info(
            "wav debug path=%s bytes=%d peak=%d rms=%.1f mean=%.1f",
            debug_path, len(wav_bytes), stats["peak"], stats["rms"], stats["mean"],
        )

        started = time.perf_counter()
        segments, info = self._model.transcribe(
            io.BytesIO(wav_bytes),
            language=language,
            vad_filter=False,  # DEBUG: bypass VAD to see raw whisper output
            beam_size=5,
        )
        text = "".join(seg.text for seg in segments).strip()
        inference_seconds = time.perf_counter() - started

        result = TranscriptionResult(
            text=text,
            language=info.language,
            duration_ms=int(audio_seconds * 1000),
            inference_ms=int(inference_seconds * 1000),
            model=self._model_name,
        )
        logger.info(
            "transcribe duration_ms=%d inference_ms=%d rtf=%.2f language=%s len=%d",
            result.duration_ms,
            result.inference_ms,
            result.rtf,
            result.language,
            len(result.text),
        )
        return result


def _wav_duration_seconds(wav_bytes: bytes) -> float:
    with wave.open(io.BytesIO(wav_bytes), "rb") as wav:
        frames = wav.getnframes()
        rate = wav.getframerate()
        return frames / float(rate) if rate else 0.0


def _wav_stats(wav_bytes: bytes) -> dict:
    """Quick PCM stats so we can tell silence from real audio from garbage."""
    import struct  # noqa: PLC0415
    with wave.open(io.BytesIO(wav_bytes), "rb") as wav:
        n = wav.getnframes()
        raw = wav.readframes(n)
    if not raw:
        return {"peak": 0, "rms": 0.0, "mean": 0.0, "samples": 0}
    samples = struct.unpack(f"<{len(raw)//2}h", raw)
    peak = max(abs(s) for s in samples)
    mean = sum(samples) / len(samples)
    rms = (sum(s * s for s in samples) / len(samples)) ** 0.5
    return {"peak": peak, "rms": rms, "mean": mean, "samples": len(samples)}


def _resolve_device(device: str, compute_type: str | None) -> tuple[str, str]:
    """Map 'auto' to the best available backend, pick a sensible compute type."""
    if device == "auto":
        try:
            import torch  # noqa: F401  (optional dep, used only for detection)

            import torch as _torch

            if _torch.cuda.is_available():
                return "cuda", compute_type or "float16"
            if getattr(_torch.backends, "mps", None) and _torch.backends.mps.is_available():
                return "cpu", compute_type or "int8"  # CT2 has no MPS backend yet
        except ImportError:
            pass
        return "cpu", compute_type or "int8"

    if device == "metal":
        # CTranslate2 has no Metal backend; we fall back to CPU+int8 with a warning.
        logger.warning("Metal not supported by CTranslate2; falling back to CPU+int8.")
        return "cpu", compute_type or "int8"

    if device == "cuda":
        return "cuda", compute_type or "float16"

    return "cpu", compute_type or "int8"
