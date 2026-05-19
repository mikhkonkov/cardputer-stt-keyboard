# CLAUDE.md — server

Guidance for Claude Code working under `server/`.

See the repo-root `../CLAUDE.md` for cross-cutting rules.

## Project

Local STT HTTP server. Accepts a WAV upload, transcribes via
`faster-whisper`, returns JSON `{ text, language, duration_ms, model }`.

Designed to run on the user's machine — no cloud, no telemetry.

## Stack

| Layer       | Choice                            |
|-------------|-----------------------------------|
| Runtime     | Python 3.11+                      |
| HTTP        | FastAPI + uvicorn                 |
| STT         | faster-whisper (CTranslate2)      |
| Upload      | python-multipart                  |
| Discovery   | zeroconf                          |
| Lint/format | ruff + black                      |
| Tests       | pytest                            |

## Endpoints

```
POST /transcribe   Bearer auth, multipart audio=WAV + language=str
GET  /health       liveness, model_loaded, device
GET  /info         model, device, version
```

WAV must be PCM 16-bit mono 16 kHz, length 0.3–30 s. Anything else → 400.

## Hard rules

1. **Bearer token is mandatory.** Empty / missing / mismatched → 401.
   Token comes from CLI flag or env. No default.
2. **Token ≥ 32 chars.** Refuse shorter at startup.
3. **No file write to disk** for received audio — keep in memory; log only
   metadata (RTF, duration, model). Avoid PII in logs.
4. **RTF in every transcription log line.** `(inference_seconds /
   audio_seconds)`. Lets the user gauge whether their hardware is enough.
5. **Cross-platform.** Win 10+, macOS 13+, Ubuntu 22.04+. No path
   assumptions. `pathlib.Path`, not `os.path` strings.

## Conventions

- Type hints on all public functions.
- Logging via stdlib `logging` configured at startup, JSON-friendly format.
- Pydantic models for request/response.
- `pytest` fixtures in `tests/conftest.py`.

## Run

```bash
python -m server --model small --device auto --token "$(openssl rand -hex 24)"
```

CLI options live in `server/config.py`.
