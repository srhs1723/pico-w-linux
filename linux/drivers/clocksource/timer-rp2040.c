/* SPDX-License-Identifier: GPL-2.0-only
 * RP2040 1MHz timer clocksource and alarm0 clock-event driver,
 * original Linux v4.4.302 board-port contribution.
 * Early loader configures clk_ref and watchdog tick generator, releases
 * only TIMER reset. No hardware validation yet. CPU architecture port is
 * independent; merely compiling this driver does not boot Linux.
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/clocksource.h>
#include <linux/clockchips.h>
#include <linux/bitops.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>

#define RP_ALARM0 0x10
#define RP_ARMED  0x20
#define RP_RAWL   0x28
#define RP_INTR   0x34
#define RP_INTE   0x38
#define RP_INTS   0x40
#define RP_ALARM0_BIT BIT(0)
#define RP_TICK_HZ 1000000u

static void __iomem *rp_timer_base;
static void rp_disarm_alarm0(void)
{
    writel_relaxed(RP_ALARM0_BIT, rp_timer_base + RP_ARMED);
    writel_relaxed(RP_ALARM0_BIT, rp_timer_base + RP_INTR);
}
static int rp_shutdown(struct clock_event_device *evt)
{
    u32 en = readl_relaxed(rp_timer_base + RP_INTE);
    writel_relaxed(en & ~RP_ALARM0_BIT, rp_timer_base + RP_INTE);
    rp_disarm_alarm0();
    return 0;
}
static int rp_oneshot(struct clock_event_device *evt)
{
    u32 en;
    rp_disarm_alarm0();
    en = readl_relaxed(rp_timer_base + RP_INTE);
    writel_relaxed(en | RP_ALARM0_BIT, rp_timer_base + RP_INTE);
    return 0;
}
static int rp_set_next(unsigned long delta, struct clock_event_device *evt)
{
    u32 target;
    if (!delta || delta > 0x7ffffffful)
        return -ETIME;
    rp_disarm_alarm0();
    target = readl_relaxed(rp_timer_base + RP_RAWL) + (u32)delta;
    writel_relaxed(target, rp_timer_base + RP_ALARM0);
    /* Counter can pass the target while programming the alarm; do not
     * wait for 32-bit wraparound (up to ~71 minutes). */
    if ((s32)(target - readl_relaxed(rp_timer_base + RP_RAWL)) <= 0) {
        rp_disarm_alarm0();
        return -ETIME;
    }
    return 0;
}
static irqreturn_t rp_timer_irq(int irq, void *dev_id)
{
    struct clock_event_device *evt = dev_id;
    if (!(readl_relaxed(rp_timer_base + RP_INTS) & RP_ALARM0_BIT))
        return IRQ_NONE;
    writel_relaxed(RP_ALARM0_BIT, rp_timer_base + RP_INTR);
    evt->event_handler(evt);
    return IRQ_HANDLED;
}
static struct clock_event_device rp_event = {
    .name = "rp2040-oneshot",
    .rating = 250,
    .features = CLOCK_EVT_FEAT_ONESHOT,
    .set_next_event = rp_set_next,
    .set_state_shutdown = rp_shutdown,
    .set_state_oneshot = rp_oneshot,
    .set_state_oneshot_stopped = rp_shutdown,
    .tick_resume = rp_shutdown,
};
static void __init rp_timer_init(struct device_node *np)
{
    int irq, ret;
    u32 freq;
    if (of_property_read_u32(np, "clock-frequency", &freq) || freq != RP_TICK_HZ) {
        pr_err("RP2040 timer: expected 1MHz bootloader tick\n");
        return;
    }
    rp_timer_base = of_iomap(np, 0);
    if (!rp_timer_base)
        return;
    irq = irq_of_parse_and_map(np, 0);
    if (!irq)
        goto err_unmap;
    rp_shutdown(&rp_event);
    ret = request_irq(irq, rp_timer_irq, IRQF_TIMER, rp_event.name, &rp_event);
    if (ret)
        goto err_irq;
    rp_event.cpumask = cpumask_of(0);
    rp_event.irq = irq;
    ret = clocksource_mmio_init(rp_timer_base + RP_RAWL, "rp2040-timer",
        freq, 250, 32, clocksource_mmio_readl_up);
    if (ret)
        pr_warn("RP2040 timer clocksource registration failed: %d\n", ret);
    clockevents_config_and_register(&rp_event, freq, 16, 0x7ffffffful);
    return;
err_irq:
    irq_dispose_mapping(irq);
err_unmap:
    iounmap(rp_timer_base);
    rp_timer_base = NULL;
}
CLOCKSOURCE_OF_DECLARE(rp2040, "raspberrypi,rp2040-timer", rp_timer_init);
