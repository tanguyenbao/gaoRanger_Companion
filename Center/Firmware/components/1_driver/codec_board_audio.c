#include "codec_board_audio.h"

#include "board_s3_audio.h"
#include "es7210_adc.h"
#include "es8311_codec.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "hal_io_expander.h"

#define PA_SUPPLY_VOLTAGE      5.0f
#define CODEC_SUPPLY_VOLTAGE   3.3f
#define DEFAULT_VOLUME_PERCENT 60
#define DEFAULT_MIC_GAIN_DB    30.0f
#define MAX_MIC_GAIN_DB        37.5f
#define SLOT_BITS              32       /* stereo I2S with 32-bit slots carries the ES7210's 4 x 16-bit TDM frame */
#define PLAYBACK_FRAMES        256      /* mono samples converted and written per call to esp_codec_dev_write */
#define MICROPHONE_CHANNEL_MASK ((uint16_t)(ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0) | ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1)))
#define REFERENCE_CHANNEL_MASK  ((uint16_t)ESP_CODEC_DEV_MAKE_CHANNEL_MASK(2))

static const char *TAG = "codec_board_audio";

static esp_codec_dev_handle_t input_handle;    /* ES7210 */
static esp_codec_dev_handle_t output_handle;   /* ES8311 */

/* ---- amplifier enable through the IO expander: an esp_codec_dev GPIO interface that knows only one pin ---- */

static int amplifier_gpio_setup(int16_t gpio, audio_gpio_dir_t direction, audio_gpio_mode_t mode)
{
    (void)mode;
    if (gpio != BOARD_PA_ENABLE_EXPANDER_PIN || direction != AUDIO_GPIO_DIR_OUT) {
        return ESP_CODEC_DEV_INVALID_ARG;
    }
    return hal_io_expander_set_output(gpio, false) == ESP_OK ? ESP_CODEC_DEV_OK : ESP_CODEC_DEV_DRV_ERR;
}

static int amplifier_gpio_set(int16_t gpio, bool high)
{
    if (gpio != BOARD_PA_ENABLE_EXPANDER_PIN) {
        return ESP_CODEC_DEV_INVALID_ARG;
    }
    const esp_err_t result = hal_io_expander_set_output(gpio, high);
    ESP_LOGI(TAG, "PA enable %s (%s)", high ? "on" : "off", esp_err_to_name(result));
    return result == ESP_OK ? ESP_CODEC_DEV_OK : ESP_CODEC_DEV_DRV_ERR;
}

static bool amplifier_gpio_get(int16_t gpio)
{
    bool level = false;
    return hal_io_expander_get_input(gpio, &level) == ESP_OK && level;
}

static const audio_codec_gpio_if_t amplifier_gpio_interface = {
    .setup = amplifier_gpio_setup,
    .set = amplifier_gpio_set,
    .get = amplifier_gpio_get,
};

/* ---- creation ---- */

esp_err_t codec_board_audio_init(const hal_audio_bus_t *bus)
{
    esp_err_t result = hal_io_expander_init(bus->i2c_bus);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "IO expander not added to the I2C bus: %s", esp_err_to_name(result));
        return result;
    }

    /* esp_codec_dev constructors take non-const config pointers, so these structs must not be const */
    audio_codec_i2c_cfg_t adc_i2c_config = {
        .port = BOARD_AUDIO_I2C_PORT,
        .addr = BOARD_AUDIO_ADC_I2C_ADDRESS,
        .bus_handle = bus->i2c_bus,
    };
    audio_codec_i2c_cfg_t dac_i2c_config = {
        .port = BOARD_AUDIO_I2C_PORT,
        .addr = BOARD_AUDIO_DAC_I2C_ADDRESS,
        .bus_handle = bus->i2c_bus,
    };
    const audio_codec_ctrl_if_t *adc_control = audio_codec_new_i2c_ctrl(&adc_i2c_config);
    const audio_codec_ctrl_if_t *dac_control = audio_codec_new_i2c_ctrl(&dac_i2c_config);
    if (adc_control == NULL || dac_control == NULL) {
        ESP_LOGE(TAG, "no answer on I2C (SDA %d, SCL %d): ES7210 %s at 0x%02X, ES8311 %s at 0x%02X", BOARD_AUDIO_I2C_SDA_GPIO,
                 BOARD_AUDIO_I2C_SCL_GPIO, adc_control != NULL ? "ok" : "missing", BOARD_AUDIO_ADC_I2C_ADDRESS,
                 dac_control != NULL ? "ok" : "missing", BOARD_AUDIO_DAC_I2C_ADDRESS);
        return ESP_FAIL;
    }

    audio_codec_i2s_cfg_t i2s_config = {
        .port = BOARD_AUDIO_I2S_PORT,
        .rx_handle = bus->i2s_rx,
        .tx_handle = bus->i2s_tx,
    };
    const audio_codec_data_if_t *data_interface = audio_codec_new_i2s_data(&i2s_config);
    if (data_interface == NULL) {
        return ESP_FAIL;
    }

    /* Four microphone inputs selected on purpose: with three or more the ES7210 switches to TDM and sends all four channels,
     * which is what carries the echo reference next to the two microphones. */
    es7210_codec_cfg_t adc_config = {
        .ctrl_if = adc_control,
        .master_mode = false,
        .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2 | ES7210_SEL_MIC3 | ES7210_SEL_MIC4,
    };
    const audio_codec_if_t *adc_interface = es7210_codec_new(&adc_config);
    if (adc_interface == NULL) {
        return ESP_FAIL;
    }

    es8311_codec_cfg_t dac_config = {
        .ctrl_if = dac_control,
        .gpio_if = &amplifier_gpio_interface,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .master_mode = false,
        .use_mclk = true,
        .pa_pin = BOARD_PA_ENABLE_EXPANDER_PIN,
        .pa_reverted = false,
        .hw_gain = {
            .pa_voltage = PA_SUPPLY_VOLTAGE,
            .codec_dac_voltage = CODEC_SUPPLY_VOLTAGE,
        },
    };
    const audio_codec_if_t *dac_interface = es8311_codec_new(&dac_config);
    if (dac_interface == NULL) {
        return ESP_FAIL;
    }

    esp_codec_dev_cfg_t input_device_config = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN,
        .codec_if = adc_interface,
        .data_if = data_interface,
    };
    esp_codec_dev_cfg_t output_device_config = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = dac_interface,
        .data_if = data_interface,
    };
    input_handle = esp_codec_dev_new(&input_device_config);
    output_handle = esp_codec_dev_new(&output_device_config);
    return (input_handle != NULL && output_handle != NULL) ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_board_audio_open(void)
{
    if (input_handle == NULL || output_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    /* Same format on both directions (they share the I2S clocks). 32 bits x 2 slots; for the ES7210 in TDM mode esp_codec_dev
     * turns this into four 16-bit channels per frame. */
    esp_codec_dev_sample_info_t sample_info = {
        .bits_per_sample = SLOT_BITS,
        .channel = 2,
        .channel_mask = 0,
        .sample_rate = CODEC_SAMPLE_RATE_HZ,
    };
    if (esp_codec_dev_open(output_handle, &sample_info) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "ES8311 open failed");
        return ESP_FAIL;
    }
    if (esp_codec_dev_open(input_handle, &sample_info) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "ES7210 open failed");
        return ESP_FAIL;
    }
    esp_codec_dev_set_out_vol(output_handle, DEFAULT_VOLUME_PERCENT);
    esp_codec_dev_set_in_channel_gain(input_handle, MICROPHONE_CHANNEL_MASK, DEFAULT_MIC_GAIN_DB);
    esp_codec_dev_set_in_channel_gain(input_handle, REFERENCE_CHANNEL_MASK, BOARD_AUDIO_REFERENCE_GAIN_DB);
    return ESP_OK;
}

esp_err_t codec_board_audio_read_raw(int16_t *raw_frames, size_t frame_count)
{
    /* one stereo frame of 32-bit slots = 8 bytes = BOARD_AUDIO_RAW_CHANNELS (4) int16 */
    const int bytes = (int)(frame_count * BOARD_AUDIO_RAW_CHANNELS * sizeof(int16_t));
    return esp_codec_dev_read(input_handle, raw_frames, bytes) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_board_audio_write(const int16_t *samples, size_t sample_count)
{
    static int32_t stereo_frames[PLAYBACK_FRAMES * 2];   /* the caller (audio_service) serialises playback */
    size_t done = 0;
    while (done < sample_count) {
        size_t in_chunk = sample_count - done;
        if (in_chunk > PLAYBACK_FRAMES) {
            in_chunk = PLAYBACK_FRAMES;
        }
        for (size_t index = 0; index < in_chunk; index++) {
            /* 16-bit sample in the upper half of a 32-bit slot, same on left and right */
            const int32_t slot = (int32_t)((uint32_t)(uint16_t)samples[done + index] << 16);
            stereo_frames[index * 2] = slot;
            stereo_frames[index * 2 + 1] = slot;
        }
        if (esp_codec_dev_write(output_handle, stereo_frames, (int)(in_chunk * 2 * sizeof(int32_t))) != ESP_CODEC_DEV_OK) {
            return ESP_FAIL;
        }
        done += in_chunk;
    }
    return ESP_OK;
}

esp_err_t codec_board_audio_set_volume(int percent)
{
    return esp_codec_dev_set_out_vol(output_handle, percent) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

esp_err_t codec_board_audio_set_mic_gain(float gain_db)
{
    if (gain_db > MAX_MIC_GAIN_DB) {
        gain_db = MAX_MIC_GAIN_DB;
    }
    return esp_codec_dev_set_in_channel_gain(input_handle, MICROPHONE_CHANNEL_MASK, gain_db) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}
