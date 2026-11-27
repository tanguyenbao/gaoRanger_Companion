#pragma once

#include "esp_err.h"

/* The Wi-Fi command link (TCP 47610, UDP discovery 47602) for the PC hub: one line in, text lines out, the last line starts
 * with ok / error. The first word of the line picks the feature: `gemini ...`, `audio ...`, `wake ...`.
 * Needs the services behind those features started. */

/* Starts the link tasks. Call after the features are registered. */
esp_err_t app_link_start(void);
