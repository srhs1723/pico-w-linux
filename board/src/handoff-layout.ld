/* SPDX-License-Identifier: MIT
 * Layout-only linker template. No real kernel payload is present.
 * A future approved packer must validate exact native kernel ELF entry,
 * flash XIP load ranges and machine-code compatibility separately.
 */
MEMORY { STUB (rx) : ORIGIN = 0x10000000, LENGTH = 4K }
ENTRY(linux_handoff)
SECTIONS {
    .boot2 ORIGIN(STUB) : { KEEP(*(.boot2)) } > STUB
    .vectors 0x10000100 : { KEEP(*(.vectors)) } > STUB
    .text : ALIGN(4) { *(.text.linux_handoff) *(.text*) *(.rodata*) } > STUB
    .dtb : ALIGN(8) {
        __dtb_start = .; KEEP(*(.dtb)) __dtb_end = .;
    } > STUB
    .data : { *(.data*) } > STUB
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } > STUB
    /DISCARD/ : { *(.note*) *(.comment*) }
}
__handoff_stack_top = 0x20042000;
/* Placeholder to measure layout only; not a verified Linux entry. */
__linux_entry_thumb = 0x10001001;
ASSERT(SIZEOF(.boot2)==256,"invalid boot2 size")
ASSERT(ADDR(.vectors)==0x10000100,"bad boot ROM vector address")
ASSERT(__dtb_end<=0x10001000,"DTB/stub overlap intended kernel start")
ASSERT(SIZEOF(.data)==0 && SIZEOF(.bss)==0,"handoff must have no RAM static state")
