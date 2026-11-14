# Center Firmware plan (ESP32-S31-Function-CoreBoard-1)

Scope: Center/Firmware only (ESP-IDF >= v6.1, ESP32-S31 is a preview target: `idf.py --preview set-target esp32s31`).
Cross-board design: architecture.md, meetings/. CLI-first: every feature has a console command that tests it and a
`check <name>: PASS|FAIL|INFO` line. The agent never builds or flashes; the user does. The earlier ESP32-S3 Audio
plan lives on branch `esp32s3-audio`.

## Layers (components/ in Center/Firmware)
- board    : constants only (UART0 GPIO58/59, BOOT GPIO61, RGB LED GPIO60). Audio pins missing on purpose.
- hal      : hal_nvs, hal_wifi, hal_net (UDP broadcast, TCP client), hal_ble (NimBLE peripheral).
- protocol : frame_codec (SOF 0xA5|LEN|ID|FLAGS|SEQ|PAYLOAD|CRC16), codebook (help text -> command/arg ids), wire_protocol.h (draft kinds).
- service  : config_service (NVS), wifi_service, ble_provisioning_service (custom GATT), home_link_service (discovery, TCP, HELLO, help fetch, commands).
- app      : console, wifi, ble, node (+ ID01..ID04), selftest, heartbeat; each folder has help.txt.
- main     : wiring only.

## Steps
| # | Step | Status | Notes |
|---|---|---|---|
| 1 | Skeleton, partitions (2 OTA slots), sdkconfig.defaults, console | written, unverified | PSRAM/flash mode not set (unknown) |
| 2 | Frame codec + CRC + codebook | written, unverified | `selftest codec` |
| 3 | Wi-Fi + NVS config | written, unverified | `wifi ...`, `selftest wifi` |
| 4 | BLE provisioning (custom GATT, NimBLE) | written, unverified | `ble status`, `selftest ble`; PC tool `s31` |
| 5 | Home link over Wi-Fi (UDP discovery, TCP, HELLO, help, commands) | written, unverified | `node ...`, `ID02 ...`, `selftest link`; PC tool `home` |
| 6 | Gemini Live: WebSocket session, tools `node_command` + `end_session` | written, unverified | decided 2026-11-14: Live API, plain API key in NVS; `gemini_live_service` |
| 7a | Audio: ES8311 codec, mic level, speaker tone | written, unverified | `audio ...`, `selftest audio`; pins confirmed by the user 2026-11-14 (source: esp-board-manager) |
| 7b | Wake word "Hey Kira" (ESP-SR AFE + WakeNet) | written, unverified | `wake status`, `selftest wake`; WakeNet9 on S31 unconfirmed; PSRAM 200 MHz OCT assumed |
| 7c | After the wake word: LED + sounds, stop wake engine (frees RAM), Gemini Live session, goodbye -> engine restarts | written, unverified | `assistant_service`, `feedback_service`; `gemini start` tests it without the wake word |
| 7d | Wi-Fi config link (TCP 47610 + UDP 47602) and `gemini` command: key, model, mic gain, volume | written, unverified | `config_link_service`, `app_gemini`; PC tool `gemini` |
| 8 | Hub checklist entries for every selftest | planned | |
| 9 | Wi-Fi OTA (slots already in the table) | planned (later) | |

## Not in this phase
Display, MAC/crypto, IRQ line, USB CDC transport, Ethernet.

## Proposed, pending user
1. (done 2026-11-14) Audio pins confirmed from the esp-board-manager board definition. Still worth checking the I2C/MCLK pins against the schematic.
2. Console port: UART0 (USB-C-to-UART) is assumed; switch in sdkconfig.defaults if the USB Serial/JTAG port is used.
3. (decided 2026-11-14) Gemini Live API over WebSocket. The model is chosen from the PC tool (Refresh models lists the models that support bidiGenerateContent); the firmware has no default model name on purpose.
4. BLE password protection: keep custom GATT with LE Secure Connections, or move to Espressif's `network_provisioning` component (BluFi is in maintenance mode).
