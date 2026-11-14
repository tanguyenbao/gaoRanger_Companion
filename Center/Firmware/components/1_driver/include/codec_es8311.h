#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "hal_audio_bus.h"

/* ES8311 audio codec through esp_codec_dev: playback to the NS4150B speaker amplifier and the onboard microphone.
 * The format is mono, 16 bit, 16 kHz in both directions (what the wake-word engine needs). The codec driver switches the
 * amplifier on while playing and off otherwise (board pin 57, active high). */

#define CODEC_SAMPLE_RATE_HZ   16000

/* Creates the control, data and codec interfaces on the given buses. Call once. */
esp_err_t codec_es8311_init(const hal_audio_bus_t *bus);

/* Opens playback and recording (starts the I2S channels). Call once after init. */
esp_err_t codec_es8311_open(void);

/* Blocking read of `bytes` bytes of microphone audio (16-bit mono samples). */
esp_err_t codec_es8311_read(void *buffer, size_t bytes);

/* Blocking write of `bytes` bytes of 16-bit mono samples to the speaker. */
esp_err_t codec_es8311_write(const void *data, size_t bytes);

/* Speaker volume 0..100. */
esp_err_t codec_es8311_set_volume(int percent);

/* Microphone gain in dB (the codec supports about 0..37.5 dB in 3 dB steps). */
esp_err_t codec_es8311_set_mic_gain(float gain_db);
