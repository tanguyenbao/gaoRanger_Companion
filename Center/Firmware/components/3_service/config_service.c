#include "config_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hal_nvs.h"

#define CONFIG_NAMESPACE   "gaoranger"
#define KEY_WIFI_SSID      "wifi_ssid"
#define KEY_WIFI_PASSWORD  "wifi_pass"

esp_err_t config_service_init(void)
{
    return hal_nvs_init();
}

bool config_service_load_wifi(char *ssid, char *password)
{
    ssid[0] = '\0';
    password[0] = '\0';
    if (hal_nvs_get_string(CONFIG_NAMESPACE, KEY_WIFI_SSID, ssid, CONFIG_SSID_MAX_LENGTH + 1) != ESP_OK ||
        ssid[0] == '\0') {
        return false;
    }
    if (hal_nvs_get_string(CONFIG_NAMESPACE, KEY_WIFI_PASSWORD, password, CONFIG_PASSWORD_MAX_LENGTH + 1) != ESP_OK) {
        password[0] = '\0';   /* open network */
    }
    return true;
}

esp_err_t config_service_save_wifi(const char *ssid, const char *password)
{
    if (ssid[0] == '\0' || strlen(ssid) > CONFIG_SSID_MAX_LENGTH || strlen(password) > CONFIG_PASSWORD_MAX_LENGTH) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t result = hal_nvs_set_string(CONFIG_NAMESPACE, KEY_WIFI_SSID, ssid);
    if (result == ESP_OK) {
        result = hal_nvs_set_string(CONFIG_NAMESPACE, KEY_WIFI_PASSWORD, password);
    }
    return result;
}

esp_err_t config_service_clear_wifi(void)
{
    esp_err_t result = hal_nvs_erase_key(CONFIG_NAMESPACE, KEY_WIFI_SSID);
    if (result == ESP_OK) {
        result = hal_nvs_erase_key(CONFIG_NAMESPACE, KEY_WIFI_PASSWORD);
    }
    return result;
}

/* --- Gemini Live and audio settings --- */

#define KEY_GEMINI_KEY     "gemini_key"
#define KEY_GEMINI_MODEL   "gemini_model"
#define KEY_MIC_GAIN_DB    "mic_gain_db"
#define KEY_VOLUME_PERCENT "volume_pct"

bool config_service_load_gemini_key(char *key)
{
    key[0] = '\0';
    return hal_nvs_get_string(CONFIG_NAMESPACE, KEY_GEMINI_KEY, key, CONFIG_GEMINI_KEY_MAX_LENGTH + 1) == ESP_OK &&
           key[0] != '\0';
}

esp_err_t config_service_save_gemini_key(const char *key)
{
    if (key[0] == '\0' || strlen(key) > CONFIG_GEMINI_KEY_MAX_LENGTH) {
        return ESP_ERR_INVALID_ARG;
    }
    return hal_nvs_set_string(CONFIG_NAMESPACE, KEY_GEMINI_KEY, key);
}

esp_err_t config_service_clear_gemini_key(void)
{
    return hal_nvs_erase_key(CONFIG_NAMESPACE, KEY_GEMINI_KEY);
}

void config_service_load_gemini_model(char *model)
{
    if (hal_nvs_get_string(CONFIG_NAMESPACE, KEY_GEMINI_MODEL, model, CONFIG_GEMINI_MODEL_MAX_LENGTH + 1) != ESP_OK ||
        model[0] == '\0') {
        strlcpy(model, CONFIG_DEFAULT_GEMINI_MODEL, CONFIG_GEMINI_MODEL_MAX_LENGTH + 1);
    }
}

esp_err_t config_service_save_gemini_model(const char *model)
{
    if (model[0] == '\0' || strlen(model) > CONFIG_GEMINI_MODEL_MAX_LENGTH) {
        return ESP_ERR_INVALID_ARG;
    }
    return hal_nvs_set_string(CONFIG_NAMESPACE, KEY_GEMINI_MODEL, model);
}

/* hal_nvs keeps strings only, so numbers are stored as decimal text. */
static int load_number(const char *key, int default_value)
{
    char text[12];
    if (hal_nvs_get_string(CONFIG_NAMESPACE, key, text, sizeof(text)) != ESP_OK || text[0] == '\0') {
        return default_value;
    }
    return atoi(text);
}

static esp_err_t save_number(const char *key, int value)
{
    char text[12];
    snprintf(text, sizeof(text), "%d", value);
    return hal_nvs_set_string(CONFIG_NAMESPACE, key, text);
}

int config_service_load_mic_gain_db(void)
{
    return load_number(KEY_MIC_GAIN_DB, CONFIG_DEFAULT_MIC_GAIN_DB);
}

esp_err_t config_service_save_mic_gain_db(int gain_db)
{
    return (gain_db < 0 || gain_db > 36) ? ESP_ERR_INVALID_ARG : save_number(KEY_MIC_GAIN_DB, gain_db);
}

int config_service_load_volume_percent(void)
{
    return load_number(KEY_VOLUME_PERCENT, CONFIG_DEFAULT_VOLUME_PERCENT);
}

esp_err_t config_service_save_volume_percent(int percent)
{
    return (percent < 0 || percent > 100) ? ESP_ERR_INVALID_ARG : save_number(KEY_VOLUME_PERCENT, percent);
}
