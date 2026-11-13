# History (agent log, English, dated)

## 2026-11-12
- Created project skeleton: Center/{Firmware,Hardware}, Node/{Firmware,Hardware}, Tools, .agent, .doc, Workspace/.
- Created per-board workspaces in Workspace/ (shared folders included in each).
- Kickoff meeting held; see meetings/2026-11-12_kickoff.md. No code written yet.
- Added .agent notes (history, features, issue, architecture, meetings) + 4 board-side plan files; CLAUDE.md rules; updated skill coding-embedded (references/project-organization.md), packaged zip in .doc/skill_packages for upload.

## 2026-11-13
- Meeting: Center changes to ESP32-S31 Function CoreBoard; 3 branches planned (S3 Audio, S3 3.5 Inch, S31); simulation; PySide6 app (BLE config, config window, smart-home sim); voice control. Minutes: meetings/2026-11-13_esp32s31_pivot.md. Updated CLAUDE.md, architecture, plans, features.
- Round 2: git init done, branches main (neutral) + esp32s3-audio + esp32s3-35inch + esp32s31-core. S31 board facts looked up (see minutes). Tools hub scaffolded in Tools/hub (PySide6, bleak, pyserial in .venv) with tools `s31` (BLE Wi-Fi config) and `home` (smart-home sim). Checked headless only; nothing built or flashed.
- Round 3: hub tool `home` now shows a 3D house (QtQuick3D, status board per room) and talks to the S31 over Wi-Fi (TCP server on PC, UDP discovery); UART kept as fallback. Wi-Fi path tested against a fake S31 socket client on localhost; 3D rendered and viewed in a screenshot; no real S31 involved.

## 2026-11-12 (kickoff answers)
- Decided: Center v1 = Waveshare ESP32-S3 Audio Board; Node v1 = STM32F401RE (LED RGB, light, SHT41, buzzer); Gemini direct over WiFi; voice+display wanted.
- Decided: help text is the codebook (cmd id = line index, arg id = choice index). Details in meetings/2026-11-12_kickoff.md.
- Round 2 answers recorded (voice + Gemini key in NVS, Nucleo-F401RE, help format "/" + LF, int16 sensors, handshake/security deferred). Waveshare doc read: GPIO map only in schematic; header pins shared with display - risk logged in center_hardware_plan.md.
- Waveshare pinout image saved to .doc/waveshare; proposed Center link pins UART1 GPIO17/18 + IRQ GPIO21 (camera connector), pending user.
- Decided v1 transport = UART (Center UART1 GPIO17/18, IRQ GPIO21); USB CDC later as 2nd transport.
- Read Funix/Lumi kit code + SDK manual (copied to .doc/nucleo_f401re). Found SI7020 not SHT41 (ISS-001), pin map, existing serial on USART2/ST-LINK VCP; proposed USART6 PC6/PC7 for Center link.
- Round 4: sensor = SI7020 (ISS-001 fixed), Node framework = HAL, link USART6 PC6/PA12 + IRQ PC10 chosen (LCD kept).
- Round 5: LCD dropped; TEXT -> USART2 only; kit buttons PB5/PB3/PA4/PB0/PB4 checked, no clash with link pins.
- Handshake+security meeting opened: meetings/2026-11-12_handshake_security.md (agent proposals recorded, waiting for the user's scheme).
- Handshake+security decided: approved all proposals; MVP = CRC16+SEQ+HELLO, no MAC; ID fixed in firmware; SOF 0xA5.
- IRQ line dropped from v1.
- OTA meeting opened: meetings/2026-11-12_ota.md (agent proposals, waiting for the user).
- OTA decided: Center two-slot table from day one; Node OTA implemented LAST, after full MVP code; flash map in meetings/2026-11-12_ota.md.
- Center firmware plan drafted (layers, steps, partition table); awaiting user correction before coding in the next session.
