#pragma once

#include <stddef.h>

#include "esp_err.h"

/* Thin wrapper over NVS (string values only). */

/* Initialises the NVS partition (erases and re-inits it when the layout changed). Call once at boot. */
esp_err_t hal_nvs_init(void);

/* Reads a string into buffer. ESP_ERR_NVS_NOT_FOUND when the key does not exist. */
esp_err_t hal_nvs_get_string(const char *name_space, const char *key, char *buffer, size_t buffer_size);

esp_err_t hal_nvs_set_string(const char *name_space, const char *key, const char *value);

/* Removes a key. Not an error when it does not exist. */
esp_err_t hal_nvs_erase_key(const char *name_space, const char *key);
