# Cardputer STT — local Whisper server

> Локальный сервер распознавания речи для Cardputer STT Keyboard.
> Local speech-recognition server for the Cardputer STT Keyboard.

Slim FastAPI service: принимает WAV по HTTP, возвращает JSON с распознанным
текстом. Под капотом — `mlx-whisper` (Apple MLX, Metal). Auth по Bearer-токену.
Discovery через mDNS.

Slim FastAPI service: accepts a WAV upload, returns JSON with the recognised
text. Backed by `mlx-whisper` (Apple MLX, Metal). Bearer-token auth. mDNS
discovery.

---

## Requirements / Требования

- **macOS 13+ on Apple Silicon** (M1/M2/M3/M4). MLX is Apple-only.
- Python **3.11**, 3.12, or 3.13.
- ~500 MB free disk for the default `large-v3-turbo-q4` model on first
  download (cached under `~/.cache/huggingface/`).

---

## Install

```sh
cd server
./install.sh
```

The script creates `.venv/`, upgrades pip, and installs the package with dev
extras (`mlx-whisper`, `silero-vad`, `numpy`, FastAPI stack).

### Manual

```sh
cd server
python3.11 -m venv .venv
source .venv/bin/activate
pip install -e ".[dev]"
```

---

## Run

```sh
source .venv/bin/activate
python -m server \
    --token "$(openssl rand -hex 24)" \
    --model large-v3-turbo-q4
```

| Flag             | Default              | What it does                                          |
|------------------|----------------------|-------------------------------------------------------|
| `--token`        | (required)           | Bearer token. Must be ≥ 32 chars.                     |
| `--model`        | `large-v3-turbo-q4`  | `tiny` / `base` / `small` / `medium` / `large-v3` / `large-v3-turbo` / `large-v3-turbo-q4`. |
| `--host`         | `0.0.0.0`            | Bind address.                                         |
| `--port`         | `9000`               | TCP port.                                             |
| `--no-vad`       | (off)                | Disable silero-vad silence pre-filter.                |
| `--no-mdns`      | (off)                | Disable mDNS service announce.                        |
| `--config`       | —                    | Path to a YAML file. CLI flags override YAML keys.    |
| `--log-level`    | `info`               | `debug` / `info` / `warning` / `error`.               |

Model runs on Metal automatically — no `--device` flag is needed (and none
is accepted; MLX is Apple-only).

You can also set `CARDPUTER_STT_TOKEN=...` instead of `--token`.

Example YAML config:

```yaml
model: large-v3-turbo-q4
token: "32-char-or-longer-token-here-abcdef"
port: 9000
vad_filter: true
mdns: true
```

---

## API

```
GET  /health           liveness + model status; no auth
GET  /info             model / device / version; no auth
POST /transcribe       Bearer-auth; multipart upload
```

### `POST /transcribe`

```
Headers:
    Authorization: Bearer <token>

Body: multipart/form-data
    audio:    WAV file (PCM 16-bit mono 16 kHz, 0.3–30 s)
    language: "ru" | "en" | "auto"     (optional; default "auto")

Response 200:
    {
      "text": "распознанный текст",
      "language": "ru",
      "duration_ms": 1234,
      "model": "large-v3-turbo-q4"
    }

Errors:
    401  invalid or missing Bearer token
    400  WAV failed validation (wrong rate, channels, bit-depth, or length)
    503  model still loading (very brief window after startup)
```

### Curl smoke test

```sh
curl -sS \
    -H "Authorization: Bearer $TOKEN" \
    -F "audio=@sample.wav;type=audio/wav" \
    -F "language=ru" \
    http://localhost:9000/transcribe
```

---

## mDNS

When `mdns: true` (default), the server publishes:

```
service type: _cardputer-stt._tcp.local.
service name: Cardputer STT <hostname>._cardputer-stt._tcp.local.
TXT records : version=<x>, path=/transcribe
```

The Cardputer firmware (stage 4.3) uses this to auto-discover the server. To
test from your laptop:

```sh
dns-sd -B _cardputer-stt._tcp .
```

---

## Logs

Every transcription line includes Real-Time Factor (RTF =
`inference_seconds / audio_seconds`):

```
2026-05-20 16:42:10 INFO server.transcribe :: transcribe duration_ms=1820 inference_ms=180 rtf=0.10 language=ru len=42
```

RTF < 1.0 means faster than real-time. On Apple Silicon with
`large-v3-turbo-q4` you should see RTF ~ 0.1–0.2.

---

## Development

```sh
source .venv/bin/activate
ruff check .
black --check .
pytest
```

CI runs the same trio on every push to `server/**` — see
`.github/workflows/server-ci.yml`.

The fake transcriber in `tests/conftest.py` mimics the real interface, so
tests don't need to download a Whisper model or have MLX installed.

---

## Service install (optional)

The spec (`SPEC.md`) flags these as optional / out-of-scope for v1, but example:

- **launchd** (macOS): a plist in `~/Library/LaunchAgents/` with
  `ProgramArguments` pointing at `.venv/bin/python -m server --token ...`.

Not shipped — add it on the host that runs the server.

---

## Troubleshooting

- **401 on every request**: the firmware's stored token doesn't match the
  server's `--token`. Re-run the AP config form on the device.
- **400 "wrong rate"**: firmware sent a non-16 kHz WAV — check the I2S
  config in `firmware/include/config.h`.
- **`mlx` import error**: you're not on Apple Silicon. MLX is macOS-only.
- **`zeroconf` Permission denied**: ensure UDP port 5353 isn't blocked by
  the firewall (System Settings → Network → Firewall).

---

## License

MIT.
