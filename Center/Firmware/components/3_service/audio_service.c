#include "audio_service.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#include "board_s3_audio.h"
#include "codec_board_audio.h"
#include "esp_log.h"
#include "esp_timer.h"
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
static audio_capture_consumer_t capture_tap;
static void *capture_tap_context;

static volatile bool playing;                  /* the speaker is being written right now */
static volatile int64_t playback_end_ms;       /* when the last playback finished (0 = never) */

static void playback_begin(void)
{
    playing = true;
}

static void playback_end(void)
{
    playback_end_ms = esp_timer_get_time() / 1000;
    playing = false;
}

static int16_t window_peak;
static uint64_t window_square_sum;
static uint32_t window_sample_count;
static uint64_t window_raw_square_sum[BOARD_AUDIO_RAW_CHANNELS];

/* Measures the chunk: microphone A for peak/rms, every raw position for the mapping check. Runs in the capture task. */
static void update_level(const int16_t *raw_frames, const int16_t *mapped_frames, size_t frame_count)
{
    int16_t peak = 0;
    uint64_t square_sum = 0;
    uint64_t raw_square_sum[BOARD_AUDIO_RAW_CHANNELS] = {0};
    for (size_t frame = 0; frame < frame_count; frame++) {
        const int value = mapped_frames[frame * AUDIO_CAPTURE_CHANNELS];
        const int magnitude = value < 0 ? -value : value;
        if (magnitude > peak) {
            peak = (int16_t)(magnitude > INT16_MAX ? INT16_MAX : magnitude);
        }
        square_sum += (uint64_t)(value * value);
        for (int channel = 0; channel < BOARD_AUDIO_RAW_CHANNELS; channel++) {
            const int raw_value = raw_frames[frame * BOARD_AUDIO_RAW_CHANNELS + channel];
            raw_square_sum[channel] += (uint64_t)(raw_value * raw_value);
        }
    }
    xSemaphoreTake(level_mutex, portMAX_DELAY);
    if (peak > window_peak) {
        window_peak = peak;
    }
    window_square_sum += square_sum;
    window_sample_count += (uint32_t)frame_count;
    for (int channel = 0; channel < BOARD_AUDIO_RAW_CHANNELS; channel++) {
        window_raw_square_sum[channel] += raw_square_sum[channel];
    }
    xSemaphoreGive(level_mutex);
}

static void capture_task(void *parameter)
{
    (void)parameter;
    static int16_t raw_frames[AUDIO_CAPTURE_FRAMES * BOARD_AUDIO_RAW_CHANNELS];
    static int16_t mapped_frames[AUDIO_CAPTURE_FRAMES * AUDIO_CAPTURE_CHANNELS];
    for (;;) {
        if (codec_board_audio_read_raw(raw_frames, AUDIO_CAPTURE_FRAMES) != ESP_OK) {
            ESP_LOGW(TAG, "microphone read failed");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        /* raw ES7210 frame -> microphone A, microphone B (, echo reference), in the order the front-end expects */
        for (size_t frame = 0; frame < AUDIO_CAPTURE_FRAMES; frame++) {
            const int16_t *raw = &raw_frames[frame * BOARD_AUDIO_RAW_CHANNELS];
            int16_t *mapped = &mapped_frames[frame * AUDIO_CAPTURE_CHANNELS];
            mapped[0] = raw[BOARD_AUDIO_RAW_INDEX_MIC_A];
            mapped[1] = raw[BOARD_AUDIO_RAW_INDEX_MIC_B];
#if BOARD_AUDIO_ECHO_REFERENCE
            mapped[2] = raw[BOARD_AUDIO_RAW_INDEX_REFERENCE];
#endif
        }
        update_level(raw_frames, mapped_frames, AUDIO_CAPTURE_FRAMES);
        if (capture_consumer != NULL) {
            capture_consumer(mapped_frames, AUDIO_CAPTURE_FRAMES, capture_consumer_context);
        }
        if (capture_tap != NULL) {
            capture_tap(mapped_frames, AUDIO_CAPTURE_FRAMES, capture_tap_context);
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
    result = codec_board_audio_init(&audio_bus);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "codec init failed (check the I2C pins and the codec power)");
        return result;
    }
    result = codec_board_audio_open();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "codec open failed");
        return result;
    }
    if (xTaskCreate(capture_task, "audio_capture", CAPTURE_TASK_STACK, NULL, CAPTURE_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    running = true;
    ESP_LOGI(TAG, "audio running: 16 kHz, 2 microphones%s (ES7210), speaker (ES8311)",
             BOARD_AUDIO_ECHO_REFERENCE ? " + echo reference" : "");
    return ESP_OK;
}

void audio_service_set_capture_consumer(audio_capture_consumer_t consumer, void *context)
{
    capture_consumer_context = context;
    capture_consumer = consumer;
}

void audio_service_set_capture_tap(audio_capture_consumer_t consumer, void *context)
{
    capture_tap_context = context;
    capture_tap = consumer;
}

audio_level_t audio_service_take_level(void)
{
    audio_level_t level = {0};
    xSemaphoreTake(level_mutex, portMAX_DELAY);
    level.peak = window_peak;
    level.sample_count = window_sample_count;
    level.rms = window_sample_count > 0 ? (uint16_t)sqrt((double)window_square_sum / (double)window_sample_count) : 0;
    for (int channel = 0; channel < BOARD_AUDIO_RAW_CHANNELS; channel++) {
        level.raw_channel_rms[channel] = window_sample_count > 0
            ? (uint16_t)sqrt((double)window_raw_square_sum[channel] / (double)window_sample_count) : 0;
        window_raw_square_sum[channel] = 0;
    }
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
    playback_begin();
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
        result = codec_board_audio_write(chunk, in_chunk);
        written += in_chunk;
    }
    playback_end();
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
    playback_begin();
    const esp_err_t result = codec_board_audio_write(samples, sample_count);
    playback_end();
    xSemaphoreGive(playback_mutex);
    return result;
}

uint32_t audio_service_playback_idle_ms(void)
{
    if (playing) {
        return 0;
    }
    if (playback_end_ms == 0) {
        return UINT32_MAX;
    }
    const int64_t idle_ms = esp_timer_get_time() / 1000 - playback_end_ms;
    return idle_ms < 0 ? 0 : (idle_ms > (int64_t)(UINT32_MAX - 1) ? UINT32_MAX - 1 : (uint32_t)idle_ms);
}

esp_err_t audio_service_set_volume(int percent)
{
    if (!running || percent < 0 || percent > 100) {
        return running ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE;
    }
    return codec_board_audio_set_volume(percent);
}

esp_err_t audio_service_set_mic_gain(float gain_db)
{
    /* ES7210 microphone amplifier: 0..37.5 dB (larger requests are clamped by the codec driver). */
    if (!running || gain_db < 0.0f) {
        return running ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE;
    }
    return codec_board_audio_set_mic_gain(gain_db);
}

bool audio_service_is_running(void)
{
    return running;
}
