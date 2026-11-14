#include "app_ble.h"

#include <stdio.h>
#include <string.h>

#include "ble_provisioning_service.h"
#include "esp_console.h"

static const char *state_text(hal_ble_state_t state)
{
    switch (state) {
    case HAL_BLE_STATE_ADVERTISING: return "advertising";
    case HAL_BLE_STATE_CONNECTED: return "connected";
    case HAL_BLE_STATE_PAUSED: return "paused (a Gemini session is running)";
    default: return "off";
    }
}

static int ble_command(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        printf("ble: %s, name '%s'\n", state_text(ble_provisioning_service_get_state()), BLE_PROVISIONING_DEVICE_NAME);
        return 0;
    }
    printf("usage: ble status\n");
    return 1;
}

esp_err_t app_ble_register(void)
{
    const esp_console_cmd_t command = {
        .command = "ble",
        .help = "BLE provisioning: status",
        .hint = NULL,
        .func = ble_command,
    };
    return esp_console_cmd_register(&command);
}
