#include "assistant_service.h"

#include <string.h>

#include "audio_service.h"
#include "config_service.h"
#include "esp_log.h"
#include "feedback_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "gemini_live_service.h"
#include "home_link_service.h"
#include "wakeword_service.h"

#define ASSISTANT_TASK_STACK      4096
#define ASSISTANT_TASK_PRIORITY   5
#define EVENT_QUEUE_LENGTH        6
#define AFTER_GOODBYE_DELAY_MS    900    /* let the goodbye sound die out before the microphone listens for the wake word */
#define RESTART_RETRY_MS          2000
#define RESTART_ATTEMPTS          3

typedef enum {
    EVENT_WAKE_WORD,
    EVENT_REQUEST_SESSION,
    EVENT_SESSION_ENDED,
    EVENT_SESSION_FAILED,
} assistant_event_t;

typedef enum {
    STATE_LISTENING,
    STATE_STARTING,
    STATE_SESSION,
    STATE_ENDING,
} assistant_state_t;

static const char *TAG = "assistant";

static QueueHandle_t event_queue;
static SemaphoreHandle_t wake_mutex;          /* wake-word engine start/stop, so a mode switch never overlaps a restart */
static volatile assistant_state_t state = STATE_LISTENING;
static volatile bool listening_enabled;       /* false in BLE mode: the engine stays off and sessions are refused */

static void post_event(assistant_event_t event)
{
    if (event_queue != NULL) {
        xQueueSend(event_queue, &event, 0);
    }
}

/* Called from the wake-word detect task: only posts, the engine cannot stop itself from here. */
/* A report from the Node (a move was played): Kira says it when a conversation is running, otherwise it is dropped. */
static void on_device_event(const char *text)
{
    gemini_live_service_notify_device_event(text);
}

static void on_wake_word(void *context)
{
    (void)context;
    post_event(EVENT_WAKE_WORD);
}

/* Called from the Gemini session task. */
static void on_session_ended(const char *reason, bool is_error, void *context)
{
    (void)context;
    ESP_LOGI(TAG, "session ended: %s%s", reason, is_error ? " (error)" : "");
    post_event(is_error ? EVENT_SESSION_FAILED : EVENT_SESSION_ENDED);
}

static void start_wake_word_again(void)
{
    for (int attempt = 1; attempt <= RESTART_ATTEMPTS; attempt++) {
        xSemaphoreTake(wake_mutex, portMAX_DELAY);
        if (!listening_enabled) {
            xSemaphoreGive(wake_mutex);
            return;   /* BLE mode started meanwhile: the engine must stay off */
        }
        /* the engine normally never stopped during the session (start returns OK when it runs): detection is switched back on */
        esp_err_t result = wakeword_service_start();
        if (result == ESP_OK) {
            result = wakeword_service_set_detection_enabled(true);
        }
        xSemaphoreGive(wake_mutex);
        if (result == ESP_OK) {
            return;
        }
        ESP_LOGE(TAG, "wake-word engine did not start again (attempt %d of %d)", attempt, RESTART_ATTEMPTS);
        vTaskDelay(pdMS_TO_TICKS(RESTART_RETRY_MS));
    }
    ESP_LOGE(TAG, "giving up on the wake word; `gemini start` still opens a conversation");
}

/* Wake word heard (or a manual request): light and sound, then open the session. On this board the voice front-end keeps
 * running during the session (echo cancellation and noise reduction clean the speech sent to Gemini); only its wake-word
 * model is switched off. The 8 MB PSRAM leaves room for it next to the session buffers. */
static void begin_session(void)
{
    state = STATE_STARTING;
    feedback_service_play(FEEDBACK_WAKE);
    xSemaphoreTake(wake_mutex, portMAX_DELAY);
    esp_err_t result = wakeword_service_start();   /* no-op when it runs; starts it for a manual request after a failed restart */
    if (result == ESP_OK) {
        result = wakeword_service_set_detection_enabled(false);
    }
    xSemaphoreGive(wake_mutex);
    if (result == ESP_OK) {
        result = gemini_live_service_start_session();
    }
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "session did not start: %s", esp_err_to_name(result));
        feedback_service_play(FEEDBACK_ERROR);
        vTaskDelay(pdMS_TO_TICKS(AFTER_GOODBYE_DELAY_MS));
        start_wake_word_again();
        state = STATE_LISTENING;
        return;
    }
    state = STATE_SESSION;
}

static void finish_session(bool is_error)
{
    state = STATE_ENDING;
    feedback_service_play(is_error ? FEEDBACK_ERROR : FEEDBACK_GOODBYE);
    vTaskDelay(pdMS_TO_TICKS(AFTER_GOODBYE_DELAY_MS));
    start_wake_word_again();
    state = STATE_LISTENING;
}

static void assistant_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        assistant_event_t event;
        if (xQueueReceive(event_queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        switch (event) {
        case EVENT_WAKE_WORD:
        case EVENT_REQUEST_SESSION:
            if (state == STATE_LISTENING && listening_enabled) {
                begin_session();
            }
            break;
        case EVENT_SESSION_ENDED:
        case EVENT_SESSION_FAILED:
            if (state == STATE_SESSION || state == STATE_STARTING) {
                finish_session(event == EVENT_SESSION_FAILED);
            }
            break;
        }
    }
}

esp_err_t assistant_service_start(void)
{
    event_queue = xQueueCreate(EVENT_QUEUE_LENGTH, sizeof(assistant_event_t));
    wake_mutex = xSemaphoreCreateMutex();
    if (event_queue == NULL || wake_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    if (audio_service_is_running()) {
        audio_service_set_mic_gain((float)config_service_load_mic_gain_db());
        audio_service_set_volume(config_service_load_volume_percent());
    }
    wakeword_service_set_callback(on_wake_word, NULL);
    gemini_live_service_set_ended_callback(on_session_ended, NULL);
    home_link_service_set_event_callback(on_device_event);
    if (xTaskCreate(assistant_task, "assistant", ASSISTANT_TASK_STACK, NULL, ASSISTANT_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t assistant_service_set_listening_enabled(bool enabled)
{
    if (enabled) {
        listening_enabled = true;
        xSemaphoreTake(wake_mutex, portMAX_DELAY);
        const esp_err_t result = state == STATE_LISTENING ? wakeword_service_start() : ESP_OK;   /* otherwise finish_session restarts it */
        xSemaphoreGive(wake_mutex);
        return result;
    }
    if (state != STATE_LISTENING) {
        return ESP_ERR_INVALID_STATE;   /* a conversation is running: do not cut it */
    }
    listening_enabled = false;
    xSemaphoreTake(wake_mutex, portMAX_DELAY);
    const esp_err_t result = wakeword_service_stop();
    xSemaphoreGive(wake_mutex);
    return result;
}

bool assistant_service_is_listening_enabled(void)
{
    return listening_enabled;
}

esp_err_t assistant_service_request_session(void)
{
    if (state != STATE_LISTENING || !listening_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    post_event(EVENT_REQUEST_SESSION);
    return ESP_OK;
}

void assistant_service_request_stop(void)
{
    gemini_live_service_stop_session();
}

const char *assistant_service_get_state_text(void)
{
    switch (state) {
    case STATE_LISTENING: return "listening";
    case STATE_STARTING:  return "starting";
    case STATE_SESSION:   return "session";
    case STATE_ENDING:    return "ending";
    }
    return "unknown";
}
