#include "hal_audio_bus.h"

#include "board_s31_coreboard.h"

#define DEFAULT_SAMPLE_RATE_HZ 16000

esp_err_t hal_audio_bus_init(hal_audio_bus_t *bus)
{
    const i2c_master_bus_config_t i2c_config = {
        .i2c_port = BOARD_AUDIO_I2C_PORT,
        .sda_io_num = BOARD_AUDIO_I2C_SDA_GPIO,
        .scl_io_num = BOARD_AUDIO_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t result = i2c_new_master_bus(&i2c_config, &bus->i2c_bus);
    if (result != ESP_OK) {
        return result;
    }

    i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(BOARD_AUDIO_I2S_PORT, I2S_ROLE_MASTER);
    channel_config.auto_clear = true;   /* send silence, not the last buffer, when the playback buffer runs dry */
    result = i2s_new_channel(&channel_config, &bus->i2s_tx, &bus->i2s_rx);
    if (result != ESP_OK) {
        return result;
    }

    const i2s_std_config_t standard_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(DEFAULT_SAMPLE_RATE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = BOARD_AUDIO_I2S_MCLK_GPIO,
            .bclk = BOARD_AUDIO_I2S_BCLK_GPIO,
            .ws = BOARD_AUDIO_I2S_WS_GPIO,
            .dout = BOARD_AUDIO_I2S_DOUT_GPIO,
            .din = BOARD_AUDIO_I2S_DIN_GPIO,
            .invert_flags = {.mclk_inv = false, .bclk_inv = false, .ws_inv = false},
        },
    };
    result = i2s_channel_init_std_mode(bus->i2s_tx, &standard_config);
    if (result != ESP_OK) {
        return result;
    }
    return i2s_channel_init_std_mode(bus->i2s_rx, &standard_config);
}
