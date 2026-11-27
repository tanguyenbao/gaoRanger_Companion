#include "app_wake.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "wakeword_service.h"

static void say(config_link_write_t write, void *context, const char *format, ...) __attribute__((format(printf, 3, 4)));

static void say(config_link_write_t write, void *context, const char *format, ...)
{
    char line[CONFIG_LINK_LINE_MAX];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    write(context, line);
}

void app_wake_run(int argc, char **argv, config_link_write_t write, void *context)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        if (!wakeword_service_is_running()) {
            say(write, context, "error wake: not running");
            return;
        }
        say(write, context, "ok wake: listening for '%s', detections=%u", wakeword_service_get_model_name(),
            (unsigned)wakeword_service_get_detection_count());
        return;
    }
    say(write, context, "error usage: wake status");
}

static void write_to_console(void *context, const char *line)
{
    (void)context;
    printf("%s\n", line);
}

static int wake_command(int argc, char **argv)
{
    app_wake_run(argc, argv, write_to_console, NULL);
    return 0;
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
