/* SPDX-License-Identifier: GPL-2.0-only */
/* Original Thumb-1 equivalent of the upstream generic partial checksum.
 * No unaligned halfword/word accesses: RP2040 is little-endian and v6-M
 * faults on unaligned wide accesses. IEEE one-complement end-around carry. */
#include <linux/types.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/errno.h>
#include <linux/export.h>

__wsum csum_partial(const void *buff, int len, __wsum seed)
{
	const u8 *p = buff;
	u32 sum = 0, old = (__force u32)seed;

	/* Each word is in native little-endian order. Fold the data portion
	 * to 16 bits exactly as upstream lib/checksum.c before adding seed.
	 * An odd final byte is zero-padded in the upper byte. */
	while (len >= 2) {
		sum += (u32)p[0] | ((u32)p[1] << 8);
		sum = (sum & 0xffffU) + (sum >> 16);
		p += 2;
		len -= 2;
	}
	if (len == 1)
		sum += *p;
	sum = (sum & 0xffffU) + (sum >> 16);
	sum = (sum & 0xffffU) + (sum >> 16);
	sum += old;
	if (sum < old)
		sum++;
	return (__force __wsum)sum;
}
EXPORT_SYMBOL(csum_partial);

__wsum csum_partial_copy_nocheck(const void *src, void *dst, int len, __wsum sum)
{
	if (len > 0)
		memcpy(dst, src, len);
	return csum_partial(dst, len, sum);
}
EXPORT_SYMBOL(csum_partial_copy_nocheck);

__wsum csum_partial_copy_from_user(const void __user *src, void *dst,
				  int len, __wsum sum, int *err_ptr)
{
	unsigned long missing = 0;
	if (len > 0)
		missing = copy_from_user(dst, src, len);
	if (missing) {
		/* Keep the upstream copy+checksum contract: zero any uncopied
		 * suffix and signal -EFAULT, then checksum destination bytes. */
		if (missing > (unsigned long)len)
			missing = len;
		memset((u8 *)dst + len - missing, 0, missing);
		*err_ptr = -EFAULT;
	} else {
		*err_ptr = 0;
	}
	return csum_partial(dst, len, sum);
}
EXPORT_SYMBOL(csum_partial_copy_from_user);
