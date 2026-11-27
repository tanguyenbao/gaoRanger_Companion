#pragma once

#include "config_link_service.h"
#include "esp_err.h"

/* Console command `wake`, also reachable over the Wi-Fi link (feature `link`). */

/* Registers `wake status`. */
esp_err_t app_wake_register(void);

/* Runs one `wake ...` command (argv[0] is "wake"). Every answer goes through write(); the last line starts with ok / error. */
void app_wake_run(int argc, char **argv, config_link_write_t write, void *context);
