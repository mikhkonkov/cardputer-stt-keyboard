"""mlx-whisper wrapper (Apple MLX, Metal).

The Transcriber loads the model once at process start and serves requests
synchronously. mlx-whisper holds per-process model state that is not safe
to call concurrently, so the route layer guards inference with an asyncio
lock and dispatches it to a worker thread.

Optional silero-vad preprocessing trims silence before passing audio to
mlx-whisper, which has no built-in VAD.
"""

from __future__ import annotations

import logging
import time
from dataclasses import dataclass

import numpy as np

from .wav import parse_wav

logger = logging.getLogger(__name__)

SAMPLE_RATE = 16000

# Short CLI alias -> Hugging Face repo on mlx-community.
_MODEL_REPOS: dict[str, str] = {
    "tiny": "mlx-community/whisper-tiny",
    "base": "mlx-community/whisper-base",
    "small": "mlx-community/whisper-small",
    "medium": "mlx-community/whisper-medium",
    "large-v3": "mlx-community/whisper-large-v3",
    "large-v3-turbo": "mlx-community/whisper-large-v3-turbo",
    "large-v3-turbo-q4": "mlx-community/whisper-large-v3-turbo-q4",
}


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
        vad_filter: bool,
    ) -> None:
        import mlx_whisper  # lazy: heavy import
        from mlx_whisper.load_models import load_model

        if model_name not in _MODEL_REPOS:
            raise ValueError(
                f"Unknown model '{model_name}'. Choices: {sorted(_MODEL_REPOS)}"
            )
        self._model_name = model_name
        self._repo = _MODEL_REPOS[model_name]
        self._device = "metal"
        self._vad_filter = vad_filter
        self._mlx = mlx_whisper

        logger.info("Loading mlx-whisper model repo=%s", self._repo)
        load_model(self._repo)
        logger.info("Model loaded.")

        self._vad_model = None
        self._vad_get_ts = None
        if vad_filter:
            from silero_vad import get_speech_timestamps, load_silero_vad

            logger.info("Loading silero-vad")
            self._vad_model = load_silero_vad()
            self._vad_get_ts = get_speech_timestamps
            logger.info("silero-vad loaded.")

    @property
    def model_name(self) -> str:
        return self._model_name

    @property
    def device(self) -> str:
        return self._device

    def warmup(self) -> None:
        """Run inference once on silence so the first real request is fast.

        mlx-whisper compiles its Metal kernels lazily on the first call;
        doing it at startup keeps cold-start latency off the user path.
        """
        started = time.perf_counter()
        silence = np.zeros(SAMPLE_RATE, dtype=np.float32)
        self._mlx.transcribe(
            silence,
            path_or_hf_repo=self._repo,
            language="ru",
            condition_on_previous_text=False,
            temperature=0.0,
        )
        logger.info("Warmup done in %d ms", int((time.perf_counter() - started) * 1000))

    def transcribe(self, wav_bytes: bytes, language: str | None) -> TranscriptionResult:
        audio = _wav_bytes_to_float32(wav_bytes)
        audio_seconds = len(audio) / float(SAMPLE_RATE)
        if language == "auto":
            language = None

        if self._vad_model is not None:
            audio = _apply_vad(self._vad_model, self._vad_get_ts, audio)
            if audio.size == 0:
                logger.info("VAD discarded entire clip; returning empty text.")
                return TranscriptionResult(
                    text="",
                    language=language or "",
                    duration_ms=int(audio_seconds * 1000),
                    inference_ms=0,
                    model=self._model_name,
                )

        started = time.perf_counter()
        result = self._mlx.transcribe(
            audio,
            path_or_hf_repo=self._repo,
            language=language,
            # Push-to-talk clips are independent; skip the prior-text decode
            # pass and the low-confidence temperature fallback retries.
            condition_on_previous_text=False,
            temperature=0.0,
        )
        inference_seconds = time.perf_counter() - started

        text = str(result.get("text", "")).strip()
        detected_language = str(result.get("language", language or ""))

        out = TranscriptionResult(
            text=text,
            language=detected_language,
            duration_ms=int(audio_seconds * 1000),
            inference_ms=int(inference_seconds * 1000),
            model=self._model_name,
        )
        logger.info(
            "transcribe duration_ms=%d inference_ms=%d rtf=%.2f language=%s len=%d",
            out.duration_ms,
            out.inference_ms,
            out.rtf,
            out.language,
            len(out.text),
        )
        return out


def _wav_bytes_to_float32(wav_bytes: bytes) -> np.ndarray:
    """Decode 16-bit PCM mono WAV to a float32 numpy array in [-1, 1].

    Uses ``parse_wav`` rather than the stdlib ``wave`` module so a streamed
    clip with a placeholder ``data`` chunk size still decodes.
    """
    raw = parse_wav(wav_bytes)
    pcm = np.frombuffer(raw, dtype=np.int16)
    return pcm.astype(np.float32) / 32768.0


def _apply_vad(model, get_speech_timestamps, audio: np.ndarray) -> np.ndarray:
    """Concatenate the speech regions silero-vad identified in the audio."""
    import torch

    audio_t = torch.from_numpy(audio)
    timestamps = get_speech_timestamps(audio_t, model, sampling_rate=SAMPLE_RATE)
    if not timestamps:
        return np.empty(0, dtype=np.float32)
    return np.concatenate([audio[ts["start"]: ts["end"]] for ts in timestamps])
