#include <linux/linkage.h>
#include <asm/assembler.h>
/*
 * Function: nommu_early_abort
 *
 * Params  : r2 = pt_regs
 *	   : r4 = aborted context pc
 *	   : r5 = aborted context psr
 *
 * Returns : r4 - r11, r13 preserved
 *
 * Note: There is no FSR/FAR on !CPU_CP15_MMU cores.
 *       Just fill zero into the registers.
 */
	.align	5
ENTRY(nommu_early_abort)
#if defined(CONFIG_RP2040_NATIVE_EXPERIMENTAL)
	/* Thumb-1 lacks non-flag-setting immediate MOV and long B. Preserve
	 * the caller's LR for this tail call; r3 is caller-saved. */
	movs	r0, #0
	movs	r1, #0
	ldr	r3, =do_DataAbort
	bx	r3
#else
	mov	r0, #0				@ clear r0, r1 (no FSR/FAR)
	mov	r1, #0
	b	do_DataAbort
#endif
ENDPROC(nommu_early_abort)
