#pragma once

#include <stdbool.h>

#include "esp_err.h"

/* One push button wired to ground (active low) with the internal pull-up. Polled, no interrupt. */

esp_err_t hal_button_init(int gpio_number);

bool hal_button_is_pressed(int gpio_number);
