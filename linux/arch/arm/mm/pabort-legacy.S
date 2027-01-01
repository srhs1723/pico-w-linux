#include <linux/linkage.h>
#include <asm/assembler.h>

/*
 * Function: legacy_pabort
 *
 * Params  : r2 = pt_regs
 *	   : r4 = address of aborted instruction
 *	   : r5 = psr for parent context
 *
 * Returns : r4 - r11, r13 preserved
 *
 * Purpose : obtain information about current prefetch abort.
 */

	.align	5
ENTRY(legacy_pabort)
	mov	r0, r4
#ifdef CONFIG_RP2040_NATIVE_EXPERIMENTAL
	movs	r1, #5
	ldr	r3, =do_PrefetchAbort
	bx	r3
#else
	mov	r1, #5
	b	do_PrefetchAbort
#endif
ENDPROC(legacy_pabort)
