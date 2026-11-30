# Issues

One entry per issue; update in place.

## ISS-001 Node sensor name mismatch [fixed 2026-11-12] (first seen 2026-11-12)
Help said `SHT41`, kit has SI7020 (I2C1 PB8/PB9). User confirmed SI7020 is correct; command 03 renamed `SI7020`.

## ISS-S3-001 ES7210 raw channel mapping unknown [open] (first seen 2026-11-27)
Which of the four raw int16 positions is microphone A, microphone B and the echo reference is a reasoned guess (slots MIC1..MIC4, the two 16-bit halves of a 32-bit word swapped) in `board_s3_audio.h`. Check with `audio level` while speaking and during `audio beep`; fix the three `BOARD_AUDIO_RAW_INDEX_*` numbers. If the reference channel never moves with the beep, set `BOARD_AUDIO_ECHO_REFERENCE` to 0 ("MM", no AEC).

## ISS-S3-002 I2S data pin names disagree [open] (first seen 2026-11-27)
Waveshare picture: GPIO15 = I2S_DOUT, GPIO16 = I2S_DIN. xiaozhi code: DIN = 15, DOUT = 16. Firmware follows xiaozhi (ESP receives on 15, sends on 16). If silent or deaf, swap `BOARD_AUDIO_I2S_DIN_GPIO` / `DOUT` in `board_s3_audio.h`.

## ISS-S3-003 Open board facts [open] (first seen 2026-11-27)
Flash mode/frequency not stated by Waveshare (left at the IDF default). PA enable polarity (active high) and the USB mux claim about EXIO7 come from the agy research only. Waveshare wiki and schematic returned HTTP 403: re-check by hand if something misbehaves. First board run (2026-11-27): HIGH_PERF AFE ended in ESP_ERR_NO_MEM (internal free was 76 KB before the engine). Changed to LOW_COST, feed buffer no longer forced into internal RAM, PSRAM malloc threshold 2048 + Wi-Fi/lwIP buffers to PSRAM in sdkconfig.defaults, more logging at the failing steps. Not rebuilt yet. AFE log also said "noise suppression off" (AFE_TYPE_SR has no NS model; the 2-microphone BSS stage is the noise reduction) and AEC NLP_OFF.

## ISS-S3-004 Gemini session "out of memory" (internal RAM) [fix coded, NOT built or verified] (first seen 2026-11-27)
Log: wake word detected, session closed after 57 ms with `out of memory`, `heap_free=11983 heap_min=624`. Internal RAM numbers from the log: 76 KB free after boot, 29.8 KB after the AFE was created, 17.4 KB with the engine running (the front-end costs ~59 KB of internal RAM even with PSRAM allocation mode). Cause 1: my earlier sdkconfig.defaults additions (PSRAM malloc threshold, Wi-Fi/lwIP to PSRAM) never took effect because an existing `sdkconfig` is not regenerated (the log numbers before/after were identical). Cause 2: the session kept the AFE running (change of 2026-11-27), which the S31 design had avoided. Fix: engine stopped again during a session (Gemini reads microphone A through audio_service, as on S31), plus sdkconfig.defaults: mbedTLS and NimBLE host to PSRAM, Wi-Fi/lwIP buffers to PSRAM, malloc threshold 2 KB, Wi-Fi IRAM optimisations off (IRAM and DRAM share the SRAM on the S3), fewer Wi-Fi buffers. NEEDS a new sdkconfig: delete Center/Firmware/sdkconfig (or `idf.py set-target esp32s3`) before building. Open risk: stopping/starting the engine fragments internal RAM (largest block was 7.6 KB with the engine running); watch `wake-word engine did not start again`.

## ISS-S3-005 Sound side uses draft geometry [open] (first seen 2026-11-27)
The `doa` pointer compares the smoothed levels of microphone A and B (no threshold). Drafts, not measured: microphone A lies at 0 deg on the LED ring (at LED 0), microphone B opposite, LEDs evenly spaced (LED n at n*360/7 deg). Expect the first run to light the opposite or a rotated side: calibrate with `doa axis <deg>` (try 180 first), then write the verified value into `board_s3_audio.h`. The two microphone channels may differ in sensitivity, which tilts the decision for a sound in the middle; the channel mapping (`BOARD_AUDIO_RAW_INDEX_MIC_A/B`) is only verified by `audio level`. Not built, not verified on the board.
