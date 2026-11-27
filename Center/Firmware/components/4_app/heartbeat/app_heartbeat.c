#include "app_heartbeat.h"

#include "audio_service.h"
#include "ble_provisioning_service.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "home_link_service.h"
#include "wakeword_service.h"
#include "connectivity_service.h"
#include "wifi_service.h"

#define HEARTBEAT_PERIOD_MS 10000

static const char *TAG = "heartbeat";

static void heartbeat_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        char wifi_status[48];
        wifi_service_get_status_text(wifi_status, sizeof(wifi_status));
        const hal_ble_state_t ble_state = ble_provisioning_service_get_state();
        ESP_LOGI(TAG, "mode=%s wifi=%s ble=%s link=%s audio=%s wake=%s detections=%u", connectivity_service_get_mode_text(), wifi_status,
                 ble_state == HAL_BLE_STATE_CONNECTED ? "connected" : (ble_state == HAL_BLE_STATE_ADVERTISING ? "advertising" : "off"),
                 home_link_service_state_text(home_link_service_get_state()), audio_service_is_running() ? "on" : "off",
                 wakeword_service_is_running() ? "on" : "off", (unsigned)wakeword_service_get_detection_count());
        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_PERIOD_MS));
    }
}

esp_err_t app_heartbeat_start(void)
{
    return xTaskCreate(heartbeat_task, "heartbeat", 3072, NULL, 1, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
