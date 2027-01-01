/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef RP2040_HAL_MMIO_H
#define RP2040_HAL_MMIO_H

#define PICO_USB_BASE  0x50110000u
#define PICO_USB_DPRAM 0x50100000u
#define PICO_RESETS    0x4000c000u
#define PICO_IO_BANK0  0x40014000u
#define PICO_PADS      0x4001c000u
#define PICO_ADC       0x4004c000u
#define PICO_CLOCKS    0x40008000u
#define PICO_SYSINFO   0x40000000u
#define PICO_TIMERAWL  0x40054028u
#define RESET_USBCTRL  (1u << 24)
#define RESET_BANK0    ((1u << 8) | (1u << 5))
#define RESET_ADC      (1u << 0)
#define CLOCK_ENABLE   (1u << 11)

#ifdef PICO_HAL_HOST_TEST
unsigned pico_read(unsigned address);
void pico_store(unsigned address, unsigned value);
void pico_set(unsigned address, unsigned bits);
void pico_clear(unsigned address, unsigned bits);
volatile unsigned char *pico_dpram(unsigned offset);
#else
static inline unsigned pico_read(unsigned address)
{
    return *(volatile unsigned *)(unsigned long)address;
}
static inline void pico_store(unsigned address, unsigned value)
{
    *(volatile unsigned *)(unsigned long)address = value;
}
static inline void pico_set(unsigned address, unsigned bits)
{
    pico_store(address + 0x2000u, bits);
}
static inline void pico_clear(unsigned address, unsigned bits)
{
    pico_store(address + 0x3000u, bits);
}
static inline volatile unsigned char *pico_dpram(unsigned offset)
{
    return (volatile unsigned char *)(unsigned long)(PICO_USB_DPRAM + offset);
}
#endif

/* Brief, bounded register waits, leaving interrupts disabled state unchanged. */
static inline int pico_wait(unsigned address, unsigned bits)
{
    unsigned n = 100000u;
    while (n--) {
        if ((pico_read(address) & bits) == bits)
            return 1;
    }
    return 0;
}
#endif
