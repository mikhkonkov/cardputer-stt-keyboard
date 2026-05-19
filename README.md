# Cardputer STT Keyboard

> Голосовая BLE-клавиатура на базе M5Stack Cardputer ADV + локальный Whisper.
> Voice-driven BLE keyboard on M5Stack Cardputer ADV with a local Whisper server.

Удерживаете `Space` на Cardputer — устройство пишет звук с встроенного
I2S-микрофона, отправляет WAV на ваш локальный сервер, получает текст и
печатает его как BLE HID-клавиатура на ноутбуке или телефоне. Никаких облачных
API, никаких подписок.

Hold `Space` on the Cardputer — the device records audio from the on-board I2S
mic, POSTs a WAV to your local server, gets the recognised text back, and types
it via BLE HID into your laptop / phone. No cloud API, no subscriptions.

---

## Архитектура / Architecture

```
┌─────────────────────┐    WiFi / HTTPS         ┌──────────────────────┐
│  Cardputer ADV      │  ─────────────────────► │  Local server        │
│  (ESP32-S3)         │   POST /transcribe       │  (PC / Mac / Linux)  │
│                     │   (WAV, 16 kHz)          │                      │
│  • I2S mic          │                          │  • FastAPI           │
│  • PTT key          │  ◄─────────────────────  │  • faster-whisper    │
│  • LCD status       │   { "text": "..." }      │  • CUDA / Metal / CPU│
│  • BLE HID          │                          │                      │
└─────────┬───────────┘                          └──────────────────────┘
          │ BLE HID Keyboard
          ▼
┌─────────────────────┐
│  Target host        │
│  (laptop / phone)   │
└─────────────────────┘
```

## Компоненты / Components

- [`firmware/`](firmware/) — прошивка для Cardputer ADV (PlatformIO, Arduino-ESP32).
- [`server/`](server/) — FastAPI + faster-whisper (Python 3.11+, кроссплатформенно).
- [`docs/`](docs/) — flashing, server setup, RU-layout tables, troubleshooting.

## Quick start

### 1. Server

```sh
cd server
./install.sh                       # Linux / macOS
# install.ps1 для Windows
python -m server --token "$(openssl rand -hex 24)" --model small
```

The server prints its URL and token on first run. Note them down.

### 2. Firmware

```sh
cd firmware
make flash                         # PlatformIO + esptool, USB-C connection
```

On first boot the device starts an AP `Cardputer-STT-Setup`. Connect to it,
open `http://192.168.4.1`, fill in the form (WiFi SSID/pass, server URL,
token, BLE name, target OS layout), and reboot.

### 3. Use

Pair the Cardputer (`Cardputer STT Keyboard` by default) with your host over
BLE. Open any text field. Hold `Space`, speak, release. The recognised text is
typed into the focused field.

---

## Что внутри / What's in the box

- Локальный Whisper-сервер с авторизацией по Bearer-токену.
- mDNS-discovery сервиса (`_cardputer-stt._tcp.local.`).
- BLE HID-клавиатура с поддержкой кириллицы (раскладка JCUKEN для Windows и macOS).
- Web-форма настройки на AP-режиме устройства.
- Конфигурация через NVS, переключение языка/модели на лету.

---

## Документация / Docs

| Файл / File                               | Описание                                       |
|-------------------------------------------|------------------------------------------------|
| [`docs/architecture.md`](docs/architecture.md)         | Детальная архитектура                          |
| [`docs/flashing.md`](docs/flashing.md)                 | Прошивка Cardputer ADV                         |
| [`docs/server-setup.md`](docs/server-setup.md)         | Установка сервера на Win / macOS / Linux       |
| [`docs/ru-layout.md`](docs/ru-layout.md)               | Таблицы HID-кодов для русской раскладки        |
| [`docs/troubleshooting.md`](docs/troubleshooting.md)   | Частые проблемы                                |
| [`tz.md`](tz.md)                                       | Полное ТЗ (ru)                                 |

---

## License

MIT.
