/* SPDX-License-Identifier: GPL-2.0-only */
/* Original Thumb-1 AAPCS helpers for RP2040 native Linux. */
.syntax unified
.arch armv6-m
.thumb
.text
.align 2

.global __loop_delay
.type __loop_delay,%function
.thumb_func
__loop_delay:
	cmp r0,#0
	beq 2f
1:	subs r0,#1
	bne 1b
2:	bx lr
.size __loop_delay,.-__loop_delay

/* void call_with_stack(void (*fn)(void *), void *arg, void *sp)
 * Preserve the exact upstream two-word old LR/old SP save layout. */
.global call_with_stack
.type call_with_stack,%function
.thumb_func
call_with_stack:
	mov r3,sp
	subs r2,#8
	str r3,[r2,#4]
	mov r3,lr
	str r3,[r2]
	mov sp,r2
	mov r3,r0
	mov r0,r1
	blx r3
	ldr r3,[sp]
	ldr r2,[sp,#4]
	mov sp,r2
	bx r3
.size call_with_stack,.-call_with_stack

/* AAPCS __aeabi_[lu]ldivmod: two 64-bit args r0-r3, returns quotient r0-r1
 * and remainder r2-r3. C helper writes four words to an aligned local buffer. */
.macro divmod64 name, worker
.global \name
.type \name,%function
.thumb_func
\name:
	push {r4,lr}
	sub sp,#24
	add r4,sp,#8
	str r4,[sp]
	bl \worker
	ldmia r4!,{r0-r3}
	add sp,#24
	pop {r4,pc}
.size \name,.-\name
.endm
divmod64 __aeabi_uldivmod, rp2040_udivmod64
divmod64 __aeabi_ldivmod, rp2040_sdivmod64
.section .note.GNU-stack,"",%progbits
