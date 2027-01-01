/* SPDX-License-Identifier: MIT
 * RP2040 native Thumb-1 Linux handoff template. It can be bound only to a
 * real audited ARMv6-M kernel ELF/image at the matching XIP physical address.
 * Never flash the layout-only ELF: no kernel is contained in it.
 */
.syntax unified
.cpu cortex-m0plus
.thumb
.section .vectors,"a",%progbits
.balign 256
.global handoff_vectors
handoff_vectors:
.word __handoff_stack_top
.word linux_handoff
.rept 2
.word handoff_fault
.endr
.rept 7
.word 0
.endr
.word handoff_fault
.word 0
.word 0
.rept 34
.word handoff_fault
.endr

.section .text.linux_handoff,"ax",%progbits
.align 2
.global linux_handoff
.type linux_handoff,%function
.thumb_func
linux_handoff:
    cpsid i
    ldr r0, =handoff_vectors
    ldr r1, =0xe000ed08 /* VTOR */
    str r0,[r1]
    dsb
    isb
    bl board_clock_init
    cmp r0,#0
    bne handoff_fault
    bl board_uart_init
    cmp r0,#0
    bne handoff_fault
    /* Linux NOMMU DT convention: r0=0, r1=~0, r2=physical FDT pointer;
     * ARMv6-M has no ARM state, verified kernel entry must be Thumb. */
    movs r0,#0
    mvns r1,r0
    ldr r2, =__dtb_start
    ldr r3, =__linux_entry_thumb
    dsb
    isb
    bx r3
.size linux_handoff,.-linux_handoff

.section .text.handoff_fault,"ax",%progbits
.global handoff_fault
.type handoff_fault,%function
.thumb_func
handoff_fault:
    cpsid i
1:  wfi
    b 1b
.size handoff_fault,.-handoff_fault
