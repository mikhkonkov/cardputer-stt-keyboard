# CLAUDE.md — server

Guidance for Claude Code working under `server/`.

See the repo-root `../CLAUDE.md` for cross-cutting rules.

## Project

Local STT HTTP server. Accepts a WAV upload, transcribes via
`mlx-whisper`, returns JSON `{ text, language, duration_ms, model }`.

Designed to run on the user's macOS machine — no cloud, no telemetry.

`mlx-whisper` has no built-in VAD: `silero-vad` runs as a separate
preprocessing step in `transcribe.py` (gated by `vad_filter` / `--no-vad`).
Default model is `large-v3-turbo-q4`. No `--device` flag — MLX always uses
Metal on Apple Silicon.

The PSRAM-less firmware streams audio over a chunked HTTP request and
writes a WAV header with placeholder (0xFFFFFFFF) RIFF/`data` chunk sizes
because it cannot know the length up front. `wav.py:parse_wav` walks the
RIFF chunk list and recomputes the real PCM length from the byte count
rather than trusting declared sizes — do not switch back to the stdlib
`wave` module, it chokes on the placeholder header.

## Stack

| Layer       | Choice                            |
|-------------|-----------------------------------|
| Runtime     | Python 3.11+ on macOS / Apple Silicon |
| HTTP        | FastAPI + uvicorn                 |
| STT         | mlx-whisper (Apple MLX, Metal)    |
| VAD         | silero-vad                        |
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
5. **macOS-only.** Apple Silicon required (MLX is Metal-only). No
   Windows / Linux compatibility. Use `pathlib.Path`, not `os.path` strings.

## Conventions

- Type hints on all public functions.
- Logging via stdlib `logging` configured at startup, JSON-friendly format.
- Pydantic models for request/response.
- `pytest` fixtures in `tests/conftest.py`.

## Run

```bash
python -m server --model large-v3-turbo-q4 --token "$(openssl rand -hex 24)"
```

CLI options live in `server/config.py`.
