#include "led.h"

#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/timer.h>

/* PA9 = TIM1_CH2 (red), PA10 = TIM1_CH3 (green), both active high */
#define LED_PORT (GPIOA)
#define LED_PINS (GPIO9 | GPIO10)
#define LED_AF (GPIO_AF2)
#define LED_TIMER (TIM1)

/* 48 MHz / 48 = 1 MHz timer clock, 255 steps -> ~3.9 kHz PWM. With the
 * counter running 0..254 a compare value of 255 keeps the output high. */
#define LED_TIMER_PRESCALER (48 - 1)
#define LED_TIMER_PERIOD (255 - 1)

struct led {
    enum tim_oc_id    oc;
    uint8_t           channel; /* Colour channel this LED displays */
    volatile uint8_t  rgb[3];
    volatile bool     blink_enabled;
    volatile uint16_t blink_period;
    volatile uint16_t blink_phase;
};

static struct led leds[LED_COUNT] = {
    [LED_INDEX_RED]   = {.oc = TIM_OC2, .channel = 0},
    [LED_INDEX_GREEN] = {.oc = TIM_OC3, .channel = 1},
};

static void led_apply(struct led *led) {
    bool on = true;

    if (led->blink_enabled && led->blink_period > 1) {
        on = led->blink_phase < led->blink_period / 2;
    }

    timer_set_oc_value(LED_TIMER, led->oc, on ? led->rgb[led->channel] : 0);
}

void led_setup(void) {
    rcc_periph_clock_enable(RCC_GPIOA);
    rcc_periph_clock_enable(RCC_TIM1);

    gpio_mode_setup(LED_PORT, GPIO_MODE_AF, GPIO_PUPD_NONE, LED_PINS);
    gpio_set_af(LED_PORT, LED_AF, LED_PINS);

    timer_set_mode(LED_TIMER, TIM_CR1_CKD_CK_INT, TIM_CR1_CMS_EDGE, TIM_CR1_DIR_UP);
    timer_set_prescaler(LED_TIMER, LED_TIMER_PRESCALER);
    timer_set_period(LED_TIMER, LED_TIMER_PERIOD);
    timer_enable_preload(LED_TIMER);

    for (uint8_t i = 0; i < LED_COUNT; i++) {
        timer_set_oc_mode(LED_TIMER, leds[i].oc, TIM_OCM_PWM1);
        timer_enable_oc_preload(LED_TIMER, leds[i].oc);
        timer_set_oc_value(LED_TIMER, leds[i].oc, 0);
        timer_enable_oc_output(LED_TIMER, leds[i].oc);
    }

    /* Advanced timer: outputs stay off until MOE is set */
    timer_enable_break_main_output(LED_TIMER);
    timer_generate_event(LED_TIMER, TIM_EGR_UG);
    timer_enable_counter(LED_TIMER);
}

bool led_set_rgb(uint16_t index, uint8_t r, uint8_t g, uint8_t b) {
    if (index >= LED_COUNT) {
        return false;
    }

    struct led *led = &leds[index];
    led->rgb[0]     = r;
    led->rgb[1]     = g;
    led->rgb[2]     = b;
    led_apply(led);
    return true;
}

bool led_get_rgb(uint16_t index, uint8_t rgb[3]) {
    if (index >= LED_COUNT) {
        return false;
    }

    rgb[0] = leds[index].rgb[0];
    rgb[1] = leds[index].rgb[1];
    rgb[2] = leds[index].rgb[2];
    return true;
}

bool led_set_blink(uint16_t index, bool enabled, uint16_t period_ms) {
    if (index >= LED_COUNT) {
        return false;
    }

    struct led *led    = &leds[index];
    led->blink_enabled = false;
    led->blink_period  = period_ms;
    led->blink_phase   = 0;
    led->blink_enabled = enabled;
    led_apply(led);
    return true;
}

bool led_get_blink(uint16_t index, bool *enabled, uint16_t *period_ms) {
    if (index >= LED_COUNT) {
        return false;
    }

    *enabled   = leds[index].blink_enabled;
    *period_ms = leds[index].blink_period;
    return true;
}

void led_tick(void) {
    for (uint8_t i = 0; i < LED_COUNT; i++) {
        struct led *led = &leds[i];

        if (!led->blink_enabled || led->blink_period <= 1) {
            continue;
        }

        uint16_t phase = led->blink_phase + 1;
        if (phase >= led->blink_period) {
            phase = 0;
        }
        led->blink_phase = phase;

        /* Only touch the timer on the edges */
        if (phase == 0 || phase == led->blink_period / 2) {
            led_apply(led);
        }
    }
}
