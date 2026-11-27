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
