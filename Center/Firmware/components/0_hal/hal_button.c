#include "hal_button.h"

#include "driver/gpio.h"

esp_err_t hal_button_init(int gpio_number)
{
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << gpio_number,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&config);
}

bool hal_button_is_pressed(int gpio_number)
{
    return gpio_get_level(gpio_number) == 0;   /* BOOT button to ground, active low */
}
