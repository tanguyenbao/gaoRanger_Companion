#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Voice front-end and wake-word detection ("Hey Kira", ESP-SR AFE + WakeNet) on the capture stream of audio_service.
 * Input: microphone A, microphone B and the hardware echo reference ("MMR"). The AFE cancels the speaker echo, enhances
 * the speech with both microphones, suppresses noise and runs the wake-word model.
 * The model is chosen in sdkconfig (CONFIG_SR_WN_WN9_HEYKIRA_TTS3) and read from the `model` partition.
 * This service reports the detection and hands out the cleaned speech; what follows (Gemini session, LED, sounds) is decided
 * in the app layer. The engine stays running during a Gemini session (so the echo cancellation keeps working) with the
 * wake-word detection switched off. It can still be stopped to give its RAM back and started again. */

/* Called from the detection task when the wake word is heard. Must return quickly. */
typedef void (*wakeword_callback_t)(void *context);

/* Called from the detection task with every block of cleaned mono 16 kHz speech (sample_count samples). Must return quickly. */
typedef void (*wakeword_audio_consumer_t)(const int16_t *samples, size_t sample_count, void *context);

/* Creates the AFE and starts feeding it from audio_service. Detection is enabled after every start.
 * Needs audio_service_start first. */
esp_err_t wakeword_service_start(void);

/* Stops the engine and frees the AFE, the model list and the buffers. Call it from any task EXCEPT the detection
 * callback (the detect task cannot wait for itself). start can be called again afterwards. */
esp_err_t wakeword_service_stop(void);

void wakeword_service_set_callback(wakeword_callback_t callback, void *context);

/* Registers (or clears with NULL) the single consumer of the cleaned speech (the Gemini session). */
void wakeword_service_set_audio_consumer(wakeword_audio_consumer_t consumer, void *context);

/* Switches the wake-word model on or off while the rest of the front-end (echo cancellation, noise reduction) keeps running.
 * ESP_ERR_INVALID_STATE when the engine is not running. */
esp_err_t wakeword_service_set_detection_enabled(bool enabled);

bool wakeword_service_is_running(void);

/* Number of detections since boot. */
uint32_t wakeword_service_get_detection_count(void);

/* Name of the loaded wake-word model (empty when not running). */
const char *wakeword_service_get_model_name(void);
