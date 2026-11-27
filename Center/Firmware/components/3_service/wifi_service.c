#include "wifi_service.h"

#include <stdio.h>
#include <string.h>

#include "config_service.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "hal_wifi.h"

#define MAX_RETRIES 5

typedef enum {
    WIFI_STATE_IDLE,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_FAILED,
} wifi_state_t;

static const char *TAG = "wifi_service";

static SemaphoreHandle_t state_mutex;
static wifi_state_t state = WIFI_STATE_IDLE;
static bool radio_started;
static bool radio_enabled = true;     /* false while BLE owns the radio */
static bool connect_requested;
static int retry_count;
static char requested_ssid[CONFIG_SSID_MAX_LENGTH + 1];
static char requested_password[CONFIG_PASSWORD_MAX_LENGTH + 1];
static char ip_text[16];
static char failure_reason[16];

static void begin_connect_locked(void)
{
    state = WIFI_STATE_CONNECTING;
    retry_count = 0;
    ip_text[0] = '\0';
    esp_err_t result = hal_wifi_connect(requested_ssid, requested_password);
    if (result != ESP_OK) {
        state = WIFI_STATE_FAILED;
        snprintf(failure_reason, sizeof(failure_reason), "err 0x%x", (unsigned)result);
    }
}

static void on_hal_event(hal_wifi_event_t event, const char *detail)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    switch (event) {
    case HAL_WIFI_EVENT_STARTED:
        if (!radio_enabled) {
            break;   /* a late start event after the radio was switched off again */
        }
        radio_started = true;
        if (connect_requested) {
            begin_connect_locked();
        }
        break;
    case HAL_WIFI_EVENT_GOT_IP:
        state = WIFI_STATE_CONNECTED;
        retry_count = 0;
        strlcpy(ip_text, detail, sizeof(ip_text));
        ESP_LOGI(TAG, "connected, ip %s", ip_text);
        break;
    case HAL_WIFI_EVENT_DISCONNECTED:
        ip_text[0] = '\0';
        if (!connect_requested || !radio_enabled) {
            state = WIFI_STATE_IDLE;
        } else if (retry_count < MAX_RETRIES) {
            retry_count++;
            state = WIFI_STATE_CONNECTING;
            ESP_LOGW(TAG, "disconnected (reason %s), retry %d/%d", detail, retry_count, MAX_RETRIES);
            hal_wifi_connect(requested_ssid, requested_password);
        } else {
            state = WIFI_STATE_FAILED;
            snprintf(failure_reason, sizeof(failure_reason), "reason %s", detail);
            ESP_LOGE(TAG, "giving up after %d retries (reason %s)", MAX_RETRIES, detail);
        }
        break;
    }
    xSemaphoreGive(state_mutex);
}

esp_err_t wifi_service_start(void)
{
    state_mutex = xSemaphoreCreateMutex();
    if (state_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char saved_ssid[CONFIG_SSID_MAX_LENGTH + 1];
    char saved_password[CONFIG_PASSWORD_MAX_LENGTH + 1];
    if (config_service_load_wifi(saved_ssid, saved_password)) {
        strlcpy(requested_ssid, saved_ssid, sizeof(requested_ssid));
        strlcpy(requested_password, saved_password, sizeof(requested_password));
        connect_requested = true;
        ESP_LOGI(TAG, "saved network found, will connect after start");
    } else {
        ESP_LOGI(TAG, "no saved network; configure it over BLE or with `wifi connect`");
    }
    return hal_wifi_init(on_hal_event);
}

esp_err_t wifi_service_connect(const char *ssid, const char *password)
{
    if (ssid[0] == '\0' || strlen(ssid) > CONFIG_SSID_MAX_LENGTH || strlen(password) > CONFIG_PASSWORD_MAX_LENGTH) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    strlcpy(requested_ssid, ssid, sizeof(requested_ssid));
    strlcpy(requested_password, password, sizeof(requested_password));
    connect_requested = true;
    if (radio_started) {
        hal_wifi_disconnect();   /* leave a previous network; its DISCONNECTED event then counts as one retry of the new attempt */
        begin_connect_locked();
    }
    xSemaphoreGive(state_mutex);
    return ESP_OK;
}

esp_err_t wifi_service_forget(void)
{
    esp_err_t result = config_service_clear_wifi();
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    connect_requested = false;
    state = WIFI_STATE_IDLE;
    ip_text[0] = '\0';
    requested_ssid[0] = '\0';
    requested_password[0] = '\0';
    xSemaphoreGive(state_mutex);
    hal_wifi_disconnect();
    return result;
}

esp_err_t wifi_service_set_enabled(bool enabled)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (enabled == radio_enabled) {
        xSemaphoreGive(state_mutex);
        return ESP_OK;
    }
    radio_enabled = enabled;
    state = WIFI_STATE_IDLE;
    ip_text[0] = '\0';
    retry_count = 0;
    if (!enabled) {
        radio_started = false;   /* a connect request now only records the credentials, STARTED connects later */
    }
    xSemaphoreGive(state_mutex);
    const esp_err_t result = hal_wifi_set_enabled(enabled);
    ESP_LOGI(TAG, "Wi-Fi radio %s", enabled ? "on" : "off");
    return result;
}

bool wifi_service_is_enabled(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const bool enabled = radio_enabled;
    xSemaphoreGive(state_mutex);
    return enabled;
}

bool wifi_service_has_saved_network(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const bool saved = connect_requested;
    xSemaphoreGive(state_mutex);
    return saved;
}

bool wifi_service_has_failed(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const bool failed = radio_enabled && state == WIFI_STATE_FAILED;
    xSemaphoreGive(state_mutex);
    return failed;
}

bool wifi_service_is_connected(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const bool connected = state == WIFI_STATE_CONNECTED;
    xSemaphoreGive(state_mutex);
    return connected;
}

void wifi_service_get_status_text(char *buffer, size_t buffer_size)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    switch (state) {
    case WIFI_STATE_CONNECTING: snprintf(buffer, buffer_size, "connecting"); break;
    case WIFI_STATE_CONNECTED: snprintf(buffer, buffer_size, "connected %s", ip_text); break;
    case WIFI_STATE_FAILED: snprintf(buffer, buffer_size, "failed %s", failure_reason); break;
    default: snprintf(buffer, buffer_size, "idle"); break;
    }
    xSemaphoreGive(state_mutex);
}

void wifi_service_get_ip_text(char *buffer, size_t buffer_size)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    strlcpy(buffer, ip_text, buffer_size);
    xSemaphoreGive(state_mutex);
}

esp_err_t wifi_service_set_power_save(bool enabled)
{
    return hal_wifi_set_power_save(enabled);
}
