#pragma once

#include "esp_err.h"

/* Configuration link over Wi-Fi for the PC hub tool `gemini` (DRAFT, matches Tools/hub/core/center_link_protocol.py).
 *   TCP 47610: the PC sends one command per line (`gemini key <key>`), the board answers with text lines; the LAST line
 *              of every answer starts with `ok` or `error`. One client at a time. For a trusted LAN only: nothing is
 *              encrypted (issue ISS-008).
 *   UDP 47602: the PC broadcasts "GAORANGER-CENTER?", the board answers "GAORANGER-CENTER tcp=47610", so the PC finds
 *              the board without typing its IP. */

#define CONFIG_LINK_TCP_PORT        47610
#define CONFIG_LINK_DISCOVERY_PORT  47602
#define CONFIG_LINK_LINE_MAX        320

/* Writes one answer line (the service appends the newline). */
typedef void (*config_link_write_t)(void *context, const char *line);

/* Runs one command line in the link task: keep it short. Answer through write(); the last line starts with ok / error. */
typedef void (*config_link_handler_t)(const char *command_line, config_link_write_t write, void *write_context);

/* Starts the TCP and UDP tasks (they wait for the network by retrying). The handler must stay valid for ever. */
esp_err_t config_link_service_start(config_link_handler_t handler);
