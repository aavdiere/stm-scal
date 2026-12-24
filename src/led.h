#ifndef LED_H
#define LED_H

#include "common.h"

/* Each physical LED is exposed to the host as its own "RGB" LED, addressed by
 * the SCPI suffix / wIndex: LED0 = red (PA9), LED1 = green (PA10). The LED
 * shows its own colour channel (R for LED0, G for LED1); the other channels
 * are only stored so they read back. */
#define LED_INDEX_RED (0)
#define LED_INDEX_GREEN (1)
#define LED_COUNT (2)

void led_setup(void);

/* Return false for an invalid index */
bool led_set_rgb(uint16_t index, uint8_t r, uint8_t g, uint8_t b);
bool led_get_rgb(uint16_t index, uint8_t rgb[3]);

/* Blink with a 50 % duty cycle, period in milliseconds. A period of 0 or 1
 * keeps the LED on while blinking is enabled. */
bool led_set_blink(uint16_t index, bool enabled, uint16_t period_ms);
bool led_get_blink(uint16_t index, bool *enabled, uint16_t *period_ms);

/* Call at 1 kHz */
void led_tick(void);

#endif
