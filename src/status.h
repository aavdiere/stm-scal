#ifndef STATUS_H
#define STATUS_H

#include "common.h"

/* Status indication on the LEDs:
 *  - error (self test failed): red blinks fast, latched
 *  - warming up: red on
 *  - ready (temperature stable for 5 s): green on
 * Once the host sets an LED over USB, the status no longer drives them. */

void status_setup(bool self_test_ok);

/* Call from the main loop with the 1 kHz tick count */
void status_poll(uint32_t now_ms);

/* The host has taken over the LEDs */
void status_release_leds(void);

#endif
