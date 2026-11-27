#pragma once

#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_err.h"

/* The buses the audio chips sit on: I2C (control of ES7210, ES8311 and the TCA9555 expander) and one full-duplex I2S port
 * (microphones in, speaker out). Pins come from board_s3_audio.h. */

typedef struct {
    i2c_master_bus_handle_t i2c_bus;
    i2s_chan_handle_t i2s_tx;   /* playback: ESP -> ES8311 */
    i2s_chan_handle_t i2s_rx;   /* microphones: ES7210 -> ESP */
} hal_audio_bus_t;

/* Creates the I2C master bus and the full-duplex I2S standard-mode channels: 16 kHz, stereo, 32-bit slots, MCLK = 256 x fs.
 * The 32-bit stereo slots carry the ES7210's 4 x 16-bit TDM frame (one 32-bit word = two 16-bit samples).
 * The channels are created and initialised but not enabled: the codec driver reconfigures and enables them when it
 * opens the devices. */
esp_err_t hal_audio_bus_init(hal_audio_bus_t *bus);
