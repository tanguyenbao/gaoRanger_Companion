#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* Wake-word detection ("Hey Kira", ESP-SR WakeNet) on the microphone stream of audio_service.
 * The model is chosen in sdkconfig (CONFIG_SR_WN_WN9_HEYKIRA_TTS3) and read from the `model` partition.
 * This service only reports the detection; what follows (Gemini session, LED, sounds) is decided in the app layer.
 * It can be stopped to give its RAM back while a Gemini session runs, and started again afterwards. */

/* Called from the detection task when the wake word is heard. Must return quickly. */
typedef void (*wakeword_callback_t)(void *context);

/* Creates the AFE (single microphone, no echo reference) and starts feeding it from audio_service.
 * Needs audio_service_start first. */
esp_err_t wakeword_service_start(void);

/* Stops the detection and frees the AFE, the model list and the buffers. Call it from any task EXCEPT the detection
 * callback (the detect task cannot wait for itself). start can be called again afterwards. */
esp_err_t wakeword_service_stop(void);

void wakeword_service_set_callback(wakeword_callback_t callback, void *context);

bool wakeword_service_is_running(void);

/* Number of detections since boot. */
uint32_t wakeword_service_get_detection_count(void);

/* Name of the loaded wake-word model (empty when not running). */
const char *wakeword_service_get_model_name(void);
