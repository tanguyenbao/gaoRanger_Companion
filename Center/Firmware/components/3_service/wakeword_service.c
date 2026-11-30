#include "wakeword_service.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "audio_service.h"
#include "esp_afe_config.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "model_path.h"

#define DETECT_TASK_STACK    6144
#define DETECT_TASK_PRIORITY 5
#define FETCH_WAIT_MS        100     /* the detect task looks at the stop flag this often */
#define STOP_WAIT_MS         3000

static const char *TAG = "wakeword";

static srmodel_list_t *model_list;
static const esp_afe_sr_iface_t *afe_handle;
static esp_afe_sr_data_t *afe_data;
static int16_t *feed_buffer;
static size_t feed_chunk_samples;
static size_t feed_fill;

static bool running;
static volatile bool stop_requested;
static SemaphoreHandle_t detect_task_done;
static volatile uint32_t detection_count;
static char model_name[48];
static wakeword_callback_t detection_callback;
static void *detection_callback_context;

#define AFE_INPUT_FORMAT     (AUDIO_CAPTURE_CHANNELS == 3 ? "MMR" : "MM")   /* M = microphone, R = playback (echo) reference */

/* Diagnostics (why is the wake word less sensitive than before?): one stats line every STATS_INTERVAL_MS with the microphone
 * level the engine really receives, how healthy the fetch loop is, and how much memory is left. */
#define STATS_INTERVAL_MS    10000

/* Echo cancellation only while the speaker plays (and for the room's echo tail after it): idle, it costs CPU and can colour
 * the speech for nothing. The detect task switches it with the speaker flag of the audio service. */
#define AEC_TAIL_MS          300
static bool aec_available;                          /* the engine was created with echo cancellation */
static bool aec_on;                                 /* detect task only */
static uint32_t aec_switch_count;
static uint32_t engine_start_count;                 /* how many times the engine was created since boot */
static volatile uint64_t window_sum_squares;        /* written by the capture task, read and cleared by the detect task */
static volatile uint32_t window_samples;
static volatile int16_t window_peak;
static uint64_t clean_sum_squares;                  /* front-end output level, written and read by the detect task only */
static uint32_t clean_samples;

/* Runs in the audio capture task: collects 256-frame chunks until the AFE's feed size is full, then feeds it.
 * The level statistics follow microphone A only (first channel of each frame). */
static void on_capture_chunk(const int16_t *samples, size_t frame_count, void *context)
{
    (void)context;
    const size_t sample_count = frame_count * AUDIO_CAPTURE_CHANNELS;
    uint64_t sum_squares = 0;
    int16_t peak = window_peak;
    for (size_t index = 0; index < sample_count; index += AUDIO_CAPTURE_CHANNELS) {
        const int32_t value = samples[index];
        sum_squares += (uint64_t)(value * value);
        const int16_t magnitude = (int16_t)(value < 0 ? (value == -32768 ? 32767 : -value) : value);
        if (magnitude > peak) {
            peak = magnitude;
        }
    }
    window_sum_squares += sum_squares;
    window_samples += (uint32_t)frame_count;
    window_peak = peak;
    size_t consumed = 0;
    while (consumed < sample_count) {
        size_t room = feed_chunk_samples - feed_fill;
        size_t take = sample_count - consumed < room ? sample_count - consumed : room;
        memcpy(&feed_buffer[feed_fill], &samples[consumed], take * sizeof(int16_t));
        feed_fill += take;
        consumed += take;
        if (feed_fill == feed_chunk_samples) {
            afe_handle->feed(afe_data, feed_buffer);
            feed_fill = 0;
        }
    }
}

static void log_memory(const char *when)
{
    ESP_LOGI(TAG, "memory %s: internal free %u (largest block %u, lowest ever %u), PSRAM free %u (largest block %u)", when,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

/* Takes the numbers of the last window (and starts a new one) and prints them. Runs in the detect task. */
static void log_stats(uint32_t fetch_count, uint32_t timeout_count, uint32_t longest_gap_ms)
{
    const uint32_t samples = window_samples;
    const uint64_t sum_squares = window_sum_squares;
    const int16_t peak = window_peak;
    window_samples = 0;
    window_sum_squares = 0;
    window_peak = 0;
    const uint32_t rms = samples > 0 ? (uint32_t)sqrt((double)sum_squares / (double)samples) : 0;
    const uint32_t clean_rms = clean_samples > 0 ? (uint32_t)sqrt((double)clean_sum_squares / (double)clean_samples) : 0;
    clean_sum_squares = 0;
    clean_samples = 0;
    ESP_LOGI(TAG, "stats %us: mic A rms %u peak %d (%u frames; 16 kHz = %u per 10 s), front-end output rms %u, fetch ok %u timeout %u longest gap %u ms, "
                  "internal free %u PSRAM free %u, engine start #%u, detections %u",
             (unsigned)(STATS_INTERVAL_MS / 1000), (unsigned)rms, (int)peak, (unsigned)samples, 160000u, (unsigned)clean_rms, (unsigned)fetch_count,
             (unsigned)timeout_count, (unsigned)longest_gap_ms, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)engine_start_count, (unsigned)detection_count);
}

/* Runs in the detect task, between two fetches: echo cancellation on while the speaker plays or has just stopped. */
static void update_aec(void)
{
    if (!aec_available) {
        return;
    }
    const bool wanted = audio_service_playback_idle_ms() < AEC_TAIL_MS;
    if (wanted == aec_on) {
        return;
    }
    if (wanted) {
        afe_handle->enable_aec(afe_data);
    } else {
        afe_handle->disable_aec(afe_data);
    }
    aec_on = wanted;
    aec_switch_count++;
    ESP_LOGI(TAG, "echo cancellation %s (speaker %s), switch #%u", wanted ? "on" : "off", wanted ? "playing" : "silent",
             (unsigned)aec_switch_count);
}

static void detect_task(void *parameter)
{
    (void)parameter;
    int64_t window_start_ms = esp_timer_get_time() / 1000;
    int64_t last_result_ms = window_start_ms;
    uint32_t fetch_count = 0;
    uint32_t timeout_count = 0;
    uint32_t longest_gap_ms = 0;
    window_samples = 0;
    window_sum_squares = 0;
    window_peak = 0;
    while (!stop_requested) {
        update_aec();
        afe_fetch_result_t *result = afe_handle->fetch_with_delay(afe_data, pdMS_TO_TICKS(FETCH_WAIT_MS));
        const int64_t now_ms = esp_timer_get_time() / 1000;
        if (now_ms - window_start_ms >= STATS_INTERVAL_MS) {
            log_stats(fetch_count, timeout_count, longest_gap_ms);
            window_start_ms = now_ms;
            fetch_count = timeout_count = longest_gap_ms = 0;
        }
        if (result == NULL || result->ret_value == ESP_ERR_TIMEOUT) {
            timeout_count++;
            continue;
        }
        fetch_count++;
        if ((uint32_t)(now_ms - last_result_ms) > longest_gap_ms) {
            longest_gap_ms = (uint32_t)(now_ms - last_result_ms);
        }
        last_result_ms = now_ms;
        if (result->ret_value == ESP_FAIL) {
            ESP_LOGW(TAG, "AFE fetch failed");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (result->data != NULL && result->data_size > 0) {
            const size_t clean_count = (size_t)result->data_size / sizeof(int16_t);
            for (size_t index = 0; index < clean_count; index++) {
                clean_sum_squares += (uint64_t)((int32_t)result->data[index] * (int32_t)result->data[index]);
            }
            clean_samples += (uint32_t)clean_count;
        }
        if (result->wakeup_state == WAKENET_DETECTED) {
            detection_count++;
            ESP_LOGI(TAG, "wake word detected (#%u) while the mic level was rms %u peak %d so far in this window", (unsigned)detection_count,
                     window_samples > 0 ? (unsigned)sqrt((double)window_sum_squares / (double)window_samples) : 0u, (int)window_peak);
            if (detection_callback != NULL) {
                detection_callback(detection_callback_context);
            }
        }
    }
    xSemaphoreGive(detect_task_done);
    vTaskDelete(NULL);
}

esp_err_t wakeword_service_start(void)
{
    if (running) {
        return ESP_OK;
    }
    if (!audio_service_is_running()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (detect_task_done == NULL) {
        detect_task_done = xSemaphoreCreateBinary();
        if (detect_task_done == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    engine_start_count++;
    log_memory("before the engine is created");
    model_list = esp_srmodel_init("model");
    if (model_list == NULL) {
        ESP_LOGE(TAG, "no model found in the `model` partition (was the model flashed?)");
        return ESP_ERR_NOT_FOUND;
    }
    /* "MMR": two microphones + the playback reference of the board's hardware echo loopback (without the reference: "MM").
     * The default configuration of afe_config_init switches on every algorithm the target and the format allow: echo
     * cancellation (needs R), speech enhancement over the two microphones, noise suppression, VAD and WakeNet.
     * LOW_COST = quantised models: lighter on internal RAM and CPU (HIGH_PERF used too much internal RAM next to Wi-Fi and
     * TLS: first run on the board ended in ESP_ERR_NO_MEM). The large buffers go to PSRAM. */
    afe_config_t *afe_config = afe_config_init(AFE_INPUT_FORMAT, model_list, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (afe_config == NULL) {
        esp_srmodel_deinit(model_list);
        model_list = NULL;
        return ESP_FAIL;
    }
    afe_config->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    aec_available = afe_config->aec_init;   /* the engine starts with it on; the detect task switches it with the speaker */
    aec_on = aec_available;
    ESP_LOGI(TAG, "front-end input \"%s\": echo cancellation %s, 2-microphone enhancement %s, noise suppression %s, VAD %s", AFE_INPUT_FORMAT,
             afe_config->aec_init ? "on" : "off", afe_config->se_init ? "on" : "off", afe_config->ns_init ? "on" : "off",
             afe_config->vad_init ? "on" : "off");
    if (afe_config->wakenet_model_name != NULL) {
        strlcpy(model_name, afe_config->wakenet_model_name, sizeof(model_name));
    }
    afe_handle = esp_afe_handle_from_config(afe_config);
    afe_data = afe_handle != NULL ? afe_handle->create_from_config(afe_config) : NULL;
    afe_config_free(afe_config);
    if (afe_data == NULL) {
        ESP_LOGE(TAG, "AFE could not be created (PSRAM configured and found?)");
        esp_srmodel_deinit(model_list);
        model_list = NULL;
        return ESP_ERR_NO_MEM;
    }

    if ((int)afe_handle->get_feed_channel_num(afe_data) != AUDIO_CAPTURE_CHANNELS) {
        ESP_LOGE(TAG, "the front-end expects %d channels per frame, the audio service delivers %d",
                 (int)afe_handle->get_feed_channel_num(afe_data), AUDIO_CAPTURE_CHANNELS);
        afe_handle->destroy(afe_data);
        afe_data = NULL;
        esp_srmodel_deinit(model_list);
        model_list = NULL;
        return ESP_ERR_INVALID_STATE;
    }
    feed_chunk_samples = (size_t)afe_handle->get_feed_chunksize(afe_data) * (size_t)afe_handle->get_feed_channel_num(afe_data);
    log_memory("after the AFE was created");
    /* a plain 8-bit buffer: internal RAM is the scarce resource on this board, PSRAM is fine for a few KB */
    feed_buffer = heap_caps_malloc(feed_chunk_samples * sizeof(int16_t), MALLOC_CAP_8BIT);
    if (feed_buffer == NULL) {
        ESP_LOGE(TAG, "no memory for the feed buffer (%u bytes)", (unsigned)(feed_chunk_samples * sizeof(int16_t)));
        afe_handle->destroy(afe_data);
        afe_data = NULL;
        esp_srmodel_deinit(model_list);
        model_list = NULL;
        return ESP_ERR_NO_MEM;
    }
    feed_fill = 0;
    stop_requested = false;
    if (xTaskCreate(detect_task, "wakeword_detect", DETECT_TASK_STACK, NULL, DETECT_TASK_PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "no memory for the detect task stack (%u bytes, internal largest block %u)", (unsigned)DETECT_TASK_STACK,
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        free(feed_buffer);
        feed_buffer = NULL;
        afe_handle->destroy(afe_data);
        afe_data = NULL;
        esp_srmodel_deinit(model_list);
        model_list = NULL;
        return ESP_ERR_NO_MEM;
    }
    audio_service_set_capture_consumer(on_capture_chunk, NULL);
    running = true;
    log_memory("with the engine running");
    ESP_LOGI(TAG, "listening for '%s' (feed chunk %u samples)", model_name, (unsigned)feed_chunk_samples);
    return ESP_OK;
}

esp_err_t wakeword_service_stop(void)
{
    if (!running) {
        return ESP_OK;
    }
    /* Order matters: no more audio into the AFE, then the detect task leaves its loop, then the AFE and its memory go. */
    audio_service_set_capture_consumer(NULL, NULL);
    stop_requested = true;
    if (xSemaphoreTake(detect_task_done, pdMS_TO_TICKS(STOP_WAIT_MS)) != pdTRUE) {
        ESP_LOGE(TAG, "detect task did not stop, the wake-word engine stays allocated");
        return ESP_ERR_TIMEOUT;
    }
    afe_handle->destroy(afe_data);
    afe_data = NULL;
    free(feed_buffer);
    feed_buffer = NULL;
    esp_srmodel_deinit(model_list);
    model_list = NULL;
    running = false;
    ESP_LOGI(TAG, "wake-word engine stopped, memory released (free heap %u, free PSRAM %u)",
             (unsigned)esp_get_free_heap_size(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    log_memory("after the engine is released");
    return ESP_OK;
}

void wakeword_service_set_callback(wakeword_callback_t callback, void *context)
{
    detection_callback_context = context;
    detection_callback = callback;
}

bool wakeword_service_is_running(void)
{
    return running;
}

uint32_t wakeword_service_get_detection_count(void)
{
    return detection_count;
}

const char *wakeword_service_get_model_name(void)
{
    return model_name;
}
