# Issues

One entry per issue; update in place.

## ISS-001 Node sensor name mismatch [fixed 2026-11-12] (first seen 2026-11-12)
Help said `SHT41`, kit has SI7020 (I2C1 PB8/PB9). User confirmed SI7020 is correct; command 03 renamed `SI7020`.

## ISS-002 BLE Wi-Fi password sent in clear (open, first seen 2026-11-13)
Draft GATT (Tools/hub/core/ble_protocol.py) writes the Wi-Fi password as plain text. Needs a decision: LE Secure Connections pairing with encrypted characteristics, or an app-level key exchange. Not blocking the simulation.

## ISS-003 Hub tool pages not styled/checked on screen (open, first seen 2026-11-13)
Hub + tools `s31` and `home` were checked headless only (offscreen Qt, logic asserts). Layout on a real screen and real BLE/serial not seen yet.

## ISS-004 Windows firewall / network for the Wi-Fi link (open, first seen 2026-11-13)
The simulator listens on TCP 47600 and UDP 47601 on all PC adapters (several virtual adapters exist: 192.168.115.x, 192.168.152.x, 192.168.1.x). Windows Firewall may block inbound traffic on the first run; the S31 must be on the same LAN as the PC (192.168.1.x) and the router must not isolate Wi-Fi clients. Not tested with a real S31.

## ISS-005 Center firmware never compiled or run (open, first seen 2026-11-14)
All of Center/Firmware was written without a build (agent rule). Expect compile errors on the first `idf.py build`, especially: NimBLE and lwIP includes/APIs on the ESP32-S31 preview target, `esp_console` UART config macros on IDF 6.1, component REQUIRES lists. Also unconfirmed: PSRAM mode/speed and flash mode/frequency (left unset), console port choice (UART0 assumed), WakeNet9 "Hey Kira" on S31. Fix list goes here as the user reports build/run results.

## ISS-006 Audio + wake word unverified assumptions (open, first seen 2026-11-14)
(1) PSRAM set to OCT 200 MHz from the IDF S31 Kconfig reference, not from the board's own defaults. (2) esp_codec_dev and esp-sr are pulled by the component manager with loose versions (>=1.6.0 and *); the esp-sr Kconfig symbol names (CONFIG_SR_WN_WN9_HEYKIRA_TTS3, CONFIG_SR_MN_*_NONE) and API (afe_config_init "M") come from docs, not from a build. (3) WakeNet9 "Hey Kira" on ESP32-S31 is unconfirmed (docs list WakeNet9 for S3/P4; the ESP-SR README lists S31 as a supported target). (4) The I2S is standard (Philips) mono through esp_codec_dev, while the board definition uses TDM stereo with a reference channel: if the mic level is silent, try the TDM layout. (5) I2C/MCLK pins are marked TO_BE_CONFIRMED in the source file.

## ISS-007 Project component `hal` shadowed the ESP-IDF `hal` component (fixed in source 2026-11-14, awaiting user build)
First build failed with `hal/etm_types.h: No such file` (esp_http_server -> esp_timer -> esp_etm.h). Cause: Center/Firmware/components/hal had the same name as the IDF component `hal`, so the project copy replaced it and every `hal/...` IDF header vanished. Fix: renamed to `0_hal` (rule: project component names never equal an IDF component name; numeric tier prefix, see CLAUDE.md). Run `idf.py fullclean` / set-target again before building.
