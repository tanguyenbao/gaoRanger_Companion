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
