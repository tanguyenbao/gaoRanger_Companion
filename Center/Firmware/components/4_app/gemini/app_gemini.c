#include "app_gemini.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assistant_service.h"
#include "audio_service.h"
#include "config_link_service.h"
#include "config_service.h"
#include "esp_console.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "gemini_live_service.h"
#include "wakeword_service.h"
#include "wifi_service.h"

#define MIC_GAIN_STEP_DB      3
#define MIC_GAIN_MAX_DB       42
#define KEY_MIN_LENGTH        20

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

static void command_status(config_link_write_t write, void *context)
{
    char key[CONFIG_GEMINI_KEY_MAX_LENGTH + 1];
    char model[CONFIG_GEMINI_MODEL_MAX_LENGTH + 1];
    char wifi[64];
    char session[96];
    const bool key_present = config_service_load_gemini_key(key);
    memset(key, 0, sizeof(key));   /* the key is never printed */
    config_service_load_gemini_model(model);
    wifi_service_get_status_text(wifi, sizeof(wifi));
    gemini_live_service_get_status_text(session, sizeof(session));
    say(write, context, "key=%s", key_present ? "set" : "missing");
    say(write, context, "model=%s", model[0] != '\0' ? model : "(none)");
    say(write, context, "mic_gain_db=%d", config_service_load_mic_gain_db());
    say(write, context, "volume=%d", config_service_load_volume_percent());
    say(write, context, "wifi=%s", wifi);
    say(write, context, "assistant=%s", assistant_service_get_state_text());
    say(write, context, "session=%s", session);
    say(write, context, "wake=%s", wakeword_service_is_running() ? "listening" : "stopped");
    char stats[260];
    gemini_live_service_get_stats_text(stats, sizeof(stats));
    say(write, context, "stats=%s", stats);
    say(write, context, "free_heap=%u free_psram=%u", (unsigned)esp_get_free_heap_size(),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    say(write, context, "ok");
}

static void command_key(const char *argument, config_link_write_t write, void *context)
{
    if (strcmp(argument, "clear") == 0) {
        if (config_service_clear_gemini_key() == ESP_OK) {
            say(write, context, "ok key cleared");
        } else {
            say(write, context, "error could not clear the key");
        }
        return;
    }
    const size_t length = strlen(argument);
    if (length < KEY_MIN_LENGTH || length > CONFIG_GEMINI_KEY_MAX_LENGTH) {
        say(write, context, "error a key has %d..%d characters", KEY_MIN_LENGTH, CONFIG_GEMINI_KEY_MAX_LENGTH);
        return;
    }
    for (size_t index = 0; index < length; index++) {
        if (isspace((unsigned char)argument[index])) {
            say(write, context, "error a key has no spaces");
            return;
        }
    }
    if (config_service_save_gemini_key(argument) != ESP_OK) {
        say(write, context, "error could not store the key");
        return;
    }
    say(write, context, "ok key stored (%u characters, not shown again)", (unsigned)length);
}

static void command_model(const char *argument, config_link_write_t write, void *context)
{
    if (argument[0] == '\0') {
        char model[CONFIG_GEMINI_MODEL_MAX_LENGTH + 1];
        config_service_load_gemini_model(model);
        say(write, context, "ok model %s", model[0] != '\0' ? model : "(none)");
        return;
    }
    /* The Live API setup wants "models/<name>"; the PC tool sends that form, a bare name gets the prefix. */
    char model[CONFIG_GEMINI_MODEL_MAX_LENGTH + 1];
    if (strncmp(argument, "models/", 7) == 0) {
        strlcpy(model, argument, sizeof(model));
    } else {
        snprintf(model, sizeof(model), "models/%s", argument);
    }
    if (strlen(model) >= sizeof(model) - 1 || strchr(model, ' ') != NULL) {
        say(write, context, "error a model name has no spaces and at most %d characters", CONFIG_GEMINI_MODEL_MAX_LENGTH);
        return;
    }
    if (config_service_save_gemini_model(model) == ESP_OK) {
        say(write, context, "ok model %s", model);
    } else {
        say(write, context, "error could not store the model %s", model);
    }
}

static void command_mic(const char *argument, config_link_write_t write, void *context)
{
    char *end = NULL;
    const long requested = strtol(argument, &end, 10);
    if (argument[0] == '\0' || *end != '\0' || requested < 0 || requested > MIC_GAIN_MAX_DB) {
        say(write, context, "error mic gain is 0..%d dB in steps of %d dB", MIC_GAIN_MAX_DB, MIC_GAIN_STEP_DB);
        return;
    }
    const int gain_db = ((int)requested / MIC_GAIN_STEP_DB) * MIC_GAIN_STEP_DB;   /* the ES7210 has 3 dB steps and tops out at 37.5 dB (larger values are clamped by the codec driver) */
    if (audio_service_set_mic_gain((float)gain_db) != ESP_OK) {
        say(write, context, "error the codec did not accept the gain (audio not running?)");
        return;
    }
    config_service_save_mic_gain_db(gain_db);
    say(write, context, "ok mic gain %d dB", gain_db);
}

static void command_volume(const char *argument, config_link_write_t write, void *context)
{
    char *end = NULL;
    const long requested = strtol(argument, &end, 10);
    if (argument[0] == '\0' || *end != '\0' || requested < 0 || requested > 100) {
        say(write, context, "error volume is 0..100");
        return;
    }
    if (audio_service_set_volume((int)requested) != ESP_OK) {
        say(write, context, "error the codec did not accept the volume (audio not running?)");
        return;
    }
    config_service_save_volume_percent((int)requested);
    say(write, context, "ok volume %d", (int)requested);
}

static void command_start(config_link_write_t write, void *context)
{
    char key[CONFIG_GEMINI_KEY_MAX_LENGTH + 1];
    const bool key_present = config_service_load_gemini_key(key);
    memset(key, 0, sizeof(key));
    char model[CONFIG_GEMINI_MODEL_MAX_LENGTH + 1];
    config_service_load_gemini_model(model);
    if (!key_present) {
        say(write, context, "error no API key, send `gemini key <key>` first");
    } else if (model[0] == '\0') {
        say(write, context, "error no model, send `gemini model <name>` first");
    } else if (!wifi_service_is_connected()) {
        say(write, context, "error Wi-Fi is not connected");
    } else if (assistant_service_request_session() != ESP_OK) {
        say(write, context, "error a session is already running (assistant=%s)", assistant_service_get_state_text());
    } else {
        say(write, context, "ok session requested: the LED flashes, then speak; say goodbye to end it");
    }
}

static void command_help(config_link_write_t write, void *context)
{
    say(write, context, "gemini status                 key set or missing, model, mic gain, volume, Wi-Fi, session, memory");
    say(write, context, "gemini key <key> | clear       store or delete the Gemini API key (never printed back)");
    say(write, context, "gemini model [<name>]          show or set the Live model (models/<name>)");
    say(write, context, "gemini mic <0-42>              microphone gain in dB, 3 dB steps (max 37.5), saved");
    say(write, context, "gemini volume <0-100>          speaker volume, saved");
    say(write, context, "gemini start | stop            start or end a conversation without the wake word");
    say(write, context, "ok");
}

/* One entry for the serial console and for the Wi-Fi link: the line is `gemini <verb> [argument]`. */
static void execute_line(const char *line, config_link_write_t write, void *context)
{
    while (isspace((unsigned char)*line)) {
        line++;
    }
    if (strncmp(line, "gemini", 6) != 0 || (line[6] != '\0' && !isspace((unsigned char)line[6]))) {
        say(write, context, "error unknown command, send `gemini help`");
        return;
    }
    line += 6;
    while (isspace((unsigned char)*line)) {
        line++;
    }
    char verb[12];
    size_t verb_length = 0;
    while (line[verb_length] != '\0' && !isspace((unsigned char)line[verb_length]) && verb_length < sizeof(verb) - 1) {
        verb[verb_length] = line[verb_length];
        verb_length++;
    }
    verb[verb_length] = '\0';
    const char *argument = line + verb_length;
    while (isspace((unsigned char)*argument)) {
        argument++;
    }

    if (strcmp(verb, "status") == 0) {
        command_status(write, context);
    } else if (strcmp(verb, "key") == 0) {
        command_key(argument, write, context);
    } else if (strcmp(verb, "model") == 0) {
        command_model(argument, write, context);
    } else if (strcmp(verb, "mic") == 0) {
        command_mic(argument, write, context);
    } else if (strcmp(verb, "volume") == 0) {
        command_volume(argument, write, context);
    } else if (strcmp(verb, "start") == 0) {
        command_start(write, context);
    } else if (strcmp(verb, "stop") == 0) {
        assistant_service_request_stop();
        say(write, context, "ok stop requested");
    } else if (strcmp(verb, "help") == 0 || verb[0] == '\0') {
        command_help(write, context);
    } else {
        say(write, context, "error unknown verb '%s', send `gemini help`", verb);
    }
}

static void write_to_console(void *context, const char *line)
{
    (void)context;
    printf("%s\n", line);
}

static int gemini_console_command(int argc, char **argv)
{
    char line[CONFIG_LINK_LINE_MAX];
    size_t length = 0;
    for (int index = 0; index < argc; index++) {
        length += (size_t)snprintf(line + length, sizeof(line) - length, index == 0 ? "%s" : " %s", argv[index]);
        if (length >= sizeof(line)) {
            printf("error line too long\n");
            return 1;
        }
    }
    execute_line(line, write_to_console, NULL);
    return 0;
}

esp_err_t app_gemini_register(void)
{
    const esp_console_cmd_t command = {
        .command = "gemini",
        .help = "Gemini Live: status | key <key>|clear | model [<name>] | mic <0-42> | volume <0-100> | start | stop",
        .hint = NULL,
        .func = gemini_console_command,
    };
    esp_err_t result = esp_console_cmd_register(&command);
    if (result != ESP_OK) {
        return result;
    }
    return config_link_service_start(execute_line);
}
