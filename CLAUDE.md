# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Project

**Cardputer STT Keyboard** — M5Stack Cardputer ADV (ESP32-S3) acts as a BLE
HID keyboard that records voice (push-to-talk), POSTs WAV to a local
mlx-whisper server, and types the recognised text into the host via BLE.

Local STT server eliminates cloud dependence and gives zero per-use cost.

Two independent components:

- `firmware/` — PlatformIO project, Arduino-ESP32, C++17.
- `server/`   — Python 3.11+ on macOS / Apple Silicon, FastAPI + mlx-whisper.

See `SPEC.md` for the full spec (Russian).

## Stack

| Component | Choice                                        | Why                                 |
|-----------|-----------------------------------------------|-------------------------------------|
| Firmware  | PlatformIO + Arduino-ESP32 + M5Cardputer      | Cardputer-native ecosystem          |
| BLE HID   | NimBLE-Arduino                                | Lower RAM than ESP32-BLE-Keyboard   |
| Server    | FastAPI + uvicorn                             | Async, simple, typed                |
| STT       | mlx-whisper (Apple MLX, Metal)                | Native Apple-Silicon inference, ~5x faster than faster-whisper on CPU |
| Discovery | zeroconf (`_cardputer-stt._tcp.local.`)       | No manual IP entry                  |

## Hard rules

1. **No layer-jumping.** UI never knows HTTP. Audio never knows BLE. Layout
   tables never know about transports. One concern per directory.
2. **Tunable constants live in `firmware/include/config.h`** (firmware) and
   `server/server/config.py` (server). Don't sprinkle magic numbers.
3. **No emojis in source.** Comments only for non-obvious WHY.
4. **WiFi TX and BLE TX never overlap.** State machine phases: record →
   POST → recv → BLE print. See `SPEC.md` § 10.
5. **I2S pins come from M5Stack official docs, not guesses.** Cite the source
   in `firmware/include/config.h`.
6. **Auth token is mandatory** end-to-end. ≥ 32 chars. Empty token = 401.
7. **Bilingual docs.** README.md root + each component README has ru and en
   sections.

## Audio streaming protocol

Audio is streamed firmware -> server over a **chunked HTTP/1.1 multipart POST**
(`POST /transcribe`). No UDP, no WebSocket.

- **Why HTTP over UDP:** push-to-talk STT needs full audio integrity (a lost
  PCM chunk corrupts the transcript) and a request/response model (server
  returns the recognised text). TCP gives reliable, ordered delivery for free;
  HTTP carries Bearer auth and reuses the existing FastAPI server.
- **Why streamed (chunked):** the board has no PSRAM and cannot buffer a 30 s
  clip. `Transfer-Encoding: chunked` sends PCM as it is captured.
- **Flow:** `SttClient::begin()` opens the request + multipart prelude +
  streaming WAV header; `writePcm()` sends PCM as HTTP chunks; `finish()`
  sends the multipart epilogue + `0\r\n\r\n` terminator.
- **Streaming WAV header:** RIFF + `data` chunk sizes are written as
  `0xFFFFFFFF` placeholders (length unknown up front). Server (`server/wav.py`)
  walks RIFF chunks and recomputes real length from the byte count.

## Repo layout

```
.
├── README.md                          # bilingual ru/en
├── CLAUDE.md                          # this file
├── SPEC.md                            # full spec (ru)
├── docs/
│   ├── architecture.md
│   ├── flashing.md
│   ├── server-setup.md
│   ├── ru-layout.md                   # HID code tables for cyrillic
│   └── troubleshooting.md
├── firmware/
│   ├── CLAUDE.md
│   ├── platformio.ini
│   ├── Makefile
│   ├── include/config.h
│   ├── src/
│   │   ├── main.cpp
│   │   ├── app/                       # App owner + state machine
│   │   ├── audio/                     # I2S mic, ring buffer, WAV
│   │   ├── net/                       # WiFi, HTTP multipart client
│   │   ├── ble/                       # NimBLE HID keyboard
│   │   ├── layout/                    # US, RU JCUKEN (Win/Mac)
│   │   ├── config/                    # NVS store, AP config web form
│   │   ├── ui/                        # Screens, Theme
│   │   └── input/                     # Cardputer key polling, PTT
│   └── data/                          # HTML for config web form
└── server/
    ├── CLAUDE.md
    ├── pyproject.toml
    ├── server/
    │   ├── main.py                    # FastAPI app
    │   ├── transcribe.py              # mlx-whisper wrapper
    │   ├── auth.py
    │   ├── mdns.py
    │   └── config.py
    ├── tests/
    └── install.sh
```

## Build / run

| Component | Command                                        |
|-----------|------------------------------------------------|
| Firmware  | `cd firmware && make flash` (PlatformIO)       |
| Server    | `cd server && ./install.sh && python -m server --token <secret>` |

See per-component README for full instructions.

## Don't

- Don't track `firmware/.pio/`, `server/.venv/`, `.codegraphcontext/`.
- Don't pass `--no-verify` or skip CI hooks.
- Don't bypass the Bearer-token auth in any code path.
- Don't activate BLE transmit while WiFi is uploading audio.
- Don't add abstractions beyond what the task requires.

## Conventions

- C++17 (`gnu++17`). Namespaces match directory: `app::`, `audio::`, `net::`,
  `ble::`, `layout::`, `ui::`, `input::`, `config::`.
- Python: ruff + black. Type hints everywhere on public surfaces.
- Filenames: PascalCase for class units (`HidKeyboard.cpp`), snake_case for
  data tables (`ru_jcuken_win.cpp`).
