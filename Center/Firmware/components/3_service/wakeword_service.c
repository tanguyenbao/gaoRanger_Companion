#include "wakeword_service.h"

#include <string.h>

#include "audio_service.h"
#include "esp_afe_config.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model_path.h"

#define DETECT_TASK_STACK    6144
#define DETECT_TASK_PRIORITY 5

static const char *TAG = "wakeword";

static const esp_afe_sr_iface_t *afe_handle;
static esp_afe_sr_data_t *afe_data;
static int16_t *feed_buffer;
static size_t feed_chunk_samples;
static size_t feed_fill;

static bool running;
static volatile uint32_t detection_count;
static char model_name[48];
static wakeword_callback_t detection_callback;
static void *detection_callback_context;

/* Runs in the audio capture task: collects 256-sample chunks until the AFE's feed size is full, then feeds it. */
static void on_capture_chunk(const int16_t *samples, size_t sample_count, void *context)
{
    (void)context;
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

static void detect_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        afe_fetch_result_t *result = afe_handle->fetch(afe_data);
        if (result == NULL || result->ret_value == ESP_FAIL) {
            ESP_LOGW(TAG, "AFE fetch failed");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (result->wakeup_state == WAKENET_DETECTED) {
            detection_count++;
            ESP_LOGI(TAG, "wake word detected (#%u)", (unsigned)detection_count);
            if (detection_callback != NULL) {
                detection_callback(detection_callback_context);
            }
        }
    }
}

esp_err_t wakeword_service_start(void)
{
    if (!audio_service_is_running()) {
        return ESP_ERR_INVALID_STATE;
    }
    srmodel_list_t *models = esp_srmodel_init("model");
    if (models == NULL) {
        ESP_LOGE(TAG, "no model found in the `model` partition (was the model flashed?)");
        return ESP_ERR_NOT_FOUND;
    }
    /* "M" = one microphone channel, no playback reference. LOW_COST = quantised, lighter on the CPU. */
    afe_config_t *afe_config = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (afe_config == NULL) {
        return ESP_FAIL;
    }
    if (afe_config->wakenet_model_name != NULL) {
        strlcpy(model_name, afe_config->wakenet_model_name, sizeof(model_name));
    }
    afe_handle = esp_afe_handle_from_config(afe_config);
    afe_data = afe_handle != NULL ? afe_handle->create_from_config(afe_config) : NULL;
    afe_config_free(afe_config);
    if (afe_data == NULL) {
        ESP_LOGE(TAG, "AFE could not be created (PSRAM configured and found?)");
        return ESP_ERR_NO_MEM;
    }

    feed_chunk_samples = (size_t)afe_handle->get_feed_chunksize(afe_data) * (size_t)afe_handle->get_feed_channel_num(afe_data);
    feed_buffer = heap_caps_malloc(feed_chunk_samples * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (feed_buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    feed_fill = 0;
    if (xTaskCreate(detect_task, "wakeword_detect", DETECT_TASK_STACK, NULL, DETECT_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    audio_service_set_capture_consumer(on_capture_chunk, NULL);
    running = true;
    ESP_LOGI(TAG, "listening for '%s' (feed chunk %u samples)", model_name, (unsigned)feed_chunk_samples);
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
