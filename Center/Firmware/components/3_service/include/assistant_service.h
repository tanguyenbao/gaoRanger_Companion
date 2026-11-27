#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/* The voice assistant life cycle, in one place:
 *   LISTENING  wake word engine running, nothing else (cheap)
 *   wake word -> light + sound, the engine is STOPPED to free its RAM, a Gemini Live session starts
 *   SESSION    Gemini Live streams and talks; no wake word engine
 *   session ends (the model said goodbye, a timeout, an error, `gemini stop`) -> light + sound, the engine STARTS again.
 * Needs audio_service, feedback_service, wakeword_service and gemini_live_service. */

/* Applies the saved microphone gain and volume, hooks the wake word and the session end, starts the task. */
esp_err_t assistant_service_start(void);

/* true: the wake-word engine runs while listening (the normal state). false (BLE mode): the engine is stopped and its RAM
 * freed, sessions are refused. Returns ESP_ERR_INVALID_STATE when asked to disable during a conversation. Not from the
 * assistant task. Initial value is false: main enables it once the connectivity mode is known. */
esp_err_t assistant_service_set_listening_enabled(bool enabled);
bool assistant_service_is_listening_enabled(void);

/* Same as hearing the wake word (for tests). ESP_ERR_INVALID_STATE unless listening. */
esp_err_t assistant_service_request_session(void);

/* Ends a running session. */
void assistant_service_request_stop(void);

/* "listening", "starting", "session" or "ending". */
const char *assistant_service_get_state_text(void);
