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
| Center: Wi-Fi connect + status | Center | written, unverified | ISS-005 | `wifi` command, wifi_service |
| Center: config (Wi-Fi in NVS; Gemini key later) | Center | written, unverified | ISS-005 | config_service |
| Center: node link over Wi-Fi (discovery, HELLO, PING, help cache, commands) | Center | written, unverified | ISS-005 | `node`, `ID02 ...`, home_link_service |
| Center: voice (mics, speaker, push-to-talk or wake word TBD) | Center | planned | - | feature voice |
| Center: selftest commands | Center | written, unverified | ISS-005 | codec, wifi, ble, link |
| Fake-node PC tool (proposed) | Tools | proposed | - | pending user |
| PC app: BLE Wi-Fi config (hub tool `s31`) | Tools+Center | in-progress | ISS-002, ISS-003 | PC side written; firmware GATT written (unverified, ISS-005); draft UUIDs in core/ble_protocol.py and ble_provisioning_service.c |
| PC app: S31 config window | Tools | in-progress | ISS-003 | same tool `s31` |
| PC app: smart-home simulator (hub tool `home`) | Tools | in-progress | ISS-003 | 3D house (QtQuick3D) + fake Node over Wi-Fi TCP (UART fallback); S31 firmware client written (unverified, ISS-005); discovery UDP draft |
| Center: voice control of the house | Center | planned | - | S31; PC mic vs board mic TBD |
| Git branches per board (3) | repo | done | - | main (neutral), esp32s3-audio, esp32s3-35inch, esp32s31-core |
| Center: wake word "Hey Kira" (ESP-SR WakeNet) | Center | planned | - | stock model wn9_heykira_tts3 exists; S31 support to verify; custom voice later |
