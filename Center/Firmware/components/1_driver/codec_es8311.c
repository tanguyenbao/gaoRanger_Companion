#include "codec_es8311.h"

#include "board_s31_coreboard.h"
#include "es8311_codec.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"

#define PA_SUPPLY_VOLTAGE      5.0f
#define CODEC_SUPPLY_VOLTAGE   3.3f
#define DEFAULT_VOLUME_PERCENT 60
#define DEFAULT_MIC_GAIN_DB    30.0f

static const char *TAG = "codec_es8311";

static esp_codec_dev_handle_t codec_handle;

esp_err_t codec_es8311_init(const hal_audio_bus_t *bus)
{
    /* esp_codec_dev constructors take non-const config pointers, so these structs must not be const */
    audio_codec_i2c_cfg_t i2c_config = {
        .port = BOARD_AUDIO_I2C_PORT,
        .addr = BOARD_AUDIO_CODEC_I2C_ADDRESS,
        .bus_handle = bus->i2c_bus,
    };
    const audio_codec_ctrl_if_t *control_interface = audio_codec_new_i2c_ctrl(&i2c_config);
    if (control_interface == NULL) {
        ESP_LOGE(TAG, "no answer from the codec on I2C (SDA %d, SCL %d, address 0x%02X)", BOARD_AUDIO_I2C_SDA_GPIO,
                 BOARD_AUDIO_I2C_SCL_GPIO, BOARD_AUDIO_CODEC_I2C_ADDRESS);
        return ESP_FAIL;
    }

    audio_codec_i2s_cfg_t i2s_config = {
        .port = BOARD_AUDIO_I2S_PORT,
        .rx_handle = bus->i2s_rx,
        .tx_handle = bus->i2s_tx,
    };
    const audio_codec_data_if_t *data_interface = audio_codec_new_i2s_data(&i2s_config);
    const audio_codec_gpio_if_t *gpio_interface = audio_codec_new_gpio();
    if (data_interface == NULL || gpio_interface == NULL) {
        return ESP_FAIL;
    }

    es8311_codec_cfg_t es8311_config = {
        .ctrl_if = control_interface,
        .gpio_if = gpio_interface,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .master_mode = false,
        .use_mclk = true,
        .pa_pin = BOARD_AUDIO_PA_ENABLE_GPIO,
        .pa_reverted = false,
        .hw_gain = {
            .pa_voltage = PA_SUPPLY_VOLTAGE,
            .codec_dac_voltage = CODEC_SUPPLY_VOLTAGE,
        },
    };
    const audio_codec_if_t *codec_interface = es8311_codec_new(&es8311_config);
    if (codec_interface == NULL) {
        return ESP_FAIL;
    }

    esp_codec_dev_cfg_t device_config = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT,
        .codec_if = codec_interface,
        .data_if = data_interface,
    };
    codec_handle = esp_codec_dev_new(&device_config);
    return codec_handle != NULL ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_es8311_open(void)
{
    if (codec_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_codec_dev_sample_info_t sample_info = {
        .bits_per_sample = 16,
        .channel = 1,
        .channel_mask = 0x01,
        .sample_rate = CODEC_SAMPLE_RATE_HZ,
    };
    if (esp_codec_dev_open(codec_handle, &sample_info) != ESP_CODEC_DEV_OK) {
        return ESP_FAIL;
    }
    esp_codec_dev_set_out_vol(codec_handle, DEFAULT_VOLUME_PERCENT);
    esp_codec_dev_set_in_gain(codec_handle, DEFAULT_MIC_GAIN_DB);
    return ESP_OK;
}

esp_err_t codec_es8311_read(void *buffer, size_t bytes)
{
    return esp_codec_dev_read(codec_handle, buffer, (int)bytes) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_es8311_write(const void *data, size_t bytes)
{
    /* esp_codec_dev takes a non-const pointer but does not modify the data */
    return esp_codec_dev_write(codec_handle, (void *)data, (int)bytes) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_es8311_set_volume(int percent)
{
    return esp_codec_dev_set_out_vol(codec_handle, percent) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_es8311_set_mic_gain(float gain_db)
{
    return esp_codec_dev_set_in_gain(codec_handle, gain_db) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}
