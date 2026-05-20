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
   TX never overlap. See `SPEC.md` § 10.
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
Russian sentence cannot be typed correctly** unless the host layout is
switched around them — a US `a` keycode produces `ф`, etc.

Mitigation (opt-in): the provisioning `switch_key` field holds a free-form
RU<->US layout-switch hotkey — modifiers `ctrl`/`shift`/`alt`/`cmd`(`win`)
joined with `+`, plus an optional key (`space`/`tab`/`enter`/letter/digit),
e.g. `ctrl+space` or `ctrl+shift+l`. `layout::parseSwitchKey` parses it into
a `SwitchKey` combo. When enabled, `layout::typeString` presses that hotkey
around each run of latin letters and restores the Cyrillic layout afterwards,
so "это API запрос" types correctly. `kLayoutSwitchDelayMs` paces the host's
layout-apply latency.

Caveat — this assumes the host has **exactly two** layouts and the hotkey
toggles between them; 3+ installed layouts break the round-trip. Default
is `none` (mixed-script garbled); dictate in one script if unsure.

Known issue — the layout switch is **unreliable**: sometimes the hotkey
does not register and the firmware keeps typing the rest of the run under
the old layout (wrong glyphs). The firmware sends the switch blind — it has
no feedback on the host's active layout — so a dropped hotkey report or a
too-short `kLayoutSwitchDelayMs` desyncs `typeString`'s `hostLatin` state
from reality, and every later character of that run is garbled. Not fixed.

Each `sendReport` is paced by `config::kBleInterCharDelayMs` (≥ the BLE
connection interval) on both key-down and key-up — a dropped key-up
notification leaves the host auto-repeating that key. `typeString` also
emits a final all-keys-up frame as a safety net.

### BLE HID typing speed — do not retry these

Typing is slow (~40 ms/char: two reports, each paced by the 20 ms
`kBleInterCharDelayMs`). Speeding it up was attempted and **every timing
tweak failed** — they drop characters, mostly spaces, in clusters:

- Lowering `kBleInterCharDelayMs` (20 -> 14 ms): dropped chars.
- Requesting a fast BLE connection interval via `updateConnParams`
  (7.5-15 ms): did not help; macOS grants its own interval.
- Report coalescing (one report per char, next report's key-down doubles
  as the previous key-up): dropped chars even at the safe 20 ms delay.

Root cause is not report timing. The clustered drops point to ESP32-S3
single-radio BLE/WiFi coexistence: the WiFi stack stays up after the POST,
time-slicing the 2.4 GHz radio, so `notify()` silently drops reports in
bursts. `notify()` returns `void` in NimBLE 1.4.2 — a failed send cannot
be detected or retried. A real speedup needs the radio freed first
(`esp_wifi_stop()` for the BLE-print phase, restart + reconnect before the
next recording) before any timing tweak is safe. Untested; not done.

The current `sendReport` press+release at 20 ms is the known-good baseline:
slow but reliable. Do not re-apply the tweaks above without the radio fix.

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
