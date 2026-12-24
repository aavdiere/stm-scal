#include "status.h"
#include "analog.h"
#include "led.h"

#include <math.h>

#define STATUS_POLL_MS (100)
#define STABLE_TIME_MS (5000)
/* The proportional loop settles below the setpoint (measured on three boards:
 * -0.40 .. -0.95 C). The READY band is centred on the setpoint minus this offset. */
#define STABLE_OFFSET_C (-0.6f)
/* Hysteresis: enter READY within the narrow band, only leave it outside the
 * wide band, so noise at the band edge does not make the LED flap. */
#define STABLE_ENTER_BAND_C (1.0f)
#define STABLE_EXIT_BAND_C (1.5f)
#define ERROR_BLINK_MS (200)

enum status_state {
    STATUS_WARMUP,
    STATUS_READY,
    STATUS_ERROR,
};

static enum status_state state;
static bool              leds_released;
static uint32_t          stable_ms;
static uint32_t          last_poll_ms;

static void status_apply(void) {
    if (leds_released) {
        return;
    }

    switch (state) {
        case STATUS_ERROR:
            led_set_rgb(LED_INDEX_GREEN, 0, 0, 0);
            led_set_rgb(LED_INDEX_RED, 255, 0, 0);
            led_set_blink(LED_INDEX_RED, true, ERROR_BLINK_MS);
            break;

        case STATUS_WARMUP:
            led_set_rgb(LED_INDEX_GREEN, 0, 0, 0);
            led_set_rgb(LED_INDEX_RED, 255, 0, 0);
            led_set_blink(LED_INDEX_RED, false, 0);
            break;

        case STATUS_READY:
            led_set_rgb(LED_INDEX_RED, 0, 0, 0);
            led_set_blink(LED_INDEX_RED, false, 0);
            led_set_rgb(LED_INDEX_GREEN, 0, 255, 0);
            break;
    }
}

void status_setup(bool self_test_ok) {
    state     = self_test_ok ? STATUS_WARMUP : STATUS_ERROR;
    stable_ms = 0;
    status_apply();
}

void status_poll(uint32_t now_ms) {
    if (state == STATUS_ERROR || now_ms - last_poll_ms < STATUS_POLL_MS) {
        return;
    }
    last_poll_ms = now_ms;

    const float band = state == STATUS_READY ? STABLE_EXIT_BAND_C : STABLE_ENTER_BAND_C;
    const bool  in_band =
        analog_temperature_valid() &&
        fabsf(analog_read_temperature() - (analog_setpoint_temperature() + STABLE_OFFSET_C)) <= band;

    if (!in_band) {
        stable_ms = 0;
    } else if (stable_ms < STABLE_TIME_MS) {
        stable_ms += STATUS_POLL_MS;
    }

    const enum status_state next = stable_ms >= STABLE_TIME_MS ? STATUS_READY : STATUS_WARMUP;
    if (next != state) {
        state = next;
        status_apply();
    }
}

void status_release_leds(void) {
    leds_released = true;
}
