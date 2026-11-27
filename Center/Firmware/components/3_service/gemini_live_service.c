#include "gemini_live_service.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_service.h"
#include "cJSON.h"
#include "config_service.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "feedback_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "home_link_service.h"
#include "mbedtls/base64.h"
#include "wifi_service.h"

/* ---- sizes and timings (all in one place so they can be tuned) ---- */
#define SESSION_TASK_STACK        7168
#define PLAYBACK_TASK_STACK       3072
#define WEBSOCKET_TASK_STACK      8192
#define WEBSOCKET_BUFFER_BYTES    4096
#define WEBSOCKET_PING_SECONDS    10
#define MESSAGE_BUFFER_BYTES      (96 * 1024)                 /* one server message, PSRAM */
#define DECODE_BUFFER_BYTES       (MESSAGE_BUFFER_BYTES / 4 * 3)   /* PCM 24 kHz from the largest base64 text */
#define RESAMPLED_BUFFER_BYTES    (DECODE_BUFFER_BYTES * 2 / 3 + 16)
#define PLAYBACK_STREAM_BYTES     (192 * 1024)                /* 16 kHz mono: six seconds of speech, PSRAM */
#define PLAYBACK_CHUNK_BYTES      2048
#define MIC_STREAM_BYTES          (8 * 1024)                  /* internal RAM, filled by the capture task */
#define MIC_SEND_BYTES            1280                        /* 40 ms of 16 kHz 16 bit mono */
#define SEND_BUFFER_BYTES         2304                        /* base64 of MIC_SEND_BYTES plus the JSON frame */
#define URI_BYTES                 384
#define CONNECT_TIMEOUT_MS        15000
#define SETUP_TIMEOUT_MS          10000
#define SESSION_IDLE_TIMEOUT_MS   30000    /* nothing heard from Gemini for this long: end the session */
#define CLOSING_TIMEOUT_MS        6000     /* after end_session: wait this long for the goodbye to finish */
#define SPEAKER_TAIL_MS           350      /* microphone stays muted this long after the speaker stopped */
#define TOOL_QUEUE_LENGTH         4
#define NOTE_QUEUE_LENGTH         4
#define NOTE_MAX_CHARS            252
#define NODE_COMMAND_TIMEOUT_MS   2500
#define SPEAKING_HOLD_MS          250      /* the LED keeps "speaking" this long after the last audio part */
#define TOOL_COMMAND_BYTES        512
#define TOOL_RESULT_BYTES         1024

#define LIVE_URI_FORMAT \
    "wss://generativelanguage.googleapis.com/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key=%s"

typedef enum {
    SESSION_IDLE,
    SESSION_CONNECTING,
    SESSION_ACTIVE,
    SESSION_CLOSING,
} session_state_t;

typedef struct {
    char id[48];
    char name[24];
    char command[TOOL_COMMAND_BYTES];   /* one command, or several (one per line) */
} tool_job_t;

static const char *TAG = "gemini_live";

static volatile session_state_t state = SESSION_IDLE;
static char last_end_reason[48] = "never started";
static gemini_live_ended_callback_t ended_callback;
static void *ended_callback_context;

/* flags written by the WebSocket task and the other tasks, read by the session task */
/* Numbers for finding out why the voice is choppy; reset at every session, printed at its end and by `gemini status`. */
typedef struct {
    uint32_t audio_messages;
    uint32_t underruns;           /* an audio part arrived after the speaker had run dry in the middle of a turn */
    uint32_t longest_starve_ms;   /* the longest dry spell of that kind */
    uint32_t longest_gap_ms;      /* longest time between two audio parts of the same turn */
    uint32_t min_buffer_ms;       /* least audio waiting in the playback buffer when a part arrived (UINT32_MAX = none) */
    uint32_t max_message_bytes;
    uint32_t session_ms;
} session_stats_t;

#define PLAYBACK_BYTES_PER_MS     32      /* 16 kHz, 16 bit, mono */

static session_stats_t stats;
static int64_t session_start_ms;
static bool turn_audio_started;           /* an audio part of the current model turn has arrived */
static int64_t last_audio_ms;

static volatile bool flag_connected;
static volatile bool flag_disconnected;
static volatile bool flag_setup_done;
static volatile bool flag_go_away;
static volatile bool flag_turn_complete;
static volatile bool flag_stop_requested;
static volatile bool flag_closing;            /* the model called end_session */
static volatile bool mic_enabled;
static volatile bool playback_busy;
static volatile bool playback_run;
static bool playback_task_started;
static volatile int64_t last_activity_ms;     /* last message from the server */
static volatile int64_t last_play_ms;

static esp_websocket_client_handle_t client;
static StreamBufferHandle_t playback_stream;
static StreamBufferHandle_t mic_stream;
static QueueHandle_t tool_queue;
static QueueHandle_t note_queue;   /* events of the device, created once and never deleted: other tasks may post at any time */
static SemaphoreHandle_t playback_task_done;
static char *message_buffer;
static size_t message_length;
static bool message_overflow;
static uint8_t *decode_buffer;
static int16_t *resampled_buffer;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

void gemini_live_service_set_ended_callback(gemini_live_ended_callback_t callback, void *context)
{
    ended_callback_context = context;
    ended_callback = callback;
}

bool gemini_live_service_is_active(void)
{
    return state != SESSION_IDLE;
}

void gemini_live_service_get_status_text(char *buffer, size_t buffer_size)
{
    static const char *const names[] = { "idle", "connecting", "active", "closing" };
    snprintf(buffer, buffer_size, "%s (last end: %s)", names[state], last_end_reason);
}

void gemini_live_service_get_stats_text(char *buffer, size_t buffer_size)
{
    snprintf(buffer, buffer_size,
             "audio_msgs=%u underruns=%u starve_max_ms=%u gap_max_ms=%u min_buffer_ms=%u max_msg_bytes=%u session_ms=%u "
             "heap_free=%u heap_min=%u psram_free=%u psram_min=%u",
             (unsigned)stats.audio_messages, (unsigned)stats.underruns, (unsigned)stats.longest_starve_ms,
             (unsigned)stats.longest_gap_ms, (unsigned)(stats.min_buffer_ms == UINT32_MAX ? 0 : stats.min_buffer_ms),
             (unsigned)stats.max_message_bytes, (unsigned)stats.session_ms,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
}

void gemini_live_service_stop_session(void)
{
    if (state != SESSION_IDLE) {
        flag_stop_requested = true;
    }
}

/* ------------------------------------------------------------------ audio out: 24 kHz from Gemini to the 16 kHz codec */

/* Linear interpolation, ratio 3 input samples to 2 output samples. Speech has little energy above 8 kHz, so no filter. */
static size_t resample_24k_to_16k(const int16_t *input, size_t input_count, int16_t *output)
{
    const size_t output_count = input_count * 2 / 3;
    for (size_t index = 0; index < output_count; index++) {
        const size_t whole = (index * 3) / 2;
        const bool half = ((index * 3) % 2) != 0;
        const int32_t first = input[whole];
        const int32_t second = (whole + 1 < input_count) ? input[whole + 1] : first;
        output[index] = (int16_t)(half ? (first + second) / 2 : first);
    }
    return output_count;
}

static void playback_task(void *parameter)
{
    (void)parameter;
    static int16_t chunk[PLAYBACK_CHUNK_BYTES / sizeof(int16_t)];
    bool led_speaking = false;
    while (playback_run) {
        const size_t received = xStreamBufferReceive(playback_stream, chunk, sizeof(chunk), pdMS_TO_TICKS(50));
        if (received >= sizeof(int16_t)) {
            playback_busy = true;
            audio_service_play_pcm(chunk, received / sizeof(int16_t));
            last_play_ms = now_ms();
            playback_busy = false;
        }
        /* the LED shows "the AI is talking" from the first audio until a short pause after the last one */
        const bool talking = (now_ms() - last_play_ms) < SPEAKING_HOLD_MS && last_play_ms != 0;
        if (talking != led_speaking) {
            led_speaking = talking;
            feedback_service_set_speaking(talking);
        }
    }
    if (led_speaking) {
        feedback_service_set_speaking(false);
    }
    xSemaphoreGive(playback_task_done);
    vTaskDelete(NULL);
}

static bool speaker_is_busy(void)
{
    return playback_busy || xStreamBufferBytesAvailable(playback_stream) > 0 || (now_ms() - last_play_ms) < SPEAKER_TAIL_MS;
}

/* Decodes one base64 audio part and queues it for playback. Runs in the WebSocket task. */
static void queue_audio_part(const char *base64_text)
{
    size_t decoded_bytes = 0;
    const int result = mbedtls_base64_decode(decode_buffer, DECODE_BUFFER_BYTES, &decoded_bytes,
                                             (const unsigned char *)base64_text, strlen(base64_text));
    if (result != 0 || decoded_bytes < 2) {
        ESP_LOGW(TAG, "audio part dropped (base64 decode error %d)", result);
        return;
    }
    const size_t sample_count = decoded_bytes / sizeof(int16_t);
    const size_t resampled_count = resample_24k_to_16k((const int16_t *)decode_buffer, sample_count, resampled_buffer);
    const size_t bytes = resampled_count * sizeof(int16_t);

    const int64_t arrived_ms = now_ms();
    const size_t waiting_bytes = xStreamBufferBytesAvailable(playback_stream);
    stats.audio_messages++;
    if (turn_audio_started) {
        const uint32_t gap_ms = (uint32_t)(arrived_ms - last_audio_ms);
        if (gap_ms > stats.longest_gap_ms) {
            stats.longest_gap_ms = gap_ms;
        }
        const uint32_t waiting_ms = (uint32_t)(waiting_bytes / PLAYBACK_BYTES_PER_MS);
        if (waiting_ms < stats.min_buffer_ms) {
            stats.min_buffer_ms = waiting_ms;
        }
        if (waiting_bytes == 0 && !playback_busy) {
            stats.underruns++;
            const uint32_t starve_ms = (uint32_t)(arrived_ms - last_play_ms);
            if (starve_ms > stats.longest_starve_ms) {
                stats.longest_starve_ms = starve_ms;
            }
        }
    }
    turn_audio_started = true;
    last_audio_ms = arrived_ms;
    if (xStreamBufferSend(playback_stream, resampled_buffer, bytes, pdMS_TO_TICKS(3000)) != bytes) {
        ESP_LOGW(TAG, "playback buffer full, audio dropped");
    }
}

/* ------------------------------------------------------------------ messages from Gemini (WebSocket task) */

static void handle_tool_call(const cJSON *tool_call)
{
    const cJSON *calls = cJSON_GetObjectItemCaseSensitive(tool_call, "functionCalls");
    const cJSON *call = NULL;
    cJSON_ArrayForEach(call, calls) {
        tool_job_t job = {0};
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(call, "id");
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(call, "name");
        const cJSON *args = cJSON_GetObjectItemCaseSensitive(call, "args");
        if (cJSON_IsString(id)) {
            strlcpy(job.id, id->valuestring, sizeof(job.id));
        }
        if (cJSON_IsString(name)) {
            strlcpy(job.name, name->valuestring, sizeof(job.name));
        }
        const cJSON *command = cJSON_GetObjectItemCaseSensitive(args, "command");
        if (cJSON_IsString(command)) {
            strlcpy(job.command, command->valuestring, sizeof(job.command));
        }
        ESP_LOGI(TAG, "tool call: %s %s", job.name, job.command);
        if (xQueueSend(tool_queue, &job, 0) != pdTRUE) {
            ESP_LOGW(TAG, "tool queue full, call dropped");
        }
    }
}

static void handle_server_content(const cJSON *content)
{
    const cJSON *model_turn = cJSON_GetObjectItemCaseSensitive(content, "modelTurn");
    const cJSON *parts = cJSON_GetObjectItemCaseSensitive(model_turn, "parts");
    const cJSON *part = NULL;
    cJSON_ArrayForEach(part, parts) {
        const cJSON *inline_data = cJSON_GetObjectItemCaseSensitive(part, "inlineData");
        const cJSON *data = cJSON_GetObjectItemCaseSensitive(inline_data, "data");
        if (cJSON_IsString(data)) {
            queue_audio_part(data->valuestring);
        }
    }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(content, "turnComplete"))) {
        flag_turn_complete = true;
        turn_audio_started = false;   /* the pause between two turns is not a dry spell */
    }
    /* "interrupted" cannot happen in practice: the microphone is not sent while the speaker plays. */
}

static void handle_message(const char *text, size_t length)
{
    last_activity_ms = now_ms();
    if (length > stats.max_message_bytes) {
        stats.max_message_bytes = (uint32_t)length;
    }
    cJSON *root = cJSON_ParseWithLength(text, length);
    if (root == NULL) {
        ESP_LOGW(TAG, "server message is not JSON (%u bytes)", (unsigned)length);
        return;
    }
    if (cJSON_GetObjectItemCaseSensitive(root, "setupComplete") != NULL) {
        flag_setup_done = true;
    }
    const cJSON *server_content = cJSON_GetObjectItemCaseSensitive(root, "serverContent");
    if (server_content != NULL) {
        handle_server_content(server_content);
    }
    const cJSON *tool_call = cJSON_GetObjectItemCaseSensitive(root, "toolCall");
    if (tool_call != NULL) {
        handle_tool_call(tool_call);
    }
    if (cJSON_GetObjectItemCaseSensitive(root, "goAway") != NULL) {
        flag_go_away = true;
    }
    cJSON_Delete(root);
}

#define WS_OPCODE_CONTINUATION 0x00
#define WS_OPCODE_TEXT         0x01
#define WS_OPCODE_BINARY       0x02

static void on_websocket_event(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)handler_args;
    (void)base;
    const esp_websocket_event_data_t *data = (const esp_websocket_event_data_t *)event_data;
    switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED:
        flag_connected = true;
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_ERROR:
        flag_disconnected = true;
        break;
    case WEBSOCKET_EVENT_DATA:
        if (data->op_code != WS_OPCODE_TEXT && data->op_code != WS_OPCODE_BINARY && data->op_code != WS_OPCODE_CONTINUATION) {
            break;   /* ping, pong, close are handled by the client */
        }
        if (data->payload_offset == 0 && data->op_code != WS_OPCODE_CONTINUATION) {
            message_length = 0;
            message_overflow = false;
        }
        if (message_overflow || message_length + data->data_len >= MESSAGE_BUFFER_BYTES) {
            if (!message_overflow) {
                ESP_LOGW(TAG, "server message larger than %d bytes dropped", MESSAGE_BUFFER_BYTES);
            }
            message_overflow = true;
            break;
        }
        memcpy(message_buffer + message_length, data->data_ptr, data->data_len);
        message_length += data->data_len;
        if (data->payload_offset + data->data_len >= data->payload_len) {
            message_buffer[message_length] = '\0';
            handle_message(message_buffer, message_length);
            message_length = 0;
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ messages to Gemini (session task) */

static bool send_text(const char *text, size_t length)
{
    return esp_websocket_client_send_text(client, text, (int)length, pdMS_TO_TICKS(2000)) >= 0;
}

static bool send_json(cJSON *root)
{
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (text == NULL) {
        return false;
    }
    const bool sent = send_text(text, strlen(text));
    cJSON_free(text);
    return sent;
}

/* Spoken greeting and goodbye. They are prompts, not recordings: Kira says them in her own words and the user's language. */
#define GREETING_PROMPT \
    "The user just woke you by saying 'Hey Kira'. Greet them with one very short friendly sentence, then wait for the request."
#define DEVICE_EVENT_PREFIX "[DEVICE EVENT] "
#define IDLE_PROMPT \
    "The user has been silent for a while. Say a very short goodbye and tell them to say 'Hey Kira' when they need you, then call end_session."

static const char *const SYSTEM_INSTRUCTION =
    "You are Kira, a voice assistant that controls the device connected to you (a smart home, a robot arm, ...), speaking through a small speaker. "
    "Answer in the language the user speaks (usually Vietnamese), in short spoken sentences, no lists or markdown. "
    "When a conversation starts you are greeted with a note that the user woke you: greet them back briefly. "
    "To control the connected device call node_command, then tell the user the result. "
    "The list below was just read from the connected device itself; it is the only thing you can control, never invent a command word. "
    "node_command takes ONE OR MANY commands, one per line (at most 16). Whenever a request needs more than one action, put all the lines in a single call: "
    "'turn on every light' means one line per room; 'what is on in the house' means one query line per device; "
    "a movement or show ('dance', 'wave', 'greet me', 'draw a circle') is yours to compose out of the listed commands, so work out a sequence of 6 to 14 lines yourself "
    "(for a robot arm: swing joints to one side then the other with different angles inside their limits, open and close the gripper, finish with HOME) instead of answering that you cannot. "
    "The device plays the lines in order and queues movements, so do not wait between lines. "
    "A line that has fewer words than the set form asks for the device's state: its reply is 'ok, value 1' (1 = on, locked or open) or 'ok, value 0' (0 = off, unlocked or closed); "
    "TEMP answers in tenths of a degree. Each line of the result is '<command> -> <result>': report failures out loud, and when some lines failed say which. "
    "A message that starts with [DEVICE EVENT] is a report from the connected device, not something the user said, and it needs no node_command. "
    "Say it out loud in one short sentence. When the device played a move by itself (the robot engine), say it as your own move: you are the one playing, e.g. \"Mình đi pháo 8 bình 5 nhé\". "
    "When it says the person moved a piece by hand, acknowledge that move briefly and, if the report says it is your turn, the answer follows in the next report. "
    "When the user says goodbye, thanks you and leaves, or asks you to stop, say a very short goodbye and call end_session. "
    "Commands of the connected device, one per line (a group A/B/C means choose one word; a word starting with < is a value you fill in, for example a number or a chess move):\n";

static cJSON *make_function(const char *name, const char *description, bool with_command)
{
    cJSON *function = cJSON_CreateObject();
    cJSON_AddStringToObject(function, "name", name);
    cJSON_AddStringToObject(function, "description", description);
    if (with_command) {
        cJSON *parameters = cJSON_AddObjectToObject(function, "parameters");
        cJSON_AddStringToObject(parameters, "type", "OBJECT");
        cJSON *properties = cJSON_AddObjectToObject(parameters, "properties");
        cJSON *command = cJSON_AddObjectToObject(properties, "command");
        cJSON_AddStringToObject(command, "type", "STRING");
        cJSON_AddStringToObject(command, "description", "One command exactly as written in the list of the connected device, or up to 16 of them separated by newlines");
        cJSON *required = cJSON_AddArrayToObject(parameters, "required");
        cJSON_AddItemToArray(required, cJSON_CreateString("command"));
    }
    return function;
}

static bool send_setup(const char *model)
{
    char help[HOME_LINK_HELP_MAX + 1];
    if (!home_link_service_copy_help(help, sizeof(help))) {
        strlcpy(help, "(no device is connected right now, so there are no commands: say so if the user asks to control something)", sizeof(help));
    }
    const size_t instruction_bytes = strlen(SYSTEM_INSTRUCTION) + strlen(help) + 1;
    char *instruction = malloc(instruction_bytes);
    if (instruction == NULL) {
        return false;
    }
    snprintf(instruction, instruction_bytes, "%s%s", SYSTEM_INSTRUCTION, help);

    cJSON *root = cJSON_CreateObject();
    cJSON *setup = cJSON_AddObjectToObject(root, "setup");
    cJSON_AddStringToObject(setup, "model", model);
    cJSON *generation = cJSON_AddObjectToObject(setup, "generationConfig");
    cJSON *modalities = cJSON_AddArrayToObject(generation, "responseModalities");
    cJSON_AddItemToArray(modalities, cJSON_CreateString("AUDIO"));
    cJSON *system_instruction = cJSON_AddObjectToObject(setup, "systemInstruction");
    cJSON *parts = cJSON_AddArrayToObject(system_instruction, "parts");
    cJSON *part = cJSON_CreateObject();
    cJSON_AddStringToObject(part, "text", instruction);
    cJSON_AddItemToArray(parts, part);
    free(instruction);
    cJSON *tools = cJSON_AddArrayToObject(setup, "tools");
    cJSON *tool = cJSON_CreateObject();
    cJSON *declarations = cJSON_AddArrayToObject(tool, "functionDeclarations");
    cJSON_AddItemToArray(declarations, make_function("node_command", "Send one or several text commands (one per line) to the connected device.", true));
    cJSON_AddItemToArray(declarations, make_function("end_session",
        "End this voice session. Call it after the user says goodbye or wants to stop.", false));
    cJSON_AddItemToArray(tools, tool);
    return send_json(root);
}

/* A text turn typed on the user's behalf (the Live API accepts text next to the audio stream). */
static bool send_prompt_text(const char *text)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *input = cJSON_AddObjectToObject(root, "realtimeInput");
    cJSON_AddStringToObject(input, "text", text);
    return send_json(root);
}

static bool send_microphone_chunk(const uint8_t *pcm, size_t bytes)
{
    static const char PREFIX[] = "{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
    static const char SUFFIX[] = "\"}}}";
    static char frame[SEND_BUFFER_BYTES];
    size_t length = sizeof(PREFIX) - 1;
    memcpy(frame, PREFIX, length);
    size_t encoded = 0;
    if (mbedtls_base64_encode((unsigned char *)frame + length, sizeof(frame) - length - sizeof(SUFFIX), &encoded, pcm, bytes) != 0) {
        return false;
    }
    length += encoded;
    memcpy(frame + length, SUFFIX, sizeof(SUFFIX));
    length += sizeof(SUFFIX) - 1;
    return send_text(frame, length);
}

static bool send_tool_response(const tool_job_t *job, const char *result)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *tool_response = cJSON_AddObjectToObject(root, "toolResponse");
    cJSON *responses = cJSON_AddArrayToObject(tool_response, "functionResponses");
    cJSON *response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "id", job->id);
    cJSON_AddStringToObject(response, "name", job->name);
    cJSON *body = cJSON_AddObjectToObject(response, "response");
    cJSON_AddStringToObject(body, "result", result);
    cJSON_AddItemToArray(responses, response);
    return send_json(root);
}

/* Runs one tool call. node_command talks to the Node (one command, or several, one per line); end_session starts the goodbye. */
static bool run_tool(const tool_job_t *job)
{
    if (strcmp(job->name, "end_session") == 0) {
        flag_turn_complete = false;
        flag_closing = true;
        state = SESSION_CLOSING;
        ESP_LOGI(TAG, "tool end_session");
        return send_tool_response(job, "ok, session will end after your goodbye");
    }
    if (strcmp(job->name, "node_command") != 0) {
        return send_tool_response(job, "error: unknown tool");
    }
    char *summary = malloc(TOOL_RESULT_BYTES);
    if (summary == NULL) {
        return send_tool_response(job, "error: out of memory");
    }
    home_link_service_run_batch(HOME_LINK_NODE_ID, job->command, summary, TOOL_RESULT_BYTES, NODE_COMMAND_TIMEOUT_MS);
    const size_t length = strlen(summary);
    if (length > 0 && summary[length - 1] == '\n') {
        summary[length - 1] = '\0';
    }
    ESP_LOGI(TAG, "tool node_command ->\n%s", summary);
    const bool sent = send_tool_response(job, summary);
    free(summary);
    return sent;
}

/* ------------------------------------------------------------------ microphone (capture task) */

/* The capture chunk holds AUDIO_CAPTURE_CHANNELS interleaved samples per frame (mic A, mic B, echo reference); Gemini gets
 * microphone A as mono. */
static void on_capture_chunk(const int16_t *frames, size_t frame_count, void *context)
{
    (void)context;
    if (!mic_enabled || speaker_is_busy()) {
        return;   /* half duplex: the board must not hear its own voice */
    }
    static int16_t mono[AUDIO_CAPTURE_FRAMES];
    if (frame_count > AUDIO_CAPTURE_FRAMES) {
        frame_count = AUDIO_CAPTURE_FRAMES;
    }
    for (size_t index = 0; index < frame_count; index++) {
        mono[index] = frames[index * AUDIO_CAPTURE_CHANNELS];
    }
    xStreamBufferSend(mic_stream, mono, frame_count * sizeof(int16_t), 0);
}

/* ------------------------------------------------------------------ session life cycle */

static void release_resources(void)
{
    audio_service_set_capture_consumer(NULL, NULL);
    mic_enabled = false;
    vTaskDelay(pdMS_TO_TICKS(50));   /* a capture chunk may still be inside on_capture_chunk(): let it finish before the streams go */
    if (client != NULL) {
        esp_websocket_client_stop(client);
        esp_websocket_client_destroy(client);
        client = NULL;
    }
    if (playback_task_started) {
        playback_run = false;
        xSemaphoreTake(playback_task_done, pdMS_TO_TICKS(2000));
        playback_task_started = false;
    }
    if (playback_stream != NULL) {
        vStreamBufferDeleteWithCaps(playback_stream);
        playback_stream = NULL;
    }
    if (mic_stream != NULL) {
        vStreamBufferDelete(mic_stream);
        mic_stream = NULL;
    }
    if (tool_queue != NULL) {
        vQueueDelete(tool_queue);
        tool_queue = NULL;
    }
    heap_caps_free(message_buffer);
    heap_caps_free(decode_buffer);
    heap_caps_free(resampled_buffer);
    message_buffer = NULL;
    decode_buffer = NULL;
    resampled_buffer = NULL;
}

static bool allocate_resources(void)
{
    message_buffer = heap_caps_malloc(MESSAGE_BUFFER_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    decode_buffer = heap_caps_malloc(DECODE_BUFFER_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    resampled_buffer = heap_caps_malloc(RESAMPLED_BUFFER_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    playback_stream = xStreamBufferCreateWithCaps(PLAYBACK_STREAM_BYTES, 1, MALLOC_CAP_SPIRAM);
    mic_stream = xStreamBufferCreate(MIC_STREAM_BYTES, 1);
    tool_queue = xQueueCreate(TOOL_QUEUE_LENGTH, sizeof(tool_job_t));
    if (note_queue == NULL) {
        note_queue = xQueueCreate(NOTE_QUEUE_LENGTH, NOTE_MAX_CHARS + 1);
    }
    if (note_queue != NULL) {
        xQueueReset(note_queue);
    }
    if (playback_task_done == NULL) {
        playback_task_done = xSemaphoreCreateBinary();
    }
    return message_buffer != NULL && decode_buffer != NULL && resampled_buffer != NULL && playback_stream != NULL &&
           mic_stream != NULL && tool_queue != NULL && note_queue != NULL && playback_task_done != NULL;
}

static bool wait_for_flag(volatile bool *flag, uint32_t timeout_ms)
{
    const int64_t deadline = now_ms() + timeout_ms;
    while (!*flag && !flag_disconnected && !flag_stop_requested && now_ms() < deadline) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return *flag;
}

/* Runs the whole conversation; returns the reason it ended and sets *is_error. */
static const char *run_session(const char *model, const char *key, bool *is_error)
{
    *is_error = true;
    if (!allocate_resources()) {
        return "out of memory";
    }
    char *uri = malloc(URI_BYTES);
    if (uri == NULL) {
        return "out of memory";
    }
    snprintf(uri, URI_BYTES, LIVE_URI_FORMAT, key);
    const esp_websocket_client_config_t config = {
        .uri = uri,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = WEBSOCKET_BUFFER_BYTES,
        .task_stack = WEBSOCKET_TASK_STACK,
        .ping_interval_sec = WEBSOCKET_PING_SECONDS,
        .network_timeout_ms = CONNECT_TIMEOUT_MS,
        .disable_auto_reconnect = true,
    };
    client = esp_websocket_client_init(&config);
    memset(uri, 0, URI_BYTES);   /* the key must not stay in RAM longer than needed */
    free(uri);
    if (client == NULL) {
        return "websocket client init failed";
    }
    esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, on_websocket_event, NULL);

    playback_run = true;
    if (xTaskCreate(playback_task, "gemini_play", PLAYBACK_TASK_STACK, NULL, 5, NULL) != pdPASS) {
        playback_run = false;
        return "playback task failed";
    }
    playback_task_started = true;
    if (esp_websocket_client_start(client) != ESP_OK) {
        return "websocket start failed";
    }
    if (!wait_for_flag(&flag_connected, CONNECT_TIMEOUT_MS)) {
        return flag_stop_requested ? "stopped" : "could not connect (check Wi-Fi, key, time)";
    }
    if (!send_setup(model)) {
        return "setup could not be sent";
    }
    if (!wait_for_flag(&flag_setup_done, SETUP_TIMEOUT_MS)) {
        return flag_stop_requested ? "stopped" : "no setupComplete (wrong model or key?)";
    }

    state = SESSION_ACTIVE;
    last_activity_ms = now_ms();
    mic_enabled = true;
    audio_service_set_capture_consumer(on_capture_chunk, NULL);
    ESP_LOGI(TAG, "session active, model %s", model);

    static uint8_t mic_chunk[MIC_SEND_BYTES];
    size_t mic_fill = 0;
    int64_t closing_since = 0;
    int64_t idle_goodbye_at = 0;
    if (!send_prompt_text(GREETING_PROMPT)) {   /* the wake word was heard: answer it out loud */
        return "could not send the greeting";
    }
    for (;;) {
        if (flag_stop_requested) {
            *is_error = false;
            return "stopped";
        }
        if (flag_disconnected) {
            return "connection closed";
        }
        if (flag_go_away) {
            *is_error = false;
            return "server goAway (session time limit)";
        }
        if (flag_closing) {
            if (closing_since == 0) {
                closing_since = now_ms();
            }
            if ((flag_turn_complete && !speaker_is_busy()) || now_ms() - closing_since > CLOSING_TIMEOUT_MS) {
                *is_error = false;
                return "the model said goodbye";
            }
        } else if (idle_goodbye_at != 0) {
            if (now_ms() - idle_goodbye_at > CLOSING_TIMEOUT_MS && !speaker_is_busy()) {
                *is_error = false;
                return "idle timeout";
            }
        } else if (now_ms() - last_activity_ms > SESSION_IDLE_TIMEOUT_MS) {
            /* Nobody spoke for a while: let Kira say goodbye out loud before the session closes. */
            idle_goodbye_at = now_ms();
            if (!send_prompt_text(IDLE_PROMPT)) {
                return "could not send audio";
            }
        }

        tool_job_t job;
        while (xQueueReceive(tool_queue, &job, 0) == pdTRUE) {
            if (!run_tool(&job)) {
                return "could not send a tool response";
            }
        }

        char note[NOTE_MAX_CHARS + 1];
        while (!flag_closing && xQueueReceive(note_queue, note, 0) == pdTRUE) {
            if (!send_prompt_text(note)) {
                return "could not send a device event";
            }
            last_activity_ms = now_ms();   /* the device just did something: not an idle conversation */
        }

        mic_fill += xStreamBufferReceive(mic_stream, mic_chunk + mic_fill, MIC_SEND_BYTES - mic_fill, pdMS_TO_TICKS(20));
        if (mic_fill == MIC_SEND_BYTES) {
            mic_fill = 0;
            if (!flag_closing && !send_microphone_chunk(mic_chunk, MIC_SEND_BYTES)) {
                return "could not send audio";
            }
        }
    }
}

static void session_task(void *parameter)
{
    (void)parameter;
    char *key = malloc(CONFIG_GEMINI_KEY_MAX_LENGTH + 1);
    char *model = malloc(CONFIG_GEMINI_MODEL_MAX_LENGTH + 1);
    bool is_error = true;
    const char *reason = "out of memory";
    /* Audio streaming wants steady delivery: no Wi-Fi modem sleep and no BLE sharing the radio, until the session ends. */
    wifi_service_set_power_save(false);
    session_start_ms = now_ms();
    if (key != NULL && model != NULL) {
        config_service_load_gemini_key(key);
        config_service_load_gemini_model(model);
        reason = run_session(model, key, &is_error);
        memset(key, 0, CONFIG_GEMINI_KEY_MAX_LENGTH + 1);
    }
    free(key);
    free(model);
    release_resources();
    wifi_service_set_power_save(true);
    stats.session_ms = (uint32_t)(now_ms() - session_start_ms);
    char stats_text[256];
    gemini_live_service_get_stats_text(stats_text, sizeof(stats_text));
    ESP_LOGI(TAG, "session stats: %s", stats_text);
    strlcpy(last_end_reason, reason, sizeof(last_end_reason));
    state = SESSION_IDLE;
    ESP_LOGI(TAG, "session closed: %s", reason);
    if (ended_callback != NULL) {
        ended_callback(reason, is_error, ended_callback_context);
    }
    vTaskDelete(NULL);
}

esp_err_t gemini_live_service_start_session(void)
{
    if (state != SESSION_IDLE) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!wifi_service_is_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    char key[CONFIG_GEMINI_KEY_MAX_LENGTH + 1];
    if (!config_service_load_gemini_key(key)) {
        return ESP_ERR_NOT_FOUND;
    }
    memset(key, 0, sizeof(key));
    char model[CONFIG_GEMINI_MODEL_MAX_LENGTH + 1];
    config_service_load_gemini_model(model);
    if (model[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    flag_connected = false;
    flag_disconnected = false;
    flag_setup_done = false;
    flag_go_away = false;
    flag_turn_complete = false;
    flag_stop_requested = false;
    flag_closing = false;
    memset(&stats, 0, sizeof(stats));
    stats.min_buffer_ms = UINT32_MAX;
    turn_audio_started = false;
    state = SESSION_CONNECTING;
    if (xTaskCreate(session_task, "gemini_session", SESSION_TASK_STACK, NULL, 5, NULL) != pdPASS) {
        state = SESSION_IDLE;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool gemini_live_service_notify_device_event(const char *text)
{
    if (state != SESSION_ACTIVE || flag_closing || note_queue == NULL || text == NULL) {
        return false;
    }
    char note[NOTE_MAX_CHARS + 1];
    snprintf(note, sizeof(note), "%s%s", DEVICE_EVENT_PREFIX, text);
    return xQueueSend(note_queue, note, 0) == pdTRUE;
}
