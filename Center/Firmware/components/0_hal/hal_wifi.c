#include "hal_wifi.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"

static hal_wifi_event_callback_t event_callback;

static void on_wifi_event(void *argument, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)argument;
    if (event_callback == NULL) {
        return;
    }
    char detail[24] = "";
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        event_callback(HAL_WIFI_EVENT_STARTED, detail);
    } else if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *disconnected = (const wifi_event_sta_disconnected_t *)event_data;
        snprintf(detail, sizeof(detail), "%d", (int)disconnected->reason);
        event_callback(HAL_WIFI_EVENT_DISCONNECTED, detail);
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *got_ip = (const ip_event_got_ip_t *)event_data;
        snprintf(detail, sizeof(detail), IPSTR, IP2STR(&got_ip->ip_info.ip));
        event_callback(HAL_WIFI_EVENT_GOT_IP, detail);
    }
}

esp_err_t hal_wifi_init(hal_wifi_event_callback_t callback)
{
    event_callback = callback;
    esp_err_t result = esp_netif_init();
    if (result != ESP_OK) {
        return result;
    }
    result = esp_event_loop_create_default();
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {   /* INVALID_STATE: loop already exists */
        return result;
    }
    esp_netif_create_default_wifi_sta();

    const wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    result = esp_wifi_init(&init_config);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_wifi_set_mode(WIFI_MODE_STA);
    if (result != ESP_OK) {
        return result;
    }
    return esp_wifi_start();
}

esp_err_t hal_wifi_connect(const char *ssid, const char *password)
{
    wifi_config_t config;
    memset(&config, 0, sizeof(config));
    strlcpy((char *)config.sta.ssid, ssid, sizeof(config.sta.ssid));
    strlcpy((char *)config.sta.password, password, sizeof(config.sta.password));
    esp_err_t result = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (result != ESP_OK) {
        return result;
    }
    return esp_wifi_connect();
}

esp_err_t hal_wifi_disconnect(void)
{
    return esp_wifi_disconnect();
}

esp_err_t hal_wifi_set_enabled(bool enabled)
{
    if (enabled) {
        return esp_wifi_start();   /* the STA_START event follows */
    }
    esp_wifi_disconnect();
    return esp_wifi_stop();
}

esp_err_t hal_wifi_set_power_save(bool enabled)
{
    return esp_wifi_set_ps(enabled ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
}
