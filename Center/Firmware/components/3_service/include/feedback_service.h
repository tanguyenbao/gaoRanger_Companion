#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* Light and sound feedback: the RGB LED flashes several colours while the speaker plays several notes at the same time.
 * Patterns run in their own task, so play() never blocks the caller (the wake-word callback may use it). */

typedef enum {
    FEEDBACK_READY,       /* boot finished: two short green flashes, two high notes, LED off */
    FEEDBACK_WAKE,        /* wake word heard: red, orange, green, blue flashes with four rising notes, LED stays blue-green */
    FEEDBACK_GOODBYE,     /* Gemini session over: pink, violet, blue flashes with three falling notes, LED off */
    FEEDBACK_ERROR,       /* something failed: three red blinks with low notes, LED off */
    FEEDBACK_BLE_ON,      /* BLE mode is on (no network): two rising notes, LED stays steady blue until BLE mode ends */
    FEEDBACK_BLE_OFF,     /* BLE mode ended, Wi-Fi and wake word come back: two falling notes, LED off */
} feedback_pattern_t;

/* Initialises the LED and starts the pattern task. Needs audio_service_start for the sound (the light works without). */
esp_err_t feedback_service_start(void);

/* Queues a pattern (dropped when the queue is full). */
void feedback_service_play(feedback_pattern_t pattern);

/* While true the LED blinks and changes colour (pink, violet, blue, cyan) to show the AI is talking; when it goes false the
 * colour that the last pattern left (e.g. the blue-green of a running session) comes back. Safe to call from any task. */
void feedback_service_set_speaking(bool is_speaking);

/* Lights the LEDs whose bit is set (bit n = LED n of the ring, 0 = all off) in yellow, to point at a sound source. It is only
 * drawn while the ring is idle: patterns, a running session, BLE mode and the speaking animation win and the pointer comes back
 * afterwards. Safe to call from any task, as often as wanted (the ring is redrawn only when the mask changed). */
void feedback_service_set_pointer(uint8_t led_mask);

/* Sets a steady colour, 0..255 per channel; brightness scaling is applied here. */
void feedback_service_set_color(uint8_t red, uint8_t green, uint8_t blue);
