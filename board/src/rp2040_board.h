/* SPDX-License-Identifier: MIT */
#ifndef PICO_W_PREBOOT_BOARD_H
#define PICO_W_PREBOOT_BOARD_H

#include <stdint.h>
#include <stddef.h>

/* Initialize the board clocks; return zero on success. */
int board_clock_init(void);

/* Initialize UART0 on GP0/GP1 at 115200 baud, 8N1. */
int board_uart_init(void);

/* Return a received byte, or -1 when unavailable. */
int board_uart_getchar(void);
void board_uart_putchar(char c);

uint32_t board_cpu_id(void);

#endif
