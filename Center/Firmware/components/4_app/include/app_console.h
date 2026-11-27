#pragma once

#include "esp_err.h"

/* Serial console (native USB Serial/JTAG). Register every feature's commands first, then call app_console_start. */

/* Creates the console REPL and starts it. Registers the built-in `help` command. */
esp_err_t app_console_start(void);
