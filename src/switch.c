#include "switch.h"

#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>

#define SWITCH_PINS (GPIO0 | GPIO1 | GPIO3 | GPIO4 | GPIO5 | GPIO6 | GPIO7 | GPIO8)

static uint8_t current_state;

/* Bits 0-1 go to PB0-PB1, bits 2-7 skip PB2 and go to PB3-PB8 */
static uint16_t state_to_pins(uint8_t state) {
    return (uint16_t)((state & 0x03) | ((uint16_t)(state & 0xFC) << 1));
}

void switch_setup(void) {
    rcc_periph_clock_enable(RCC_GPIOB);
    switch_set(0);
    gpio_mode_setup(GPIOB, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, SWITCH_PINS);
    gpio_set_output_options(GPIOB, GPIO_OTYPE_PP, GPIO_OSPEED_LOW, SWITCH_PINS);
}

void switch_set(uint8_t state) {
    uint16_t set = state_to_pins(state);
    uint16_t clr = SWITCH_PINS & ~set;

    /* A single BSRR write updates every line in the same cycle */
    GPIO_BSRR(GPIOB) = set | ((uint32_t)clr << 16);
    current_state    = state;
}

uint8_t switch_get(void) {
    return current_state;
}
