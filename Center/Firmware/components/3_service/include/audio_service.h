#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Audio service: owns the codec, runs one capture task (16 kHz, 16 bit, mono) that measures the input level and hands
 * every chunk to an optional consumer (the wake-word engine), and plays tones through the speaker. */

#define AUDIO_CAPTURE_CHUNK_SAMPLES   256

/* Called from the capture task with every chunk of microphone samples. Must return quickly. */
typedef void (*audio_capture_consumer_t)(const int16_t *samples, size_t sample_count, void *context);

typedef struct {
    int16_t peak;            /* largest absolute sample since the last call */
    uint16_t rms;            /* root mean square since the last call */
    uint32_t sample_count;   /* samples measured; 0 means the capture task delivered nothing */
} audio_level_t;

/* Initialises the buses and the codec and starts the capture task. */
esp_err_t audio_service_start(void);

/* Registers (or clears with NULL) the single consumer of microphone chunks. */
void audio_service_set_capture_consumer(audio_capture_consumer_t consumer, void *context);

/* Returns the level measured since the previous call and starts a new measurement window. */
audio_level_t audio_service_take_level(void);

/* Plays a sine tone and returns when it has been written to the codec. frequency 100..4000 Hz, duration 10..3000 ms. */
esp_err_t audio_service_play_tone(uint32_t frequency_hz, uint32_t duration_ms);

/* Plays 16 kHz mono 16 bit samples and returns when they have been written to the codec (the codec's own rate). */
esp_err_t audio_service_play_pcm(const int16_t *samples, size_t sample_count);

esp_err_t audio_service_set_volume(int percent);

/* gain_db 0..42; the ES8311 amplifier has 6 dB steps (0, 6, 12 ... 42), other values round down to the step. */
esp_err_t audio_service_set_mic_gain(float gain_db);

/* True once the codec answered on I2C and the capture task is running. */
bool audio_service_is_running(void);
