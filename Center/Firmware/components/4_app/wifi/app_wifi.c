#include "app_wifi.h"

#include <stdio.h>
#include <string.h>

#include "config_service.h"
#include "esp_console.h"
#include "wifi_service.h"

static int wifi_command(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        char status[48];
        wifi_service_get_status_text(status, sizeof(status));
        printf("wifi: %s\n", status);
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "connect") == 0) {
        const char *password = argc >= 4 ? argv[3] : "";
        if (config_service_save_wifi(argv[2], password) != ESP_OK || wifi_service_connect(argv[2], password) != ESP_OK) {
            printf("wifi: rejected (SSID 1..32 bytes, password up to 63 bytes)\n");
            return 1;
        }
        printf("wifi: connecting to '%s' (saved), see `wifi status`\n", argv[2]);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "forget") == 0) {
        wifi_service_forget();
        printf("wifi: network forgotten\n");
        return 0;
    }
    printf("usage: wifi status | wifi connect <ssid> [password] | wifi forget\n");
    return 1;
}

esp_err_t app_wifi_register(void)
{
    const esp_console_cmd_t command = {
        .command = "wifi",
        .help = "Wi-Fi: status | connect <ssid> [password] | forget",
        .hint = NULL,
        .func = wifi_command,
    };
    return esp_console_cmd_register(&command);
}
