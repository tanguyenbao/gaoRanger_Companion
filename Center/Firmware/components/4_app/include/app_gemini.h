#pragma once

#include "config_link_service.h"
#include "esp_err.h"

/* Console command `gemini`, also reachable over the Wi-Fi configuration link (feature `link`) and used by the PC hub tool `gemini`:
 * status | key <key>|clear | model <name> | mic <db> | volume <0-100> | start | stop | help.
 * Needs the services config_service, audio_service, wifi_service and assistant_service started. */

/* Registers the console command. */
esp_err_t app_gemini_register(void);

/* Runs one `gemini ...` line. Every answer goes through write(); the last line starts with ok / error. */
void app_gemini_execute_line(const char *line, config_link_write_t write, void *context);
