/* SPDX-License-Identifier: GPL-2.0 */
#include <linux/kconfig.h>
    .section ".rodata.rp2040_xip_payload","a",%progbits
    .balign 4096, 0
    .global rp2040_xip_blob_start
rp2040_xip_blob_start:
    .incbin CONFIG_RP2040_XIPFS_PAYLOAD
    .global rp2040_xip_blob_end
rp2040_xip_blob_end:
    .balign 4096, 0
    .global rp2040_xip_blob_limit
rp2040_xip_blob_limit:
