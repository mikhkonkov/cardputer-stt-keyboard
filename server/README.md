# Cardputer STT — local Whisper server

> Локальный сервер распознавания речи для Cardputer STT Keyboard.
> Local speech-recognition server for the Cardputer STT Keyboard.

Slim FastAPI service: принимает WAV по HTTP, возвращает JSON с распознанным
текстом. Под капотом — `faster-whisper` (CTranslate2). Auth по Bearer-токену.
Discovery через mDNS.

Slim FastAPI service: accepts a WAV upload, returns JSON with the recognised
text. Backed by `faster-whisper` (CTranslate2). Bearer-token auth. mDNS
discovery.

---

## Requirements / Требования

- Python **3.11**, 3.12, or 3.13 (3.14 not yet supported by `faster-whisper`).
- ~2 GB free disk for the `small` model on first download.
- CUDA-capable GPU is optional — server falls back to CPU+int8 with a warning.

---

## Install

### Linux / macOS

```sh
cd server
./install.sh
```

The script creates `.venv/`, upgrades pip, and installs the package with dev
extras.

### Windows (PowerShell)

```powershell
cd server
.\install.ps1
```

If you see `running scripts is disabled on this system`, run PowerShell as
admin and execute `Set-ExecutionPolicy RemoteSigned -Scope CurrentUser`.

### Manual

```sh
cd server
python3.11 -m venv .venv
source .venv/bin/activate           # or .venv\Scripts\Activate.ps1 on Windows
pip install -e ".[dev]"
```

---

## Run

```sh
source .venv/bin/activate
python -m server \
    --token "$(openssl rand -hex 24)" \
    --model small \
    --device auto
```

| Flag             | Default     | What it does                                          |
|------------------|-------------|-------------------------------------------------------|
| `--token`        | (required)  | Bearer token. Must be ≥ 32 chars.                     |
| `--model`        | `small`     | `tiny` / `base` / `small` / `medium` / `large-v3`.    |
| `--device`       | `auto`      | `auto` / `cpu` / `cuda`. (Metal is not supported by CTranslate2 — falls back to CPU+int8.) |
| `--compute-type` | auto        | `int8` / `int8_float16` / `float16` / `float32`.      |
| `--host`         | `0.0.0.0`   | Bind address.                                         |
| `--port`         | `9000`      | TCP port.                                             |
| `--no-vad`       | (off)       | Disable faster-whisper's VAD silence trimmer.         |
| `--no-mdns`      | (off)       | Disable mDNS service announce.                        |
| `--config`       | —           | Path to a YAML file. CLI flags override YAML keys.    |
| `--log-level`    | `info`      | `debug` / `info` / `warning` / `error`.               |

You can also set `CARDPUTER_STT_TOKEN=...` instead of `--token`.

Example YAML config:

```yaml
model: medium
device: cuda
compute_type: float16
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
      "model": "small"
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
# macOS
dns-sd -B _cardputer-stt._tcp .

# Linux (avahi-utils)
avahi-browse -t _cardputer-stt._tcp
```

---

## Logs

Every transcription line includes Real-Time Factor (RTF =
`inference_seconds / audio_seconds`):

```
2026-05-19 16:42:10 INFO server.transcribe :: transcribe duration_ms=1820 inference_ms=540 rtf=0.30 language=ru len=42
```

RTF < 1.0 means faster than real-time. If your RTF stays above 1.0, switch
to a smaller model or enable GPU.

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
tests don't need to download a Whisper model.

---

## Service install (optional)

The TZ flags these as optional / out-of-scope for v1, but examples:

- **systemd**: a unit at `/etc/systemd/system/cardputer-stt.service`
  with `ExecStart=/path/to/.venv/bin/python -m server --token ...`.
- **launchd** (macOS): a plist in `~/Library/LaunchAgents/`.
- **Windows**: wrap with [NSSM](https://nssm.cc/) or run a Scheduled Task.

These aren't shipped — add them on the host that runs the server.

---

## Troubleshooting

- **401 on every request**: the firmware's stored token doesn't match the
  server's `--token`. Re-run the AP config form on the device.
- **400 "wrong rate"**: firmware sent a non-16 kHz WAV — check the I2S
  config in `firmware/include/config.h`.
- **CUDA not detected** on Windows: `install.ps1` falls back to CPU+int8
  automatically; you can force it with `--device cuda --compute-type float16`
  once you've installed the CUDA runtime separately.
- **`zeroconf` Permission denied** on Linux: ensure UDP port 5353 isn't
  blocked by the firewall.

---

## License

MIT.
