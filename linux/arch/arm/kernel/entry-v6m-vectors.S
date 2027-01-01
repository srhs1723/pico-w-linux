/* SPDX-License-Identifier: GPL-2.0-only */
/* Cortex-M0+ exception and task switch bodies for Linux 4.4.302.
 * Uses NVIC dispatch from the upstream ARMv7M NOMMU implementation.
 */
	.text
	.thumb
	.p2align 2
	.thumb_func
__invalid_entry:
	v7m_exception_entry
#ifdef CONFIG_PRINTK
	ldr	r0, =strerr
	mrs	r1, ipsr
	mov	r2, lr
	bl	printk
#endif
	mov	r0, sp
	bl	show_regs
1:	b	1b
ENDPROC(__invalid_entry)

	.thumb_func
__irq_entry:
	v7m_exception_entry
	mrs	r0, ipsr
	movs	r1, #63		@ ARMv6-M VECTACTIVE is six bits.
	ands	r0, r1
	subs	r0, #16
	mov	r1, sp
	push	{r2, lr}	@ AAPCS SP alignment
	bl	nvic_handle_irq
	pop	{r2, r3}
	mov	lr, r3

	/* EXC_RETURN == ...fd: PendSV work for userspace (thread/PSP).
	 * ARMv6-M does not provide ARMv7-M ICSR.RETTOBASE. Returning to
	 * handler mode (nested IRQ) or MSP must consume the original frame.
	 */
	movs	r2, #12
	ands	r2, r3
	cmp	r2, #12
	bne	2f
	v6m_thread_info r1
	ldr	r2, [r1, #TI_FLAGS]
	ldr	r3, =_TIF_WORK_MASK
	tst	r2, r3
	beq	2f
	ldr	r1, =BASEADDR_V7M_SCB
	ldr	r0, =V7M_SCB_ICSR_PENDSVSET
	str	r0, [r1, #V7M_SCB_ICSR]
2:
	cpsid	i
	v6m_restore_callee
	add	sp, #S_FRAME_SIZE
	cpsie	i
	bx	lr
ENDPROC(__irq_entry)

	.thumb_func
__pendsv_entry:
	v7m_exception_entry
	/* PendSV is lowest priority; in the intended Linux mode every
	 * PendSV is raised from a return to Thread mode on PSP.
	 */
	ldr	r1, =BASEADDR_V7M_SCB
	ldr	r0, =V7M_SCB_ICSR_PENDSVCLR
	str	r0, [r1, #V7M_SCB_ICSR]
	v6m_thread_info r1
	mov	tsk, r1
	movs	r0, #0
	mov	why, r0
	ldr	r0, =ret_to_user
	bx	r0
ENDPROC(__pendsv_entry)

	.thumb_func
ENTRY(__switch_to)
	.fnstart
	.cantunwind
	adds	r1, #TI_CPU_SAVE
	stmia	r1!, {r4-r7}
	mov	r4, r8
	mov	r5, r9
	mov	r6, r10
	mov	r7, r11
	stmia	r1!, {r4-r7}
	mov	r3, sp
	str	r3, [r1]
	mov	r3, lr
	str	r3, [r1, #4]
	mov	r5, r0
	mov	r4, r2
	adds	r4, #TI_CPU_SAVE
	ldr	r0, =thread_notify_head
	movs	r1, #THREAD_NOTIFY_SWITCH
	bl	atomic_notifier_call_chain
	mov	r3, r4
	mov	r0, r5
	adds	r3, #16
	ldmia	r3!, {r4-r7}
	mov	r8, r4
	mov	r9, r5
	mov	r10, r6
	mov	r11, r7
	ldr	r1, [r3]
	ldr	r2, [r3, #4]
	subs	r3, #32
	ldmia	r3!, {r4-r7}
	mov	sp, r1
	bx	r2
	.fnend
ENDPROC(__switch_to)

	.ltorg
strerr: .asciz "\nUnhandled exception: IPSR = %08lx LR = %08lx\n"
