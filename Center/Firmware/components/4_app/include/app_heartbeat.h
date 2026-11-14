#pragma once

#include "esp_err.h"

/* Periodic status line so a quiet console still shows the firmware is running. */

/* Starts a task that logs `heartbeat: wifi=... ble=... link=...` every 10 seconds. */
esp_err_t app_heartbeat_start(void);
