/* SPDX-License-Identifier: GPL-2.0 */
#include <linux/kernel.h>
#include <linux/console.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/string.h>
#include <asm/v7m.h>
#include <asm/mach/arch.h>

static const char *const rp2040_compat[] __initconst = {
	"raspberrypi,pico-w",
	"raspberrypi,rp2040",
	NULL
};

/* The loader establishes fixed UART0/USB/ADC/timer clocks. Timer and
 * NVIC bind through early DT declarations and ttyPICO is registered
 * directly. No discoverable peripheral bus needs duplicate devices. */
static void __init rp2040_init_machine(void)
{
}

static void rp2040_early_uart_putc(char c)
{
	unsigned int n;
	/* UART0 already initialized by the native boot handoff; bounded wait. */
	for (n = 0; n < 20000; n++) {
		if (!(__raw_readl((void __iomem *)0x40034018) & (1U << 5))) {
			__raw_writel((unsigned char)c, (void __iomem *)0x40034000);
			return;
		}
	}
}

static void rp2040_early_uart_write(struct console *con, const char *s,
				     unsigned int count)
{
	while (count--) {
		if (*s == '\n')
			rp2040_early_uart_putc('\r');
		rp2040_early_uart_putc(*s++);
	}
}

static struct console rp2040_early_uart = {
	.name = "pico-uart",
	.write = rp2040_early_uart_write,
	.flags = CON_BOOT | CON_ENABLED | CON_PRINTBUFFER,
	.index = 0,
};

static int __init rp2040_early_uart_setup(char *param)
{
	if (param && !strcmp(param, "1"))
		register_console(&rp2040_early_uart);
	return 0;
}
early_param("rp2040_early_uart", rp2040_early_uart_setup);

DT_MACHINE_START(RP2040DT, "RP2040 (experimental native Cortex-M0+)")
	.dt_compat = rp2040_compat,
	.restart = armv7m_restart,
	.init_machine = rp2040_init_machine,
MACHINE_END
