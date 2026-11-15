#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "frame_codec.h"

/* Link to the simulated smart-home Node over Wi-Fi (DRAFT, matches Tools/hub/core/wifi_link_protocol.py):
 *   1. once Wi-Fi has an IP, broadcast UDP "GAORANGER?" to port 47601; the PC answers "GAORANGER tcp=<port>";
 *   2. open a TCP connection to the sender at that port; the Node starts with HELLO;
 *   3. answer HELLO_ACK, fetch the Node's help text in chunks (unless the cached help has the same hash),
 *      parse it into the codebook; the link is READY;
 *   4. PING every 5 s; no frame for 20 s drops the link and starts again from step 1.
 * The same hex frames will later run over a UART or USB CDC transport. */

#define HOME_LINK_NODE_ID        0x02
#define HOME_LINK_HELP_MAX       768
#define HOME_LINK_BATCH_MAX_COMMANDS 16

typedef enum {
    HOME_LINK_STATE_WAIT_WIFI,
    HOME_LINK_STATE_DISCOVERING,
    HOME_LINK_STATE_CONNECTING,
    HOME_LINK_STATE_WAIT_HELLO,
    HOME_LINK_STATE_FETCH_HELP,
    HOME_LINK_STATE_READY,
} home_link_state_t;

typedef struct {
    bool is_error;                       /* the Node answered with the error flag */
    uint8_t data[FRAME_MAX_PAYLOAD];     /* reply data after {kind, command id} (int16 sensor values are big-endian) */
    size_t data_length;
    char message[48];                    /* why a call failed, empty otherwise */
} home_link_reply_t;

/* The Node can report events by itself (WIRE_KIND_EVENT: a person moved a chess piece by hand, the robot engine played a
 * move). The callback runs in the link task with a NUL-terminated utf-8 text and must return quickly. */
typedef void (*home_link_event_callback_t)(const char *text);
void home_link_service_set_event_callback(home_link_event_callback_t callback);

/* Starts the link task. Needs wifi_service_start first. */
esp_err_t home_link_service_start(void);

home_link_state_t home_link_service_get_state(void);
const char *home_link_service_state_text(home_link_state_t state);

/* One line for humans: state, server address, number of help commands. */
void home_link_service_get_status_text(char *buffer, size_t buffer_size);

/* Copies the cached Node help text. Returns false when no help is cached yet. */
bool home_link_service_copy_help(char *buffer, size_t buffer_size);

/* Encodes a text command with the Node's codebook (`LIGHT BEDROOM ON`), sends it and waits for the reply.
 * ESP_OK = reply received (check reply->is_error), ESP_ERR_INVALID_STATE = link not ready, ESP_ERR_INVALID_ARG =
 * the text is not in the Node's help, ESP_ERR_TIMEOUT = no reply. reply->message explains failures. */
esp_err_t home_link_service_send_command(uint8_t node_id, const char *text, home_link_reply_t *reply,
                                         uint32_t timeout_ms);

/* One short English line for a command result (what the AI and the console are told): "ok", "ok, value 1", "error: ...".
 * One-byte values are states (1 = on / locked / open, 0 = off / unlocked / closed); two-byte values are int16 numbers. */
void home_link_service_describe_result(esp_err_t status, const home_link_reply_t *reply, char *buffer, size_t buffer_size);

/* Runs several text commands in order. Commands are separated by a newline or ';' (at most HOME_LINK_BATCH_MAX_COMMANDS).
 * Every command is sent on its own as a normal frame, so the wire protocol is unchanged and any Node works. A failing command
 * does not stop the others, except when the link is gone. `summary` gets one line per command: "<command> -> <result>".
 * Returns ESP_OK when every command was sent and answered ok at the link level (a Node `error` reply is in the summary). */
esp_err_t home_link_service_run_batch(uint8_t node_id, const char *text, char *summary, size_t summary_size,
                                      uint32_t timeout_ms);
