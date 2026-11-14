#include "connectivity_service.h"

#include "assistant_service.h"
#include "ble_provisioning_service.h"
#include "board_s31_coreboard.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "feedback_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hal_button.h"
#include "wifi_service.h"

#define TASK_STACK_BYTES        6144      /* leaving BLE mode restarts the wake-word engine from this task */
#define TASK_PRIORITY           4
#define EVENT_QUEUE_LENGTH      4
#define POLL_INTERVAL_MS        100
#define BUTTON_HOLD_MS          1500
#define BLE_MODE_TIMEOUT_MS     (3 * 60 * 1000)
#define AFTER_SEND_DELAY_MS     600       /* let the GATT write response reach the phone before BLE goes down */
#define AUTO_RETRY_DELAY_MS     10000     /* after a refused automatic switch (a conversation is running) */

typedef enum {
    EVENT_REQUEST_BLE_ON,
    EVENT_REQUEST_BLE_OFF,
    EVENT_BUTTON_HOLD,
    EVENT_CREDENTIALS_SENT,
} connectivity_event_t;

static const char *TAG = "connectivity";

static QueueHandle_t event_queue;
static volatile connectivity_mode_t mode = CONNECTIVITY_MODE_NETWORK;
static int64_t ble_mode_started_ms;
static int64_t next_automatic_attempt_ms;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void post_event(connectivity_event_t event)
{
    if (event_queue != NULL) {
        xQueueSend(event_queue, &event, 0);
    }
}

/* Called from the NimBLE host task: only posts. */
static void on_credentials_sent(void)
{
    post_event(EVENT_CREDENTIALS_SENT);
}

/* Order matters: wake word first (frees the most RAM and the microphone), then the Wi-Fi radio, then BLE gets both. */
static bool enter_ble_mode(void)
{
    esp_err_t result = assistant_service_set_listening_enabled(false);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "BLE mode refused: %s (a conversation is running?)", esp_err_to_name(result));
        feedback_service_play(FEEDBACK_ERROR);
        return false;
    }
    wifi_service_set_enabled(false);
    result = ble_provisioning_service_start();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "BLE did not start: %s, going back to the network", esp_err_to_name(result));
        wifi_service_set_enabled(true);
        assistant_service_set_listening_enabled(true);
        feedback_service_play(FEEDBACK_ERROR);
        return false;
    }
    mode = CONNECTIVITY_MODE_BLE;
    ble_mode_started_ms = now_ms();
    ESP_LOGW(TAG, "BLE ON: Wi-Fi and wake word are off. Send the Wi-Fi from the PC tool `s31`%s",
             wifi_service_has_saved_network() ? " (or hold BOOT to go back to the saved network)" : "");
    feedback_service_play(FEEDBACK_BLE_ON);
    return true;
}

/* Order matters: BLE down first (the radio is free), then Wi-Fi, then the wake word. */
static void leave_ble_mode(void)
{
    ble_provisioning_service_stop();
    wifi_service_set_enabled(true);
    mode = CONNECTIVITY_MODE_NETWORK;
    next_automatic_attempt_ms = now_ms() + AUTO_RETRY_DELAY_MS;
    ESP_LOGI(TAG, "BLE OFF: Wi-Fi back on, starting the wake word");
    feedback_service_play(FEEDBACK_BLE_OFF);
    const esp_err_t result = assistant_service_set_listening_enabled(true);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "wake word did not start: %s", esp_err_to_name(result));
    }
}

static void leave_ble_mode_if_allowed(void)
{
    if (!wifi_service_has_saved_network()) {
        ESP_LOGW(TAG, "no saved Wi-Fi: staying in BLE mode, send the network from the PC tool");
        feedback_service_play(FEEDBACK_ERROR);
        return;
    }
    leave_ble_mode();
}

static void handle_event(connectivity_event_t event)
{
    switch (event) {
    case EVENT_REQUEST_BLE_ON:
        if (mode == CONNECTIVITY_MODE_NETWORK) {
            enter_ble_mode();
        }
        break;
    case EVENT_REQUEST_BLE_OFF:
        if (mode == CONNECTIVITY_MODE_BLE) {
            leave_ble_mode_if_allowed();
        }
        break;
    case EVENT_BUTTON_HOLD:
        if (mode == CONNECTIVITY_MODE_NETWORK) {
            enter_ble_mode();
        } else {
            leave_ble_mode_if_allowed();
        }
        break;
    case EVENT_CREDENTIALS_SENT:
        if (mode == CONNECTIVITY_MODE_BLE) {
            vTaskDelay(pdMS_TO_TICKS(AFTER_SEND_DELAY_MS));
            leave_ble_mode();   /* the credentials are already saved and requested by the BLE handler */
        }
        break;
    }
}

/* One event per hold, fired while the button is still down, so the user gets the feedback without letting go. */
static void poll_button(int64_t now, int64_t *pressed_since_ms, bool *hold_reported)
{
    if (!hal_button_is_pressed(BOARD_BOOT_BUTTON_GPIO)) {
        *pressed_since_ms = 0;
        *hold_reported = false;
        return;
    }
    if (*pressed_since_ms == 0) {
        *pressed_since_ms = now;
    } else if (!*hold_reported && now - *pressed_since_ms >= BUTTON_HOLD_MS) {
        *hold_reported = true;
        post_event(EVENT_BUTTON_HOLD);
    }
}

static void check_automatic_switch(int64_t now)
{
    if (mode == CONNECTIVITY_MODE_NETWORK) {
        const bool no_network = !wifi_service_has_saved_network() || wifi_service_has_failed();
        if (no_network && now >= next_automatic_attempt_ms) {
            ESP_LOGW(TAG, "no network (%s): switching to BLE mode",
                     wifi_service_has_saved_network() ? "every Wi-Fi retry failed" : "no saved Wi-Fi");
            if (!enter_ble_mode()) {
                next_automatic_attempt_ms = now + AUTO_RETRY_DELAY_MS;
            }
        }
    } else if (now - ble_mode_started_ms >= BLE_MODE_TIMEOUT_MS && wifi_service_has_saved_network()) {
        ESP_LOGI(TAG, "BLE mode idle for %d s: trying the saved network again", BLE_MODE_TIMEOUT_MS / 1000);
        leave_ble_mode();
    }
}

static void supervisor_task(void *parameter)
{
    (void)parameter;
    int64_t pressed_since_ms = 0;
    bool hold_reported = false;
    for (;;) {
        connectivity_event_t event;
        if (xQueueReceive(event_queue, &event, pdMS_TO_TICKS(POLL_INTERVAL_MS)) == pdTRUE) {
            handle_event(event);
        }
        const int64_t now = now_ms();
        poll_button(now, &pressed_since_ms, &hold_reported);
        check_automatic_switch(now);
    }
}

esp_err_t connectivity_service_start(void)
{
    event_queue = xQueueCreate(EVENT_QUEUE_LENGTH, sizeof(connectivity_event_t));
    if (event_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    ble_provisioning_service_set_credentials_callback(on_credentials_sent);
    const esp_err_t button_result = hal_button_init(BOARD_BOOT_BUTTON_GPIO);
    if (button_result != ESP_OK) {
        ESP_LOGE(TAG, "BOOT button init failed: %s (BLE can still be switched with `ble on|off`)", esp_err_to_name(button_result));
    }

    mode = CONNECTIVITY_MODE_NETWORK;
    if (!wifi_service_has_saved_network()) {
        enter_ble_mode();   /* no network known: BLE straight away */
    }
    if (xTaskCreate(supervisor_task, "connectivity", TASK_STACK_BYTES, NULL, TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return button_result;
}

connectivity_mode_t connectivity_service_get_mode(void)
{
    return mode;
}

const char *connectivity_service_get_mode_text(void)
{
    return mode == CONNECTIVITY_MODE_BLE ? "ble" : "network";
}

void connectivity_service_request_ble(bool on)
{
    post_event(on ? EVENT_REQUEST_BLE_ON : EVENT_REQUEST_BLE_OFF);
}
