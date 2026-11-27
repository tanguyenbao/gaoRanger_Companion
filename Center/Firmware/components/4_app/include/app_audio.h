#pragma once

#include "config_link_service.h"
#include "esp_err.h"

/* Console command `audio`, also reachable over the Wi-Fi link (feature `link`). */

/* Registers `audio status | beep [hz] [ms] | level [seconds] | volume <0-100> | gain <db>`. */
esp_err_t app_audio_register(void);

/* Runs one `audio ...` command (argv[0] is "audio"). Every answer goes through write(); the last line starts with ok / error. */
void app_audio_run(int argc, char **argv, config_link_write_t write, void *context);
