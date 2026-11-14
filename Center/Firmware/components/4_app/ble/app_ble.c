#include "app_ble.h"

#include <stdio.h>
#include <string.h>

#include "ble_provisioning_service.h"
#include "connectivity_service.h"
#include "esp_console.h"

static const char *state_text(hal_ble_state_t state)
{
    switch (state) {
    case HAL_BLE_STATE_ADVERTISING: return "advertising";
    case HAL_BLE_STATE_CONNECTED: return "connected";
    default: return "off";
    }
}

static int ble_command(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        printf("ble: %s, name '%s', mode %s\n", state_text(ble_provisioning_service_get_state()), BLE_PROVISIONING_DEVICE_NAME,
               connectivity_service_get_mode_text());
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "on") == 0) {
        connectivity_service_request_ble(true);
        printf("ble: switching to BLE mode (Wi-Fi and wake word go off), see `ble status`\n");
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "off") == 0) {
        connectivity_service_request_ble(false);
        printf("ble: leaving BLE mode (needs a saved Wi-Fi), see `ble status`\n");
        return 0;
    }
    printf("usage: ble status | ble on | ble off\n");
    return 1;
}

esp_err_t app_ble_register(void)
{
    const esp_console_cmd_t command = {
        .command = "ble",
        .help = "BLE provisioning: status | on | off",
        .hint = NULL,
        .func = ble_command,
    };
    return esp_console_cmd_register(&command);
}
