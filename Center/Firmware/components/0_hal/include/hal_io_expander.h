#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

/* TCA9555 16-bit I2C IO expander (EXIO0..EXIO15). Only output pins on port 1 (EXIO8..EXIO15) are supported on purpose:
 * port 0 is wired to LCD, touch and USB-related lines on this board and must never be written. */

/* Adds the expander to the I2C bus. Call once, before hal_io_expander_set_output. */
esp_err_t hal_io_expander_init(i2c_master_bus_handle_t i2c_bus);

/* Makes EXIO<pin> (8..15) an output and drives it high or low. The other port-1 outputs keep their level. */
esp_err_t hal_io_expander_set_output(int pin, bool high);

/* Reads the level of EXIO<pin> (8..15), for example the KEY1..KEY3 buttons on EXIO9..11. */
esp_err_t hal_io_expander_get_input(int pin, bool *high);
