#pragma once

#include "esp_err.h"

/* Console command `wifi`. */

/* Registers `wifi status | wifi connect <ssid> [password] | wifi forget`. */
esp_err_t app_wifi_register(void);
