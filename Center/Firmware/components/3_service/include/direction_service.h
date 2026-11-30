#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* Sound direction by loudness: the microphone that hears more is the near side, and the LEDs on that half of the ring light
 * (feedback_service, yellow). Above a small raw-sample threshold (default 50) even a tiny difference decides. The two levels are smoothed
 * (~160 ms) so the ring does not flicker. Runs on the audio capture chunks, only while the wake-word engine listens: during a
 * Gemini conversation (engine stopped) and in BLE mode it is off and the pointer is cleared.
 *
 * It is a left/right decision along the microphone axis, not a distance and not an exact angle. The two microphone channels may
 * differ a little in sensitivity, which tilts the decision when the sound is exactly in the middle. */

typedef struct {
    bool active;                /* running right now (enabled and the wake-word engine listens) */
    bool near_microphone_a;     /* last decision: microphone A hears more */
    uint16_t rms_a;             /* smoothed level of microphone A (alternating part) */
    uint16_t rms_b;
    uint8_t led_mask;           /* LEDs lit now, bit n = LED n (0 = none) */
    uint16_t raw_peak_a;        /* largest raw sample of microphone A / B, held and slowly decaying (what the threshold looks at) */
    uint16_t raw_peak_b;
    int axis_angle_deg;         /* current settings */
    int min_raw;
} direction_status_t;

/* Registers the audio tap. Needs audio_service_start (without audio it returns ESP_ERR_INVALID_STATE). */
esp_err_t direction_service_start(void);

/* Switches the feature on or off (on at boot). Off clears the pointer. */
void direction_service_set_enabled(bool enabled);
bool direction_service_is_enabled(void);

/* Calibration at run time (kept until reboot): the angle on the LED ring (LED n = n * 360 / count degrees) where microphone A
 * lies, 0..359. */
esp_err_t direction_service_set_axis_angle_deg(int axis_angle_deg);

/* Raw-sample threshold: while the largest raw sample (16 bit, as the ADC delivers it, offset included) of both microphones stays
 * under it the ring shows nothing. 0..32767; 0 = never silent. */
esp_err_t direction_service_set_min_raw(int min_raw);

/* Copy of the current numbers (for diagnostics). */
direction_status_t direction_service_get_status(void);
