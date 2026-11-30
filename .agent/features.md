# Features

Status: planned | in-progress | done | blocked. Link issues by id from issue.md.

| Feature | Side | Status | Issues | Notes |
|---|---|---|---|---|
| Center<->Node UART link + handshake | both | planned | - | UART v1 (GPIO17/18), CRC16+SEQ+HELLO, no crypto |
| Center<->Node USB CDC transport | both | planned (later) | - | Center host, Node CDC device; for Rasp/multi-node |
| Node `help` served to Center | both | planned | - | codebook, hash-cached |
| Console `<ID> help`, `<ID> LED GREEN` | Center | planned | - | text -> hex |
| Hex frame encode/decode (help-derived codes) | both | planned | - | |
| AI (Gemini, direct WiFi) issues commands | Center | planned | - | voice + display |
| Node cmd 00 LED RGB on/off/toggle | Node | planned | - | |
| Node cmd 01 TEXT -> UART print | Node | planned | - | |
| Node cmd 02 BUZZER on/off | Node | planned | - | |
| Node cmd 03 SI7020 read | Node | planned | - | temp+humidity, I2C1 PB8/PB9 |
| Node cmd 04 LIGHT read | Node | planned | - | ADC1_IN15 PC5 |
| Node OTA (bootloader, A/B swap, rollback) | Node | planned (last) | - | after all MVP features |
| Center OTA (two slots, Wi-Fi OTA later) | Center | planned | - | partition table from day one |
| Center: Wi-Fi connect + status | Center | planned | - | feature wifi |
| Center: config (Wi-Fi, Gemini key in NVS) | Center | planned | - | feature config |
| Center: node link/status (HELLO, PING, help cache) | Center | planned | - | feature node |
| Center: voice (mics, speaker, push-to-talk or wake word TBD) | Center | planned | - | feature voice |
| Center: selftest commands | Center | planned | - | one per feature |
| Fake-node PC tool (proposed) | Tools | proposed | - | pending user |
| PC app: BLE network config (PySide6) | Tools+Center | planned | - | Wi-Fi/config over BLE to ESP32-S31; scope in meetings/2026-11-13_esp32s31_pivot.md |
| PC app: ESP32-S31 config window | Tools | planned | - | |
| PC app: smart-home simulator window (hub = ESP32-S31) | Tools | planned | - | simulated devices = Node role |
| Center: voice control of the house | Center | planned | - | S31; PC mic vs board mic TBD |
| Git branches per board (3) | repo | blocked | - | folder is not a git repo yet |
| Center: 2-microphone AEC + noise reduction front-end (esp-sr AFE "MMR") | Center | coded, NOT built or tested | - | ISS-S3-001..003 to check on the board |
| Center: ESP32-S3-AUDIO-Board port (board layer, USB console) | Center | coded, NOT built or tested | - | branch esp32s3-audio |
| Center: louder-microphone side on the LED ring (`doa`, yellow, no threshold) | Center | coded, NOT built or tested | - | ISS-S3-005: axis is a draft, calibrate with `doa axis` |
