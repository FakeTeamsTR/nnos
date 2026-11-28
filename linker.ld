ENTRY(start)

SECTIONS
{
	. = 0x1000;
	kernel_start = .;
	
	.text :
	{
		KEEP(*(.multiboot))
		*(.text*)
	}

	.rodata :
	{
		*(.rodata*)
	}
	
	.data :
	{
		*(.data*)
	}
	
	. = ALIGN(4096);
	.bss :
	{
		*(.bss*)
		*(COMMON)
	}

	. = ALIGN(4096);
	kernel_end = .;
}