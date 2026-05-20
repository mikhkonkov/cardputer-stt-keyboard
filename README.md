<div align="center">

# Cardputer STT Keyboard

**Voice-driven BLE keyboard on M5Stack Cardputer + a local Whisper server.**

Hold a key, speak, release — your words are typed into any device over Bluetooth.
No cloud API. No subscriptions. Zero per-use cost.

![Platform](https://img.shields.io/badge/board-ESP32--S3-blue)
![Firmware](https://img.shields.io/badge/firmware-PlatformIO%20%2B%20Arduino-orange)
![Server](https://img.shields.io/badge/server-FastAPI%20%2B%20mlx--whisper-green)
![License](https://img.shields.io/badge/license-MIT-lightgrey)

</div>

---

## What it does

Hold `Space` on the Cardputer. The device records audio from its on-board I2S
mic, streams a WAV to your local Whisper server, gets the recognised text back,
and types it via BLE HID into your laptop or phone — straight into the focused
text field.

Speech recognition runs entirely on your own machine (Apple Silicon, Metal-accelerated),
so nothing leaves your network.

| Idle — push-to-talk ready | After transcription |
|---------------------------|---------------------|
| ![Cardputer idle screen](docs/img/device-idle.png) | ![Cardputer with transcribed text](docs/img/device-transcribed.png) |

## Architecture

```
┌─────────────────────┐    WiFi / HTTP          ┌──────────────────────┐
│  Cardputer          │  ─────────────────────► │  Local server        │
│  (ESP32-S3)         │   POST /transcribe      │  (macOS / Apple Si)  │
│                     │   (streamed WAV, 16 kHz)│                      │
│  • I2S mic          │                         │  • FastAPI           │
│  • PTT key          │  ◄───────────────────── │  • mlx-whisper       │
│  • LCD status       │   { "text": "..." }     │  • Metal (MLX)       │
│  • BLE HID          │                         │                      │
└─────────┬───────────┘                         └──────────────────────┘
          │ BLE HID Keyboard
          ▼
┌─────────────────────┐
│  Target host        │
│  (laptop / phone)   │
└─────────────────────┘
```

Audio is streamed over a chunked HTTP/1.1 multipart `POST` — the board has no
room to buffer a full clip, so PCM goes out as it is captured. Every request
carries a mandatory Bearer token.

## Components

| Directory                  | What                                                          |
|----------------------------|---------------------------------------------------------------|
| [`firmware/`](firmware/)   | Cardputer firmware — PlatformIO, Arduino-ESP32, C++17.        |
| [`server/`](server/)       | FastAPI + mlx-whisper — Python 3.11+, macOS / Apple Silicon.  |

## Quick start

### 1. Server

```sh
make srv-install                   # macOS (Apple Silicon) — creates .venv
make srv-run                       # starts the server (token from server/.env)
```

The auth token lives in `server/.env` (`CARDPUTER_STT_TOKEN`). Run
`make srv-url` to print the provisioning URL, transcribe URL and token.
Use the **same token** in the Cardputer config form, or the device gets a
401.

### 2. Firmware

```sh
make flash                         # PlatformIO + esptool, USB-C connection
```

On first boot, with no stored config, the device comes up in provisioning
mode — a BLE GATT setup service instead of the HID keyboard.

### 3. Provisioning

The device is configured over **Web Bluetooth** — no SoftAP, no IP entry,
no app install. The server hosts the provisioning page.

```sh
make srv-url                       # prints a click-through provisioning link
```

`make srv-url` prints a `http://localhost:<port>/provision?...` URL with the
transcribe URL and auth token pre-baked as query parameters. (It must be
`localhost`: Web Bluetooth only runs in a secure-context origin.)

1. Open the printed link in **Chrome or Edge** — desktop or Android. Web
   Bluetooth is required; Safari and Firefox do not support it.
2. Click **Connect to Cardputer** and pick the device from the system
   chooser. The Cardputer must be in provisioning mode (first boot, or
   after `make erase`).
3. The form is pre-filled with the server URL and token. Fill in the rest:
   WiFi SSID/password (2.4 GHz only), BLE device name, host-OS keyboard
   layout, and an optional layout-switch hotkey.
4. Click **Save & reboot**. The config is written to NVS over BLE, the
   device reboots into normal mode, and starts advertising as a keyboard.

The device re-enters provisioning mode automatically whenever its stored
WiFi or server config is missing — `make erase` followed by `make flash`
wipes NVS and forces a fresh setup.

### 4. Use

Pair the Cardputer (`Cardputer STT Keyboard` by default) with your host over
BLE. Open any text field. Hold `Space`, speak, release — the recognised text
lands in the focused field.

## Features

- Local Whisper server with Bearer-token authentication.
- mDNS service discovery (`_cardputer-stt._tcp.local.`) — no manual IP entry.
- BLE HID keyboard with Cyrillic support (JCUKEN layout for Windows and macOS).
- Web Bluetooth provisioning — configure over BLE from a Chromium browser.
- NVS-backed configuration; language / model switching on the fly.

## Troubleshooting

| Symptom                                  | Cause / fix                                                                 |
|-------------------------------------------|-----------------------------------------------------------------------------|
| Screen shows `Error (401) Invalid ... Bearer token` | Device token ≠ server token. Re-provision the device with the token from `server/.env`. Run `make srv-url` to print it. |
| `make srv-run` exits: `CARDPUTER_STT_TOKEN is not set` | No token in env or `server/.env`. `export CARDPUTER_STT_TOKEN="$(openssl rand -hex 24)"` (≥ 32 chars). |
| Device can't reach the server             | Both must share one WiFi subnet. Top-left of the screen shows the *device* IP — it should match the server's first three octets. |
| `WiFi --` in the top-left                 | Wrong SSID/password, or 5 GHz network. ESP32-S3 is 2.4 GHz only. Re-provision. |
| `BLE --` / host won't pair                | Remove any stale `Cardputer STT Keyboard` entry from the host's Bluetooth list, then pair again. macOS pairs it as a keyboard only with bonding enabled. |
| Server fails on import of `mlx_whisper`   | MLX is Apple-Silicon only. Needs an M1+ Mac on macOS 13+. |
| Typing is slow (~40 ms/char)              | Expected. BLE/WiFi share one radio; the conservative pacing avoids dropped characters. |
| Latin words inside Russian text garbled   | HID sends key positions, not glyphs. Set a layout-switch hotkey during provisioning, or dictate in one script. |

## Docs

[`SPEC.md`](SPEC.md) — full spec (Russian).

## License

MIT.
