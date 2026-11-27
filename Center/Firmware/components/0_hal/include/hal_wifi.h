#pragma once

#include <stdbool.h>

#include "esp_err.h"

/* Wi-Fi station wrapper. Events are reported through one callback (called from the system event task). */

typedef enum {
    HAL_WIFI_EVENT_STARTED,        /* radio ready, esp_wifi_connect may be called */
    HAL_WIFI_EVENT_GOT_IP,         /* detail = IPv4 address text */
    HAL_WIFI_EVENT_DISCONNECTED,   /* detail = disconnect reason code as text */
} hal_wifi_event_t;

typedef void (*hal_wifi_event_callback_t)(hal_wifi_event_t event, const char *detail);

/* Creates the default event loop and station netif, initialises and starts Wi-Fi in station mode. Call once. */
esp_err_t hal_wifi_init(hal_wifi_event_callback_t callback);

/* Sets the credentials and starts a connection attempt. An empty password means an open network. */
esp_err_t hal_wifi_connect(const char *ssid, const char *password);

esp_err_t hal_wifi_disconnect(void);

/* false = disconnects and stops the Wi-Fi driver (the radio is free for BLE, RAM stays allocated by esp_wifi_init);
 * true = starts it again, HAL_WIFI_EVENT_STARTED follows. */
esp_err_t hal_wifi_set_enabled(bool enabled);

/* true = modem sleep (the default after hal_wifi_init, low power, packets arrive on beacon boundaries);
 * false = radio always on (lower latency and steadier delivery, for audio streaming). Station mode only. */
esp_err_t hal_wifi_set_power_save(bool enabled);
