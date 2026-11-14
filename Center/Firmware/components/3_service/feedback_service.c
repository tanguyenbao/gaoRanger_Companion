#include "feedback_service.h"

#include <stdbool.h>
#include <stddef.h>

#include "audio_service.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hal_led.h"

#define FEEDBACK_TASK_STACK     3072
#define FEEDBACK_TASK_PRIORITY  4
#define FEEDBACK_QUEUE_LENGTH   4
#define LED_BRIGHTNESS_PERCENT  25     /* the WS2812 at full power is painful to look at */

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint16_t note_hz;       /* 0 = silence for this step */
    uint16_t duration_ms;
} feedback_step_t;

typedef struct {
    const feedback_step_t *steps;
    size_t step_count;
    uint8_t final_red;      /* steady colour after the last step */
    uint8_t final_green;
    uint8_t final_blue;
} feedback_sequence_t;

static const char *TAG = "feedback";

static const feedback_step_t ready_steps[] = {
    {   0, 255,   0, 1000,  80 },
    {   0,   0,   0,    0,  60 },
    {   0, 255,   0, 1500,  80 },
};

static const feedback_step_t wake_steps[] = {
    { 255,   0,   0,  880,  90 },
    { 255, 140,   0, 1175,  90 },
    {   0, 255,   0, 1480,  90 },
    {   0, 120, 255, 1760, 140 },
};

static const feedback_step_t goodbye_steps[] = {
    { 255,   0, 140, 1480, 120 },
    { 130,   0, 255, 1175, 120 },
    {   0,  60, 255,  880, 200 },
};

static const feedback_step_t error_steps[] = {
    { 255,   0,   0,  300, 150 },
    {   0,   0,   0,    0,  80 },
    { 255,   0,   0,  300, 150 },
    {   0,   0,   0,    0,  80 },
    { 255,   0,   0,  220, 250 },
};

static const feedback_step_t ble_on_steps[] = {
    { 0,   0, 255,  988, 120 },
    { 0,   0,   0,    0,  50 },
    { 0,   0, 255, 1319, 160 },
};

static const feedback_step_t ble_off_steps[] = {
    { 0,   0, 255, 1319, 120 },
    { 0,   0,   0,    0,  50 },
    { 0,   0, 120,  988, 160 },
};

#define SEQUENCE(steps_array, red, green, blue) \
    { steps_array, sizeof(steps_array) / sizeof(steps_array[0]), red, green, blue }

static const feedback_sequence_t sequences[] = {
    [FEEDBACK_READY]   = SEQUENCE(ready_steps,   0, 0, 0),
    [FEEDBACK_WAKE]    = SEQUENCE(wake_steps,    0, 60, 90),    /* stays on while the session listens */
    [FEEDBACK_GOODBYE] = SEQUENCE(goodbye_steps, 0, 0, 0),
    [FEEDBACK_ERROR]   = SEQUENCE(error_steps,   0, 0, 0),
    [FEEDBACK_BLE_ON]  = SEQUENCE(ble_on_steps,  0, 0, 255),    /* steady blue = BLE mode, the board is not on the network */
    [FEEDBACK_BLE_OFF] = SEQUENCE(ble_off_steps, 0, 0, 0),
};

static QueueHandle_t pattern_queue;
static bool light_ready;

void feedback_service_set_color(uint8_t red, uint8_t green, uint8_t blue)
{
    if (!light_ready) {
        return;
    }
    hal_led_set_rgb((uint8_t)(red * LED_BRIGHTNESS_PERCENT / 100), (uint8_t)(green * LED_BRIGHTNESS_PERCENT / 100),
                    (uint8_t)(blue * LED_BRIGHTNESS_PERCENT / 100));
}

/* Colour and note start together: the LED is set first (it takes well under a millisecond), then the note blocks for
 * the step duration. A step without a note just waits. */
static void run_sequence(const feedback_sequence_t *sequence)
{
    for (size_t index = 0; index < sequence->step_count; index++) {
        const feedback_step_t *step = &sequence->steps[index];
        feedback_service_set_color(step->red, step->green, step->blue);
        if (step->note_hz != 0 && audio_service_is_running()) {
            audio_service_play_tone(step->note_hz, step->duration_ms);
        } else {
            vTaskDelay(pdMS_TO_TICKS(step->duration_ms));
        }
    }
    feedback_service_set_color(sequence->final_red, sequence->final_green, sequence->final_blue);
}

static void feedback_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        feedback_pattern_t pattern;
        if (xQueueReceive(pattern_queue, &pattern, portMAX_DELAY) == pdTRUE) {
            run_sequence(&sequences[pattern]);
        }
    }
}

esp_err_t feedback_service_start(void)
{
    const esp_err_t led_result = hal_led_init();
    if (led_result == ESP_OK) {
        light_ready = true;
    } else {
        ESP_LOGE(TAG, "LED init failed: %s (sounds still work)", esp_err_to_name(led_result));
    }
    pattern_queue = xQueueCreate(FEEDBACK_QUEUE_LENGTH, sizeof(feedback_pattern_t));
    if (pattern_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(feedback_task, "feedback", FEEDBACK_TASK_STACK, NULL, FEEDBACK_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return led_result;
}

void feedback_service_play(feedback_pattern_t pattern)
{
    if (pattern_queue != NULL) {
        xQueueSend(pattern_queue, &pattern, 0);
    }
}
