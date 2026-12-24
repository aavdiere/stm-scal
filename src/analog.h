#ifndef ANALOG_H
#define ANALOG_H

#include "common.h"

/* vdiff from the heater board on PA0 (ADC_IN0). U5 is a difference amplifier
 * with R9 = 10k and R10 = 100k, so vdiff = 11 * vsense - 10 * vset, i.e.
 * vsense + 10 * (vsense - vset), clipped to the 0..VDDA output range.
 *
 * vdiff and VREFINT are sampled alternately from the 1 kHz tick and low-pass
 * filtered with an exponential moving average (tau = 511 ms). */

struct analog_vdiff {
    uint16_t raw;     /* Averaged 12-bit ADC code */
    uint16_t mv;      /* vdiff in millivolts */
    uint16_t vdda_mv; /* Measured VDDA (ADC reference) in millivolts */
};

void analog_setup(void);

/* Call at 1 kHz */
void analog_tick(void);

void analog_read_vdiff(struct analog_vdiff *out);

/* Heater temperature in degrees Celsius estimated from the averaged vdiff.
 * Saturates at roughly 34 to 45 C, where vdiff clips. */
float analog_read_temperature(void);

/* Temperature the heater loop regulates to (NTC at 5.6k) */
float analog_setpoint_temperature(void);

/* False while vdiff is clipped at a rail or not sampled yet, i.e. the
 * temperature is outside the measurable range */
bool analog_temperature_valid(void);

#endif
