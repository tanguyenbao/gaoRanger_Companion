#include "config_service.h"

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
