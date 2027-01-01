/* SPDX-License-Identifier: GPL-2.0 */
/* ARM EABI NOMMU bFLT logical image, r10 = first GOT word in RAM. */
ENTRY(_start)
SECTIONS
{
  . = 0;
  __flat_text_start = .;
  .text : ALIGN(4) {
    LONG(0); /* bFLT zero pointer is never relocated; no symbol at 0. */
    KEEP(*(.text.start .text.start.* .text._start))
    *(.text .text.* .gnu.linkonce.t.*)
    *(.init .fini .plt .iplt)
    . = ALIGN(4);
  }
  .rodata : ALIGN(4) {
    *(.rodata .rodata.* .gnu.linkonce.r.*)
    . = ALIGN(4);
  }
  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) }
  .ARM.exidx : {
    __exidx_start = .; *(.ARM.exidx* .gnu.linkonce.armexidx.*); __exidx_end = .;
  }
  . = ALIGN(4);
  _etext = .; etext = .;
  .data : ALIGN(8) {
    __flat_data_start = .;
    PROVIDE(_GLOBAL_OFFSET_TABLE_ = .);
    *(.got.plt) *(.got .got.*)
    . = ALIGN(4);
    __flat_got_end = .;
    LONG(0xffffffff); /* binfmt_flat's GOT terminator */
    *(.data.rel.ro .data.rel.ro.*)
    *(.data .data.* .gnu.linkonce.d.* .sdata .sdata.*)
    . = ALIGN(4);
    __preinit_array_start = .; KEEP(*(.preinit_array)); __preinit_array_end = .;
    __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)); __init_array_end = .;
    __fini_array_start = .; KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array)); __fini_array_end = .;
    KEEP(*(.ctors .ctors.* .dtors .dtors.*))
    . = ALIGN(4);
  }
  __flat_data_end = .; _edata = .; edata = .;
  .bss (NOLOAD) : ALIGN(4) {
    __bss_start = .;
    *(.bss .bss.* .gnu.linkonce.b.* .sbss .sbss.* COMMON)
    . = ALIGN(4);
  }
  __flat_bss_end = .; _end = .; end = .;
  /DISCARD/ : { *(.eh_frame* .comment .note.*) }
}
