#pragma once

#include "esp_err.h"

/* Console command `gemini` and the same commands over the Wi-Fi configuration link used by the PC hub tool `gemini`:
 * status | key <key>|clear | model <name> | mic <db> | volume <0-100> | start | stop | help.
 * Needs the services config_service, audio_service, wifi_service and assistant_service started. */

/* Registers the console command and starts the configuration link (TCP 47610 and UDP discovery 47602). */
esp_err_t app_gemini_register(void);
