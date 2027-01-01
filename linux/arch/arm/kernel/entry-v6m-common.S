/* SPDX-License-Identifier: GPL-2.0-only */
/* EABI-only Thumb-1 entry. The upstream syscall table/calls.S and
 * generic Linux syscall, scheduler and signal functions stay unchanged.
 */
#if !defined(CONFIG_AEABI) || defined(CONFIG_OABI_COMPAT) || \
    defined(CONFIG_TRACE_IRQFLAGS) || defined(CONFIG_CONTEXT_TRACKING) || \
    defined(CONFIG_ALIGNMENT_TRAP) || defined(CONFIG_NEED_RET_TO_USER)
#error "ARMv6-M prototype requires plain EABI and NOMMU, no old ABI or optional tracing hooks"
#endif

	.equ NR_syscalls,0
#define CALL(x) .equ NR_syscalls,NR_syscalls+1
#include "calls.S"
#undef CALL
.ifne NR_syscalls - __NR_syscalls
.error "__NR_syscalls is not equal to the size of the syscall table"
.endif

	.text
	.thumb
	.p2align 2
	.thumb_func
ENTRY(vector_swi)
	v7m_exception_entry
	v6m_thread_info r1
	mov	tsk, r1
	movs	r0, #1
	mov	why, r0
	enable_irq_notrace

.Lsys_start:
	add	r0, sp, #S_R4
	ldmia	r0!, {r4-r5}
	push	{r4-r5}		@ fifth/sixth EABI arguments
	mov	r0, tsk
	ldr	r1, [r0, #TI_FLAGS]
	ldr	r2, =_TIF_SYSCALL_WORK
	tst	r1, r2
	beq	.Ldispatch
	mov	r0, sp
	adds	r0, #S_OFF
	bl	syscall_trace_enter
	mov	r7, r0
	adds	r0, #1
	beq	.Ltrace_skipped
	/* Tracer may replace arguments 5 and 6 in struct pt_regs. */
	add	r0, sp, #S_OFF + S_R4
	ldmia	r0!, {r4-r5}
	str	r4, [sp]
	str	r5, [sp, #4]

.Ldispatch:
	ldr	r3, =NR_syscalls
	cmp	r7, r3
	bhs	.Lout_of_syscalls
	ldr	r3, =sys_call_table
	lsls	r2, r7, #2
	ldr	r3, [r3, r2]
	mov	r12, r3
	add	r3, sp, #S_OFF
	ldmia	r3, {r0-r3}
	blx	r12
	b	.Lsys_done
.Lout_of_syscalls:
	ldr	r2, =__ARM_NR_BASE - __NR_SYSCALL_BASE
	cmp	r7, r2
	blo	.Lunknown_syscall
	mov	r0, r7
	add	r1, sp, #S_OFF
	bl	arm_syscall
	b	.Lsys_done
.Lunknown_syscall:
	bl	sys_ni_syscall
.Lsys_done:
	add	sp, #S_OFF
	str	r0, [sp, #S_R0]
	disable_irq_notrace
	mov	r0, tsk
	ldr	r1, [r0, #TI_FLAGS]
	ldr	r2, =_TIF_SYSCALL_WORK
	tst	r1, r2
	beq	.Lret_recheck
	b	.Lnotify_trace
.Ltrace_skipped:
	add	sp, #S_OFF
.Lnotify_trace:
	enable_irq_notrace
	mov	r0, sp
	bl	syscall_trace_exit
	b	.Lret_slow
ENDPROC(vector_swi)

	.thumb_func
ENTRY(ret_to_user)
.Lret_slow:
	disable_irq_notrace
	.thumb_func
ENTRY(ret_to_user_from_irq)
.Lret_recheck:
	mov	r0, tsk
	ldr	r1, [r0, #TI_FLAGS]
	ldr	r2, =_TIF_WORK_MASK
	tst	r1, r2
	beq	.Lno_work
	mov	r0, sp
	mov	r2, why
	bl	do_work_pending
	cmp	r0, #0
	beq	.Lno_work
	bgt	.Lsys_start
	movs	r7, #(__NR_restart_syscall - __NR_SYSCALL_BASE)
	b	.Lsys_start
.Lno_work:
	v7m_exception_slow_exit ret_r0 = 0
ENDPROC(ret_to_user_from_irq)
ENDPROC(ret_to_user)

	.thumb_func
ENTRY(ret_from_fork)
	bl	schedule_tail
	cmp	r5, #0
	beq	1f
	mov	r0, r4
	blx	r5
1:
	v6m_thread_info r1
	mov	tsk, r1
	movs	r0, #0
	mov	why, r0
	b	.Lret_slow
ENDPROC(ret_from_fork)

	.thumb_func
sys_sigreturn_wrapper:
	add	r0, sp, #S_OFF
	movs	r1, #0
	mov	why, r1
	ldr	r1, =sys_sigreturn
	bx	r1
ENDPROC(sys_sigreturn_wrapper)

	.thumb_func
sys_rt_sigreturn_wrapper:
	add	r0, sp, #S_OFF
	movs	r1, #0
	mov	why, r1
	ldr	r1, =sys_rt_sigreturn
	bx	r1
ENDPROC(sys_rt_sigreturn_wrapper)

	.thumb_func
sys_statfs64_wrapper:
	cmp	r1, #88
	bne	1f
	movs	r1, #84
1:	ldr	r3, =sys_statfs64
	bx	r3
ENDPROC(sys_statfs64_wrapper)

	.thumb_func
sys_fstatfs64_wrapper:
	cmp	r1, #88
	bne	1f
	movs	r1, #84
1:	ldr	r3, =sys_fstatfs64
	bx	r3
ENDPROC(sys_fstatfs64_wrapper)

	.thumb_func
sys_mmap2:
#if PAGE_SHIFT > 12
	ldr	r3, =PGOFF_MASK
	tst	r5, r3
	bne	1f
	lsrs	r5, r5, #PAGE_SHIFT-12
#endif
	str	r5, [sp, #4]
	push	{r0}
	ldr	r0, =sys_mmap_pgoff
	mov	r12, r0
	pop	{r0}
	bx	r12
#if PAGE_SHIFT > 12
1:	movs	r0, #EINVAL
	negs	r0, r0
	bx	lr
#endif
ENDPROC(sys_mmap2)

	.ltorg
	.p2align 2
#define CALL(x) .long x
#define ABI(native, compat) native
#define OBSOLETE(syscall) sys_ni_syscall
	.type	sys_call_table, %object
ENTRY(sys_call_table)
#include "calls.S"
#undef ABI
#undef OBSOLETE
#undef CALL
