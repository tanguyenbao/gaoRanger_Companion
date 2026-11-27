# Waveshare ESP32-S3-AUDIO-Board - hardware notes for the Center firmware

Collected 2026-11-27 (written on branch `esp32s3-audio`). Every line says where it comes from.
Legend: [CONFIRMED] = read from a source by Claude, [DRAFT] = reported by the agy research job, not re-checked,
[UNKNOWN] = nobody has verified it, must be checked on the real board.

## Sources
- Waveshare docs page (read by Claude): https://docs.waveshare.com/ESP32-S3-AUDIO-Board
- Waveshare pinout picture (in this folder): `esp32-s3-audio-board_pinout.webp`
- xiaozhi-esp32 board config for this board (working community code, read by Claude):
  https://github.com/78/xiaozhi-esp32/blob/main/main/boards/waveshare/esp32-s3-audio-board/config.h
- agy research report (Gemini 3.8 Flash Medium, one job). Its sources: Waveshare wiki / schematic PDF, the ESPHome project
  `MichalZaniewicz/esphome-waveshare-esp32-s3-audio-va`, Espressif esp-sr / esp_codec_dev docs. The Waveshare wiki and
  the schematic PDF returned HTTP 403 to Claude, so the agy claims that only come from there are [DRAFT].
  (The model named in the global rules, "Gemini 3.5 Flash (Medium)", is not offered by agy any more; 3.8 Flash was used.)

## Chip and memory
- ESP32-S3R8 (dual core LX7, 240 MHz), 8 MB PSRAM stacked, 16 MB external flash, Wi-Fi 2.4 GHz + BLE 5. [CONFIRMED, docs page]
- PSRAM is octal (R8 = octal 8 MB): `CONFIG_SPIRAM_MODE_OCT`. 80 MHz is the normal S3R8 speed. [DRAFT for the speed]
- Flash mode (QIO/DIO) is not stated anywhere: not set in sdkconfig.defaults, the IDF default is used. [UNKNOWN]
- Target is plain `esp32s3` (no `--preview`). ESP-IDF 5.x and 6.x both support it.

## Audio
- ES7210 (4-channel ADC) takes the microphones, ES8311 (mono DAC/codec) drives the speaker through the power amplifier.
  Two digital-class MEMS microphones (the docs call it a "dual microphone array" with noise reduction and echo cancellation). [CONFIRMED]
- I2C control: SDA GPIO11, SCL GPIO10. [CONFIRMED, pinout picture and xiaozhi]
- I2S (shared by both codecs, ESP is master): MCLK GPIO12, BCLK GPIO13, WS GPIO14. [CONFIRMED]
- Data pins: **the picture labels GPIO15 = I2S_DOUT and GPIO16 = I2S_DIN, xiaozhi has DIN = GPIO15 and DOUT = GPIO16.**
  Both are consistent if the picture names the pins from the codec's side. The firmware follows xiaozhi (working code):
  ESP receives the microphones on GPIO15 and sends the speaker data on GPIO16. If nothing is heard or nothing plays, swap them
  in `board_s3_audio.h`. [CONFIRMED conflict, resolution by reasoning]
- Codec I2C addresses: ES8311 0x18 (7 bit, `ES8311_CODEC_DEFAULT_ADDR` 0x30 in esp_codec_dev 8-bit form), ES7210 0x40 (7 bit, 0x80 8-bit form).
  xiaozhi uses the esp_codec_dev defaults for both, so they are right. [CONFIRMED through xiaozhi]
- **Echo reference:** xiaozhi sets `AUDIO_INPUT_REFERENCE true` on this board, which means the ES8311 output is looped back
  into an ES7210 channel in hardware (the agy report says MIC3). Which ES7210 channel carries it is [DRAFT];
  the firmware prints the level of every raw channel so it can be checked (see "How to verify" below).
- ES7210 gain 0..37.5 dB; ES8311 microphone path is NOT used on this board.
- Speaker power amplifier enable = **EXIO8 of the TCA9555 expander, not a GPIO** (pinout picture "PA_EN EXIO8"). [CONFIRMED]
  Active high. [DRAFT: the picture does not give the polarity; NS4150-type amplifiers are active high]

## IO expander TCA9555 (same I2C bus)
- Address 0x20 (7 bit, A0..A2 = 0): xiaozhi `ESP_IO_EXPANDER_I2C_TCA9555_ADDRESS_000`. [CONFIRMED]
- EXIO0..EXIO7 = port 0, EXIO8..EXIO15 = port 1. Registers: input 0x00/0x01, output 0x02/0x03, polarity 0x04/0x05, config 0x06/0x07 (1 = input). [TCA9555 datasheet standard]
- From the picture: EXIO0 LCD_RST, EXIO1 TP_RST, EXIO2 TP_INT, EXIO3 SD_CD_PIN, EXIO4 RTC_INT, EXIO5 camera PWDN, EXIO6 camera SET,
  EXIO8 PA_EN, EXIO9/10/11 KEY1/KEY2/KEY3. [CONFIRMED, picture]
- agy also claimed that EXIO7 switches GPIO19/20 between USB and the camera header. Not in the picture and not in xiaozhi: [DRAFT].
  **The firmware never writes port 0 of the expander** (it only touches EXIO8 on port 1), so EXIO7 stays untouched.

## Other pins (picture)
- WS2812 data GPIO38. The docs page says there are **7 ring RGB LEDs** in a chain, so the firmware sends 7 pixels. [CONFIRMED]
- BOOT button GPIO0, KEY1..3 on the expander. [CONFIRMED]
- TF card: CMD GPIO42, CLK GPIO40, DATA GPIO41. LCD (SPI) GPIO3..9, touch on the I2C bus. Camera on GPIO1,2,17,18,21,39,43..48. Not used by the Center.
- RTC PCF85063 on the I2C bus (address 0x51 [DRAFT]).

## USB / console
- The USB-C port is the ESP32-S3 native USB Serial/JTAG (GPIO19 = D-, GPIO20 = D+). [DRAFT for the GPIO numbers, they are the fixed S3 USB pins]
- GPIO19/20 are also on the pin header next to the screen interface: keep them free. GPIO43/44 (the default UART0 pins) are camera lines,
  so the console is **USB Serial/JTAG**, decided by the user on 2026-11-27.
- After flashing, the USB device re-enumerates: the COM port can change.

## Voice front-end (esp-sr AFE) on this board
- ESP32-S3 is the main target of esp-sr: AEC + speech enhancement for 2 microphones (beam-forming/BSS) + noise suppression + VAD + WakeNet. [CONFIRMED, esp-sr headers v2.x in managed_components]
- Input format letters (`afe_config_init`): M = microphone, R = playback reference, N = unused channel. The firmware feeds `"MMR"`
  (two microphones + the hardware echo reference), 16 kHz, 16 bit. [CONFIRMED in esp_afe_config.h]
- ES7210 with 3 or 4 microphones selected switches itself into TDM mode (4 x 16 bit per frame); esp_codec_dev reads it through a
  stereo I2S port with 32-bit slots (that is what `bits_per_sample = 32, channel = 2` means for the ES7210). [CONFIRMED in esp_codec_dev 1.6.2 source]
  One 32-bit word holds two 16-bit samples, first sample in the high half, so the int16 view of the raw buffer is pairwise swapped.
  Slot order of the four ES7210 channels is [UNKNOWN] and is configured in `board_s3_audio.h`.
- Components: `espressif/esp_codec_dev` (ES7210 + ES8311 drivers inside), `espressif/esp-sr`.

## How to verify on the real board (Sir does the build/flash)
1. `audio level` prints the RMS of the four raw channels. Speak near the board: two channels move (the microphones).
   `audio level 5` while a second terminal or a person triggers `audio beep 1000 3000`; then watch the levels: the channel that moves with the tone is the echo reference.
   If the mapping differs from `board_s3_audio.h`, change the three `BOARD_AUDIO_RAW_INDEX_*` numbers there.
2. If the reference level is zero while a tone plays, the hardware loopback is not on that ES7210 channel: AEC then has no
   reference and `BOARD_AUDIO_ECHO_REFERENCE` can be set to 0 to feed `"MM"` (noise reduction only, no AEC).
3. If the speaker is silent, check the log line `PA enable` (expander) and then swap the two data pins (see Audio).
