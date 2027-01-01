/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico_hal.h"
#include "rp2040_hal_mmio.h"

#define ADC_CS        (PICO_ADC + 0x00u)
#define ADC_RESULT    (PICO_ADC + 0x04u)
#define ADC_FCS       (PICO_ADC + 0x08u)
#define ADC_DIV       (PICO_ADC + 0x10u)
#define ADC_READY     (1u << 8)
#define ADC_ERR       (1u << 9)
#define ADC_TS_EN     (1u << 1)
#define ADC_START     (1u << 2)
#define ADC_EN        1u

static unsigned adc_enabled, analog_pins;

int pico_adc_init(void)
{
    if (adc_enabled) return 0;
    if (!(pico_read(PICO_CLOCKS + 0x60u) & CLOCK_ENABLE))
        return PICO_ADC_TIMEOUT;
    pico_clear(PICO_RESETS, RESET_ADC | RESET_BANK0);
    if (!pico_wait(PICO_RESETS + 8u, RESET_ADC | RESET_BANK0))
        return PICO_ADC_TIMEOUT;
    pico_store(ADC_FCS, 0);
    pico_store(ADC_DIV, 0);
    pico_store(ADC_CS, ADC_EN);
    if (!pico_wait(ADC_CS, ADC_READY))
        return PICO_ADC_TIMEOUT;
    adc_enabled = 1;
    return 0;
}

int pico_adc_read(unsigned channel)
{
    /* GPIO29/ADC3 is board-owned on Pico W (VSYS monitor and wireless SPI).
     * Never select or reconfigure this pin generically. GPIO26-28 are exposed.
     */
    if (channel == 3u || channel > 4u) return PICO_ADC_BAD_CHANNEL;
    if (!adc_enabled) {
        int err = pico_adc_init();
        if (err < 0) return err;
    }
    if (channel < 3u && !(analog_pins & (1u << channel))) {
        unsigned gpio = 26u + channel;
        /* Disable pad input receiver and pulls; set output disable before mux. */
        pico_set(PICO_PADS + 4u * (gpio + 1u), 0x80u);
        pico_clear(PICO_PADS + 4u * (gpio + 1u), 0x4cu);
        /* FUNCSEL 31 = disconnected; clear overrides. */
        pico_store(PICO_IO_BANK0 + 8u * gpio + 4u, 31u);
        analog_pins |= 1u << channel;
    }

    unsigned cs = ADC_EN | (channel << 12);
    if (channel == 4u) cs |= ADC_TS_EN;
    if (!pico_wait(ADC_CS, ADC_READY))
        return PICO_ADC_TIMEOUT;
    pico_store(ADC_CS, cs | ADC_START);
    if (!pico_wait(ADC_CS, ADC_READY))
        return PICO_ADC_TIMEOUT;
    if (pico_read(ADC_CS) & ADC_ERR)
        return PICO_ADC_CONVERSION;
    return (int)(pico_read(ADC_RESULT) & 0xfffu);
}
