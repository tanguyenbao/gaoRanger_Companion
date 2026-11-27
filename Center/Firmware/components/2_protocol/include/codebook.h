#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The Node's help text is the codebook: command id = 0-based line index, an `A/B/C` argument group is coded as the
 * 0-based index of the chosen word, an argument starting with '<' is free text sent as raw bytes (last argument). */

#define CODEBOOK_MAX_COMMANDS    16
#define CODEBOOK_MAX_ARGUMENTS   4
#define CODEBOOK_MAX_CHOICES     6
#define CODEBOOK_NAME_LENGTH     12

typedef struct {
    bool free_text;
    uint8_t choice_count;
    char choices[CODEBOOK_MAX_CHOICES][CODEBOOK_NAME_LENGTH];
} codebook_argument_t;

typedef struct {
    char name[CODEBOOK_NAME_LENGTH];
    uint8_t argument_count;
    codebook_argument_t arguments[CODEBOOK_MAX_ARGUMENTS];
} codebook_command_t;

typedef struct {
    uint8_t command_count;
    codebook_command_t commands[CODEBOOK_MAX_COMMANDS];
} codebook_t;

#define CODEBOOK_OK                   0
#define CODEBOOK_ERROR_EMPTY         (-1)
#define CODEBOOK_ERROR_UNKNOWN       (-2)
#define CODEBOOK_ERROR_MISSING_ARG   (-3)
#define CODEBOOK_ERROR_BAD_CHOICE    (-4)
#define CODEBOOK_ERROR_BUFFER        (-5)
#define CODEBOOK_ERROR_TOO_LARGE     (-6)

/* Parses help text (lines separated by '\n'). Returns CODEBOOK_OK or CODEBOOK_ERROR_TOO_LARGE. */
int codebook_parse(codebook_t *codebook, const char *help_text);

/* Turns `LIGHT BEDROOM ON` into {command id, choice indexes..., free text bytes...}.
 * Returns the number of bytes written to out, or a negative CODEBOOK_ERROR_*. Case-insensitive. */
int codebook_encode_text(const codebook_t *codebook, const char *line, uint8_t *out, size_t out_capacity);

const char *codebook_error_text(int error);
