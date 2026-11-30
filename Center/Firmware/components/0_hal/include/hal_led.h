#pragma once

#include <stdint.h>

#include "esp_err.h"

/* The board's ring of WS2812 LEDs (one data pin and the LED count from board_s3_audio.h), driven by one RMT channel.
 * All LEDs of the ring show the same colour. */

/* Creates the RMT channel and switches the LED off. */
esp_err_t hal_led_init(void);

/* Sets the colour, each channel 0..255. Returns ESP_ERR_INVALID_STATE before hal_led_init. */
esp_err_t hal_led_set_rgb(uint8_t red, uint8_t green, uint8_t blue);

/* Sets every LED on its own: colours[led] = {red, green, blue}, BOARD_RGB_LED_COUNT entries, LED 0 first on the data line.
 * Returns ESP_ERR_INVALID_STATE before hal_led_init. */
esp_err_t hal_led_set_pixels(const uint8_t colours[][3]);
