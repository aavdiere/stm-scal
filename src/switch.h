#ifndef SWITCH_H
#define SWITCH_H

#include "common.h"

/* The RF switch control lines are all on GPIOB. The 8-bit state maps to the
 * pins with PB2 skipped:
 *
 *   bit  7     6     5     4     3     2     1     0
 *   pin  PB8   PB7   PB6   PB5   PB4   PB3   PB1   PB0
 *   net  S4C2  S4C1  S3C2  S3C1  S2C2  S2C1  S1C2  S1C1
 */
#define SWITCH_STATE_MAX (0xFF)

/* Time the RF path gets to settle after a state change before the host is told
 * the state is set */
#define SWITCH_SETTLE_MS (500)

void switch_setup(void);

/* Drive all control lines at once */
void    switch_set(uint8_t state);
uint8_t switch_get(void);

#endif
