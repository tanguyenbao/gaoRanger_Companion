#pragma once

#include <stdbool.h>

#include "esp_err.h"

/* Persistent settings in NVS. The Wi-Fi password is stored as plain text for now (so is the Gemini key, see below). */

#define CONFIG_SSID_MAX_LENGTH       32
#define CONFIG_PASSWORD_MAX_LENGTH   63

/* Initialises NVS. Call once at boot before anything else in this layer. */
esp_err_t config_service_init(void);

/* Returns false when no Wi-Fi network was saved. Buffers must hold SSID 33 and password 64 bytes. */
bool config_service_load_wifi(char *ssid, char *password);

esp_err_t config_service_save_wifi(const char *ssid, const char *password);

esp_err_t config_service_clear_wifi(void);

/* --- Gemini Live and audio settings (all in NVS; the API key is stored as plain text, the board has no flash encryption yet) --- */

#define CONFIG_GEMINI_KEY_MAX_LENGTH     127
#define CONFIG_GEMINI_MODEL_MAX_LENGTH   95
#define CONFIG_DEFAULT_GEMINI_MODEL      ""   /* empty on purpose: model names change, pick one with the PC tool (Refresh models) */
#define CONFIG_DEFAULT_MIC_GAIN_DB       30
#define CONFIG_DEFAULT_VOLUME_PERCENT    60

/* Returns false when no key is stored. Buffer must hold CONFIG_GEMINI_KEY_MAX_LENGTH + 1 bytes. */
bool config_service_load_gemini_key(char *key);
esp_err_t config_service_save_gemini_key(const char *key);
esp_err_t config_service_clear_gemini_key(void);

/* Always fills the buffer (empty text when nothing is stored). Buffer: CONFIG_GEMINI_MODEL_MAX_LENGTH + 1. */
void config_service_load_gemini_model(char *model);
esp_err_t config_service_save_gemini_model(const char *model);

/* Microphone gain in dB (0..36, 3 dB steps: the ES7210 of the ESP32-S3-AUDIO-Board) and speaker volume in percent (0..100); defaults when nothing is stored. */
int config_service_load_mic_gain_db(void);
esp_err_t config_service_save_mic_gain_db(int gain_db);
int config_service_load_volume_percent(void);
esp_err_t config_service_save_volume_percent(int percent);
