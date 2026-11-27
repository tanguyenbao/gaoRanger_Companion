#pragma once

#include "esp_err.h"

/* Console command `audio`. */

/* Registers `audio status | beep [hz] [ms] | level [seconds] | volume <0-100> | gain <db>`. */
esp_err_t app_audio_register(void);
