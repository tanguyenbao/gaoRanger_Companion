#include "app_selftest.h"

#include <stdio.h>
#include <string.h>

#include "audio_service.h"
#include "ble_provisioning_service.h"
#include "config_service.h"
#include "codebook.h"
#include "connectivity_service.h"
#include "esp_console.h"
#include "feedback_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "frame_codec.h"
#include "home_link_service.h"
#include "wakeword_service.h"
#include "wifi_service.h"
#include "wire_protocol.h"

/* Same sample as the PC simulator's home help (Tools/hub/core/home_model.py). */
static const char *const SAMPLE_HELP =
    "LIGHT LIVING/BEDROOM/KITCHEN ON/OFF/TOGGLE\n"
    "FAN ON/OFF\n"
    "DOOR LOCK/UNLOCK\n"
    "CURTAIN OPEN/CLOSE\n"
    "TEMP\n";

/* Pure logic: CRC check value, frame round trip, bad-CRC rejection, noise resync, codebook encoding. */
static int check_codec(void)
{
    if (frame_crc16((const uint8_t *)"123456789", 9) != 0x29B1) {
        printf("check codec: FAIL crc16 check value is not 0x29B1\n");
        return 1;
    }

    frame_t original = {.node_id = 2, .flags = 0, .sequence = 7, .payload_length = 4};
    const uint8_t payload[4] = {WIRE_KIND_COMMAND, 0, 1, 0};
    memcpy(original.payload, payload, sizeof(payload));
    uint8_t bytes[FRAME_MAX_TOTAL];
    const size_t length = frame_encode(&original, bytes, sizeof(bytes));
    if (length != 11) {   /* SOF + LEN + (ID, FLAGS, SEQ, 4 payload bytes) + CRC16 */
        printf("check codec: FAIL encoded length %u, expected 11\n", (unsigned)length);
        return 1;
    }

    frame_decoder_t decoder;
    frame_decoder_reset(&decoder);
    frame_t decoded;
    bool got_frame = false;
    const uint8_t noise[3] = {0x00, 0x11, 0xA5};   /* includes a stray SOF */
    for (size_t index = 0; index < sizeof(noise); index++) {
        got_frame |= frame_decoder_feed_byte(&decoder, noise[index], &decoded);
    }
    for (size_t index = 0; index < length; index++) {
        got_frame |= frame_decoder_feed_byte(&decoder, bytes[index], &decoded);
    }
    if (!got_frame || decoded.node_id != 2 || decoded.sequence != 7 || decoded.payload_length != 4 ||
        memcmp(decoded.payload, payload, 4) != 0) {
        printf("check codec: FAIL frame round trip with leading noise\n");
        return 1;
    }

    bytes[length - 1] ^= 0x01;   /* corrupt the CRC */
    frame_decoder_reset(&decoder);
    got_frame = false;
    for (size_t index = 0; index < length; index++) {
        got_frame |= frame_decoder_feed_byte(&decoder, bytes[index], &decoded);
    }
    if (got_frame) {
        printf("check codec: FAIL a frame with a bad CRC was accepted\n");
        return 1;
    }

    static codebook_t codebook;
    uint8_t encoded[8];
    if (codebook_parse(&codebook, SAMPLE_HELP) != CODEBOOK_OK || codebook.command_count != 5) {
        printf("check codec: FAIL codebook parse (commands=%u, expected 5)\n", codebook.command_count);
        return 1;
    }
    const int light_length = codebook_encode_text(&codebook, "light bedroom on", encoded, sizeof(encoded));
    if (light_length != 3 || encoded[0] != 0 || encoded[1] != 1 || encoded[2] != 0) {
        printf("check codec: FAIL `light bedroom on` is not 00 01 00\n");
        return 1;
    }
    if (codebook_encode_text(&codebook, "LIGHT HALL ON", encoded, sizeof(encoded)) != CODEBOOK_ERROR_BAD_CHOICE ||
        codebook_encode_text(&codebook, "FAN", encoded, sizeof(encoded)) != CODEBOOK_ERROR_MISSING_ARG ||
        codebook_encode_text(&codebook, "XYZ", encoded, sizeof(encoded)) != CODEBOOK_ERROR_UNKNOWN) {
        printf("check codec: FAIL error codes for bad commands\n");
        return 1;
    }
    printf("check codec: PASS crc, frame round trip, resync, bad CRC, codebook\n");
    return 0;
}

static int check_wifi(void)
{
    char status[48];
    wifi_service_get_status_text(status, sizeof(status));
    if (wifi_service_is_connected()) {
        printf("check wifi: PASS %s\n", status);
        return 0;
    }
    if (connectivity_service_get_mode() == CONNECTIVITY_MODE_BLE) {
        printf("check wifi: INFO off on purpose (BLE mode)\n");
        return 0;
    }
    printf("check wifi: FAIL %s\n", status);
    return 1;
}

static int check_ble(void)
{
    const hal_ble_state_t state = ble_provisioning_service_get_state();
    const bool ble_mode = connectivity_service_get_mode() == CONNECTIVITY_MODE_BLE;
    if (state == HAL_BLE_STATE_OFF) {
        if (!ble_mode) {
            printf("check ble: INFO off on purpose (network mode); hold BOOT or `ble on` to switch it on\n");
            return 0;
        }
        printf("check ble: FAIL BLE mode but not advertising\n");
        return 1;
    }
    printf("check ble: PASS %s as '%s'\n", state == HAL_BLE_STATE_CONNECTED ? "connected" : "advertising",
           BLE_PROVISIONING_DEVICE_NAME);
    return 0;
}

static int check_link(void)
{
    char status[96];
    home_link_service_get_status_text(status, sizeof(status));
    if (home_link_service_get_state() == HOME_LINK_STATE_READY) {
        printf("check link: PASS %s\n", status);
        return 0;
    }
    printf("check link: FAIL %s\n", status);
    return 1;
}

/* The board cannot hear whether the speaker works: it reports the numbers and a person judges (INFO). */
static int check_audio(void)
{
    if (!audio_service_is_running()) {
        printf("check audio: FAIL audio service is not running (codec did not answer on I2C?)\n");
        return 1;
    }
    audio_service_take_level();
    const esp_err_t beep_result = audio_service_play_tone(1000, 300);
    const audio_level_t level = audio_service_take_level();
    if (beep_result != ESP_OK) {
        printf("check audio: FAIL tone write failed: %s\n", esp_err_to_name(beep_result));
        return 1;
    }
    if (level.sample_count == 0) {
        printf("check audio: FAIL the microphone delivered no samples\n");
        return 1;
    }
    printf("check audio: INFO tone played (listen for a 1 kHz beep), microphone samples=%u peak=%d rms=%u\n",
           (unsigned)level.sample_count, level.peak, level.rms);
    return 0;
}

static int check_wake(void)
{
    if (!wakeword_service_is_running()) {
        printf("check wake: FAIL wake-word engine is not running\n");
        return 1;
    }
    printf("check wake: INFO model '%s' running, detections=%u (say \"Hey Kira\" and run this again)\n",
           wakeword_service_get_model_name(), (unsigned)wakeword_service_get_detection_count());
    return 0;
}

/* The LED and the speaker cannot be judged by the board: it plays the two patterns and a person looks and listens (INFO). */
static int check_light(void)
{
    feedback_service_play(FEEDBACK_WAKE);
    vTaskDelay(pdMS_TO_TICKS(1200));
    feedback_service_play(FEEDBACK_GOODBYE);
    vTaskDelay(pdMS_TO_TICKS(900));
    printf("check light: INFO played the wake pattern (red, orange, green, blue + rising notes) then the goodbye pattern (pink, violet, blue + falling notes); the LED ends off\n");
    return 0;
}

/* PASS only when a conversation could start: key stored, model chosen, Wi-Fi up. Nothing is sent to Google. */
static int check_gemini(void)
{
    char key[CONFIG_GEMINI_KEY_MAX_LENGTH + 1];
    char model[CONFIG_GEMINI_MODEL_MAX_LENGTH + 1];
    const bool key_present = config_service_load_gemini_key(key);
    memset(key, 0, sizeof(key));
    config_service_load_gemini_model(model);
    if (!key_present) {
        printf("check gemini: FAIL no API key stored (send `gemini key <key>`)\n");
        return 1;
    }
    if (model[0] == '\0') {
        printf("check gemini: FAIL no model chosen (send `gemini model <name>`)\n");
        return 1;
    }
    if (!wifi_service_is_connected()) {
        printf("check gemini: FAIL Wi-Fi is not connected\n");
        return 1;
    }
    printf("check gemini: PASS key stored, model %s, Wi-Fi up; `gemini start` opens a conversation\n", model);
    return 0;
}

static int selftest_command(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "codec") == 0) {
        return check_codec();
    }
    if (argc >= 2 && strcmp(argv[1], "wifi") == 0) {
        return check_wifi();
    }
    if (argc >= 2 && strcmp(argv[1], "ble") == 0) {
        return check_ble();
    }
    if (argc >= 2 && strcmp(argv[1], "link") == 0) {
        return check_link();
    }
    if (argc >= 2 && strcmp(argv[1], "audio") == 0) {
        return check_audio();
    }
    if (argc >= 2 && strcmp(argv[1], "wake") == 0) {
        return check_wake();
    }
    if (argc >= 2 && strcmp(argv[1], "light") == 0) {
        return check_light();
    }
    if (argc >= 2 && strcmp(argv[1], "gemini") == 0) {
        return check_gemini();
    }
    if (argc >= 2 && strcmp(argv[1], "all") == 0) {
        int failures = check_codec();
        failures += check_ble();
        failures += check_wifi();
        failures += check_link();
        failures += check_audio();
        failures += check_wake();
        failures += check_light();
        failures += check_gemini();
        return failures;
    }
    printf("usage: selftest codec | wifi | ble | link | audio | wake | light | gemini | all\n");
    return 1;
}

esp_err_t app_selftest_register(void)
{
    const esp_console_cmd_t command = {
        .command = "selftest",
        .help = "Self tests, one `check <name>: PASS|FAIL|INFO` line each: codec | wifi | ble | link | audio | wake | light | gemini | all",
        .hint = NULL,
        .func = selftest_command,
    };
    return esp_console_cmd_register(&command);
}
