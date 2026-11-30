#include "hal_led.h"

#include "board_s3_audio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_RMT_RESOLUTION_HZ  10000000   /* 0.1 us per tick */
#define LED_RESET_DELAY_MS     1          /* WS2812 latches after more than 50 us of low level */

static rmt_channel_handle_t led_channel;
static rmt_encoder_handle_t led_encoder;

esp_err_t hal_led_init(void)
{
    if (led_channel != NULL) {
        return ESP_OK;
    }
    const rmt_tx_channel_config_t channel_config = {
        .gpio_num = BOARD_RGB_LED_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = LED_RMT_RESOLUTION_HZ,
        .mem_block_symbols = 48,   /* one RMT memory block of the ESP32-S3 */
        .trans_queue_depth = 2,
    };
    esp_err_t result = rmt_new_tx_channel(&channel_config, &led_channel);
    if (result != ESP_OK) {
        led_channel = NULL;
        return result;
    }
    /* WS2812 bit timing at 0.1 us per tick: bit 0 = 0.3 us high + 0.9 us low, bit 1 = 0.9 us high + 0.3 us low. */
    const rmt_bytes_encoder_config_t encoder_config = {
        .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },
        .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },
        .flags.msb_first = 1,
    };
    result = rmt_new_bytes_encoder(&encoder_config, &led_encoder);
    if (result != ESP_OK) {
        return result;
    }
    result = rmt_enable(led_channel);
    if (result != ESP_OK) {
        return result;
    }
    return hal_led_set_rgb(0, 0, 0);
}

esp_err_t hal_led_set_rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    uint8_t colours[BOARD_RGB_LED_COUNT][3];   /* every LED of the ring gets the same colour */
    for (int led = 0; led < BOARD_RGB_LED_COUNT; led++) {
        colours[led][0] = red;
        colours[led][1] = green;
        colours[led][2] = blue;
    }
    return hal_led_set_pixels((const uint8_t (*)[3])colours);
}

esp_err_t hal_led_set_pixels(const uint8_t colours[][3])
{
    if (led_channel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t pixels[BOARD_RGB_LED_COUNT * 3];   /* WS2812 expects GRB order */
    for (int led = 0; led < BOARD_RGB_LED_COUNT; led++) {
        pixels[led * 3 + 0] = colours[led][1];
        pixels[led * 3 + 1] = colours[led][0];
        pixels[led * 3 + 2] = colours[led][2];
    }
    const rmt_transmit_config_t transmit_config = { .loop_count = 0 };
    esp_err_t result = rmt_transmit(led_channel, led_encoder, pixels, sizeof(pixels), &transmit_config);
    if (result != ESP_OK) {
        return result;
    }
    result = rmt_tx_wait_all_done(led_channel, 100);
    vTaskDelay(pdMS_TO_TICKS(LED_RESET_DELAY_MS));
    return result;
}
