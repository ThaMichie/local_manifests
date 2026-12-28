/* SPDX-License-Identifier: GPL-2.0-only */
/* Tegra210 SC7 entry code: runs on the BPMP from the start of IRAM (IRAM-A, 64 KiB). */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start)

SECTIONS
{
	. = 0x40000000;
	.text : {
		*(.text.start)
		*(.text .text.*)
		*(.rodata .rodata.*)
		*(.data .data.*)
		. = ALIGN(4);
	}
	__image_end = .;
	/* nothing may need zeroing: the kernel only copies the image */
	.bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) }
	ASSERT(SIZEOF(.bss) == 0, "the image must not use .bss")
	ASSERT(__image_end <= 0x40004000, "image too large for the kernel's loader")
	__stack_top = 0x40010000;

	/DISCARD/ : { *(.comment) *(.note*) *(.ARM.*) }
}
