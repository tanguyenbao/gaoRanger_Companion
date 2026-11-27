#pragma once

#include <stdbool.h>

#include "esp_err.h"

/* Who owns the 2.4 GHz radio and the RAM: the network (Wi-Fi + wake word + Gemini) or BLE provisioning. Never both.
 *
 *   NETWORK  Wi-Fi on, wake word listening, BLE off. The normal state.
 *   BLE      BLE advertising, Wi-Fi radio off, wake-word engine off (its RAM is freed). Steady blue LED.
 *
 * NETWORK -> BLE: holding the BOOT button for about 1.5 s, or no network (no saved Wi-Fi at boot, or every retry failed),
 *                 or `ble on`. Refused while a Gemini conversation runs.
 * BLE -> NETWORK: the app sent SSID + password (BLE is switched off at once, Wi-Fi and wake word come back), or BOOT held
 *                 again, or `ble off`, or BLE_MODE_TIMEOUT_MS without a send. The last three need a saved network. */

typedef enum {
    CONNECTIVITY_MODE_NETWORK,
    CONNECTIVITY_MODE_BLE,
} connectivity_mode_t;

/* Decides the first mode (saved Wi-Fi -> NETWORK, none -> BLE), applies it and starts the supervising task.
 * Needs config_service, wifi_service, feedback_service and assistant_service started first. */
esp_err_t connectivity_service_start(void);

connectivity_mode_t connectivity_service_get_mode(void);
const char *connectivity_service_get_mode_text(void);

/* Same as the BOOT hold, for the console. Asynchronous: the task does the switch. */
void connectivity_service_request_ble(bool on);
