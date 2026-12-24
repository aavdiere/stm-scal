#include "analog.h"

#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>

#include <math.h>

#define VDIFF_PORT (GPIOA)
#define VDIFF_PIN (GPIO0)
#define VDIFF_CHANNEL (0)

/* VREFINT_CAL is measured by ST at VDDA = 3.4 V */
#define VREFINT_CAL_MV (3400)

/* Each channel is sampled every 2 ms and the average moves 1/2^8 of the way
 * to each sample: tau = -2 ms / ln(1 - 2^-8) = 511 ms, the closest shift that
 * is not below 500 ms (7 gives 255 ms). */
#define EMA_SHIFT (8)

/* Heater board: the NTC (NCU15XH103D60RC, 10k, B25/50 = 3380 K) is the low
 * side of a divider with 10k to the 3.3 V reference. The setpoint is the
 * same reference divided by 10k + 5.6k, so the loop settles at R_ntc = 5.6k
 * (about 41 C). */
#define HEATER_VREF (3.3f)
#define HEATER_R_TOP (10e3f)
#define HEATER_VSET (HEATER_VREF * 5.6e3f / (10e3f + 5.6e3f))
#define HEATER_GAIN (10.0f) /* R10 / R9 */
#define NTC_R25 (10e3f)
#define NTC_B (3380.0f)
#define KELVIN_25C (298.15f)
#define KELVIN_0C (273.15f)
#define NTC_R_SETPOINT (5.6e3f)

/* Codes this close to a rail count as clipped */
#define CLIP_MARGIN (32)

enum analog_slot {
    SLOT_VDIFF,
    SLOT_VREF,
    SLOT_COUNT,
};

static const uint8_t slot_channel[SLOT_COUNT] = {
    [SLOT_VDIFF] = VDIFF_CHANNEL,
    [SLOT_VREF]  = ADC_CHANNEL_VREF,
};

/* Averages as 12-bit codes in Q16, written only by analog_tick() */
static volatile int32_t average[SLOT_COUNT];
static bool             seeded[SLOT_COUNT];
static uint8_t          slot;

static void analog_start(void) {
    uint8_t sequence[] = {slot_channel[slot]};

    adc_set_regular_sequence(ADC1, 1, sequence);
    adc_start_conversion_regular(ADC1);
}

void analog_setup(void) {
    rcc_periph_clock_enable(RCC_GPIOA);
    rcc_periph_clock_enable(RCC_ADC);

    gpio_mode_setup(VDIFF_PORT, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, VDIFF_PIN);

    adc_power_off(ADC1);
    /* 48 MHz / 4 = 12 MHz, below the 14 MHz limit */
    adc_set_clk_source(ADC1, ADC_CLKSOURCE_PCLK_DIV4);
    adc_calibrate(ADC1);
    adc_set_operation_mode(ADC1, ADC_MODE_SCAN);
    adc_disable_external_trigger_regular(ADC1);
    adc_set_right_aligned(ADC1);
    adc_set_resolution(ADC1, ADC_RESOLUTION_12BIT);
    /* Longest sample time (~21 us per conversion), well within a tick */
    adc_set_sample_time_on_all_channels(ADC1, ADC_SMPTIME_239DOT5);
    adc_enable_vrefint();
    adc_power_on(ADC1);

    slot = SLOT_VDIFF;
    analog_start();
}

void analog_tick(void) {
    if (!adc_eoc(ADC1)) {
        return;
    }

    const int32_t sample = (int32_t)(adc_read_regular(ADC1) << 16);

    if (!seeded[slot]) {
        average[slot] = sample;
        seeded[slot]  = true;
    } else {
        const int32_t avg = average[slot];
        average[slot]     = avg + ((sample - avg) >> EMA_SHIFT);
    }

    slot = (uint8_t)((slot + 1) % SLOT_COUNT);
    analog_start();
}

/* Averaged vdiff and VDDA in volts */
static void analog_volts(float *vdiff, float *vdda) {
    const float raw  = (float)average[SLOT_VDIFF] / 65536.0f;
    const float vref = (float)average[SLOT_VREF] / 65536.0f;

    *vdda  = vref > 0.0f ? (VREFINT_CAL_MV / 1000.0f) * (float)ST_VREFINT_CAL / vref : HEATER_VREF;
    *vdiff = *vdda * raw / 4095.0f;
}

void analog_read_vdiff(struct analog_vdiff *out) {
    float vdiff, vdda;
    analog_volts(&vdiff, &vdda);

    out->raw     = (uint16_t)((average[SLOT_VDIFF] + 0x8000) >> 16);
    out->mv      = (uint16_t)(vdiff * 1000.0f + 0.5f);
    out->vdda_mv = (uint16_t)(vdda * 1000.0f + 0.5f);
}

/* Beta model */
static float ntc_temperature(float r_ntc) {
    return 1.0f / (1.0f / KELVIN_25C + logf(r_ntc / NTC_R25) / NTC_B) - KELVIN_0C;
}

float analog_read_temperature(void) {
    float vdiff, vdda;
    analog_volts(&vdiff, &vdda);

    /* Undo the difference amplifier, then the NTC divider */
    const float vsense = (vdiff + HEATER_GAIN * HEATER_VSET) / (HEATER_GAIN + 1.0f);
    const float r_ntc  = HEATER_R_TOP * vsense / (HEATER_VREF - vsense);

    return ntc_temperature(r_ntc);
}

float analog_setpoint_temperature(void) {
    return ntc_temperature(NTC_R_SETPOINT);
}

bool analog_temperature_valid(void) {
    const int32_t raw = (average[SLOT_VDIFF] + 0x8000) >> 16;

    return raw >= CLIP_MARGIN && raw <= 4095 - CLIP_MARGIN;
}
