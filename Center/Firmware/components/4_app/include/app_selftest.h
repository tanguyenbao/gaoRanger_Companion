#pragma once

#include "esp_err.h"

/* Console command `selftest`. Every test ends with one line `check <name>: PASS|FAIL|INFO <detail>`. */

/* Registers `selftest codec | wifi | ble | link | audio | wake | all`. */
esp_err_t app_selftest_register(void);
