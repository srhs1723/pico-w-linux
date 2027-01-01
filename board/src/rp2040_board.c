/* SPDX-License-Identifier: MIT
 * RP2040 register startup. Off-chip crystal and USB PLL only;
 * no Wi-Fi/radio initialization, overclocking, flash programming,
 * generic reset-all or interaction with the parked secondary core.
 */

#include "rp2040_board.h"

#include "hardware/regs/addressmap.h"
#include "hardware/regs/xosc.h"
#include "hardware/regs/clocks.h"
#include "hardware/regs/pll.h"
#include "hardware/regs/resets.h"
#include "hardware/regs/io_bank0.h"
#include "hardware/regs/pads_bank0.h"
#include "hardware/regs/uart.h"
#include "hardware/regs/watchdog.h"

#define MMIO(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define R(base, off) MMIO((base) + (off))
#define WAIT_LIMIT 2000000u

static int wait_bits(uint32_t base, uint32_t reg, uint32_t mask, uint32_t want)
{
	for (unsigned i = 0; i < WAIT_LIMIT; ++i) {
		if ((R(base, reg) & mask) == want)
			return 0;
	}

	return -1;
}

static int unreset(uint32_t mask)
{
	R(RESETS_BASE + REG_ALIAS_CLR_BITS, RESETS_RESET_OFFSET) = mask;
	return wait_bits(RESETS_BASE, RESETS_RESET_DONE_OFFSET, mask, mask);
}

int board_clock_init(void)
{
	/*
	 * Select clk_ref for clk_sys before changing any PLL. Then enable the
	 * 12 MHz board crystal and select it as the glitchless clk_ref source.
	 */
	R(CLOCKS_BASE, CLOCKS_CLK_SYS_CTRL_OFFSET) =
		CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLK_REF;
	if (wait_bits(CLOCKS_BASE, CLOCKS_CLK_SYS_SELECTED_OFFSET, 1u, 1u))
		return -1;
	R(CLOCKS_BASE, CLOCKS_CLK_SYS_DIV_OFFSET) =
		1u << CLOCKS_CLK_SYS_DIV_INT_LSB;
	R(XOSC_BASE, XOSC_CTRL_OFFSET) = XOSC_CTRL_FREQ_RANGE_VALUE_1_15MHZ;
	R(XOSC_BASE, XOSC_STARTUP_OFFSET) = 47u << XOSC_STARTUP_DELAY_LSB;
	R(XOSC_BASE + REG_ALIAS_SET_BITS, XOSC_CTRL_OFFSET) =
		(uint32_t)XOSC_CTRL_ENABLE_VALUE_ENABLE << XOSC_CTRL_ENABLE_LSB;
	if (wait_bits(XOSC_BASE, XOSC_STATUS_OFFSET,
		      XOSC_STATUS_STABLE_BITS, XOSC_STATUS_STABLE_BITS))
		return -2;

	R(CLOCKS_BASE, CLOCKS_CLK_REF_DIV_OFFSET) =
		1u << CLOCKS_CLK_REF_DIV_INT_LSB;
	R(CLOCKS_BASE, CLOCKS_CLK_REF_CTRL_OFFSET) =
		CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC;
	if (wait_bits(CLOCKS_BASE, CLOCKS_CLK_REF_SELECTED_OFFSET, 1u << 2, 1u << 2))
		return -3;

	/*
	 * Disable downstream clock gates while reconfiguring PLL_USB:
	 * 12 MHz reference x 100 = 1200 MHz VCO, divided by 5 and 5 = 48 MHz.
	 */
	R(CLOCKS_BASE, CLOCKS_CLK_USB_CTRL_OFFSET) = 0;
	R(CLOCKS_BASE, CLOCKS_CLK_ADC_CTRL_OFFSET) = 0;
	R(CLOCKS_BASE, CLOCKS_CLK_PERI_CTRL_OFFSET) = 0;
	for (unsigned i = 0; i < 64u; i++)
		__asm__ volatile("nop");
	R(RESETS_BASE + REG_ALIAS_SET_BITS, RESETS_RESET_OFFSET) =
		RESETS_RESET_PLL_USB_BITS;
	if (wait_bits(RESETS_BASE, RESETS_RESET_DONE_OFFSET,
		      RESETS_RESET_PLL_USB_BITS, 0))
		return -4;
	if (unreset(RESETS_RESET_PLL_USB_BITS))
		return -5;

	R(PLL_USB_BASE, PLL_CS_OFFSET) = 1u << PLL_CS_REFDIV_LSB;
	R(PLL_USB_BASE, PLL_FBDIV_INT_OFFSET) = 100u;
	R(PLL_USB_BASE + REG_ALIAS_CLR_BITS, PLL_PWR_OFFSET) =
		PLL_PWR_PD_BITS | PLL_PWR_VCOPD_BITS;
	if (wait_bits(PLL_USB_BASE, PLL_CS_OFFSET, PLL_CS_LOCK_BITS, PLL_CS_LOCK_BITS))
		return -6;
	R(PLL_USB_BASE, PLL_PRIM_OFFSET) =
		(5u << PLL_PRIM_POSTDIV1_LSB) | (5u << PLL_PRIM_POSTDIV2_LSB);
	R(PLL_USB_BASE + REG_ALIAS_CLR_BITS, PLL_PWR_OFFSET) =
		PLL_PWR_POSTDIVPD_BITS;

	/*
	 * Use 48 MHz for the CPU and peripheral clocks as well. USB controller
	 * accesses require sufficient clk_sys. Leave PLL_SYS and stock limits
	 * unchanged.
	 */
	R(CLOCKS_BASE, CLOCKS_CLK_SYS_CTRL_OFFSET) =
		(CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB
		 << CLOCKS_CLK_SYS_CTRL_AUXSRC_LSB);
	R(CLOCKS_BASE + REG_ALIAS_SET_BITS, CLOCKS_CLK_SYS_CTRL_OFFSET) =
		CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX;
	if (wait_bits(CLOCKS_BASE, CLOCKS_CLK_SYS_SELECTED_OFFSET, 2u, 2u))
		return -7;

	R(CLOCKS_BASE, CLOCKS_CLK_PERI_CTRL_OFFSET) =
		CLOCKS_CLK_PERI_CTRL_ENABLE_BITS |
		(CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS
		 << CLOCKS_CLK_PERI_CTRL_AUXSRC_LSB);
	R(CLOCKS_BASE, CLOCKS_CLK_USB_DIV_OFFSET) =
		1u << CLOCKS_CLK_USB_DIV_INT_LSB;
	R(CLOCKS_BASE, CLOCKS_CLK_USB_CTRL_OFFSET) =
		CLOCKS_CLK_USB_CTRL_ENABLE_BITS |
		(CLOCKS_CLK_USB_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB
		 << CLOCKS_CLK_USB_CTRL_AUXSRC_LSB);
	R(CLOCKS_BASE, CLOCKS_CLK_ADC_DIV_OFFSET) =
		1u << CLOCKS_CLK_ADC_DIV_INT_LSB;
	R(CLOCKS_BASE, CLOCKS_CLK_ADC_CTRL_OFFSET) =
		CLOCKS_CLK_ADC_CTRL_ENABLE_BITS |
		(CLOCKS_CLK_ADC_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB
		 << CLOCKS_CLK_ADC_CTRL_AUXSRC_LSB);

	/*
	 * The watchdog tick generator supplies the timer and external SysTick
	 * reference. Divide 12 MHz clk_ref by 12 for a 1 MHz tick.
	 * Configure the tick only; do not arm or reset the watchdog.
	 */
	R(WATCHDOG_BASE, WATCHDOG_TICK_OFFSET) =
		WATCHDOG_TICK_ENABLE_BITS | (12u << WATCHDOG_TICK_CYCLES_LSB);
	if (wait_bits(WATCHDOG_BASE, WATCHDOG_TICK_OFFSET,
		      WATCHDOG_TICK_RUNNING_BITS, WATCHDOG_TICK_RUNNING_BITS))
		return -8;
	if (unreset(RESETS_RESET_TIMER_BITS))
		return -9;

	__asm__ volatile("dsb\n isb" ::: "memory");
	return 0;
}

int board_uart_init(void)
{
	if (unreset(RESETS_RESET_IO_BANK0_BITS | RESETS_RESET_PADS_BANK0_BITS |
		    RESETS_RESET_UART0_BITS))
		return -1;

	R(IO_BANK0_BASE, IO_BANK0_GPIO0_CTRL_OFFSET) =
		IO_BANK0_GPIO0_CTRL_FUNCSEL_VALUE_UART0_TX;
	R(IO_BANK0_BASE, IO_BANK0_GPIO1_CTRL_OFFSET) =
		IO_BANK0_GPIO1_CTRL_FUNCSEL_VALUE_UART0_RX;
	R(PADS_BANK0_BASE + REG_ALIAS_SET_BITS, PADS_BANK0_GPIO1_OFFSET) =
		PADS_BANK0_GPIO1_IE_BITS;
	R(PADS_BANK0_BASE + REG_ALIAS_CLR_BITS, PADS_BANK0_GPIO0_OFFSET) =
		PADS_BANK0_GPIO0_OD_BITS;

	R(UART0_BASE, UART_UARTCR_OFFSET) = 0;
	R(UART0_BASE, UART_UARTIMSC_OFFSET) = 0;
	R(UART0_BASE, UART_UARTICR_OFFSET) = 0x7ffu;

	/* 48 MHz clk_peri / (16 * 115200) = 26 + 3/64. */
	R(UART0_BASE, UART_UARTIBRD_OFFSET) = 26u;
	R(UART0_BASE, UART_UARTFBRD_OFFSET) = 3u;
	R(UART0_BASE, UART_UARTLCR_H_OFFSET) =
		(3u << UART_UARTLCR_H_WLEN_LSB) | UART_UARTLCR_H_FEN_BITS;
	R(UART0_BASE, UART_UARTCR_OFFSET) =
		UART_UARTCR_RXE_BITS | UART_UARTCR_TXE_BITS | UART_UARTCR_UARTEN_BITS;

	return 0;
}

int board_uart_getchar(void)
{
	if (R(UART0_BASE, UART_UARTFR_OFFSET) & UART_UARTFR_RXFE_BITS)
		return -1;

	uint32_t v = R(UART0_BASE, UART_UARTDR_OFFSET);
	return (v & 0xf00u) ? -1 : (int)(v & 0xffu);
}

void board_uart_putchar(char c)
{
	for (unsigned i = 0; i < WAIT_LIMIT; ++i) {
		if (!(R(UART0_BASE, UART_UARTFR_OFFSET) & UART_UARTFR_TXFF_BITS)) {
			R(UART0_BASE, UART_UARTDR_OFFSET) = (uint8_t)c;
			return;
		}
	}
}

uint32_t board_cpu_id(void)
{
	return MMIO(0xe000ed00u);
}
