#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Wi-Fi station life cycle: connect, retry, status text. The status strings are the ones the BLE STATUS
 * characteristic returns to the PC app: "idle", "connecting", "connected <ip>", "failed <reason>". */

/* Starts Wi-Fi and, when credentials are saved in NVS, connects with them. Needs config_service_init first. */
esp_err_t wifi_service_start(void);

/* Saves nothing; connects with these credentials now (retries a few times). Call config_service_save_wifi to keep them. */
esp_err_t wifi_service_connect(const char *ssid, const char *password);

/* Forgets the saved network and disconnects. */
esp_err_t wifi_service_forget(void);

/* false = disconnects and stops the radio (BLE mode); the saved credentials stay and are used again on true. */
esp_err_t wifi_service_set_enabled(bool enabled);
bool wifi_service_is_enabled(void);

/* true when credentials are known (saved in NVS or sent by BLE/console), connected or not. */
bool wifi_service_has_saved_network(void);

/* true when the radio is on, credentials exist and every retry has failed. */
bool wifi_service_has_failed(void);

bool wifi_service_is_connected(void);

/* Copies the status text into buffer (always terminated). */
void wifi_service_get_status_text(char *buffer, size_t buffer_size);

/* Copies the IPv4 address text (empty when not connected). */
void wifi_service_get_ip_text(char *buffer, size_t buffer_size);

/* Switches Wi-Fi modem sleep on (the normal state) or off (a Gemini session streams audio and needs steady delivery). */
esp_err_t wifi_service_set_power_save(bool enabled);
