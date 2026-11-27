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

## 2026-11-14
- Center firmware first slice written in Center/Firmware (ESP-IDF project, layers board/hal/protocol/service/app, main wires): partitions (2 OTA slots), sdkconfig.defaults, UART console, frame codec + codebook, Wi-Fi + NVS, BLE GATT provisioning (NimBLE), home link over Wi-Fi (UDP discovery + TCP + HELLO + help fetch + text commands), selftest, heartbeat. NOT built, NOT flashed, NOT run: the user builds. Voice/audio not written: pins unknown.
- Board facts used (from the user guide J2 table): UART0 GPIO58/59, BOOT GPIO61, RGB LED GPIO60. ESP-IDF 6.1 treats ESP32-S31 as a preview target.
- Audio slice written (user confirmed the esp-board-manager pins on 2026-11-14): board audio pins, hal_audio_bus (I2C + I2S std), device/codec_es8311 (esp_codec_dev), audio_service (capture task, level, tone), wakeword_service (ESP-SR AFE "M" + WakeNet "Hey Kira" wn9_heykira_tts3), console `audio`/`wake`, `selftest audio|wake`, `model` partition (0x820000, 2 MB), PSRAM + ESP-SR sdkconfig defaults. NOT built/flashed/run. Nothing happens after the wake word yet.

## 2026-11-14 (build bring-up)
- set-target esp32s31 OK after cleaning a half-made build dir; registry error was transient (not reproduced).
- Build failure traced to the project component `hal` shadowing IDF `hal` (ISS-007); renamed to `0_hal`, REQUIRES updated in device and service.
- Renamed remaining Center components to the skill's tiers: `1_driver`, `2_protocol`, `3_service`, `4_app`; REQUIRES updated. Not built: leading-digit component names are only proven for `0_hal` once the user builds.
- help.txt audit in `4_app`: `wake` split out of `audio` into its own feature folder with its own help.txt; `console/help.txt` command list completed (was missing audio, wake).

## 2026-11-14 (Gemini Live assistant)
- User decisions: Gemini Live API over WebSocket; API key in NVS; stream only between wake word and goodbye (wake engine stopped to free RAM); LED flashes several colours together with several notes; Gemini can end the session (tool end_session) and the wake word comes back; model list refreshable from the PC tool.
- Firmware written (not built): hal_led (WS2812 via RMT), feedback_service, wakeword stop/start, gemini_live_service, assistant_service, config_link_service, app_gemini (`gemini ...` console + TCP), selftest light/gemini, audio gain range fixed to 0..42 dB (ES8311 6 dB steps, from es8311.c), config_service stores key/model/mic gain/volume.
- Hub tool `gemini` written and checked headless against a fake board: key, Refresh models, model, mic, volume, start/stop, status.
- Gemini Live protocol read through agy (1 job, Gemini 3.8 Flash Medium), then spot-checked against ai.google.dev; agy's model names were stale/odd and were not used.
- Boot hang in ESP-SR flash_model_info while creating the wake-word engine (ISS-011); wake engine now starts last in app_main so console/gemini/config link come up first.
- Choppy voice (ISS-012): Wi-Fi power save off + BLE paused during a Gemini session (hal_wifi_set_power_save, hal_ble_set_paused, state PAUSED), session stats in `gemini status` (and in the hub tool). Pre-buffer not done.

## 2026-11-14 (connectivity modes, greetings, codebook from the device)
- User asks: BLE only when there is no network or BOOT is held; Wi-Fi + wake word off while BLE is on; BLE off right after the app sends Wi-Fi, then Wi-Fi + wake word back; spoken greeting/goodbye; no command table built into the Center, Gemini sees only what the connected device lists.
- Written (NOT built, NOT run; ISS-013): hal_button, hal_ble_stop (pause removed), hal_wifi_set_enabled, wifi_service enable/failed/saved-network, ble_provisioning_service stop + credentials callback, connectivity_service (task, BOOT hold, auto switch, 3 min BLE timeout), assistant_service_set_listening_enabled, feedback BLE_ON/BLE_OFF (steady blue LED in BLE mode), console `ble on|off`.
- Gemini: greeting prompt at session start, spoken goodbye after 30 s silence (prompt, then closes after the goodbye), system instruction says the list comes from the connected device.
- home_link_service: codebook is wiped at every link drop and re-read from the Node's help on every HELLO (the old hash cache shortcut was removed). The only built-in command text left is the parser test string in `selftest`.
- Tools: s31 BLE client treats the BLE link dropping after the connect command as "sent".

## 2026-11-14 (robot arm tool in the hub)
- User: the project is the umbrella for the whole robot project; remote = https://github.com/tanguyenbao/robotArm.git (branch `simulator` holds the Python). Wants the robot arm (6R) + chess + xiangqi in the hub like the smart-home tool. Previous Center work committed locally (17db3b0), NOT pushed: user will create a separate remote.
- Taken from robotArm `simulator` (Python/): core (arm, kinematics, meshes, renderer, chess/xiangqi rules + engines, motion, companion prompt), adapters (Gemini REST/Live, audio, glyph), features/chess_arm, viewport. Module names do not collide with the hub's, so they sit in the hub's own layers with imports unchanged; the window became `ui/panels/robot_panel.py`, viewport `ui/robot3d/viewport.py`, tool id `robot` in tool_registry.
- Hub requirements.txt: + numpy, chess, websockets. Headless smoke test (offscreen Qt, venv): panel builds, a move makes the arm move, game switch ok. Gemini companion not tried (needs a key).
- Correction from the user: the robot is a Node like the smart home (the Center and its Gemini drive it by the help codebook), no API key / companion in the app. Removed the Gemini companion, audio and Live adapters from the hub copy. Added core/robot_help.py (codebook), features/chess_arm/robot_node.py (runs commands on the UI thread), single-joint/gripper/home moves in the controller, `run_fake_node` takes the help text. Center prompts made device-neutral (no "smart home" wording). Not yet tried against the real S31.
- Node events (new wire kind 0x11 EVENT, Node -> Center, utf-8 text): robot reports moves played by hand and the engine's moves; Center forwards them as `[DEVICE EVENT] ...` text into the live Gemini session (queue of 4, dropped when no session), system instruction tells Kira to say them (engine move = her own move). Files: wire_protocol.h, home_link_service (callback), gemini_live_service (note_queue, notify), assistant_service (wiring); hub frame_codec, run_fake_node(events), robot_node, controller announce_listener. Hub side checked headless; Center side NOT built.

- Batch commands (2026-11-15): Gemini `node_command` and the console `ID02 a ; b ; c` now take up to 16 commands (newline or `;`), sent as separate frames by `home_link_service_run_batch` (wire protocol unchanged). Codebook lets several lines share a name (fewer arguments = a question): `LIGHT LIVING`, `FAN <room>`, `DOOR`, `CURTAIN` answer 1 byte (1 = on/locked/open). Home FAN is now per room (line 1 changed in place). Robot JOINT/GRIPPER/HOME sent while the arm moves are queued (32) so a dance can be sent in one go; JOINT hint now carries the joint limits for Gemini; system prompt tells Gemini to compose sequences itself. Hub test boxes accept `;`. Python logic tested headless; firmware NOT built or flashed.
- Wake-word sensitivity investigation + speaking LED (2026-11-15): `wakeword_service` now logs memory (internal/PSRAM free, largest block, lowest ever) before/after every engine create and release, and a stats line every 10 s (mic rms/peak the engine really gets, fetch ok/timeout, longest gap, engine start count). Open question in issue.md-style: sensitivity drop vs. number of Gemini sessions (engine recreated each time) vs. mic gain vs. CPU contention with home_link. `feedback_service_set_speaking()` makes the LED blink bright/dim through pink/violet/blue/cyan while Gemini audio plays (driven from the playback task, 250 ms hold). Not built, not flashed.

- Chess commentary (2026-11-15): user wanted Kira to comment on moves, not recite "you play X, I play Y". First attempt wrongly edited the Center SYSTEM_INSTRUCTION (reverted). Correct place: `COMMENTARY_NOTE` appended to every move report in chess_arm_controller.py (Node side, no Center rebuild). Rule recorded in CLAUDE.md and ISS-014.
