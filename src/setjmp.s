@ Minimal setjmp/longjmp for the bare-metal build (fpdoom's libc has none).
@ jmp_buf: sp, r4-r11, lr. VFP registers are not saved: umac only
@ longjmps out of a fatal error.

	.syntax unified
	.thumb
	.text

	.global setjmp
	.type setjmp, %function
	.thumb_func
setjmp:
	mov	r2, sp
	stmia	r0, {r2, r4-r11, lr}
	movs	r0, #0
	bx	lr

	.global longjmp
	.type longjmp, %function
	.thumb_func
longjmp:
	ldmia	r0, {r2, r4-r11, lr}
	mov	sp, r2
	movs	r0, r1
	it	eq
	moveq	r0, #1
	bx	lr
