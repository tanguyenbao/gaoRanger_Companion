# GaoRanger_Gaitan - project rules

Umbrella project: one "brain" board (Center) + many child boards (Node). Center reads each
Node's help file to learn its commands (console-style), AI (Gemini for now) drives them.
Later Center may be replaced by a Raspberry Pi (HAT-like idea), so keep Center/Node protocol portable.

## Layout
- Center/Firmware, Center/Hardware : brain board
- Node/Firmware,   Node/Hardware   : child board(s)
- Tools/   : shared PC tools
- .agent/  : agent working notes (drafts of reports) - see below
- .doc/    : datasheets, old code, reference material ONLY. No .md here unless the user asks.
- Workspace/ : *.code-workspace files. Per-board workspaces include shared folders (.doc, .agent, Tools).

## .agent files (living drafts, agent-to-agent, ENGLISH only)
- history.md       : dated log of work done. Add commit marks only when useful. A recurring issue is logged ONCE. Just enough to remember; used later to write real reports.
- features.md      : features, status, and the issues attached to them.
- issue.md         : bugs/problems. One entry per issue, updated in place (never duplicated when fixed repeatedly).
- <board>_<side>_plan.md : one plan per board side: center_firmware_plan.md, center_hardware_plan.md, node_firmware_plan.md, node_hardware_plan.md. These are THE plans; no other plan file names.
- architecture.md  : system design; mermaid diagrams allowed.
- meetings/YYYY-MM-DD_<topic>.md : minutes of every meeting/discussion.
Update these while working (write as we go). A formal report is written only when the user asks, from these drafts.

## Rules
- Every meeting -> write minutes in .agent/meetings/. Every rule agreed -> add it here.
- Work is planned and reported through the .agent files above, not through .md files in .doc.
- Command protocol: human/AI-facing commands are explicit text (e.g. `ID02 LED GREEN`); on the wire they are compact hex frames.
- Each Node ships a help file listing its commands; Center/AI reads it. Help is the codebook: command id = 0-based line index (hex), `A/B/C` argument choice id = its index, free text = raw bytes. Append-only ordering.
- Frame: SOF 0xA5 | LEN | ID | FLAGS | SEQ | PAYLOAD | CRC16. v1 = MVP: CRC+SEQ+HELLO handshake, no auth/crypto, Node ID fixed in firmware.
- Link v1 = UART (Center UART1 GPIO17/18, no IRQ in v1); USB CDC later as second transport behind the same transport layer.
- Node v1 = Nucleo-F401RE with the Funix kit, STM32 HAL (no Lumi SDK), link on USART6 PC6/PA12, no IRQ in v1, sensor SI7020.
- Center v1 = ESP32-S31 Function CoreBoard (changed 2026-11-13; was Waveshare ESP32-S3 Audio), Node v1 = STM32F401RE. Gemini is called directly over WiFi; API key never stored in the repo.
- Git: `main` = board-neutral skeleton only (no board facts). One branch per Center board: `esp32s3-audio`, `esp32s3-35inch`, `esp32s31-core`. Board facts, plans and code live on the board's branch; shared basics go to `main` first, then merge into the branches.
- Center is the real S31 board; Node is a placeholder; the smart home is simulated on the PC. PC app = the tools-hub in `Tools/hub` (PySide6, moonsilver, skill `tools-hub`): tool `s31` (BLE: Wi-Fi SSID+password, custom GATT) and tool `home` (smart-home simulator, hub = S31). New PC tools are added to the hub, never as separate apps.
- Voice control of the house is a Center (S31) feature; wake word = "Hey Kira" for now (ESP-SR WakeNet), own-voice wake word to be discussed.
- Gemini Live (decided 2026-11-14): WebSocket Live API, API key stored in the Center's NVS (never in the repo), session only between the wake word and goodbye (wake-word engine stopped meanwhile to free RAM), Gemini ends the session with a tool call, model chosen from the PC tool `gemini` (no model name hard-coded). The PC tool configures the board over Wi-Fi with the same `gemini ...` text commands as the serial console (TCP 47610, UDP discovery 47602).
- ESP32-S31 needs ESP-IDF v6.1 or later.
- ESP32-S31 pins are not assumed: take them from the board user guide / schematic.
- Firmware component names (ESP-IDF `components/`): never equal an IDF component name (a same-named project component replaces the IDF one and breaks the build, e.g. `hal`). Tier names follow the `coding-embedded` skill: `board/` (constants, no number), `0_hal`, `1_driver`, `2_protocol`, `3_service`, `4_app`. Center firmware folders renamed 2026-11-14: device -> `1_driver`, protocol -> `2_protocol`, service -> `3_service`, app -> `4_app`. Every console feature in `4_app` has its own `help.txt` (one folder per feature: audio, ble, console, heartbeat, node, selftest, wake, wifi); a new command gets its own feature folder and help.txt, and `console/help.txt` lists all commands.
- TODO after architecture is settled: update the `coding-embedded` skill with these conventions.
- Center firmware is DEVICE-NEUTRAL and rebuilt as rarely as possible (the user builds and flashes by hand). Anything that depends on which Node is connected (chess commentary style, how to speak about a robot or a house, example sentences, per-device behaviour) belongs to the Node: its help text, its command hints, or the text of its EVENT reports (Tools/hub, Python, no Center rebuild). Never add Node-specific wording, examples or rules to the Center's SYSTEM_INSTRUCTION or other Center code. Before touching the Center for a behaviour change, ask "can the Node say this instead?"; touch the Center only when the Node genuinely cannot (new wire kind, new generic mechanism). Existing Node-specific leftovers in the Center prompt (the chess example "Mình đi pháo 8 bình 5 nhé") are to be removed at the next rebuild that happens anyway.
