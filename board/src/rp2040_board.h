/* SPDX-License-Identifier: MIT */
#ifndef PICO_W_PREBOOT_BOARD_H
#define PICO_W_PREBOOT_BOARD_H
#include <stdint.h>
#include <stddef.h>
int board_clock_init(void);    /* returns 0 on success */
int board_uart_init(void);     /* 115200 8N1 GP0/GP1 */
int board_uart_getchar(void);  /* -1 when unavailable */
void board_uart_putchar(char c);
uint32_t board_cpu_id(void);
#endif
