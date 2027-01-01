/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICO_HAL_H
#define PICO_HAL_H

/* RP2040 core 0 only. Call serial operations on one serialized path.
 * Start clk_usb/clk_adc at 48 MHz before the respective initialization.
 * No TinyUSB, libc, dynamic allocation, interrupts, or ROM calls required.
 */
void pico_usb_init(void);
void pico_usb_poll(void);
int pico_usb_configured(void);
int pico_usb_connected(void);  /* Host configuration + terminal opened (DTR). */
unsigned pico_usb_rx_pending(void); /* Received bytes, without consuming them. */
int pico_usb_getchar(void);    /* 0..255, or -1 if the receive buffer is empty. */
unsigned pico_usb_write(const void *bytes, unsigned count); /* Can be short. */

enum {
    PICO_ADC_BAD_CHANNEL = -1,
    PICO_ADC_TIMEOUT = -2,
    PICO_ADC_CONVERSION = -3,
};
int pico_adc_init(void);
int pico_adc_read(unsigned channel); /* Pico W GP26/27/28 (0..2), temperature (4). */

unsigned pico_usb_write_room(void);
unsigned pico_usb_queued(void);
#endif
