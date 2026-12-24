#include "analog.h"
#include "common.h"
#include "led.h"
#include "spi_flash.h"
#include "status.h"
#include "switch.h"
#include "usb.h"

#include <libopencm3/cm3/systick.h>
#include <libopencm3/stm32/crs.h>
#include <libopencm3/stm32/rcc.h>

#define SYSTICK_FREQ (1000)

volatile uint32_t ticks = 0;

void sys_tick_handler(void) {
    ticks++;
    led_tick();
    analog_tick();
}

static void rcc_setup(void) {
    /* Crystal-less: HSI48 for core and USB, trimmed to the USB SOF by the CRS */
    rcc_clock_setup_in_hsi48_out_48mhz();
    rcc_set_usbclk_source(RCC_HSI48);
    crs_autotrim_usb_enable();
}

static void systick_setup(void) {
    systick_set_frequency(SYSTICK_FREQ, rcc_ahb_frequency);
    systick_counter_enable();
    systick_interrupt_enable();
}

static bool flash_test(void) {
    uint8_t id[3];
    spi_flash_read_id(id);

    return id[0] == 0x1f;
}

int main(void) {
    rcc_setup();
    led_setup();
    switch_setup();
    analog_setup();

    systick_setup();

    spi_flash_setup();

    /* Red blinks fast if the flash does not answer */
    status_setup(flash_test());

    usb_setup();

    /* Infinte loop */
    for (;;) {
        usb_poll();
        status_poll(ticks);
    }

    // Never return
    return 0;
}
