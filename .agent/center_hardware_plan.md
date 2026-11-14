# Center Hardware plan

> 2026-11-13: Center moved to ESP32-S31 Function CoreBoard; no S31 facts in project yet (need user's schematic/link). Content below = ESP32-S3 Audio, branch `esp32s3-audio`.

Scope: Center/Hardware only. Cross-board design goes in architecture.md. Decisions pending the user are marked "proposed, pending user".

## Pin decision (2026-11-12)
UART1 TX=GPIO17, RX=GPIO18 via camera connector (decided). IRQ GPIO21 dropped from v1. Pending: confirm the connector is physically reachable.

## Pin findings
See meetings/2026-11-12_kickoff.md (Waveshare pinout). Decided: UART1 GPIO17 TX, GPIO18 RX, IRQ GPIO21 via camera connector; display GPIO3-9 and I2C GPIO10/11 untouched; GPIO19/20 are USB.

## Goals
- Waveshare ESP32-S3-AUDIO-Board (ESP32-S3R8, 8MB PSRAM, 16MB flash) as-is; choose free GPIOs for UART + IRQ to Node. Risk: header GPIOs overlap the display interface.


## Steps
| # | Step | Status | Notes |
|---|---|---|---|
| 1 | Read schematic: free GPIOs for UART+IRQ (header shared with display FPC) | planned | needs schematic |

## Proposed, pending user
(none yet)

## Audio pins, CANDIDATES from esp-board-manager (found 2026-11-14, NOT confirmed by the user or the schematic)
Source: esp_boards/esp32_s31_function_coreboard_1 (board_peripherals.yaml + board_devices.yaml, esp_boards v0.7.2, commit 5a984e5). The file marks I2C and MCLK pins "[TO_BE_CONFIRMED]" and its header comments disagree with its config blocks (IO50/51/52).
- I2C port 0: SDA 51, SCL 50, 400 kHz. ES8311 address 0x30 (8-bit form, 0x18 7-bit).
- I2S port 0 (TDM, 2 slots, 48 kHz, 16 bit, mclk x256): MCLK 52, BCLK 53, WS 55, DOUT 56 (ESP -> codec), DIN 54 (codec -> ESP).
- NS4150B PA enable: GPIO 57, active high, muted at boot. No codec reset pin.
- Other: BOOT GPIO 61 (active low), WS2812 GPIO 60 (inverted through an NMOS), Ethernet PHY reset GPIO 7.
- Cross-check against the user guide J2 table: GPIO 50-57 and 7 are not on the J2 header, which fits them being used on the board.
- The ESP32-S31-Korvo-1 BSP (I2S 2-6, PA 7, codec ES8389) is a DIFFERENT board: do not reuse its pins.
Status: proposed, pending user. No audio code until confirmed (schematic or the user).
