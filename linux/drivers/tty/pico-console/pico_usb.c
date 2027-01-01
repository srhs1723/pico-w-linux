/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Polling full-speed RP2040 USB CDC ACM device. See RP2040 datasheet §4.1. */
#include "pico_hal.h"
#include "rp2040_hal_mmio.h"

typedef unsigned char u8;
typedef unsigned short u16;
#define REG(x)       (PICO_USB_BASE + (x))
#define DEV_ADDR     REG(0x00u)
#define MAIN_CTRL    REG(0x40u)
#define SOF_RD       REG(0x48u)
#define SIE_CTRL     REG(0x4cu)
#define SIE_STATUS   REG(0x50u)
#define BUFF_STATUS  REG(0x58u)
#define EP_ABORT     REG(0x60u)
#define ABORT_DONE   REG(0x64u)
#define STALL_ARM    REG(0x68u)
#define MUXING       REG(0x74u)
#define POWER        REG(0x78u)
#define INTR         REG(0x8cu)
#define INTE         REG(0x90u)

#define I_STATUS    (1u << 4)
#define I_RESET     (1u << 12)
#define I_SETUP     (1u << 16)
#define I_SOF       (1u << 17)
#define SIE_RESET   (1u << 19)
#define SIE_SETUP   (1u << 17)
#define SIE_ONEBUF  (1u << 29)
#define SIE_PULLUP  (1u << 16)
#define SIE_ERRORS  0x8f000000u
#define BC_LEN      0x3ffu
#define BC_AVAIL    0x0400u
#define BC_STALL    0x0800u
#define BC_SEL      0x1000u
#define BC_DATA1    0x2000u
#define BC_LAST     0x4000u
#define BC_FULL     0x8000u
#define EC_ENABLED  0x80000000u
#define EC_IRQ_BUF  0x20000000u
#define EP0_IN      0u
#define EP0_OUT     1u
#define EP_NOTIFY   2u  /* EP1 IN 0x81 */
#define EP_TX       4u  /* EP2 IN 0x82 */
#define EP_RX       5u  /* EP2 OUT 0x02 */
#define EP0_OFFSET  0x100u
#define notify_ram  0x180u
#define tx_ram      0x1c0u
#define rx_ram      0x200u
#define BCTRL(ep)   (PICO_USB_DPRAM + 0x80u + ((ep) << 2))
#define ECTRL(ep)   (PICO_USB_DPRAM + ((ep) << 2))
#define TX_CAP      512u
#define TX_MASK     (TX_CAP-1u)
#define PACKET      64u

/* Same public development-console defaults as Pico SDK RP2040 stdio CDC.
 * Set VID/PID to your assigned pair for any production/distributed firmware.
 */
#ifndef PICO_USB_VID
#define PICO_USB_VID 0x2e8au
#endif
#ifndef PICO_USB_PID
#define PICO_USB_PID 0x000au
#endif
#define LE16(x) ((x) & 255u), (((x) >> 8) & 255u)

static const u8 dev_desc[] = {
    18, 1, LE16(0x0200), 0xef, 2, 1, PACKET,
    LE16(PICO_USB_VID), LE16(PICO_USB_PID), LE16(0x0100), 1, 2, 0, 1,
};
static const u8 config_desc[] = {
    9, 2, LE16(75), 2, 1, 0, 0x80, 50,
    8, 11, 0, 2, 2, 2, 1, 0,             /* CDC ACM function association */
    9, 4, 0, 0, 1, 2, 2, 1, 0,          /* communications interface */
    5, 0x24, 0, LE16(0x0110),             /* CDC header */
    5, 0x24, 1, 0, 1,                    /* call management */
    4, 0x24, 2, 2,                       /* ACM line controls/notify */
    5, 0x24, 6, 0, 1,                    /* CDC union */
    7, 5, 0x81, 3, LE16(16), 16,
    9, 4, 1, 0, 2, 0x0a, 0, 0, 0,       /* data interface */
    7, 5, 0x02, 2, LE16(PACKET), 0,
    7, 5, 0x82, 2, LE16(PACKET), 0,
};
_Static_assert(sizeof(dev_desc) == 18u, "bad USB device descriptor");
_Static_assert(sizeof(config_desc) == 75u, "bad USB config descriptor");
static const char manufacturer[] = "Planetesimals";
static const char product[] = "Pico W RP2040 CDC Console";
static const u8 def_line[] = { 0x00, 0xc2, 0x01, 0x00, 0, 0, 8 };
static const u8 lang_en[] = {4, 3, 0x09, 0x04};

enum ctl_stage {
    WAIT_SETUP, DATA_IN, STATUS_OUT, LINE_OUT, STATUS_IN,
    SET_ADDRESS, SET_CONFIGURATION, SET_LINE_STATE,
};

static struct usb_state {
    u8 tx[TX_CAP];
    u8 ctrl_reply[PACKET];
    u8 line[7];
    const u8 *ctrl_src;
    unsigned sof;
    u16 tx_head, tx_tail, ctrl_rem, pending;
    u8 state, cfg, line_state, ctrl_pid, ctrl_zlp;
    u8 active, have_sof, rx_pid, tx_pid, notify_pid;
    u8 rx_len, rx_pos, tx_flight, notify_busy, notify_pending;
    u8 halted;
} usb;

static void to_dpram(unsigned offset, const u8 *source, unsigned count)
{
    volatile u8 *dest = pico_dpram(offset);
    for (unsigned i = 0; i < count; ++i) dest[i] = source[i];
}

static void arm(unsigned ep, unsigned count, unsigned pid)
{
    unsigned ctrl = BC_SEL | count | (pid ? BC_DATA1 : 0u);
    if (!(ep & 1u)) ctrl |= BC_FULL | BC_LAST;
    /* RP2040 §4.1.2.5.1: stage payload metadata before handing to controller.
     * Give the RAM arbitration logic ≥12 cycles for CPU/peripheral handoff.
     */
    pico_store(BCTRL(ep), ctrl);
#ifndef PICO_HAL_HOST_TEST
    __asm__ volatile(".rept 12\n\tnop\n\t.endr" : : : "memory");
#endif
    pico_store(BCTRL(ep), ctrl | BC_AVAIL);
}

static void arm_rx(void)
{
    if (!usb.cfg || (usb.halted & (1u << EP_RX))) return;
    arm(EP_RX, PACKET, usb.rx_pid);
    usb.rx_pid ^= 1u;
}

static void clear_control(void)
{
    unsigned ab = 0;
    /* Silicon erratum E2 makes EP_ABORT unsafe before B2. */
    if ((pico_read(PICO_SYSINFO) >> 28) >= 2u) {
        if (pico_read(BCTRL(EP0_IN)) & BC_AVAIL) ab |= 1u << EP0_IN;
        if (pico_read(BCTRL(EP0_OUT)) & BC_AVAIL) ab |= 1u << EP0_OUT;
        if (ab) {
            pico_set(EP_ABORT, ab);
            (void)pico_wait(ABORT_DONE, ab);
        }
    }
    pico_store(BCTRL(EP0_IN), BC_SEL | BC_DATA1);
    pico_store(BCTRL(EP0_OUT), BC_SEL | BC_DATA1);
    if (ab) {
        pico_clear(ABORT_DONE, ab);
        pico_clear(EP_ABORT, ab);
    }
    usb.state = WAIT_SETUP;
    usb.ctrl_pid = 1;
    usb.ctrl_zlp = 0;
}

static void set_cfg(unsigned value)
{
    usb.cfg = usb.line_state = usb.tx_flight = usb.halted = 0;
    usb.notify_busy = usb.notify_pending = 0;
    usb.rx_pos = usb.rx_len = usb.rx_pid = usb.tx_pid = usb.notify_pid = 0;
    pico_store(ECTRL(EP_NOTIFY), 0);
    pico_store(ECTRL(EP_TX), 0);
    pico_store(ECTRL(EP_RX), 0);
    pico_store(BCTRL(EP_NOTIFY), BC_SEL);
    pico_store(BCTRL(EP_TX), BC_SEL);
    pico_store(BCTRL(EP_RX), BC_SEL);
    pico_clear(BUFF_STATUS, (1u << EP_NOTIFY) | (1u << EP_TX) | (1u << EP_RX));
    if (!value) return;
    usb.cfg = 1;
    pico_store(ECTRL(EP_NOTIFY), EC_ENABLED | EC_IRQ_BUF | (3u << 26) | notify_ram);
    pico_store(ECTRL(EP_TX), EC_ENABLED | EC_IRQ_BUF | (2u << 26) | tx_ram);
    pico_store(ECTRL(EP_RX), EC_ENABLED | EC_IRQ_BUF | (2u << 26) | rx_ram);
    arm_rx();
}

static void reset_bus(void)
{
    pico_store(DEV_ADDR, 0);
    pico_clear(BUFF_STATUS, 0xffffffffu);
    usb.have_sof = 0;
    clear_control();
    set_cfg(0);
    for (unsigned i = 0; i < sizeof(def_line); ++i) usb.line[i] = def_line[i];
}

static void control_stall(unsigned in)
{
    unsigned ep = in ? EP0_IN : EP0_OUT;
    usb.state = WAIT_SETUP;
    pico_set(STALL_ARM, 1u << ep);
    pico_store(BCTRL(ep), BC_STALL);
}

static void control_ack(unsigned state, unsigned pending)
{
    usb.state = state;
    usb.pending = (u16)pending;
    arm(EP0_IN, 0, 1);
}

static void control_next(void)
{
    unsigned n = usb.ctrl_rem;
    if (!n && !usb.ctrl_zlp) {
        usb.state = STATUS_OUT;
        arm(EP0_OUT, 0, 1);
        return;
    }
    if (n > PACKET) n = PACKET;
    if (n == 0) usb.ctrl_zlp = 0;
    else {
        to_dpram(EP0_OFFSET, usb.ctrl_src, n);
        usb.ctrl_src += n;
        usb.ctrl_rem -= (u16)n;
    }
    arm(EP0_IN, n, usb.ctrl_pid);
    usb.ctrl_pid ^= 1u;
}

static void control_reply(const u8 *desc, unsigned count, unsigned limit)
{
    usb.ctrl_src = desc;
    usb.ctrl_rem = (u16)(count < limit ? count : limit);
    usb.ctrl_zlp = (u8)(count < limit && (count & (PACKET-1u)) == 0u);
    usb.state = DATA_IN;
    control_next();
}

static int endpoint_index(unsigned addr)
{
    switch (addr) {
    case 0x00: return EP0_OUT;
    case 0x80: return EP0_IN;
    case 0x81: return usb.cfg ? (int)EP_NOTIFY : -1;
    case 0x02: return usb.cfg ? (int)EP_RX : -1;
    case 0x82: return usb.cfg ? (int)EP_TX : -1;
    default: return -1;
    }
}

static void get_descriptor(unsigned value, unsigned index, unsigned limit)
{
    unsigned type = value >> 8, id = value & 255u;
    if (type == 1u && !id && !index)
        return control_reply(dev_desc, sizeof(dev_desc), limit);
    if (type == 2u && !id && !index)
        return control_reply(config_desc, sizeof(config_desc), limit);
    if (type == 3u) {
        if (!id) return control_reply(lang_en, sizeof(lang_en), limit);
        const char *str = id == 1u ? manufacturer : id == 2u ? product : (const char *)0;
        if (str && index == 0x0409u) {
            unsigned i = 0;
            for (; str[i] && i < 31; ++i) {
                usb.ctrl_reply[2u + i*2u] = (u8)str[i];
                usb.ctrl_reply[3u + i*2u] = 0;
            }
            usb.ctrl_reply[0] = (u8)(2u + i*2u);
            usb.ctrl_reply[1] = 3;
            return control_reply(usb.ctrl_reply, usb.ctrl_reply[0], limit);
        }
    }
    /* High speed/qualifier and unadvertised features are not supported. */
    control_stall(1);
}

static void setup(void)
{
    unsigned first = pico_read(PICO_USB_DPRAM);
    unsigned second = pico_read(PICO_USB_DPRAM + 4u);
    unsigned type = first & 255u, req = (first >> 8) & 255u;
    unsigned value = first >> 16, index = second & 65535u, limit = second >> 16;
    clear_control();

    if (type == 0x80u) {
        if (req == 6u) return get_descriptor(value, index, limit);
        if (index == 0 && value == 0 && req == 8u && limit == 1u) {
            usb.ctrl_reply[0] = usb.cfg;
            return control_reply(usb.ctrl_reply, 1, limit);
        }
    } else if (type == 0x00u && index == 0 && limit == 0) {
        if (req == 5u && value <= 127u && !usb.cfg)
            return control_ack(SET_ADDRESS, value);
        if (req == 9u && value <= 1u)
            return control_ack(SET_CONFIGURATION, value);
    } else if (type == 0x81u && index < 2u && usb.cfg &&
               req == 10u && value == 0 && limit == 1u) {
        usb.ctrl_reply[0] = 0; /* Both interfaces have one alternate setting. */
        return control_reply(usb.ctrl_reply, 1, limit);
    } else if (type == 0x01u && usb.cfg && req == 11u &&
               index < 2u && value == 0u && limit == 0u) {
        return control_ack(STATUS_IN, 0);
    } else if (type == 0xa1u && usb.cfg && index == 0 &&
               req == 0x21u && value == 0 && limit == 7) {
        return control_reply(usb.line, sizeof(usb.line), limit);
    } else if (type == 0x21u && usb.cfg && index == 0) {
        if (req == 0x20u && value == 0 && limit == 7) {
            usb.state = LINE_OUT;
            arm(EP0_OUT, 7, 1);
            return;
        }
        if (req == 0x22u && limit == 0)
            return control_ack(SET_LINE_STATE, value & 3u);
        if (req == 0x23u && limit == 0)
            return control_ack(STATUS_IN, 0); /* USB BREAK has no physical UART. */
    }

    /* GET_STATUS: bus powered, no remote wake, optional endpoint halt. */
    if (req == 0 && value == 0 && limit == 2) {
        int endpoint = type == 0x82u ? endpoint_index(index) : -1;
        if ((type == 0x80u && index == 0) ||
            (type == 0x81u && index < 2u && usb.cfg) || endpoint >= 0) {
            usb.ctrl_reply[0] = endpoint >= 0 && (usb.halted & (1u << endpoint)) ? 1 : 0;
            usb.ctrl_reply[1] = 0;
            return control_reply(usb.ctrl_reply, 2, limit);
        }
    }
    if (type == 0x02u && value == 0 && limit == 0 && (req == 1u || req == 3u)) {
        int ep = endpoint_index(index);
        if (ep >= (int)EP_NOTIFY) {
            if (req == 3u) {
                usb.halted |= (u8)(1u << ep);
                pico_store(BCTRL((unsigned)ep), BC_STALL);
            } else {
                usb.halted &= (u8)~(1u << ep);
                pico_store(BCTRL((unsigned)ep), BC_SEL);
                if (ep == (int)EP_RX) {
                    usb.rx_pid = usb.rx_pos = usb.rx_len = 0;
                    arm_rx();
                } else if (ep == (int)EP_TX) {
                    usb.tx_pid = usb.tx_flight = 0;
                } else {
                    usb.notify_pid = usb.notify_busy = 0;
                }
            }
            return control_ack(STATUS_IN, 0);
        }
    }
    /* An OUT setup with no data stage has an IN status transaction. */
    control_stall((type & 0x80u) != 0 || limit == 0);
}

static void notify_host(void)
{
    if (!usb.cfg || !usb.notify_pending || usb.notify_busy ||
        (usb.halted & (1u << EP_NOTIFY))) return;
    static const u8 packet[10] = { 0xa1, 0x20, 0, 0, 0, 0, 2, 0, 0, 0 };
    /* DSR and DCD follow the terminal DTR signal. */
    to_dpram(notify_ram, packet, sizeof(packet));
    if (usb.line_state & 1u) pico_dpram(notify_ram)[8] = 3;
    usb.notify_pending = 0;
    usb.notify_busy = 1;
    arm(EP_NOTIFY, sizeof(packet), usb.notify_pid);
    usb.notify_pid ^= 1u;
}

static void ep_done(unsigned ep)
{
    if (ep == EP0_IN) {
        switch (usb.state) {
        case DATA_IN: control_next(); return;
        case SET_ADDRESS: pico_store(DEV_ADDR, usb.pending); break;
        case SET_CONFIGURATION: set_cfg(usb.pending); break;
        case SET_LINE_STATE:
            usb.line_state = (u8)usb.pending;
            usb.notify_pending = 1;
            break;
        case STATUS_IN: break;
        default: return;
        }
        usb.state = WAIT_SETUP;
    } else if (ep == EP0_OUT) {
        if (usb.state == LINE_OUT) {
            if ((pico_read(BCTRL(EP0_OUT)) & BC_LEN) != sizeof(usb.line))
                return control_stall(1);
            volatile u8 *src = pico_dpram(EP0_OFFSET);
            for (unsigned i = 0; i < sizeof(usb.line); ++i) usb.line[i] = src[i];
            control_ack(STATUS_IN, 0);
        } else if (usb.state == STATUS_OUT) {
            usb.state = WAIT_SETUP;
        }
    } else if (ep == EP_RX && usb.cfg) {
        unsigned n = pico_read(BCTRL(EP_RX)) & BC_LEN;
        usb.rx_pos = 0;
        usb.rx_len = (u8)(n <= PACKET ? n : 0);
        if (!usb.rx_len) arm_rx();
    } else if (ep == EP_TX) {
        usb.tx_tail = (u16)((usb.tx_tail + usb.tx_flight) & TX_MASK);
        usb.tx_flight = 0;
    } else if (ep == EP_NOTIFY) {
        usb.notify_busy = 0;
    }
}

static void flush_tx(void)
{
    unsigned count = (usb.tx_head - usb.tx_tail) & TX_MASK;
    if (!count || !pico_usb_connected() || usb.tx_flight ||
        (usb.halted & (1u << EP_TX))) return;

    /* Erratum E15: do not enable a new bulk-IN packet near end-of-frame.
     * Robust when serviced at sub-frame cadence and TIMER is at 1us/tick.
     * This is not a guarantee on all controller/hub/reset combinations.
     */
    unsigned offset = pico_read(PICO_TIMERAWL) - usb.sof;
    if (usb.have_sof && offset >= 750u && offset < 1000u) return;
    if (count > PACKET) count = PACKET;
    volatile u8 *p = pico_dpram(tx_ram);
    for (unsigned i = 0; i < count; ++i) p[i] = usb.tx[(usb.tx_tail+i) & TX_MASK];
    usb.tx_flight = (u8)count;
    arm(EP_TX, count, usb.tx_pid);
    usb.tx_pid ^= 1u;
}

void pico_usb_init(void)
{
    usb.active = 0;
    if (!(pico_read(PICO_CLOCKS + 0x54u) & CLOCK_ENABLE)) return;
    pico_set(PICO_RESETS, RESET_USBCTRL);
    pico_clear(PICO_RESETS, RESET_USBCTRL);
    if (!pico_wait(PICO_RESETS + 8u, RESET_USBCTRL)) return;
    for (unsigned i = 0; i < 0x240u; i += 4) pico_store(PICO_USB_DPRAM + i, 0);
    usb.tx_head = usb.tx_tail = 0;
    pico_store(INTE, 0); /* Use raw status polling; never assert the NVIC line. */
    pico_store(MUXING, 0x09u); /* Internal PHY and soft connect. */
    pico_store(POWER, 0x0cu);  /* No dedicated VBUS sense pin. */
    pico_store(MAIN_CTRL, 1);  /* Controller enabled in device mode. */
    pico_store(SIE_CTRL, SIE_ONEBUF);
    reset_bus();
    usb.active = 1;
    pico_set(SIE_CTRL, SIE_PULLUP);
}

void pico_usb_poll(void)
{
    if (!usb.active) return;
    /* Enough iterations for concurrent EP0 and data traffic without starving
     * an early kernel scheduler or console from a chatty host.
     */
    for (unsigned quota = 0; quota < 6u; ++quota) {
        unsigned status = pico_read(INTR) & (I_STATUS | I_RESET | I_SETUP | I_SOF);
        if (!status) break;
        if (status & I_RESET) {
            pico_clear(SIE_STATUS, SIE_RESET);
            reset_bus();
            /* A setup packet may have arrived immediately after reset. */
            continue;
        }
        if (status & I_SOF) {
            (void)pico_read(SOF_RD); /* Silences current DEV_SOF flag. */
            usb.sof = pico_read(PICO_TIMERAWL);
            usb.have_sof = 1;
        }
        if (status & I_STATUS) {
            unsigned done = pico_read(BUFF_STATUS) & 0x37u;
            for (unsigned ep = 0; done && ep <= EP_RX; ++ep) {
                unsigned bit = 1u << ep;
                if (!(done & bit)) continue;
                done &= ~bit;
                pico_clear(BUFF_STATUS, bit);
                ep_done(ep);
            }
        }
        if (status & I_SETUP) {
            pico_clear(SIE_STATUS, SIE_SETUP);
            setup();
        }
    }
    if (pico_read(SIE_STATUS) & SIE_ERRORS)
        pico_clear(SIE_STATUS, SIE_ERRORS);
    notify_host();
    flush_tx();
}

int pico_usb_configured(void) { return usb.active && usb.cfg; }
int pico_usb_connected(void) { return pico_usb_configured() && (usb.line_state & 1u); }

unsigned pico_usb_rx_pending(void)
{
    return usb.cfg ? (unsigned)(usb.rx_len - usb.rx_pos) : 0;
}

int pico_usb_getchar(void)
{
    if (!usb.cfg || usb.rx_pos == usb.rx_len) return -1;
    int byte = pico_dpram(rx_ram)[usb.rx_pos++];
    if (usb.rx_pos == usb.rx_len) { usb.rx_pos = usb.rx_len = 0; arm_rx(); }
    return byte;
}

unsigned pico_usb_write(const void *bytes, unsigned count)
{
    const u8 *p = bytes;
    unsigned room = (usb.tx_tail - usb.tx_head - 1u) & TX_MASK;
    if (count > room) count = room;
    for (unsigned i = 0; i < count; ++i)
        usb.tx[(usb.tx_head+i) & TX_MASK] = p[i];
    usb.tx_head = (u16)((usb.tx_head+count) & TX_MASK);
    return count;
}

/* Linux tty queue introspection; same core HAL as preboot. */
unsigned pico_usb_write_room(void)
{
    return (usb.tx_tail - usb.tx_head - 1u) & TX_MASK;
}
unsigned pico_usb_queued(void)
{
    return (usb.tx_head - usb.tx_tail) & TX_MASK;
}
