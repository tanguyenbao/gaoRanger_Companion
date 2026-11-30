#include "direction_service.h"

#include <math.h>

#include "audio_service.h"
#include "board_s3_audio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "feedback_service.h"
#include "wakeword_service.h"

#define SMOOTHING_PER_CHUNK   0.1f      /* each 16 ms chunk moves the smoothed level 10 % towards the new one (~160 ms filter) */
#define SIDE_HALF_ARC_DEG     90.0f     /* LEDs within this angle of a microphone's direction count as "near" it */
#define PEAK_DECAY_PER_CHUNK  0.95f     /* the held raw peak falls 5 % per chunk (~300 ms to halve) */
#define LOG_INTERVAL_MS       500

static const char *TAG = "direction";

static volatile bool enabled = true;
static volatile int axis_angle_deg = BOARD_MIC_AXIS_ANGLE_DEG;
static volatile int min_raw = BOARD_DOA_MIN_RAW;

/* Touched by the capture task only (the console reads a copy through direction_service_get_status). */
static direction_status_t status;
static float power_a;                   /* smoothed mean square of the alternating part of microphone A / B */
static float power_b;
static float held_peak_a;
static float held_peak_b;
static bool levels_started;
static int64_t last_log_ms;
static uint8_t current_mask;

static void set_pointer(uint8_t mask)
{
    if (mask != current_mask) {
        current_mask = mask;
        feedback_service_set_pointer(mask);
    }
    status.led_mask = mask;
}

/* Mean square of the alternating part of one channel: a constant offset of the ADC is not sound. */
static float channel_power(const int16_t *frames, size_t frame_count, int channel)
{
    int64_t sum = 0;
    uint64_t square_sum = 0;
    for (size_t frame = 0; frame < frame_count; frame++) {
        const int32_t value = frames[frame * AUDIO_CAPTURE_CHANNELS + channel];
        sum += value;
        square_sum += (uint64_t)(value * value);
    }
    const float mean = (float)sum / (float)frame_count;
    const float power = (float)square_sum / (float)frame_count - mean * mean;
    return power > 0.0f ? power : 0.0f;
}

/* Largest absolute raw sample of one channel in this chunk, exactly as the ADC delivered it (offset included). */
static int32_t channel_raw_peak(const int16_t *frames, size_t frame_count, int channel)
{
    int32_t peak = 0;
    for (size_t frame = 0; frame < frame_count; frame++) {
        const int32_t value = frames[frame * AUDIO_CAPTURE_CHANNELS + channel];
        const int32_t magnitude = value < 0 ? -value : value;
        peak = magnitude > peak ? magnitude : peak;
    }
    return peak;
}

/* LEDs on the half of the ring that faces `direction_deg` (LED n sits at n * 360 / BOARD_RGB_LED_COUNT degrees). */
static uint8_t leds_facing(float direction_deg)
{
    uint8_t mask = 0;
    for (int led = 0; led < BOARD_RGB_LED_COUNT; led++) {
        float difference = fmodf((float)led * 360.0f / BOARD_RGB_LED_COUNT - direction_deg, 360.0f);
        difference = difference < 0.0f ? difference + 360.0f : difference;
        difference = difference > 180.0f ? 360.0f - difference : difference;
        if (difference <= SIDE_HALF_ARC_DEG) {
            mask |= (uint8_t)(1u << led);
        }
    }
    return mask;
}

/* Runs in the audio capture task with every chunk. Must stay short. */
static void on_capture_chunk(const int16_t *frames, size_t frame_count, void *context)
{
    (void)context;
    if (frame_count < 2) {
        return;
    }
    status.active = enabled && wakeword_service_is_running();
    if (!status.active) {
        levels_started = false;
        held_peak_a = 0.0f;
        held_peak_b = 0.0f;
        set_pointer(0);
        return;
    }
    const float new_power_a = channel_power(frames, frame_count, 0);
    const float new_power_b = channel_power(frames, frame_count, 1);
    if (!levels_started) {
        power_a = new_power_a;
        power_b = new_power_b;
        levels_started = true;
    } else {
        power_a += (new_power_a - power_a) * SMOOTHING_PER_CHUNK;
        power_b += (new_power_b - power_b) * SMOOTHING_PER_CHUNK;
    }
    status.rms_a = (uint16_t)sqrtf(power_a);
    status.rms_b = (uint16_t)sqrtf(power_b);
    /* Threshold on the RAW samples: the largest raw sample of either microphone, held and decaying slowly so the ring does not
     * blink between the peaks of speech. */
    const float chunk_peak_a = (float)channel_raw_peak(frames, frame_count, 0);
    const float chunk_peak_b = (float)channel_raw_peak(frames, frame_count, 1);
    held_peak_a = chunk_peak_a > held_peak_a * PEAK_DECAY_PER_CHUNK ? chunk_peak_a : held_peak_a * PEAK_DECAY_PER_CHUNK;
    held_peak_b = chunk_peak_b > held_peak_b * PEAK_DECAY_PER_CHUNK ? chunk_peak_b : held_peak_b * PEAK_DECAY_PER_CHUNK;
    status.raw_peak_a = (uint16_t)held_peak_a;
    status.raw_peak_b = (uint16_t)held_peak_b;
    if (status.raw_peak_a < min_raw && status.raw_peak_b < min_raw) {
        set_pointer(0);   /* too quiet: nothing to point at */
        return;
    }
    if (power_a == power_b) {
        return;   /* exactly equal: keep what the ring shows */
    }
    /* Above the threshold the microphone that hears more is the near side, however small the difference. */
    const bool near_a = power_a > power_b;
    status.near_microphone_a = near_a;
    const uint8_t mask = leds_facing((float)axis_angle_deg + (near_a ? 0.0f : 180.0f));
    const int64_t now_ms = esp_timer_get_time() / 1000;
    const bool mask_changed = mask != current_mask;
    set_pointer(mask);
    if (mask_changed && now_ms - last_log_ms >= LOG_INTERVAL_MS) {
        last_log_ms = now_ms;
        ESP_LOGI(TAG, "louder on microphone %c (rms A %u, B %u) -> LED mask 0x%02x", near_a ? 'A' : 'B', (unsigned)status.rms_a,
                 (unsigned)status.rms_b, (unsigned)mask);
    }
}

esp_err_t direction_service_start(void)
{
    if (!audio_service_is_running()) {
        return ESP_ERR_INVALID_STATE;
    }
    audio_service_set_capture_tap(on_capture_chunk, NULL);
    ESP_LOGI(TAG, "sound direction on: louder microphone lights the LEDs on its side, microphone A at %d deg on the ring (draft)", axis_angle_deg);
    return ESP_OK;
}

void direction_service_set_enabled(bool enable)
{
    enabled = enable;   /* the capture task clears the pointer at its next chunk */
}

bool direction_service_is_enabled(void)
{
    return enabled;
}

esp_err_t direction_service_set_axis_angle_deg(int new_axis_angle_deg)
{
    if (new_axis_angle_deg < 0 || new_axis_angle_deg > 359) {
        return ESP_ERR_INVALID_ARG;
    }
    axis_angle_deg = new_axis_angle_deg;
    return ESP_OK;
}

esp_err_t direction_service_set_min_raw(int new_min_raw)
{
    if (new_min_raw < 0 || new_min_raw > 32767) {
        return ESP_ERR_INVALID_ARG;
    }
    min_raw = new_min_raw;
    return ESP_OK;
}

direction_status_t direction_service_get_status(void)
{
    direction_status_t copy = status;
    copy.axis_angle_deg = axis_angle_deg;
    copy.min_raw = min_raw;
    return copy;
}
