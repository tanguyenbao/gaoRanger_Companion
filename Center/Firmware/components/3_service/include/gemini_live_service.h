#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/* One Gemini Live API conversation over a WebSocket (wss, API key in the URL, model from NVS):
 *   setup (system instruction + tools node_command / end_session) -> stream the microphone (16 kHz PCM) ->
 *   play the model's voice (24 kHz PCM, resampled to the codec's 16 kHz) -> run tool calls -> end.
 * Half duplex: the microphone is not sent while the speaker plays (no echo canceller, the board would hear itself).
 * A session ends when the model calls end_session (after it finished speaking), when the server says goAway or closes,
 * when the connection fails, after SESSION_IDLE_TIMEOUT of silence from both sides, or on stop_session. In every case the
 * socket is closed, the memory freed and the ended callback is called once from the session task. */

typedef void (*gemini_live_ended_callback_t)(const char *reason, bool is_error, void *context);

void gemini_live_service_set_ended_callback(gemini_live_ended_callback_t callback, void *context);

/* Creates the session task and returns; connecting happens in the task. ESP_ERR_INVALID_STATE when a session is already
 * running or Wi-Fi is down, ESP_ERR_NOT_FOUND when no API key is stored, ESP_ERR_INVALID_ARG when no model is stored. */
esp_err_t gemini_live_service_start_session(void);

/* Asks a running session to end (the ended callback follows). No effect when idle. */
void gemini_live_service_stop_session(void);

bool gemini_live_service_is_active(void);

/* A report from the device (see home_link_service_set_event_callback): said out loud as a short sentence. Copied into a queue
 * of 4; returns false (dropped) when no session is active or the queue is full. Safe to call from any task. */
bool gemini_live_service_notify_device_event(const char *text);

/* "idle", "connecting", "active", "closing" plus the last end reason, for `gemini status`. */
void gemini_live_service_get_status_text(char *buffer, size_t buffer_size);

/* Numbers of the last (or running) session for diagnosing choppy sound: audio parts received, underruns (the speaker ran dry
 * in the middle of a turn), longest dry spell, longest gap between parts, least audio buffered, biggest message, session length,
 * and the internal/PSRAM heap now and at its lowest since boot. One line of key=value words. */
void gemini_live_service_get_stats_text(char *buffer, size_t buffer_size);
