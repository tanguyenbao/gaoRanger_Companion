#include "app_doa.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "direction_service.h"
#include "esp_console.h"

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

void app_doa_run(int argc, char **argv, config_link_write_t write, void *context)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        const direction_status_t status = direction_service_get_status();
        say(write, context, "doa: %s%s", direction_service_is_enabled() ? "on" : "off",
            status.active ? " (running)" : " (idle: the wake-word engine is not listening)");
        say(write, context, "doa: smoothed level mic A rms %u, mic B rms %u -> louder side: microphone %c", (unsigned)status.rms_a,
            (unsigned)status.rms_b, status.near_microphone_a ? 'A' : 'B');
        say(write, context, "doa: raw sample peak A %u, B %u (threshold %d)", (unsigned)status.raw_peak_a, (unsigned)status.raw_peak_b,
            status.min_raw);
        say(write, context, "doa: LED mask 0x%02x, microphone A at %d deg on the ring", (unsigned)status.led_mask, status.axis_angle_deg);
        say(write, context, "ok doa status");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "on") == 0) {
        direction_service_set_enabled(true);
        say(write, context, "ok doa on");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "off") == 0) {
        direction_service_set_enabled(false);
        say(write, context, "ok doa off");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "axis") == 0) {
        if (argc < 3 || direction_service_set_axis_angle_deg(atoi(argv[2])) != ESP_OK) {
            say(write, context, "error doa axis needs 0..359 (degrees on the LED ring where microphone A lies)");
            return;
        }
        say(write, context, "ok doa axis = %d", atoi(argv[2]));
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "threshold") == 0) {
        if (argc < 3 || direction_service_set_min_raw(atoi(argv[2])) != ESP_OK) {
            say(write, context, "error doa threshold needs 0..32767 (raw sample value below which the ring shows nothing)");
            return;
        }
        say(write, context, "ok doa threshold = %d", atoi(argv[2]));
        return;
    }
    say(write, context, "error usage: doa status | on | off | axis <deg> | threshold <raw>");
}

static void write_to_console(void *context, const char *line)
{
    (void)context;
    printf("%s\n", line);
}

static int doa_command(int argc, char **argv)
{
    app_doa_run(argc, argv, write_to_console, NULL);
    return 0;
}

esp_err_t app_doa_register(void)
{
    const esp_console_cmd_t doa = {
        .command = "doa",
        .help = "Louder-side pointer on the LED ring: status | on | off | axis <deg> | threshold <raw>",
        .hint = NULL,
        .func = doa_command,
    };
    return esp_console_cmd_register(&doa);
}
