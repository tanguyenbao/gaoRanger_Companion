#pragma once

#include "esp_err.h"

/* Console commands for the Node link. */

/* Registers `node status | node help` and `ID01`..`ID04` (`ID02 LIGHT BEDROOM ON` -> hex frame -> reply). */
esp_err_t app_node_register(void);
