#include "app_wake.h"

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "wakeword_service.h"

static int wake_command(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        if (!wakeword_service_is_running()) {
            printf("wake: not running\n");
            return 1;
        }
        printf("wake: listening for '%s', detections=%u\n", wakeword_service_get_model_name(),
               (unsigned)wakeword_service_get_detection_count());
        return 0;
    }
    printf("usage: wake status\n");
    return 1;
}

esp_err_t app_wake_register(void)
{
    const esp_console_cmd_t wake = {
        .command = "wake",
        .help = "Wake word: status",
        .hint = NULL,
        .func = wake_command,
    };
    return esp_console_cmd_register(&wake);
}
