/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Tegra210 SC7 entry code for the BPMP (ARM7TDMI): start-up and the halt stub.
 *
 * The kernel copies the image to the start of IRAM, points the BPMP's reset
 * vector at it and releases the BPMP from reset.
 *
 * Image header (the kernel relies on these offsets):
 *   0x00  branch to the entry code
 *   0x04  branch to the halt stub
 *   0x08  magic "ESC7"
 *   0x0c  parameter: address of the boot test's marker page, or 0
 *   0x10  parameter: options, see sc7entry.c (0 = the normal sequence)
 */

	.arm
	.section .text.start, "ax"
	.global _start
_start:
	b	crt0
	b	halt_stub
	.ascii	"ESC7"
	.global sc7_marker_page
sc7_marker_page:
	.word	0
	.global sc7_options
sc7_options:
	.word	0

crt0:
	msr	cpsr_cxsf, #0xd3	/* SVC mode, IRQ and FIQ masked */
	ldr	sp, =__stack_top
	bl	sc7_entry_main
1:	b	1b

/*
 * Halts the BPMP for good. Position independent: the trusted firmware restarts
 * the BPMP at the address in PMC_SCRATCH39 when the SoC resumes, when IRAM is
 * empty again, so the kernel points that at this stub in its own copy of the
 * image in RAM.
 */
halt_stub:
	ldr	r2, sc7_marker_page	/* boot test: "the BPMP was restarted" */
	cmp	r2, #0
	ldrne	r3, =0x42504d52		/* "RMPB" */
	strne	r3, [r2, #32]
	ldr	r0, =0x60007004		/* FLOW_CTRL_HALT_COP_EVENTS */
	mov	r1, #0x40000000		/* stop, with no event to resume on */
	str	r1, [r0]
2:	b	2b
	.ltorg

/* void spin(uint32_t count): a short delay that doesn't need the timer */
	.global spin
	.type spin, %function
spin:
	subs	r0, r0, #1
	bgt	spin
	bx	lr
