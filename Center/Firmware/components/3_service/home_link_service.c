#include "home_link_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codebook.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal_net.h"
#include "wifi_service.h"
#include "wire_protocol.h"

#define DISCOVERY_PORT            47601
#define DISCOVERY_QUERY           "GAORANGER?"
#define DISCOVERY_TIMEOUT_MS      2000
#define CONNECT_TIMEOUT_MS        3000
#define RETRY_DELAY_MS            3000
#define READ_TIMEOUT_MS           200
#define PING_INTERVAL_MS          5000
#define SILENCE_TIMEOUT_MS        20000
#define TASK_STACK_BYTES          6144
#define TASK_PRIORITY             5

static const char *TAG = "home_link";

static SemaphoreHandle_t state_mutex;       /* state, server info, cached help and codebook */
static SemaphoreHandle_t transmit_mutex;    /* socket writes and the tx sequence counter */
static SemaphoreHandle_t command_mutex;     /* one command in flight at a time */
static SemaphoreHandle_t reply_semaphore;   /* given when the pending command is answered */

static home_link_state_t link_state = HOME_LINK_STATE_WAIT_WIFI;
static char server_ip[16];
static uint16_t server_port;

static char help_text[HOME_LINK_HELP_MAX + 1];
static size_t help_length;
static codebook_t codebook;           /* filled from the Node's help at every connection, empty otherwise: nothing built in */
static bool help_cached;              /* true only between a finished help fetch and the end of that connection */
static uint16_t announced_help_hash;

static int active_socket = -1;
static uint8_t transmit_sequence;
static bool command_pending;
static uint8_t pending_sequence;
static home_link_reply_t *pending_reply;
static int64_t last_receive_ms;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void set_state(home_link_state_t new_state)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    link_state = new_state;
    xSemaphoreGive(state_mutex);
}

/* Sends one frame to the Node. When pending_command is set, the sequence is registered for the reply before the
 * bytes leave, so a fast reply cannot be missed. */
static esp_err_t send_frame(uint8_t flags, const uint8_t *payload, size_t payload_length, bool pending_command)
{
    frame_t frame;
    frame.node_id = HOME_LINK_NODE_ID;
    frame.flags = flags;
    frame.payload_length = payload_length;
    memcpy(frame.payload, payload, payload_length);

    uint8_t bytes[FRAME_MAX_TOTAL];
    esp_err_t result = ESP_FAIL;
    xSemaphoreTake(transmit_mutex, portMAX_DELAY);
    frame.sequence = transmit_sequence++;
    const size_t length = frame_encode(&frame, bytes, sizeof(bytes));
    if (length > 0 && active_socket >= 0) {
        if (pending_command) {
            pending_sequence = frame.sequence;
            command_pending = true;
        }
        result = hal_net_tcp_write(active_socket, bytes, length) == 0 ? ESP_OK : ESP_FAIL;
        if (result != ESP_OK && pending_command) {
            command_pending = false;
        }
    }
    xSemaphoreGive(transmit_mutex);
    return result;
}

static void request_help(size_t offset)
{
    const uint8_t payload[] = {WIRE_KIND_HELP_REQUEST, (uint8_t)(offset >> 8), (uint8_t)(offset & 0xFF)};
    send_frame(0, payload, sizeof(payload), false);
}

static void finish_help_fetch(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    help_text[help_length] = '\0';
    const uint16_t computed_hash = frame_crc16((const uint8_t *)help_text, help_length);
    if (computed_hash != announced_help_hash) {
        ESP_LOGW(TAG, "help hash mismatch (announced 0x%04X, computed 0x%04X), using the received text",
                 announced_help_hash, computed_hash);
    }
    const int parse_result = codebook_parse(&codebook, help_text);
    if (parse_result == CODEBOOK_OK) {
        help_cached = true;
        link_state = HOME_LINK_STATE_READY;
        ESP_LOGI(TAG, "node ID%02X ready, %u commands in the codebook", HOME_LINK_NODE_ID, codebook.command_count);
    } else {
        help_cached = false;
        ESP_LOGE(TAG, "help text rejected: %s", codebook_error_text(parse_result));
    }
    xSemaphoreGive(state_mutex);
}

static void handle_hello(const frame_t *frame)
{
    if (frame->payload_length < WIRE_HELLO_PAYLOAD_LENGTH) {
        ESP_LOGW(TAG, "HELLO too short (%u bytes)", (unsigned)frame->payload_length);
        return;
    }
    announced_help_hash = (uint16_t)(((uint16_t)frame->payload[3] << 8) | frame->payload[4]);
    ESP_LOGI(TAG, "HELLO from node (proto %u, fw %u, help hash 0x%04X)", frame->payload[1], frame->payload[2],
             announced_help_hash);

    uint8_t acknowledge[5];
    acknowledge[0] = WIRE_KIND_HELLO_ACK;
    const uint32_t nonce = esp_random();
    memcpy(&acknowledge[1], &nonce, sizeof(nonce));
    send_frame(WIRE_FLAG_RESPONSE, acknowledge, sizeof(acknowledge), false);

    /* The codebook is always read from the device that just said hello; the announced hash is only a check. */
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    help_cached = false;
    memset(&codebook, 0, sizeof(codebook));
    help_length = 0;
    link_state = HOME_LINK_STATE_FETCH_HELP;
    xSemaphoreGive(state_mutex);
    request_help(0);
}

/* The command table lives only as long as the connection that delivered it. */
static void forget_codebook(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    help_cached = false;
    help_length = 0;
    help_text[0] = '\0';
    memset(&codebook, 0, sizeof(codebook));
    xSemaphoreGive(state_mutex);
}

static void handle_help_data(const frame_t *frame)
{
    if (link_state != HOME_LINK_STATE_FETCH_HELP || frame->payload_length < 2) {
        return;
    }
    const bool more = frame->payload[1] != 0;
    const size_t chunk_length = frame->payload_length - 2;
    if (help_length + chunk_length > HOME_LINK_HELP_MAX) {
        ESP_LOGE(TAG, "node help is longer than %d bytes, dropping the link", HOME_LINK_HELP_MAX);
        set_state(HOME_LINK_STATE_WAIT_HELLO);
        help_length = 0;
        return;
    }
    memcpy(&help_text[help_length], &frame->payload[2], chunk_length);
    help_length += chunk_length;
    if (more) {
        request_help(help_length);
    } else {
        finish_help_fetch();
    }
}

static void handle_command_reply(const frame_t *frame)
{
    if (!(frame->flags & WIRE_FLAG_RESPONSE) || !command_pending || frame->sequence != pending_sequence ||
        pending_reply == NULL) {
        return;
    }
    pending_reply->is_error = (frame->flags & WIRE_FLAG_ERROR) != 0;
    pending_reply->data_length = 0;
    if (frame->payload_length > 2) {
        pending_reply->data_length = frame->payload_length - 2;
        memcpy(pending_reply->data, &frame->payload[2], pending_reply->data_length);
    }
    command_pending = false;
    xSemaphoreGive(reply_semaphore);
}

static home_link_event_callback_t event_callback;

void home_link_service_set_event_callback(home_link_event_callback_t callback)
{
    event_callback = callback;
}

static void handle_event(const frame_t *frame)
{
    char text[FRAME_MAX_PAYLOAD];
    const size_t length = frame->payload_length - 1;
    memcpy(text, &frame->payload[1], length);
    text[length] = '\0';
    ESP_LOGI(TAG, "node event: %s", text);
    if (event_callback != NULL && length > 0) {
        event_callback(text);
    }
}

static void handle_frame(const frame_t *frame)
{
    if (frame->node_id != HOME_LINK_NODE_ID || frame->payload_length == 0) {
        return;
    }
    last_receive_ms = now_ms();
    switch (frame->payload[0]) {
    case WIRE_KIND_HELLO: handle_hello(frame); break;
    case WIRE_KIND_HELP_DATA: handle_help_data(frame); break;
    case WIRE_KIND_COMMAND: handle_command_reply(frame); break;
    case WIRE_KIND_EVENT: handle_event(frame); break;
    default: break;   /* PING replies only refresh last_receive_ms */
    }
}

/* Runs one TCP session until it breaks. */
static void run_session(int socket_fd)
{
    frame_decoder_t decoder;
    frame_decoder_reset(&decoder);
    frame_t frame;
    uint8_t buffer[128];
    last_receive_ms = now_ms();
    int64_t last_ping_ms = last_receive_ms;
    set_state(HOME_LINK_STATE_WAIT_HELLO);

    for (;;) {
        const int received = hal_net_tcp_read(socket_fd, buffer, sizeof(buffer), READ_TIMEOUT_MS);
        if (received < 0) {
            ESP_LOGW(TAG, "connection closed by the other side or broken");
            return;
        }
        for (int index = 0; index < received; index++) {
            if (frame_decoder_feed_byte(&decoder, buffer[index], &frame)) {
                handle_frame(&frame);
            }
        }
        const int64_t now = now_ms();
        if (home_link_service_get_state() == HOME_LINK_STATE_READY && now - last_receive_ms > PING_INTERVAL_MS &&
            now - last_ping_ms > PING_INTERVAL_MS) {
            const uint8_t ping[] = {WIRE_KIND_PING};
            send_frame(0, ping, sizeof(ping), false);
            last_ping_ms = now;
        }
        if (now - last_receive_ms > SILENCE_TIMEOUT_MS) {
            ESP_LOGW(TAG, "no frame for %d s, dropping the link", SILENCE_TIMEOUT_MS / 1000);
            return;
        }
        if (!wifi_service_is_connected()) {
            ESP_LOGW(TAG, "Wi-Fi lost, dropping the link");
            return;
        }
    }
}

static void home_link_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        if (!wifi_service_is_connected()) {
            set_state(HOME_LINK_STATE_WAIT_WIFI);
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        set_state(HOME_LINK_STATE_DISCOVERING);
        char reply[64];
        char sender_ip[16];
        const int reply_length = hal_net_udp_broadcast_request(DISCOVERY_PORT, DISCOVERY_QUERY, strlen(DISCOVERY_QUERY),
                                                               reply, sizeof(reply) - 1, sender_ip, DISCOVERY_TIMEOUT_MS);
        if (reply_length <= 0) {
            ESP_LOGW(TAG, "no answer to discovery (is the PC simulator running on this network?)");
            vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));
            continue;
        }
        reply[reply_length] = '\0';
        unsigned int tcp_port = 0;
        if (sscanf(reply, "GAORANGER tcp=%u", &tcp_port) != 1 || tcp_port == 0 || tcp_port > 65535) {
            ESP_LOGW(TAG, "unexpected discovery answer '%s'", reply);
            vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));
            continue;
        }

        xSemaphoreTake(state_mutex, portMAX_DELAY);
        strlcpy(server_ip, sender_ip, sizeof(server_ip));
        server_port = (uint16_t)tcp_port;
        xSemaphoreGive(state_mutex);
        set_state(HOME_LINK_STATE_CONNECTING);
        ESP_LOGI(TAG, "simulator found at %s:%u", sender_ip, tcp_port);

        const int socket_fd = hal_net_tcp_connect(sender_ip, (uint16_t)tcp_port, CONNECT_TIMEOUT_MS);
        if (socket_fd < 0) {
            ESP_LOGW(TAG, "TCP connect to %s:%u failed", sender_ip, tcp_port);
            vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));
            continue;
        }
        active_socket = socket_fd;
        run_session(socket_fd);
        forget_codebook();
        xSemaphoreTake(transmit_mutex, portMAX_DELAY);
        active_socket = -1;
        xSemaphoreGive(transmit_mutex);
        hal_net_close(socket_fd);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

esp_err_t home_link_service_start(void)
{
    state_mutex = xSemaphoreCreateMutex();
    transmit_mutex = xSemaphoreCreateMutex();
    command_mutex = xSemaphoreCreateMutex();
    reply_semaphore = xSemaphoreCreateBinary();
    if (state_mutex == NULL || transmit_mutex == NULL || command_mutex == NULL || reply_semaphore == NULL) {
        return ESP_ERR_NO_MEM;
    }
    return xTaskCreate(home_link_task, "home_link", TASK_STACK_BYTES, NULL, TASK_PRIORITY, NULL) == pdPASS
               ? ESP_OK : ESP_ERR_NO_MEM;
}

home_link_state_t home_link_service_get_state(void)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const home_link_state_t state = link_state;
    xSemaphoreGive(state_mutex);
    return state;
}

const char *home_link_service_state_text(home_link_state_t state)
{
    switch (state) {
    case HOME_LINK_STATE_WAIT_WIFI: return "wait_wifi";
    case HOME_LINK_STATE_DISCOVERING: return "discovering";
    case HOME_LINK_STATE_CONNECTING: return "connecting";
    case HOME_LINK_STATE_WAIT_HELLO: return "wait_hello";
    case HOME_LINK_STATE_FETCH_HELP: return "fetch_help";
    case HOME_LINK_STATE_READY: return "ready";
    default: return "?";
    }
}

void home_link_service_get_status_text(char *buffer, size_t buffer_size)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    snprintf(buffer, buffer_size, "%s node=ID%02X server=%s:%u commands=%u", home_link_service_state_text(link_state),
             HOME_LINK_NODE_ID, server_ip[0] ? server_ip : "-", server_port, help_cached ? codebook.command_count : 0);
    xSemaphoreGive(state_mutex);
}

bool home_link_service_copy_help(char *buffer, size_t buffer_size)
{
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const bool available = help_cached;
    if (available) {
        strlcpy(buffer, help_text, buffer_size);
    }
    xSemaphoreGive(state_mutex);
    return available;
}

esp_err_t home_link_service_send_command(uint8_t node_id, const char *text, home_link_reply_t *reply,
                                         uint32_t timeout_ms)
{
    reply->is_error = false;
    reply->data_length = 0;
    reply->message[0] = '\0';
    if (node_id != HOME_LINK_NODE_ID || home_link_service_get_state() != HOME_LINK_STATE_READY) {
        strlcpy(reply->message, "node link is not ready", sizeof(reply->message));
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t payload[FRAME_MAX_PAYLOAD];
    payload[0] = WIRE_KIND_COMMAND;
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    const int encoded = codebook_encode_text(&codebook, text, &payload[1], sizeof(payload) - 1);
    xSemaphoreGive(state_mutex);
    if (encoded < 0) {
        strlcpy(reply->message, codebook_error_text(encoded), sizeof(reply->message));
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(command_mutex, portMAX_DELAY);
    xSemaphoreTake(reply_semaphore, 0);   /* drop a stale reply */
    pending_reply = reply;
    esp_err_t result = send_frame(0, payload, 1 + (size_t)encoded, true);
    if (result != ESP_OK) {
        strlcpy(reply->message, "send failed", sizeof(reply->message));
    } else if (xSemaphoreTake(reply_semaphore, pdMS_TO_TICKS(timeout_ms)) == pdTRUE) {
        result = ESP_OK;
    } else {
        command_pending = false;
        strlcpy(reply->message, "no reply from the node", sizeof(reply->message));
        result = ESP_ERR_TIMEOUT;
    }
    pending_reply = NULL;
    xSemaphoreGive(command_mutex);
    return result;
}

void home_link_service_describe_result(esp_err_t status, const home_link_reply_t *reply, char *buffer, size_t buffer_size)
{
    if (status == ESP_ERR_INVALID_STATE) {
        strlcpy(buffer, "error: no device is connected", buffer_size);
    } else if (status == ESP_ERR_INVALID_ARG) {
        snprintf(buffer, buffer_size, "error: %s", reply->message[0] ? reply->message : "not in the device list");
    } else if (status != ESP_OK) {
        strlcpy(buffer, "error: the device did not answer", buffer_size);
    } else if (reply->is_error) {
        strlcpy(buffer, "error: the device refused the command", buffer_size);
    } else if (reply->data_length == 1) {
        snprintf(buffer, buffer_size, "ok, value %u", reply->data[0]);
    } else if (reply->data_length == 2) {
        snprintf(buffer, buffer_size, "ok, value %d", (int16_t)(((uint16_t)reply->data[0] << 8) | reply->data[1]));
    } else {
        strlcpy(buffer, "ok", buffer_size);
    }
}

/* Runs one trimmed command line and appends "<line> -> <result>\n" to the summary. Returns the send status. */
static esp_err_t run_batch_line(uint8_t node_id, const char *line, home_link_reply_t *reply, uint32_t timeout_ms,
                                char *summary, size_t summary_size)
{
    const esp_err_t status = home_link_service_send_command(node_id, line, reply, timeout_ms);
    char result[64];
    home_link_service_describe_result(status, reply, result, sizeof(result));
    const size_t used = strlen(summary);
    if (used + 1 < summary_size) {
        snprintf(&summary[used], summary_size - used, "%s -> %s\n", line, result);
    }
    return status;
}

esp_err_t home_link_service_run_batch(uint8_t node_id, const char *text, char *summary, size_t summary_size,
                                      uint32_t timeout_ms)
{
    summary[0] = '\0';
    home_link_reply_t *reply = calloc(1, sizeof(*reply));
    const size_t text_bytes = strlen(text) + 1;
    char *lines = malloc(text_bytes);
    if (reply == NULL || lines == NULL) {
        free(reply);
        free(lines);
        strlcpy(summary, "error: out of memory", summary_size);
        return ESP_ERR_NO_MEM;
    }
    memcpy(lines, text, text_bytes);

    esp_err_t worst = ESP_OK;
    size_t executed = 0;
    char *cursor = lines;
    while (*cursor != '\0') {
        char *line_end = cursor + strcspn(cursor, "\n;");
        const bool last_line = (*line_end == '\0');
        *line_end = '\0';
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r') {
            cursor++;
        }
        char *trim = cursor + strlen(cursor);
        while (trim > cursor && (trim[-1] == ' ' || trim[-1] == '\t' || trim[-1] == '\r')) {
            *--trim = '\0';
        }
        if (*cursor != '\0') {
            if (executed >= HOME_LINK_BATCH_MAX_COMMANDS) {
                const size_t used = strlen(summary);
                snprintf(&summary[used], summary_size - used, "error: more than %d commands, the rest was not sent\n",
                         HOME_LINK_BATCH_MAX_COMMANDS);
                worst = ESP_ERR_INVALID_SIZE;
                break;
            }
            const esp_err_t status = run_batch_line(node_id, cursor, reply, timeout_ms, summary, summary_size);
            executed++;
            if (status != ESP_OK && worst == ESP_OK) {
                worst = status;
            }
            if (status == ESP_ERR_INVALID_STATE || status == ESP_ERR_TIMEOUT) {
                break;   /* the link is gone: the next lines would fail the same way */
            }
        }
        if (last_line) {
            break;
        }
        cursor = line_end + 1;
    }
    if (executed == 0 && summary[0] == '\0') {
        strlcpy(summary, "error: empty command", summary_size);
        worst = ESP_ERR_INVALID_ARG;
    }
    free(reply);
    free(lines);
    return worst;
}
