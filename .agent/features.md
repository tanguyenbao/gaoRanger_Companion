# Features

Status: planned | in-progress | done | blocked. Link issues by id from issue.md.

| Feature | Side | Status | Issues | Notes |
|---|---|---|---|---|
| Center<->Node UART link + handshake | both | planned | - | UART v1 (GPIO17/18), CRC16+SEQ+HELLO, no crypto |
| Center<->Node USB CDC transport | both | planned (later) | - | Center host, Node CDC device; for Rasp/multi-node |
| Node `help` served to Center | both | planned | - | codebook, hash-cached |
| Console `<ID> help`, `<ID> LED GREEN` | Center | planned | - | text -> hex |
| Hex frame encode/decode (help-derived codes) | both | planned | - | |
| AI (Gemini Live, direct WiFi) issues commands | Center | written, unverified | ISS-009 | tool node_command; see the Gemini Live assistant row |
| Node cmd 00 LED RGB on/off/toggle | Node | planned | - | |
| Node cmd 01 TEXT -> UART print | Node | planned | - | |
| Node cmd 02 BUZZER on/off | Node | planned | - | |
| Node cmd 03 SI7020 read | Node | planned | - | temp+humidity, I2C1 PB8/PB9 |
| Node cmd 04 LIGHT read | Node | planned | - | ADC1_IN15 PC5 |
| Node OTA (bootloader, A/B swap, rollback) | Node | planned (last) | - | after all MVP features |
| Center OTA (two slots, Wi-Fi OTA later) | Center | planned | - | partition table from day one |
| Center: Wi-Fi connect + status | Center | written, unverified | ISS-005 | `wifi` command, wifi_service |
| Center: config (Wi-Fi, Gemini key, model, mic gain, volume in NVS) | Center | written, unverified | ISS-005, ISS-008 | config_service |
| Center: node link over Wi-Fi (discovery, HELLO, PING, help cache, commands) | Center | written, unverified | ISS-005 | `node`, `ID02 ...`, home_link_service |
| Center: voice (mics, speaker, push-to-talk or wake word TBD) | Center | planned | - | feature voice |
| Center: selftest commands | Center | written, unverified | ISS-005 | codec, wifi, ble, link |
| Fake-node PC tool (proposed) | Tools | proposed | - | pending user |
| PC app: BLE Wi-Fi config (hub tool `s31`) | Tools+Center | in-progress | ISS-002, ISS-003 | PC side written; firmware GATT written (unverified, ISS-005); draft UUIDs in core/ble_protocol.py and ble_provisioning_service.c |
| PC app: S31 config window | Tools | in-progress | ISS-003 | same tool `s31` |
| PC app: smart-home simulator (hub tool `home`) | Tools | in-progress | ISS-003 | 3D house (QtQuick3D) + fake Node over Wi-Fi TCP (UART fallback); S31 firmware client written (unverified, ISS-005); discovery UDP draft |
| Center: voice control of the house | Center | planned | - | S31; PC mic vs board mic TBD |
| Git branches per board (3) | repo | done | - | main (neutral), esp32s3-audio, esp32s3-35inch, esp32s31-core |
| Center: wake word "Hey Kira" (ESP-SR WakeNet) | Center | written, unverified | ISS-005, ISS-006 | `wake status`; engine can stop/start (RAM freed during a session) |
| Center: Gemini Live assistant (wake -> LED+sounds -> WebSocket session -> goodbye -> wake again) | Center | written, unverified | ISS-005, ISS-008, ISS-009, ISS-011, ISS-012 | assistant_service, gemini_live_service, feedback_service; tools node_command + end_session; half duplex |
| Center: LED + sound feedback (wake, goodbye, error, ready) | Center | written, unverified | ISS-005 | feedback_service, hal_led (WS2812 on GPIO60); `selftest light` |
| Center: Wi-Fi config link + `gemini` command | Center | written, unverified | ISS-005, ISS-008 | config_link_service TCP 47610 / UDP 47602 |
| PC app: Gemini config (hub tool `gemini`) | Tools | in-progress | ISS-003, ISS-008 | key, Refresh models (REST models.list filtered by bidiGenerateContent), mic gain 0-42 dB (6 dB steps), volume, test conversation; checked headless against a fake board only |
| Center: BLE only when needed (no network or BOOT hold), Wi-Fi + wake word off during BLE, BLE off right after the send | Center | written, unverified | ISS-013 | connectivity_service; `ble on|off`; steady blue LED = BLE mode |
| Center: spoken greeting on wake word and goodbye (also after silence) | Center | written, unverified | ISS-013 | text prompts via realtimeInput.text in gemini_live_service |
| Center: command table read from the connected device only (erased on disconnect) | Center | written, unverified | - | home_link_service; Gemini instruction built from the Node help |
| PC app: robot arm as a Node (hub tool `robot`, Node ID02 like `home`) | Tools | in-progress | - | codebook JOINT/GRIPPER/HOME/GAME/SIDE/MOVE/ROBOTMOVE/NEWGAME/STATE; arm + chess + xiangqi from robotArm `simulator`; checked headless (local commands and Node-thread path), not yet with the real Center | 
| Node events: Kira speaks hand moves and the engine move (EVENT 0x11) | Center + Tools | written, unverified (Center not built) | - | only while a Gemini session is active; events are dropped otherwise |
| Batch commands: many commands in one request (Gemini node_command multi-line, console `ID02 a ; b`, hub test boxes `;`), state questions, per-room fans, queued robot motions | Center + Tools | Python tested headless; firmware written, unverified (not built) | - | up to 16 commands, each its own frame; Center prompt tells Gemini to compose dances itself; if Gemini still refuses to dance, tune SYSTEM_INSTRUCTION |
| LED animation while the AI speaks (blink + colour steps) | Center | written, unverified (not built) | - | feedback_service_set_speaking, driven by gemini_live_service playback task |
