/* SPDX-License-Identifier: GPL-2.0-only */
/* USB CDC console and ADC access for RP2040 on Linux 4.4.
 * The board handoff sets clk_usb/clk_adc at 48MHz and starts TIMER at 1MHz.
 * The HAL owns only USBCTRL/ADC and the pins explicitly sampled.
 */
#include <linux/console.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/timer.h>
#include <linux/tty.h>
#include <linux/tty_driver.h>
#include <linux/tty_flip.h>
#include "pico_hal.h"
#include "rp2040_hal_mmio.h"

static DEFINE_SPINLOCK(pico_lock);
static DEFINE_MUTEX(pico_adc_lock);
static struct tty_port pico_port;
static struct tty_driver *pico_driver;
static struct timer_list pico_timer;
static bool pico_present;
static bool pico_early_usb;

/* Startup CPU/clock handoff has completed, but Linux timer interrupts and
 * console infrastructure are not running yet. Use only the local HAL.
 */
void __init rp2040_cdc_boot_probe(void)
{
	static const char banner[] =
		"LINUX_RP2040_C_ENTRY: start_kernel reached; PID1 not reached\r\n";
	unsigned int start, limit;

	pico_usb_init();
	pico_early_usb = true;
	pico_usb_write(banner, sizeof(banner) - 1);
	start = pico_read(PICO_TIMERAWL);
	for (limit = 4000000u; limit; --limit) {
		pico_usb_poll();
		if ((pico_usb_connected() && !pico_usb_queued()) ||
		    pico_read(PICO_TIMERAWL) - start >= 2500000u)
			break;
	}
}

static bool __init pico_board(void)
{
	return of_machine_is_compatible("raspberrypi,pico-w-rp2040");
}

static void pico_console_write(struct console *co, const char *s, unsigned n)
{
	unsigned long flags;
	unsigned sent = 0;
	/* printk can run with IRQs masked. Never wait for VBUS/DTR/OUT or for
	 * USB bus cycles here. Preserve other USB traffic if lock is held.
	 */
	local_irq_save(flags);
	if (!spin_trylock(&pico_lock))
		goto done;

	pico_usb_poll();
	while (n-- && sent < 512) {
		if (*s == '\n') {
			if (pico_usb_write_room() < 2)
				break;
			pico_usb_write("\r", 1);
		}
		if (!pico_usb_write(s++, 1))
			break;
		++sent;
	}
	pico_usb_poll();
	spin_unlock(&pico_lock);
done:
	local_irq_restore(flags);
}

static struct tty_driver *pico_console_device(struct console *co, int *index)
{
	*index = 0;
	return pico_driver;
}

static int pico_console_setup(struct console *co, char *options)
{
	if (co->index > 0)
		return -ENODEV;
	co->index = 0;
	return 0;
}

static struct console pico_console = {
	.name = "ttyPICO",
	.write = pico_console_write,
	.device = pico_console_device,
	.setup = pico_console_setup,
	.flags = CON_PRINTBUFFER,
	.index = -1,
};

static int __init pico_console_init(void)
{
	if (!pico_board())
		return 0;
	if (!pico_early_usb)
		pico_usb_init();
	pico_present = true;
	register_console(&pico_console);
	return 0;
}
console_initcall(pico_console_init);

static void pico_service(unsigned long arg)
{
	unsigned char rx[64];
	unsigned long flags;
	int requested, got = 0;
	unsigned before, after, pending;
	struct tty_struct *tty = tty_port_tty_get(&pico_port);

	spin_lock_irqsave(&pico_lock, flags);
	before = pico_usb_write_room();
	pico_usb_poll();
	after = pico_usb_write_room();
	pending = tty ? pico_usb_rx_pending() : 0;
	spin_unlock_irqrestore(&pico_lock, flags);

	/* Reserve flip storage only for a packet which has actually arrived.
	 * Until getchar consumes it, the HAL does not re-arm the RX endpoint.
	 * If allocation fails the pending data remain in DPRAM for a retry.
	 */
	requested = pending ? tty_buffer_request_room(&pico_port,
					min_t(unsigned, pending, sizeof(rx))) : 0;
	spin_lock_irqsave(&pico_lock, flags);
	while (got < requested && got < (int)sizeof(rx)) {
		int byte = pico_usb_getchar();
		if (byte < 0)
			break;
		rx[got++] = byte;
	}
	spin_unlock_irqrestore(&pico_lock, flags);

	if (got) {
		tty_insert_flip_string(&pico_port, rx, got);
		tty_flip_buffer_push(&pico_port);
	}
	if (tty) {
		if (after > before)
			tty_wakeup(tty);
		tty_kref_put(tty);
	}
	mod_timer(&pico_timer, jiffies + 1);
}

static int pico_tty_install(struct tty_driver *driver, struct tty_struct *tty)
{
	return tty_port_install(&pico_port, driver, tty);
}
static int pico_tty_open(struct tty_struct *tty, struct file *file)
{
	return tty_port_open(&pico_port, tty, file);
}
static void pico_tty_close(struct tty_struct *tty, struct file *file)
{
	tty_port_close(&pico_port, tty, file);
}
static void pico_tty_hangup(struct tty_struct *tty)
{
	tty_port_hangup(&pico_port);
}
static int pico_tty_write(struct tty_struct *tty, const unsigned char *buf, int n)
{
	unsigned long flags;
	unsigned sent;
	if (n <= 0)
		return 0;
	spin_lock_irqsave(&pico_lock, flags);
	sent = pico_usb_write(buf, n);
	pico_usb_poll();
	spin_unlock_irqrestore(&pico_lock, flags);
	return sent;
}
static int pico_tty_room(struct tty_struct *tty)
{
	unsigned long flags;
	unsigned room;
	spin_lock_irqsave(&pico_lock, flags);
	room = pico_usb_write_room();
	spin_unlock_irqrestore(&pico_lock, flags);
	return room;
}
static int pico_tty_queued(struct tty_struct *tty)
{
	unsigned long flags;
	unsigned queued;
	spin_lock_irqsave(&pico_lock, flags);
	queued = pico_usb_queued();
	spin_unlock_irqrestore(&pico_lock, flags);
	return queued;
}
static const struct tty_operations pico_tty_ops = {
	.install = pico_tty_install,
	.open = pico_tty_open,
	.close = pico_tty_close,
	.hangup = pico_tty_hangup,
	.write = pico_tty_write,
	.write_room = pico_tty_room,
	.chars_in_buffer = pico_tty_queued,
};

#ifdef CONFIG_PROC_FS
static int pico_adc_show(struct seq_file *file, void *data)
{
	static const unsigned int channel[] = {0,1,2,4};
	static const char *const name[] = {"adc0","adc1","adc2","temperature_raw"};
	unsigned int i;

	mutex_lock(&pico_adc_lock);
	for (i = 0; i < ARRAY_SIZE(channel); ++i)
		seq_printf(file, "%s %d\n", name[i], pico_adc_read(channel[i]));
	mutex_unlock(&pico_adc_lock);
	return 0;
}
static int pico_adc_open(struct inode *inode, struct file *file)
{
	return single_open(file, pico_adc_show, NULL);
}
static const struct file_operations pico_adc_fops = {
	.open = pico_adc_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};
#endif

#if defined(CONFIG_RP2040_NATIVE_EXPERIMENTAL) && \
    !defined(CONFIG_SYSFS) && !defined(CONFIG_DEVTMPFS) && \
    !defined(CONFIG_SERIAL_CORE) && !defined(CONFIG_VT) && \
    !defined(CONFIG_UNIX98_PTYS) && !defined(CONFIG_LEGACY_PTYS) && \
    !defined(CONFIG_TTY_PRINTK)
#define RP2040_STATIC_TTY_ONLY
#endif

static int __init pico_tty_init(void)
{
	static const struct tty_port_operations port_ops = {};
	struct tty_driver *driver;
	unsigned long flags = TTY_DRIVER_REAL_RAW | TTY_DRIVER_RESET_TERMIOS;
	int err;

	if (!pico_present)
		return 0;
#ifdef RP2040_STATIC_TTY_ONLY
	/* Direct cdev registration, without an invisible class device.
	 * pico_tty_install explicitly installs the dedicated tty_port.
	 */
	flags |= TTY_DRIVER_DYNAMIC_DEV | TTY_DRIVER_DYNAMIC_ALLOC;
#endif
	driver = tty_alloc_driver(1, flags);
	if (IS_ERR(driver))
		return PTR_ERR(driver);
	driver->driver_name = "rp2040-cdc";
	driver->name = "ttyPICO";
	driver->type = TTY_DRIVER_TYPE_SERIAL;
	driver->subtype = SERIAL_TYPE_NORMAL;
	driver->init_termios = tty_std_termios;
	driver->init_termios.c_cflag = B115200 | CS8 | CREAD | CLOCAL;
	tty_set_operations(driver, &pico_tty_ops);
	tty_port_init(&pico_port);
	pico_port.ops = &port_ops;
#ifndef RP2040_STATIC_TTY_ONLY
	tty_port_link_device(&pico_port, driver, 0);
#endif
	err = tty_register_driver(driver);
	if (err) {
		tty_port_destroy(&pico_port);
		put_tty_driver(driver);
		return err;
	}
	pico_driver = driver;
	setup_timer(&pico_timer, pico_service, 0);
	mod_timer(&pico_timer, jiffies + 1);
#ifdef CONFIG_PROC_FS
	if (!proc_create("pico_adc", 0400, NULL, &pico_adc_fops))
		pr_warn("rp2040: could not create /proc/pico_adc\n");
#endif
	return 0;
}
device_initcall(pico_tty_init);
