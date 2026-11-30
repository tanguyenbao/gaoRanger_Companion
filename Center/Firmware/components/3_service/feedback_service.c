#include "feedback_service.h"

#include <stdbool.h>
#include <stddef.h>

#include "audio_service.h"
#include "board_s3_audio.h"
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

/* While the AI speaks the LED blinks bright/dim and steps through these colours, two blinks per colour. */
static const uint8_t speaking_palette[][3] = {
    { 255,   0, 140 },    /* pink */
    { 130,   0, 255 },    /* violet */
    {   0, 120, 255 },    /* blue */
    {   0, 255, 200 },    /* cyan */
};
#define SPEAKING_PALETTE_COUNT   (sizeof(speaking_palette) / sizeof(speaking_palette[0]))
#define SPEAKING_STEP_MS         110
#define SPEAKING_DIM_PERCENT     15

/* Sound-direction pointer: yellow (no pattern uses it), drawn only while nothing else owns the LED. */
static const uint8_t pointer_colour[3] = { 255, 190, 0 };
static volatile uint8_t pointer_mask;       /* bit n = LED n lit, set by feedback_service_set_pointer */
static volatile int painted_mask = -1;      /* what the LED shows from the pointer; -1 = something else painted last */

static QueueHandle_t pattern_queue;
static bool light_ready;
static volatile bool speaking;
static bool speaking_animating;           /* the LED shows the speaking animation right now (feedback task only) */
static unsigned speaking_phase;
static uint8_t resting_red, resting_green, resting_blue;   /* colour after the last pattern; comes back when the speech stops */

void feedback_service_set_color(uint8_t red, uint8_t green, uint8_t blue)
{
    if (!light_ready) {
        return;
    }
    painted_mask = -1;   /* the ring no longer shows the pointer */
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
    resting_red = sequence->final_red;
    resting_green = sequence->final_green;
    resting_blue = sequence->final_blue;
    feedback_service_set_color(resting_red, resting_green, resting_blue);
    speaking_animating = false;   /* the sequence painted over the animation */
}

/* One animation step while the AI speaks; when the speech has stopped, puts the resting colour back. */
static void speaking_tick(void)
{
    if (speaking) {
        const uint8_t *colour = speaking_palette[(speaking_phase / 2) % SPEAKING_PALETTE_COUNT];
        const unsigned percent = (speaking_phase % 2 == 0) ? 100 : SPEAKING_DIM_PERCENT;
        feedback_service_set_color((uint8_t)(colour[0] * percent / 100), (uint8_t)(colour[1] * percent / 100),
                                   (uint8_t)(colour[2] * percent / 100));
        speaking_phase++;
        speaking_animating = true;
    } else if (speaking_animating) {
        speaking_animating = false;
        speaking_phase = 0;
        feedback_service_set_color(resting_red, resting_green, resting_blue);
    }
}

/* Draws the pointer when the LED is free (no steady colour, no speech animation, no pattern running: this runs in the
 * feedback task between patterns) and only when the wanted LEDs changed. */
static void pointer_tick(void)
{
    const bool led_is_free = resting_red == 0 && resting_green == 0 && resting_blue == 0 && !speaking && !speaking_animating;
    if (!light_ready || !led_is_free) {
        return;
    }
    const uint8_t wanted = pointer_mask;
    if (painted_mask == (int)wanted) {
        return;
    }
    uint8_t colours[BOARD_RGB_LED_COUNT][3] = {{0}};
    for (int led = 0; led < BOARD_RGB_LED_COUNT; led++) {
        if ((wanted >> led) & 1u) {
            for (int channel = 0; channel < 3; channel++) {
                colours[led][channel] = (uint8_t)(pointer_colour[channel] * LED_BRIGHTNESS_PERCENT / 100);
            }
        }
    }
    hal_led_set_pixels((const uint8_t (*)[3])colours);
    painted_mask = (int)wanted;
}

static void feedback_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        feedback_pattern_t pattern;
        if (xQueueReceive(pattern_queue, &pattern, pdMS_TO_TICKS(SPEAKING_STEP_MS)) == pdTRUE) {
            run_sequence(&sequences[pattern]);
        } else {
            speaking_tick();   /* nothing queued for one step: advance the speaking animation (or leave it) */
            pointer_tick();
        }
    }
}

void feedback_service_set_speaking(bool is_speaking)
{
    speaking = is_speaking;
}

void feedback_service_set_pointer(uint8_t led_mask)
{
    pointer_mask = led_mask;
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
