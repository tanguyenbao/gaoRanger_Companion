#include "app_audio.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_service.h"
#include "board_s3_audio.h"
#include "esp_console.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define DEFAULT_BEEP_HZ    1000
#define DEFAULT_BEEP_MS    400
#define MAX_LEVEL_SECONDS  10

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

void app_audio_run(int argc, char **argv, config_link_write_t write, void *context)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        say(write, context, "ok audio %s", audio_service_is_running() ? "running (16 kHz, 2 microphones + echo reference on ES7210, speaker on ES8311)"
                                                                      : "not running");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "beep") == 0) {
        const uint32_t frequency = argc >= 3 ? (uint32_t)atoi(argv[2]) : DEFAULT_BEEP_HZ;
        const uint32_t duration = argc >= 4 ? (uint32_t)atoi(argv[3]) : DEFAULT_BEEP_MS;
        const esp_err_t result = audio_service_play_tone(frequency, duration);
        if (result != ESP_OK) {
            say(write, context, "error beep failed (%s); frequency 100..4000 Hz, duration 10..3000 ms", esp_err_to_name(result));
            return;
        }
        say(write, context, "ok played %u Hz for %u ms", (unsigned)frequency, (unsigned)duration);
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "level") == 0) {
        int seconds = argc >= 3 ? atoi(argv[2]) : 2;
        if (seconds < 1 || seconds > MAX_LEVEL_SECONDS) {
            seconds = 2;
        }
        audio_service_take_level();   /* start a fresh window */
        say(write, context, "audio: measuring the microphone for %d s, make some noise...", seconds);
        vTaskDelay(pdMS_TO_TICKS(seconds * 1000));
        const audio_level_t level = audio_service_take_level();
        say(write, context, "audio: frames=%u mic A peak=%d rms=%u (full scale 32767)", (unsigned)level.sample_count, level.peak, level.rms);
        say(write, context, "audio: raw ES7210 channel rms [0]=%u [1]=%u [2]=%u [3]=%u (mapping in board_s3_audio.h: mic A=%d, mic B=%d, reference=%d)",
            (unsigned)level.raw_channel_rms[0], (unsigned)level.raw_channel_rms[1], (unsigned)level.raw_channel_rms[2],
            (unsigned)level.raw_channel_rms[3], BOARD_AUDIO_RAW_INDEX_MIC_A, BOARD_AUDIO_RAW_INDEX_MIC_B, BOARD_AUDIO_RAW_INDEX_REFERENCE);
        say(write, context, "ok");
        return;
    }
    if (argc >= 3 && strcmp(argv[1], "volume") == 0) {
        const esp_err_t result = audio_service_set_volume(atoi(argv[2]));
        say(write, context, result == ESP_OK ? "ok volume set" : "error volume must be 0..100");
        return;
    }
    if (argc >= 3 && strcmp(argv[1], "gain") == 0) {
        const esp_err_t result = audio_service_set_mic_gain((float)atof(argv[2]));
        say(write, context, result == ESP_OK ? "ok microphone gain set" : "error gain must be 0..37.5 dB (3 dB steps)");
        return;
    }
    say(write, context, "error usage: audio status | beep [hz] [ms] | level [seconds] | volume <0-100> | gain <db>");
}

static void write_to_console(void *context, const char *line)
{
    (void)context;
    printf("%s\n", line);
}

static int audio_command(int argc, char **argv)
{
    app_audio_run(argc, argv, write_to_console, NULL);
    return 0;
}

esp_err_t app_audio_register(void)
{
    const esp_console_cmd_t audio = {
        .command = "audio",
        .help = "Audio: status | beep [hz] [ms] | level [seconds] | volume <0-100> | gain <db>",
        .hint = NULL,
        .func = audio_command,
    };
    return esp_console_cmd_register(&audio);
}
