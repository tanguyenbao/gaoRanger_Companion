#pragma once

#include <stdint.h>

#include "esp_err.h"

/* The board's single addressable RGB LED (WS2812 type, data pin from board_s31_coreboard.h), driven by one RMT channel. */

/* Creates the RMT channel and switches the LED off. */
esp_err_t hal_led_init(void);

/* Sets the colour, each channel 0..255. Returns ESP_ERR_INVALID_STATE before hal_led_init. */
esp_err_t hal_led_set_rgb(uint8_t red, uint8_t green, uint8_t blue);
