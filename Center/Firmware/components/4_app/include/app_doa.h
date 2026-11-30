#pragma once

#include "config_link_service.h"
#include "esp_err.h"

/* Console command `doa` (sound direction on the LED ring), also reachable over the Wi-Fi link (feature `link`). */

/* Registers `doa`. */
esp_err_t app_doa_register(void);

/* Runs one `doa ...` command (argv[0] is "doa"). Every answer goes through write(); the last line starts with ok / error. */
void app_doa_run(int argc, char **argv, config_link_write_t write, void *context);
