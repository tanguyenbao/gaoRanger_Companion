#pragma once

#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_err.h"

/* The two buses the ES8311 codec sits on: I2C (control) and I2S (audio data). Pins come from board_s31_coreboard.h. */

typedef struct {
    i2c_master_bus_handle_t i2c_bus;
    i2s_chan_handle_t i2s_tx;   /* playback: ESP -> codec */
    i2s_chan_handle_t i2s_rx;   /* microphone: codec -> ESP */
} hal_audio_bus_t;

/* Creates the I2C master bus and the full-duplex I2S standard-mode channels (16 kHz, 16 bit, MCLK = 256 x fs).
 * The channels are created and initialised but not enabled: the codec driver reconfigures and enables them when it
 * opens the device. */
esp_err_t hal_audio_bus_init(hal_audio_bus_t *bus);
