#include "hal_nvs.h"

#include "nvs.h"
#include "nvs_flash.h"

esp_err_t hal_nvs_init(void)
{
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        result = nvs_flash_erase();
        if (result == ESP_OK) {
            result = nvs_flash_init();
        }
    }
    return result;
}

esp_err_t hal_nvs_get_string(const char *name_space, const char *key, char *buffer, size_t buffer_size)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open(name_space, NVS_READONLY, &handle);
    if (result != ESP_OK) {
        return result;
    }
    size_t length = buffer_size;
    result = nvs_get_str(handle, key, buffer, &length);
    nvs_close(handle);
    return result;
}

esp_err_t hal_nvs_set_string(const char *name_space, const char *key, const char *value)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open(name_space, NVS_READWRITE, &handle);
    if (result != ESP_OK) {
        return result;
    }
    result = nvs_set_str(handle, key, value);
    if (result == ESP_OK) {
        result = nvs_commit(handle);
    }
    nvs_close(handle);
    return result;
}

esp_err_t hal_nvs_erase_key(const char *name_space, const char *key)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open(name_space, NVS_READWRITE, &handle);
    if (result != ESP_OK) {
        return result == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : result;
    }
    result = nvs_erase_key(handle, key);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        result = ESP_OK;
    }
    if (result == ESP_OK) {
        result = nvs_commit(handle);
    }
    nvs_close(handle);
    return result;
}
