# CLAUDE.md — firmware

Guidance for Claude Code working under `firmware/`.

See the repo-root `../CLAUDE.md` for cross-cutting rules.

## Project

PlatformIO firmware for **M5Stack Cardputer ADV** (Stamp S3A, ESP32-S3 with
PSRAM, ST7789V2 1.14" IPS, 14×4 keyboard, I2S microphone).

The firmware:

1. Boots, reads NVS config (WiFi + server URL + token + BLE name + RU layout).
2. Connects to WiFi; if empty config → starts SoftAP `Cardputer-STT-Setup`
   with a web form on `192.168.4.1`.
3. Advertises BLE HID keyboard as the configured name.
4. On `Space` press → starts recording from I2S mic and opens a chunked
   HTTP request, streaming captured audio to the server as it arrives
   (the board has no PSRAM — see `audio/RingBuffer.h`, it is a small
   transfer buffer, not a whole-clip store).
5. On `Space` release → closes the request body, reads the response,
   displays "Transcribing…".
6. On response → types the text through BLE HID using the configured layout.

## Stack

| Layer       | Choice                            | Why                                    |
|-------------|-----------------------------------|----------------------------------------|
| Build       | PlatformIO Core                   | Reproducible, `board=m5stack-stamps3`  |
| Framework   | Arduino-ESP32 ≥ 3.0               | M5Cardputer + NimBLE ecosystem         |
| Display     | M5GFX (LovyanGFX-based)           | Cardputer-native; M5Canvas for double buffering |
| BLE         | NimBLE-Arduino                    | Lower RAM than ESP32-BLE-Keyboard      |
| HTTP        | `HTTPClient.h` (built-in)         | Built-in multipart via raw stream      |
| Storage     | `Preferences` (NVS)               | Built-in, no SPIFFS overhead           |
| Std         | C++17 (`gnu++17`)                 | enums, `using`-aliases, nested namespaces |

Library versions are pinned in `platformio.ini`. Don't unpin without reason.

## Hard rules

1. **One concern per directory.** UI in `src/ui/`, BLE in `src/ble/`, etc.
2. **No layer-jumping.** UI never references HTTP. Audio never references BLE.
3. **Phases not parallel.** `app::App` state machine ensures WiFi TX and BLE
   TX never overlap. See `tz.md` § 10.
4. **I2S pins from M5Stack docs only.** Cite source in `include/config.h`.
5. **PSRAM mandatory.** 30 s @ 16 kHz × 16 bit mono = 960 KB. Allocate audio
   ring buffer in PSRAM (`ps_malloc`).
6. **No designated initializers** — PlatformIO's GCC config may reject them
   for some aggregate types; prefer positional aggregate init.

## Conventions

- Filenames: PascalCase for class units (`HidKeyboard.cpp`), snake_case for
  data tables (`ru_jcuken_win.cpp`).
- Namespaces match directory: `app::`, `audio::`, `net::`, `ble::`,
  `layout::`, `ui::`, `input::`, `config::`.
- No emojis in source.
- Comments only for non-obvious WHY.

## Known limitations

### Keyboard layout — mixed RU / latin text

HID transmits physical key *positions*, not characters; the host's active
keyboard layout decides the glyph. The firmware types Cyrillic by sending
the US-QWERTY positions that the host's Russian layout maps to Cyrillic
letters (`layout/ru_jcuken_*.cpp`), and ASCII punctuation through the same
per-layout tables (punctuation positions differ between Windows JCUKEN and
macOS "Russian" — see `ru_jcuken_mac.cpp`).

Consequence: with the host on a Russian layout, **latin words inside a
Russian sentence cannot be typed correctly** — a US `a` keycode produces
`ф`, etc. A transcript like "это API запрос" types the `API` run as
Cyrillic garbage.

There is no clean fix: positional HID + a single fixed host layout can
only reliably produce that layout's characters. The only workaround is to
script a host layout-switch hotkey around each latin run — fragile
(depends on the host's switch shortcut, the installed-layout cycle order,
and switch-processing delays), so it is intentionally *not* implemented.
Treat mixed-script output as a known limitation; dictate in one script.

Each `sendReport` is paced by `config::kBleInterCharDelayMs` (≥ the BLE
connection interval) on both key-down and key-up — a dropped key-up
notification leaves the host auto-repeating that key. `typeString` also
emits a final all-keys-up frame as a safety net.

## Build / flash

| Target           | Effect                                          |
|------------------|-------------------------------------------------|
| `make build`     | `pio run`                                       |
| `make flash`     | Compile + upload                                |
| `make monitor`   | Serial monitor                                  |
| `make dev`       | Flash + monitor                                 |
| `make clean`     | Wipe `.pio/build/`                              |
| `make size`      | Print firmware size summary                     |
| `make erase`     | Erase entire flash on device                    |
