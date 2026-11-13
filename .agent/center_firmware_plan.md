# Center Firmware plan (draft, awaiting user correction)

> 2026-11-13: Center moved to ESP32-S31 Function CoreBoard (meetings/2026-11-13_esp32s31_pivot.md). Everything below is the ESP32-S3 Audio plan (branch `esp32s3-audio`); redo board/ and codec parts for S31 once its docs are given. New step candidates: BLE config service, simulated-home hub logic.

Scope: Center/Firmware only (ESP-IDF, Waveshare ESP32-S3-AUDIO-Board). Cross-board design: architecture.md, meetings/. CLI-first: every feature has a console test command + a Tools-hub checklist entry. Never build/flash from the agent.

## Layers (skill coding-embedded)
- board/ : constants only. UART1 TX=GPIO17 RX=GPIO18 (camera connector), I2C GPIO10/11, I2S GPIO12-16, PA_EN=EXIO8 (TCA9555), buttons KEY1-3 = EXIO9-11.
- 0_hal : uart, nvs, wifi, i2s, i2c wrappers.
- 1_driver : node UART transport, ES8311 (speaker) / ES7210 (mics) codec, TCA9555.
- 2_protocol : frame codec (SOF 0xA5|LEN|ID|FLAGS|SEQ|PAYLOAD|CRC16 CCITT-FALSE), handshake (HELLO/HELLO_ACK/PING), help fetch in chunks, codebook parser (help text -> command/arg indices), text->hex encoder and reply decoder (int16 sensors).
- 3_service : node registry (ID -> help cache by hash), command dispatcher (send, wait reply, timeout/retry), console service, wifi service, config service (NVS: Wi-Fi, Gemini key), Gemini client (voice + function call), safety (allowlist; OTA frames never exposed to AI).
- 4_app : features, each with its own help.txt: console, node link/status, wifi, config, gemini/voice, selftest.
- main : entrypoint only wires layers.

## Partition table (first flash, 16MB)
nvs, otadata, ota_0, ota_1 (two slots from day one), room for NVS key storage. Wi-Fi OTA code later.

## Steps
| # | Step | Status | Notes |
|---|---|---|---|
| 1 | Skeleton, board constants, partition table, console | planned | |
| 2 | UART transport + frame codec + CRC | planned | |
| 3 | Handshake + help fetch + codebook parser | planned | |
| 4 | Console: `ID02 help`, `ID02 LED GREEN` -> hex -> reply | planned | |
| 5 | Wi-Fi + NVS config commands (set Wi-Fi, set Gemini key) | planned | |
| 6 | Gemini text + function call (node command tool) | planned | |
| 7 | Voice: mics/speaker/codec + Gemini audio | planned | |
| 8 | Self-test commands + hub checklist entries | planned | per feature |

## Not in this phase
Display, Wi-Fi OTA, MAC/crypto, IRQ line, USB CDC.

## Support tool (proposed)
PC "fake node" script in Tools/ (venv) answering HELLO/help/commands over a USB-UART adapter, so Center steps 2-4 can be tested before the Node firmware exists.

## Proposed, pending user
- Voice trigger: push-to-talk on KEY1-3 or wake word?
- Gemini access mode (Live audio API vs STT->text) and model.
- Fake-node tool approved?
