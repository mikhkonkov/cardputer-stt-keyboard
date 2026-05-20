# firmware — Cardputer STT keyboard

PlatformIO firmware for the **M5Stack Cardputer ADV** (Stamp S3A, ESP32-S3).

Roles:

- **Record**: I2S microphone → ring buffer in PSRAM → WAV in memory.
- **Transmit**: HTTP multipart POST of the WAV to the local STT server.
- **Type**: BLE HID keyboard (NimBLE), Cyrillic via JCUKEN layouts.
- **Configure**: SoftAP + web form on `192.168.4.1` for first-run setup.

The single radio rule: **WiFi TX and BLE TX never overlap.** The state
machine phases (`record → upload → receive → type`) make that physically
true; see `src/app/State.h`.

---

## Build / flash

```sh
pipx install platformio   # if not already
make flash                 # compile + upload over USB-C
make monitor               # 115200 baud serial monitor
make dev                   # flash + monitor in one shot
```

If `make flash` fails to detect the device: hold **G0** (bottom-left key) on
the Cardputer, tap **reset**, release **G0**, re-run `make flash`. After it
finishes, tap reset once to launch the firmware.

Full target list: `make help`.

---

## First boot

On a clean device the NVS is empty, so the firmware enters **Config AP**
mode. The LCD shows:

```
Configure WiFi
SSID: Cardputer-STT-Setup-XXXX
Pass: <random 10 chars>
Open http://192.168.4.1
```

Join that network from your phone/laptop, open the URL, fill in:

| Field           | Notes                                                       |
|-----------------|-------------------------------------------------------------|
| WiFi SSID/pass  | Your home network                                           |
| Server URL      | `http://<ip>:9000/transcribe` from the server's first run   |
| Auth Token      | The token printed by `python -m server ...`                 |
| BLE name        | Defaults to `Cardputer STT Keyboard`                        |
| PTT key         | Single character, default is Space                          |
| Language        | `ru` / `en` / `auto`                                        |
| HID Layout      | `win` (Windows JCUKEN) or `mac` (macOS Russian)             |

Hit *Save and reboot*. The device persists the config to NVS and resets.

---

## Daily use

1. WiFi connects automatically (≤ 15 s, then it errors out).
2. The BLE keyboard advertises as the configured name. Pair it from the host
   OS (Windows Settings → Bluetooth, macOS System Settings → Bluetooth, …).
3. Open any text field on the host.
4. On the Cardputer, **hold Space** and speak.
5. Release Space. The LCD shows `Transcribing…`, then the result, then
   types it via BLE.

While Space is held the LCD shows a red `● REC`, a VU meter, and an elapsed
timer. Maximum clip length is 30 seconds (configurable in
`include/config.h::kAudioMaxClipMs`).

### Settings menu

**Hold Esc for 2 s** from the idle screen to open Settings:

| Item                    | Effect                                       |
|-------------------------|----------------------------------------------|
| Language                | Cycles `ru → en → auto → ru`                 |
| Wipe + reconfigure      | Clears NVS and reboots into Config AP mode   |
| Restart                 | Reboots                                      |

Navigate with `;` / `.`, confirm with **Enter**, leave with **Esc**.

---

## Hardware

- M5Stack Cardputer ADV (Stamp S3A + 1.14" IPS + 14×4 keys + I2S MEMS mic)
- 16 MB flash, 8 MB PSRAM (required — see `platformio.ini`)

### I2S microphone pins — verify before you flash

The I2S pin numbers in `include/config.h` are **placeholders** (`-1`). You
**must** fill them in from the [M5Stack Cardputer ADV
schematic](https://docs.m5stack.com/en/core/Cardputer) before flashing. A
wrong BCK/WS will result in silence — don't guess.

```c
inline constexpr int kI2sMicSckPin = ??;  // BCLK
inline constexpr int kI2sMicWsPin  = ??;  // WS / LRCLK
inline constexpr int kI2sMicSdPin  = ??;  // DOUT
```

---

## Architecture

```
src/main.cpp
   └── app::App                       single owner; main loop + state machine
        ├── config::NvsStore          Preferences wrapper (NVS)
        ├── config::ApConfig          SoftAP + web form (first-run setup)
        ├── net::WifiManager          station-mode connect with timeout
        ├── net::MdnsResolver         _cardputer-stt._tcp.local. discovery
        ├── net::SttClient            multipart POST of WAV to server
        ├── audio::RingBuffer         PSRAM ring (pre-roll + clip)
        ├── audio::I2SMic             driver task → ring buffer
        ├── audio::wavSize/writeHeader RIFF/WAVE assembly helpers
        ├── ble::HidKeyboard          NimBLE HID keyboard
        ├── layout::typeString        UTF-8 → HID via per-OS RU table
        └── M5Canvas (off-screen 240x135) blitted once per tick
```

State machine: `Boot → ConfigAp | WifiConnecting → Idle ↔ Settings`. From
Idle: `Idle → Recording → Uploading → Typing → Idle` (errors detour through
`Error → Idle`).

---

## Customise

| Want to change...                | Edit                                       |
|----------------------------------|--------------------------------------------|
| WiFi/BLE/HTTP timeouts           | `include/config.h::k*TimeoutMs`            |
| Max clip length / pre-roll       | `include/config.h::kAudio*Ms`              |
| BLE inter-character delay        | `include/config.h::kBleInterCharDelayMs`   |
| Colors                           | `src/ui/Theme.h`                           |
| Russian layout (Windows)         | `src/layout/ru_jcuken_win.cpp`             |
| Russian layout (macOS)           | `src/layout/ru_jcuken_mac.cpp`             |
| Default values shown in AP form  | `src/config/ApConfig.cpp::kFormHtml`       |

---

## Acceptance checklist (SPEC § 9)

- [ ] `make build` succeeds on a fresh checkout (toolchain downloads on first run).
- [ ] Empty NVS → device shows Config AP screen with SSID/password.
- [ ] Web form saves → reboot → WiFi connects → Idle screen.
- [ ] Hold Space → red REC + VU meter; release → Transcribing → text on LCD.
- [ ] Text appears in Notepad / TextEdit on the paired host.
- [ ] End-to-end latency ≤ 5 s for a 5 s clip on a GPU server.
- [ ] Server offline → readable error on LCD, no hang.
- [ ] Esc 2 s → Settings menu cycles language / wipes / restarts.

---

## Known unknowns

- **I2S pins**: see warning above.
- **NimBLE coexistence**: WiFi-STA + BLE-NimBLE on ESP32-S3 is generally
  reliable but TX power may need to drop on weak power supplies; see
  `SPEC.md` § 10.
- **Self-signed TLS** is accepted by default (`config::kHttpAllowInsecure`).
  Acceptable for a local LAN; flip the flag for stricter validation if you
  prepare a CA.
- **Linux JCUKEN**: not shipped in stage 1. Add `layout/ru_jcuken_linux.cpp`
  following the same shape as the Windows table and register it in
  `Layout.cpp::typeString`.

---

## License

MIT.
