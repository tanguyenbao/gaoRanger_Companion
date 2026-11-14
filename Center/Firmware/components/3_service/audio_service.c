#include "audio_service.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#include "codec_es8311.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal_audio_bus.h"

#define TONE_AMPLITUDE        9000
#define TONE_FADE_SAMPLES     80      /* 5 ms at 16 kHz, avoids clicks */
#define TONE_CHUNK_SAMPLES    512
#define CAPTURE_TASK_STACK    4096
#define CAPTURE_TASK_PRIORITY 6

static const char *TAG = "audio_service";

static hal_audio_bus_t audio_bus;
static SemaphoreHandle_t level_mutex;
static SemaphoreHandle_t playback_mutex;
static bool running;

static audio_capture_consumer_t capture_consumer;
static void *capture_consumer_context;

static int16_t window_peak;
static uint64_t window_square_sum;
static uint32_t window_sample_count;

static void update_level(const int16_t *samples, size_t count)
{
    int16_t peak = 0;
    uint64_t square_sum = 0;
    for (size_t index = 0; index < count; index++) {
        const int value = samples[index];
        const int magnitude = value < 0 ? -value : value;
        if (magnitude > peak) {
            peak = (int16_t)(magnitude > INT16_MAX ? INT16_MAX : magnitude);
        }
        square_sum += (uint64_t)(value * value);
    }
    xSemaphoreTake(level_mutex, portMAX_DELAY);
    if (peak > window_peak) {
        window_peak = peak;
    }
    window_square_sum += square_sum;
    window_sample_count += (uint32_t)count;
    xSemaphoreGive(level_mutex);
}

static void capture_task(void *parameter)
{
    (void)parameter;
    static int16_t chunk[AUDIO_CAPTURE_CHUNK_SAMPLES];
    for (;;) {
        if (codec_es8311_read(chunk, sizeof(chunk)) != ESP_OK) {
            ESP_LOGW(TAG, "microphone read failed");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        update_level(chunk, AUDIO_CAPTURE_CHUNK_SAMPLES);
        if (capture_consumer != NULL) {
            capture_consumer(chunk, AUDIO_CAPTURE_CHUNK_SAMPLES, capture_consumer_context);
        }
    }
}

esp_err_t audio_service_start(void)
{
    level_mutex = xSemaphoreCreateMutex();
    playback_mutex = xSemaphoreCreateMutex();
    if (level_mutex == NULL || playback_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t result = hal_audio_bus_init(&audio_bus);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "audio buses failed: %s", esp_err_to_name(result));
        return result;
    }
    result = codec_es8311_init(&audio_bus);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "codec init failed (check the I2C pins and the codec power)");
        return result;
    }
    result = codec_es8311_open();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "codec open failed");
        return result;
    }
    if (xTaskCreate(capture_task, "audio_capture", CAPTURE_TASK_STACK, NULL, CAPTURE_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    running = true;
    ESP_LOGI(TAG, "audio running: 16 kHz mono, codec ES8311");
    return ESP_OK;
}

void audio_service_set_capture_consumer(audio_capture_consumer_t consumer, void *context)
{
    capture_consumer_context = context;
    capture_consumer = consumer;
}

audio_level_t audio_service_take_level(void)
{
    audio_level_t level = {0};
    xSemaphoreTake(level_mutex, portMAX_DELAY);
    level.peak = window_peak;
    level.sample_count = window_sample_count;
    level.rms = window_sample_count > 0 ? (uint16_t)sqrt((double)window_square_sum / (double)window_sample_count) : 0;
    window_peak = 0;
    window_square_sum = 0;
    window_sample_count = 0;
    xSemaphoreGive(level_mutex);
    return level;
}

esp_err_t audio_service_play_tone(uint32_t frequency_hz, uint32_t duration_ms)
{
    if (!running) {
        return ESP_ERR_INVALID_STATE;
    }
    if (frequency_hz < 100 || frequency_hz > 4000 || duration_ms < 10 || duration_ms > 3000) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint32_t total_samples = (CODEC_SAMPLE_RATE_HZ / 1000) * duration_ms;
    static int16_t chunk[TONE_CHUNK_SAMPLES];
    esp_err_t result = ESP_OK;

    xSemaphoreTake(playback_mutex, portMAX_DELAY);
    uint32_t written = 0;
    while (written < total_samples && result == ESP_OK) {
        uint32_t in_chunk = total_samples - written;
        if (in_chunk > TONE_CHUNK_SAMPLES) {
            in_chunk = TONE_CHUNK_SAMPLES;
        }
        for (uint32_t index = 0; index < in_chunk; index++) {
            const uint32_t position = written + index;
            float envelope = 1.0f;
            if (position < TONE_FADE_SAMPLES) {
                envelope = (float)position / TONE_FADE_SAMPLES;
            } else if (total_samples - position < TONE_FADE_SAMPLES) {
                envelope = (float)(total_samples - position) / TONE_FADE_SAMPLES;
            }
            const float phase = 2.0f * (float)M_PI * (float)frequency_hz * (float)position / CODEC_SAMPLE_RATE_HZ;
            chunk[index] = (int16_t)(TONE_AMPLITUDE * envelope * sinf(phase));
        }
        result = codec_es8311_write(chunk, in_chunk * sizeof(int16_t));
        written += in_chunk;
    }
    xSemaphoreGive(playback_mutex);
    return result;
}

esp_err_t audio_service_play_pcm(const int16_t *samples, size_t sample_count)
{
    if (!running) {
        return ESP_ERR_INVALID_STATE;
    }
    if (samples == NULL || sample_count == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(playback_mutex, portMAX_DELAY);
    const esp_err_t result = codec_es8311_write(samples, sample_count * sizeof(int16_t));
    xSemaphoreGive(playback_mutex);
    return result;
}

esp_err_t audio_service_set_volume(int percent)
{
    if (!running || percent < 0 || percent > 100) {
        return running ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE;
    }
    return codec_es8311_set_volume(percent);
}

esp_err_t audio_service_set_mic_gain(float gain_db)
{
    /* ES8311 microphone amplifier: 0..42 dB in 6 dB steps (esp_codec_dev rounds down to the step). */
    if (!running || gain_db < 0.0f || gain_db > 42.0f) {
        return running ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE;
    }
    return codec_es8311_set_mic_gain(gain_db);
}

bool audio_service_is_running(void)
{
    return running;
}
