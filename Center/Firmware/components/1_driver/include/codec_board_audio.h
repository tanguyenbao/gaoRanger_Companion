#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "hal_audio_bus.h"

/* The audio chips of the Waveshare ESP32-S3-AUDIO-Board through esp_codec_dev:
 *  - ES7210 4-channel ADC: the two microphones and the hardware echo reference (the ES8311 output looped back), in TDM mode;
 *  - ES8311 DAC: the speaker. Its power amplifier is switched by EXIO8 of the TCA9555 IO expander (not a GPIO), so this driver
 *    gives esp_codec_dev its own small GPIO interface that talks to the expander.
 * Both directions run at 16 kHz on stereo I2S with 32-bit slots. Capture is raw: BOARD_AUDIO_RAW_CHANNELS int16 per frame, in the
 * order and with the swap described in board_s3_audio.h. Playback is mono 16 bit. */

#define CODEC_SAMPLE_RATE_HZ   16000

/* Creates the control, data and codec interfaces on the given buses and the IO expander. Call once. */
esp_err_t codec_board_audio_init(const hal_audio_bus_t *bus);

/* Opens capture and playback (starts the I2S channels) and sets the amplifier pin. Call once after init. */
esp_err_t codec_board_audio_open(void);

/* Blocking read of `frame_count` raw capture frames into `raw_frames` (frame_count x BOARD_AUDIO_RAW_CHANNELS int16). */
esp_err_t codec_board_audio_read_raw(int16_t *raw_frames, size_t frame_count);

/* Blocking write of `sample_count` mono 16-bit samples to the speaker. */
esp_err_t codec_board_audio_write(const int16_t *samples, size_t sample_count);

/* Speaker volume 0..100. */
esp_err_t codec_board_audio_set_volume(int percent);

/* Gain of the two microphone channels in dB (ES7210: 0..37.5). The echo-reference channel keeps BOARD_AUDIO_REFERENCE_GAIN_DB. */
esp_err_t codec_board_audio_set_mic_gain(float gain_db);
