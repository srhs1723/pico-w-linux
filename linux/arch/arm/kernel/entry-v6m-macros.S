/* SPDX-License-Identifier: GPL-2.0-only */
/* ARMv6-M basic exception frame <-> Linux 4.4 pt_regs.
 * Upstream ARMv7-M register and stack contracts retained.
 * Requires the ARMv6-M 8-byte exception stack alignment convention.
 */

	.macro v6m_thread_info, low
	mov	\low, sp
	lsrs	\low, \low, #THREAD_SIZE_ORDER + PAGE_SHIFT
	lsls	\low, \low, #THREAD_SIZE_ORDER + PAGE_SHIFT
	.endm

	.macro v6m_restore_callee
	/* Thumb-1 STM/LDM only names low registers. */
	add	r1, sp, #S_R8
	ldmia	r1!, {r2-r5}
	mov	r8, r2
	mov	r9, r3
	mov	r10, r4
	mov	r11, r5
	add	r1, sp, #S_R4
	ldmia	r1!, {r4-r7}
	.endm

	.macro v7m_exception_entry
	cpsid	i
	/* Core stores EXC_RETURN in the live LR. Do not overwrite it. */
	mov	r0, lr
	movs	r1, #EXC_RET_STACK_MASK
	tst	r0, r1
	beq	.Lmsp\@
	mrs	r0, psp
	b	.Lautostack\@
.Lmsp\@:
	mov	r0, sp
.Lautostack\@:
	sub	sp, #S_FRAME_SIZE
	add	r1, sp, #S_R4
	stmia	r1!, {r4-r7}
	mov	r2, r8
	mov	r3, r9
	mov	r4, r10
	mov	r5, r11
	stmia	r1!, {r2-r5}

	/* Reload volatile registers from the exception stack, not tail-chain
	 * register contents. First four words are r0..r3. */
	ldmia	r0!, {r2-r5}
	mov	r1, sp
	stmia	r1!, {r2-r5}
	str	r2, [sp, #S_OLD_R0]

	/* Remaining four hardware words are IP, LR, PC, xPSR. */
	ldmia	r0!, {r2-r5}
	str	r2, [sp, #S_IP]
	str	r3, [sp, #S_LR]
	str	r4, [sp, #S_PC]
	str	r5, [sp, #S_PSR]
	lsls	r1, r5, #22		@ xPSR bit 9 -> N
	bpl	.Lunpad\@
	adds	r0, #4
.Lunpad\@:
	str	r0, [sp, #S_SP]
	/* Match upstream entry convention: SVC still sees r0-r7. */
	mov	r0, sp
	ldmia	r0, {r0-r7}
	.endm

	.macro v7m_exception_slow_exit ret_r0
	cpsid	i
	ldr	r1, [sp, #S_SP]
	ldr	r2, [sp, #S_PSR]
	movs	r3, #4
	tst	r1, r3
	beq	.Laligned\@
	subs	r1, #4
	movs	r3, #1
	lsls	r3, r3, #9
	orrs	r2, r3
	b	.Lnewframe\@
.Laligned\@:
	movs	r3, #1
	lsls	r3, r3, #9
	bics	r2, r3
.Lnewframe\@:
	subs	r1, #32
	str	r2, [r1, #28]
	ldr	r2, [sp, #S_PC]
	movs	r3, #1
	bics	r2, r3		@ Hardware-stacked PC has bit 0 clear.
	str	r2, [r1, #24]
	ldr	r2, [sp, #S_LR]
	str	r2, [r1, #20]
	ldr	r2, [sp, #S_IP]
	str	r2, [r1, #16]
	ldr	r2, [sp, #S_R3]
	str	r2, [r1, #12]
	ldr	r2, [sp, #S_R2]
	str	r2, [r1, #8]
	ldr	r2, [sp, #S_R1]
	str	r2, [r1, #4]
	.if	\ret_r0
	str	r0, [r1]
	.else
	ldr	r2, [sp, #S_R0]
	str	r2, [r1]
	.endif
	msr	psp, r1
	v6m_restore_callee
	add	sp, #S_FRAME_SIZE
	ldr	r0, =EXC_RET_THREADMODE_PROCESSSTACK
	cpsie	i
	bx	r0
	.endm
