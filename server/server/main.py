"""FastAPI app for the Cardputer STT server.

Endpoints:
    GET  /health      liveness + model status
    GET  /info        model / device / version
    POST /transcribe  Bearer auth; multipart WAV upload; returns text

Auth and WAV validation live in dedicated modules so they remain testable
in isolation.
"""

from __future__ import annotations

import asyncio
import logging
from contextlib import asynccontextmanager

from pathlib import Path

from fastapi import Depends, FastAPI, File, Form, HTTPException, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import HTMLResponse
from pydantic import BaseModel

from . import __version__
from .auth import bearer_auth_factory
from .config import ServerConfig
from .transcribe import Transcriber
from .wav import WavValidationError, validate_wav

logger = logging.getLogger(__name__)


class TranscriberProtocol:
    """Subset of Transcriber used by the app; lets tests inject fakes."""

    model_name: str
    device: str

    def transcribe(self, wav_bytes: bytes, language: str | None):  # pragma: no cover
        raise NotImplementedError


class TranscribeResponse(BaseModel):
    text: str
    language: str
    duration_ms: int
    model: str


class HealthResponse(BaseModel):
    status: str
    model_loaded: bool
    device: str


class InfoResponse(BaseModel):
    model: str
    device: str
    version: str


def create_app(
    config: ServerConfig,
    *,
    transcriber: TranscriberProtocol | None = None,
) -> FastAPI:
    """Build the FastAPI app.

    If ``transcriber`` is provided, it's used directly (tests inject fakes
    here to avoid loading the real model). Otherwise the real
    ``Transcriber`` is constructed during the lifespan event.
    """
    config.validate()
    state: dict = {"transcriber": transcriber, "lock": asyncio.Lock()}

    @asynccontextmanager
    async def lifespan(_: FastAPI):
        if state["transcriber"] is None:
            state["transcriber"] = Transcriber(
                model_name=config.model,
                device=config.device,
                compute_type=config.compute_type,
                vad_filter=config.vad_filter,
            )
        try:
            yield
        finally:
            # Only release if we created it ourselves; preserve injected ones
            # so tests can reuse the app for multiple requests.
            if transcriber is None:
                state["transcriber"] = None

    app = FastAPI(
        title="Cardputer STT Server",
        version=__version__,
        lifespan=lifespan,
    )

    if config.cors_origins:
        app.add_middleware(
            CORSMiddleware,
            allow_origins=config.cors_origins,
            allow_methods=["GET", "POST"],
            allow_headers=["*"],
        )

    require_token = bearer_auth_factory(config.token)

    @app.get("/provision", response_class=HTMLResponse)
    def provision() -> HTMLResponse:
        html = (Path(__file__).parent / "static" / "provision.html").read_text(
            encoding="utf-8"
        )
        return HTMLResponse(content=html)

    @app.get("/health", response_model=HealthResponse)
    def health() -> HealthResponse:
        t: TranscriberProtocol | None = state["transcriber"]
        return HealthResponse(
            status="ok",
            model_loaded=t is not None,
            device=t.device if t else "n/a",
        )

    @app.get("/info", response_model=InfoResponse)
    def info() -> InfoResponse:
        t: TranscriberProtocol | None = state["transcriber"]
        return InfoResponse(
            model=t.model_name if t else config.model,
            device=t.device if t else config.device,
            version=__version__,
        )

    @app.post(
        "/transcribe",
        response_model=TranscribeResponse,
        dependencies=[Depends(require_token)],
    )
    async def transcribe(
        audio: UploadFile = File(...),
        language: str = Form("auto"),
    ) -> TranscribeResponse:
        t: TranscriberProtocol | None = state["transcriber"]
        if t is None:
            raise HTTPException(status_code=503, detail="Model still loading.")

        wav_bytes = await audio.read()
        try:
            validate_wav(wav_bytes)
        except WavValidationError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

        # Serialise inference: faster-whisper isn't safe to call concurrently
        # on the same model instance.
        async with state["lock"]:
            result = await asyncio.to_thread(t.transcribe, wav_bytes, language)

        return TranscribeResponse(
            text=result.text,
            language=result.language,
            duration_ms=result.duration_ms,
            model=result.model,
        )

    return app
