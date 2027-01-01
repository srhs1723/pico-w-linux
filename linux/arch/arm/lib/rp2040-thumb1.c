/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Thumb-1 runtime helpers for experimental UP RP2040 Linux.
 * Original implementation retaining Linux ARM EABI and raw MMIO contracts.
 * No MMU, SMP, network checksum or architecture-specific NEON support.
 */
#include <linux/types.h>
#include <linux/string.h>
#include <asm/delay.h>
#include <linux/jiffies.h>
#undef memset

extern void __div0(void);
extern unsigned long loops_per_jiffy;
extern void __loop_delay(unsigned long loops);

union halves64 {
	u64 value;
	struct { u32 lo, hi; } w;
};

static u64 packed64(u32 lo, u32 hi)
{
	union halves64 x;
	x.w.lo = lo;
	x.w.hi = hi;
	return x.value;
}

static u64 unsigned_divmod32(u32 n, u32 d)
{
	u32 q = 0, r = 0, i;
	if (!d) {
		__div0();
		return packed64(0, n);
	}
	for (i = 0; i < 32; i++) {
		u32 carry = r >> 31;
		r = (r << 1) | (n >> 31);
		n <<= 1;
		q <<= 1;
		if (carry || r >= d) {
			r -= d;
			q |= 1;
		}
	}
	return packed64(q, r);
}

/* AAPCS32 __aeabi_*divmod returns quotient r0, remainder r1. A 64-bit
 * C scalar is exactly that two-register little-endian result. */
u64 __aeabi_uidivmod(u32 n, u32 d) { return unsigned_divmod32(n, d); }
u32 __aeabi_uidiv(u32 n, u32 d)
{
	union halves64 x;
	x.value = unsigned_divmod32(n, d);
	return x.w.lo;
}
u32 __udivsi3(u32 n, u32 d) __attribute__((alias("__aeabi_uidiv")));
u32 __umodsi3(u32 n, u32 d)
{
	union halves64 x;
	x.value = unsigned_divmod32(n, d);
	return x.w.hi;
}

u64 __aeabi_idivmod(s32 n, s32 d)
{
	union halves64 x;
	u32 a = (u32)n, b = (u32)d;
	if (n < 0)
		a = 0U - a;
	if (d < 0)
		b = 0U - b;
	x.value = unsigned_divmod32(a, b);
	if ((n < 0) != (d < 0))
		x.w.lo = 0U - x.w.lo;
	if (n < 0)
		x.w.hi = 0U - x.w.hi;
	return x.value;
}
s32 __aeabi_idiv(s32 n, s32 d)
{
	union halves64 x;
	x.value = __aeabi_idivmod(n, d);
	return (s32)x.w.lo;
}
s32 __divsi3(s32 n, s32 d) __attribute__((alias("__aeabi_idiv")));
s32 __modsi3(s32 n, s32 d)
{
	union halves64 x;
	x.value = __aeabi_idivmod(n, d);
	return (s32)x.w.hi;
}

static int cmp64(union halves64 a, union halves64 b)
{
	if (a.w.hi != b.w.hi)
		return a.w.hi < b.w.hi ? -1 : 1;
	if (a.w.lo != b.w.lo)
		return a.w.lo < b.w.lo ? -1 : 1;
	return 0;
}
int __aeabi_ulcmp(u64 a, u64 b)
{
	union halves64 x, y;
	x.value = a; y.value = b;
	return cmp64(x, y);
}
int __ucmpdi2(u64 a, u64 b) { return __aeabi_ulcmp(a, b) + 1; }
int __aeabi_lcmp(s64 a, s64 b)
{
	union halves64 x, y;
	x.value = (u64)a; y.value = (u64)b;
	if ((s32)x.w.hi != (s32)y.w.hi)
		return (s32)x.w.hi < (s32)y.w.hi ? -1 : 1;
	if (x.w.lo != y.w.lo)
		return x.w.lo < y.w.lo ? -1 : 1;
	return 0;
}

u64 __aeabi_llsl(u64 n, int s)
{
	union halves64 x;
	x.value = n;
	if (s <= 0) return n;
	if (s >= 64) return 0;
	if (s >= 32) return packed64(0, x.w.lo << (s - 32));
	return packed64(x.w.lo << s, (x.w.hi << s) | (x.w.lo >> (32 - s)));
}
u64 __ashldi3(u64 n, int s) __attribute__((alias("__aeabi_llsl")));

u64 __aeabi_llsr(u64 n, int s)
{
	union halves64 x;
	x.value = n;
	if (s <= 0) return n;
	if (s >= 64) return 0;
	if (s >= 32) return packed64(x.w.hi >> (s - 32), 0);
	return packed64((x.w.lo >> s) | (x.w.hi << (32 - s)), x.w.hi >> s);
}
u64 __lshrdi3(u64 n, int s) __attribute__((alias("__aeabi_llsr")));

s64 __aeabi_lasr(s64 n, int s)
{
	union halves64 x;
	u32 sign;
	x.value = (u64)n;
	sign = (s32)x.w.hi < 0 ? ~0U : 0;
	if (s <= 0) return n;
	if (s >= 64) return (s64)packed64(sign, sign);
	if (s >= 32) return (s64)packed64((s32)x.w.hi >> (s - 32), sign);
	return (s64)packed64((x.w.lo >> s) | (x.w.hi << (32 - s)), (s32)x.w.hi >> s);
}
s64 __ashrdi3(s64 n, int s) __attribute__((alias("__aeabi_lasr")));

/* Cortex-M0+ has a 32-bit multiply but no UMULL. Four halfword
 * products form the low×low doubleword; cross products add its high word. */
u64 __aeabi_lmul(u64 a, u64 b)
{
	union halves64 x, y;
	u32 x0, x1, y0, y1, w0, w1, w2, t, lo, hi;
	x.value = a; y.value = b;
	x0 = x.w.lo & 0xffffU; x1 = x.w.lo >> 16;
	y0 = y.w.lo & 0xffffU; y1 = y.w.lo >> 16;
	w0 = x0 * y0;
	t = x1 * y0 + (w0 >> 16);
	w1 = t & 0xffffU; w2 = t >> 16;
	w1 += x0 * y1;
	lo = (w1 << 16) | (w0 & 0xffffU);
	hi = x1 * y1 + w2 + (w1 >> 16);
	hi += x.w.hi * y.w.lo + x.w.lo * y.w.hi;
	return packed64(lo, hi);
}
u64 __muldi3(u64 a, u64 b) __attribute__((alias("__aeabi_lmul")));

u32 __bswapsi2(u32 a) { return __builtin_bswap32(a); }
u64 __bswapdi2(u64 a)
{
	union halves64 x;
	x.value = a;
	return packed64(__builtin_bswap32(x.w.hi), __builtin_bswap32(x.w.lo));
}
int __clzsi2(u32 n)
{
	int i = 0;
	if (!n) return 32;
	while (!(n & 0x80000000U)) { i++; n <<= 1; }
	return i;
}
int __ctzsi2(u32 n)
{
	int i = 0;
	if (!n) return 32;
	while (!(n & 1U)) { i++; n >>= 1; }
	return i;
}

static union halves64 neg64(union halves64 x)
{
	x.w.lo = 0U - x.w.lo;
	x.w.hi = ~x.w.hi + (x.w.lo == 0);
	return x;
}

/* Assembly wrappers marshal the AAPCS special 4-register divmod result.
 * Avoid all 64-bit division/multiplication operators here. */
static void divide64(union halves64 n, union halves64 d,
		     union halves64 *q, union halves64 *r)
{
	u32 i;
	q->w.lo = q->w.hi = r->w.lo = r->w.hi = 0;
	if (!(d.w.lo | d.w.hi)) {
		__div0();
		*r = n;
		return;
	}
	for (i = 0; i < 64; i++) {
		u32 carry = r->w.hi >> 31;
		r->w.hi = (r->w.hi << 1) | (r->w.lo >> 31);
		r->w.lo = (r->w.lo << 1) | (n.w.hi >> 31);
		n.w.hi = (n.w.hi << 1) | (n.w.lo >> 31);
		n.w.lo <<= 1;
		q->w.hi = (q->w.hi << 1) | (q->w.lo >> 31);
		q->w.lo <<= 1;
		if (carry || cmp64(*r, d) >= 0) {
			u32 old = r->w.lo;
			r->w.lo -= d.w.lo;
			r->w.hi -= d.w.hi + (old < d.w.lo);
			q->w.lo |= 1;
		}
	}
}
void rp2040_udivmod64(u64 a, u64 b, u32 *out)
{
	union halves64 n, d, q, r;
	n.value = a; d.value = b;
	divide64(n, d, &q, &r);
	out[0] = q.w.lo; out[1] = q.w.hi;
	out[2] = r.w.lo; out[3] = r.w.hi;
}
void rp2040_sdivmod64(s64 a, s64 b, u32 *out)
{
	union halves64 n, d, q, r;
	int ns, ds;
	n.value = (u64)a; d.value = (u64)b;
	ns = (s32)n.w.hi < 0; ds = (s32)d.w.hi < 0;
	if (ns) n = neg64(n);
	if (ds) d = neg64(d);
	divide64(n, d, &q, &r);
	if (ns != ds) q = neg64(q);
	if (ns) r = neg64(r);
	out[0] = q.w.lo; out[1] = q.w.hi;
	out[2] = r.w.lo; out[3] = r.w.hi;
}

/* The ordinary memory/string routines are the upstream generic C
 * implementations (lib/string.c). Retain compiler EABI helper aliases. */
void __memzero(void *p, size_t n) { memset(p, 0, n); }
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) __attribute__((alias("__aeabi_memcpy")));
void __aeabi_memcpy8(void *d, const void *s, size_t n) __attribute__((alias("__aeabi_memcpy")));
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, size_t n) __attribute__((alias("__aeabi_memmove")));
void __aeabi_memmove8(void *d, const void *s, size_t n) __attribute__((alias("__aeabi_memmove")));
void __aeabi_memset(void *d, size_t n, int v) { memset(d, v, n); }
void __aeabi_memset4(void *d, size_t n, int v) __attribute__((alias("__aeabi_memset")));
void __aeabi_memset8(void *d, size_t n, int v) __attribute__((alias("__aeabi_memset")));
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) __attribute__((alias("__aeabi_memclr")));
void __aeabi_memclr8(void *d, size_t n) __attribute__((alias("__aeabi_memclr")));

/* Same calibrated-delay arithmetic as the upstream delay loop. */
void __loop_const_udelay(unsigned long xloops)
{
	unsigned long a = (xloops + 0x3fffUL) >> 14;
	unsigned long b = (loops_per_jiffy + 0x3ffUL) >> 10;
	__loop_delay((a * b + 0x3fUL) >> 6);
}
void __loop_udelay(unsigned long usecs) { __loop_const_udelay(usecs * UDELAY_MULT); }

/* Raw IO repeats hold the MMIO address fixed. Buffer may be unaligned;
 * RP2040 is little endian. Width of each actual MMIO access is preserved. */
void __raw_readsb(const volatile void *a, void *d, int n)
{
	u8 *p = d;
	while (n-- > 0) *p++ = *(const volatile u8 *)a;
}
void __raw_readsw(const volatile void *a, void *d, int n)
{
	u8 *p = d;
	while (n-- > 0) {
		u16 v = *(const volatile u16 *)a;
		*p++ = v; *p++ = v >> 8;
	}
}
void __raw_readsl(const volatile void *a, void *d, int n)
{
	u8 *p = d;
	while (n-- > 0) {
		u32 v = *(const volatile u32 *)a;
		*p++ = v; *p++ = v >> 8; *p++ = v >> 16; *p++ = v >> 24;
	}
}
void __raw_writesb(volatile void *a, const void *s, int n)
{
	const u8 *p = s;
	while (n-- > 0) *(volatile u8 *)a = *p++;
}
void __raw_writesw(volatile void *a, const void *s, int n)
{
	const u8 *p = s;
	while (n-- > 0) {
		*(volatile u16 *)a = (u16)p[0] | ((u16)p[1] << 8);
		p += 2;
	}
}
void __raw_writesl(volatile void *a, const void *s, int n)
{
	const u8 *p = s;
	while (n-- > 0) {
		*(volatile u32 *)a = (u32)p[0] | ((u32)p[1] << 8) |
			((u32)p[2] << 16) | ((u32)p[3] << 24);
		p += 4;
	}
}
void mmiocpy(void *d, const void *s, size_t n)
{
	volatile u8 *p = d;
	const volatile u8 *q = s;
	while (n--) *p++ = *q++;
}
void mmioset(void *d, unsigned int v, size_t n)
{
	volatile u8 *p = d;
	while (n--) *p++ = (u8)v;
}
