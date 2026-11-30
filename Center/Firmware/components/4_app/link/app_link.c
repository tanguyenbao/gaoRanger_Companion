#include "app_link.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "app_audio.h"
#include "app_doa.h"
#include "app_gemini.h"
#include "app_wake.h"
#include "config_link_service.h"

#define MAX_WORDS 8

static void write_error(config_link_write_t write, void *context, const char *text)
{
    char line[CONFIG_LINK_LINE_MAX];
    snprintf(line, sizeof(line), "error %s", text);
    write(context, line);
}

/* Splits the line in place into words separated by spaces. Returns the number of words (at most MAX_WORDS). */
static int split_words(char *line, char **words)
{
    int count = 0;
    char *cursor = line;
    while (*cursor != '\0' && count < MAX_WORDS) {
        while (isspace((unsigned char)*cursor)) {
            cursor++;
        }
        if (*cursor == '\0') {
            break;
        }
        words[count++] = cursor;
        while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
            cursor++;
        }
        if (*cursor != '\0') {
            *cursor++ = '\0';
        }
    }
    return count;
}

/* One entry for the whole Wi-Fi link: the first word picks the feature. Runs in the link task. */
static void execute_line(const char *line, config_link_write_t write, void *context)
{
    char copy[CONFIG_LINK_LINE_MAX];
    strlcpy(copy, line, sizeof(copy));
    char *words[MAX_WORDS];
    const int count = split_words(copy, words);
    if (count == 0) {
        write_error(write, context, "empty line, send `gemini help`");
    } else if (strcmp(words[0], "gemini") == 0) {
        app_gemini_execute_line(line, write, context);   /* keeps its own parsing (keys and names with spaces) */
    } else if (strcmp(words[0], "audio") == 0) {
        app_audio_run(count, words, write, context);
    } else if (strcmp(words[0], "wake") == 0) {
        app_wake_run(count, words, write, context);
    } else if (strcmp(words[0], "doa") == 0) {
        app_doa_run(count, words, write, context);
    } else {
        write_error(write, context, "unknown command, the Wi-Fi link knows: gemini ..., audio ..., wake ..., doa ...");
    }
}

esp_err_t app_link_start(void)
{
    return config_link_service_start(execute_line);
}
