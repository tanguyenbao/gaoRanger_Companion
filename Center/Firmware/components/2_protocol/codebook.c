#include "codebook.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

#define WORD_MAX 12

typedef struct {
    const char *start;
    size_t length;
} word_t;

/* Splits one line into words (separated by spaces or tabs). Returns the number of words found (at most max_words). */
static size_t split_words(const char *line, size_t line_length, word_t *words, size_t max_words)
{
    size_t count = 0;
    size_t index = 0;
    while (index < line_length && count < max_words) {
        while (index < line_length && (line[index] == ' ' || line[index] == '\t' || line[index] == '\r')) {
            index++;
        }
        if (index >= line_length) {
            break;
        }
        const size_t word_start = index;
        while (index < line_length && line[index] != ' ' && line[index] != '\t' && line[index] != '\r') {
            index++;
        }
        words[count].start = &line[word_start];
        words[count].length = index - word_start;
        count++;
    }
    return count;
}

static void copy_word(char *destination, size_t capacity, const word_t *word)
{
    size_t length = word->length < capacity - 1 ? word->length : capacity - 1;
    memcpy(destination, word->start, length);
    destination[length] = '\0';
}

static bool parse_argument(codebook_argument_t *argument, const word_t *word)
{
    memset(argument, 0, sizeof(*argument));
    if (word->start[0] == '<') {
        argument->free_text = true;
        return true;
    }
    size_t index = 0;
    while (index <= word->length) {
        size_t end = index;
        while (end < word->length && word->start[end] != '/') {
            end++;
        }
        if (argument->choice_count >= CODEBOOK_MAX_CHOICES) {
            return false;
        }
        word_t choice = {.start = &word->start[index], .length = end - index};
        copy_word(argument->choices[argument->choice_count], CODEBOOK_NAME_LENGTH, &choice);
        argument->choice_count++;
        index = end + 1;
    }
    return true;
}

int codebook_parse(codebook_t *codebook, const char *help_text)
{
    memset(codebook, 0, sizeof(*codebook));
    const char *cursor = help_text;
    while (*cursor != '\0') {
        const char *line_end = strchr(cursor, '\n');
        const size_t line_length = line_end ? (size_t)(line_end - cursor) : strlen(cursor);
        word_t words[1 + CODEBOOK_MAX_ARGUMENTS + 1];
        const size_t word_count = split_words(cursor, line_length, words, sizeof(words) / sizeof(words[0]));
        if (word_count > 0) {
            if (codebook->command_count >= CODEBOOK_MAX_COMMANDS || word_count - 1 > CODEBOOK_MAX_ARGUMENTS) {
                return CODEBOOK_ERROR_TOO_LARGE;
            }
            codebook_command_t *command = &codebook->commands[codebook->command_count];
            copy_word(command->name, CODEBOOK_NAME_LENGTH, &words[0]);
            for (char *letter = command->name; *letter != '\0'; letter++) {
                *letter = (char)toupper((unsigned char)*letter);
            }
            for (size_t position = 1; position < word_count; position++) {
                if (!parse_argument(&command->arguments[command->argument_count], &words[position])) {
                    return CODEBOOK_ERROR_TOO_LARGE;
                }
                command->argument_count++;
            }
            codebook->command_count++;
        }
        if (line_end == NULL) {
            break;
        }
        cursor = line_end + 1;
    }
    return CODEBOOK_OK;
}

int codebook_encode_text(const codebook_t *codebook, const char *line, uint8_t *out, size_t out_capacity)
{
    const size_t line_length = strlen(line);
    word_t words[1 + CODEBOOK_MAX_ARGUMENTS + 1];
    const size_t word_count = split_words(line, line_length, words, sizeof(words) / sizeof(words[0]));
    if (word_count == 0) {
        return CODEBOOK_ERROR_EMPTY;
    }
    char name[CODEBOOK_NAME_LENGTH];
    copy_word(name, sizeof(name), &words[0]);

    /* Several lines may share a name (`LIGHT LIVING ON` sets, `LIGHT LIVING` asks): take the one whose number of arguments fits
     * the words given (a free-text argument takes any number of words); when none fits, the first with that name reports the error. */
    const codebook_command_t *command = NULL;
    uint8_t command_id = 0;
    bool command_fits = false;
    for (uint8_t index = 0; index < codebook->command_count; index++) {
        const codebook_command_t *candidate = &codebook->commands[index];
        if (strcasecmp(candidate->name, name) != 0) {
            continue;
        }
        const size_t given = word_count - 1;
        const bool has_free_text = candidate->argument_count > 0 && candidate->arguments[candidate->argument_count - 1].free_text;
        const bool fits = candidate->argument_count == given || (has_free_text && candidate->argument_count <= given);
        if (command == NULL || (fits && !command_fits)) {
            command = candidate;
            command_id = index;
            command_fits = fits;
        }
        if (command_fits) {
            break;
        }
    }
    if (command == NULL) {
        return CODEBOOK_ERROR_UNKNOWN;
    }
    if (word_count - 1 < command->argument_count || out_capacity < 1) {
        return out_capacity < 1 ? CODEBOOK_ERROR_BUFFER : CODEBOOK_ERROR_MISSING_ARG;
    }

    size_t written = 0;
    out[written++] = command_id;
    for (uint8_t position = 0; position < command->argument_count; position++) {
        const codebook_argument_t *argument = &command->arguments[position];
        const word_t *word = &words[1 + position];
        if (argument->free_text) {
            const char *text_start = word->start;
            const size_t text_length = (size_t)(line + line_length - text_start);
            if (written + text_length > out_capacity) {
                return CODEBOOK_ERROR_BUFFER;
            }
            memcpy(&out[written], text_start, text_length);
            written += text_length;
            break;
        }
        int choice_index = -1;
        for (uint8_t choice = 0; choice < argument->choice_count; choice++) {
            if (strlen(argument->choices[choice]) == word->length &&
                strncasecmp(argument->choices[choice], word->start, word->length) == 0) {
                choice_index = choice;
                break;
            }
        }
        if (choice_index < 0) {
            return CODEBOOK_ERROR_BAD_CHOICE;
        }
        if (written + 1 > out_capacity) {
            return CODEBOOK_ERROR_BUFFER;
        }
        out[written++] = (uint8_t)choice_index;
    }
    return (int)written;
}

const char *codebook_error_text(int error)
{
    switch (error) {
    case CODEBOOK_ERROR_EMPTY: return "empty command";
    case CODEBOOK_ERROR_UNKNOWN: return "unknown command (not in the Node help)";
    case CODEBOOK_ERROR_MISSING_ARG: return "missing argument";
    case CODEBOOK_ERROR_BAD_CHOICE: return "argument is not one of the allowed words";
    case CODEBOOK_ERROR_BUFFER: return "command too long";
    case CODEBOOK_ERROR_TOO_LARGE: return "help text too large for the codebook limits";
    default: return "ok";
    }
}
