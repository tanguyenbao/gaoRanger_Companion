#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "board_s3_audio.h"
#include "esp_err.h"

/* Audio service: owns the codec, runs one capture task (16 kHz, 16 bit) that measures the input levels and hands every chunk
 * to an optional consumer (the wake-word / voice front-end), and plays tones and PCM through the speaker.
 *
 * Capture chunks are frames of AUDIO_CAPTURE_CHANNELS interleaved int16: microphone A, microphone B and, when the board has
 * the hardware echo reference (BOARD_AUDIO_ECHO_REFERENCE), the playback reference. That is exactly the layout the esp-sr
 * front-end wants ("MMR" or "MM"). Which raw ES7210 channel is which is set in board_s3_audio.h. */

#define AUDIO_CAPTURE_FRAMES      256
#define AUDIO_CAPTURE_CHANNELS    (BOARD_AUDIO_ECHO_REFERENCE ? 3 : 2)

/* Called from the capture task with every chunk: frame_count frames of AUDIO_CAPTURE_CHANNELS samples. Must return quickly. */
typedef void (*audio_capture_consumer_t)(const int16_t *frames, size_t frame_count, void *context);

typedef struct {
    int16_t peak;            /* largest absolute sample of microphone A since the last call */
    uint16_t rms;            /* root mean square of microphone A since the last call */
    uint32_t sample_count;   /* frames measured; 0 means the capture task delivered nothing */
    uint16_t raw_channel_rms[BOARD_AUDIO_RAW_CHANNELS];   /* RMS of each raw ES7210 position (to find the mapping) */
} audio_level_t;

/* Initialises the buses and the codecs and starts the capture task. */
esp_err_t audio_service_start(void);

/* Registers (or clears with NULL) the single consumer of capture chunks. */
void audio_service_set_capture_consumer(audio_capture_consumer_t consumer, void *context);

/* Registers (or clears with NULL) a second, passive consumer of the same chunks (the sound-direction estimate). It is called
 * after the main consumer, in the same capture task, and must return quickly. */
void audio_service_set_capture_tap(audio_capture_consumer_t consumer, void *context);

/* Returns the level measured since the previous call and starts a new measurement window. */
audio_level_t audio_service_take_level(void);

/* Plays a sine tone and returns when it has been written to the codec. frequency 100..4000 Hz, duration 10..3000 ms. */
esp_err_t audio_service_play_tone(uint32_t frequency_hz, uint32_t duration_ms);

/* Plays 16 kHz mono 16 bit samples and returns when they have been written to the codec (the codec's own rate). */
esp_err_t audio_service_play_pcm(const int16_t *samples, size_t sample_count);

/* Speaker flag: 0 while a tone or PCM is being written to the codec, otherwise the milliseconds since the last playback ended
 * (UINT32_MAX = nothing was played since boot). The wake-word engine keeps echo cancellation on only while this is small. */
uint32_t audio_service_playback_idle_ms(void);

esp_err_t audio_service_set_volume(int percent);

/* gain_db 0..37.5 for the two microphones (ES7210); larger values are clamped. */
esp_err_t audio_service_set_mic_gain(float gain_db);

/* True once the codecs answered on I2C and the capture task is running. */
bool audio_service_is_running(void);
