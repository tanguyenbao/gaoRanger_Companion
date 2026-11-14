#pragma once

#include <stdbool.h>

#include "esp_err.h"

/* Persistent settings in NVS. The Wi-Fi password is stored as plain text for now (the Gemini key is not stored yet). */

#define CONFIG_SSID_MAX_LENGTH       32
#define CONFIG_PASSWORD_MAX_LENGTH   63

/* Initialises NVS. Call once at boot before anything else in this layer. */
esp_err_t config_service_init(void);

/* Returns false when no Wi-Fi network was saved. Buffers must hold SSID 33 and password 64 bytes. */
bool config_service_load_wifi(char *ssid, char *password);

esp_err_t config_service_save_wifi(const char *ssid, const char *password);

esp_err_t config_service_clear_wifi(void);
