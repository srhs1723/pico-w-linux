/* SPDX-License-Identifier: MIT */
ENTRY(_start)
SECTIONS {
    . = ORIGIN_ADDR;
    .payload : ALIGN(4) {
        KEEP(*(.text.start))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    }
    .bad_rw : { *(.data .data.*) *(.bss .bss.* COMMON) *(.got .got.*) *(.igot .igot.*) *(.plt .plt.*) *(.iplt .iplt.*) *(.dynamic .dynsym .dynstr) }
    ASSERT(SIZEOF(.bad_rw) == 0, "requires writable storage or GOT")
    /DISCARD/ : { *(.ARM.exidx* .ARM.extab* .eh_frame* .comment .note.*) }
}
