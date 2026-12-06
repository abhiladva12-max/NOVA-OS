/* Loaded at physical 1 MiB; everything after .boot runs in the higher half. */
ENTRY(_start)

KERNEL_VMA = 0xFFFFFFFF80000000;

SECTIONS
{
    . = 1M;

    .boot : { KEEP(*(.multiboot2)) *(.boot.text) }
    .boot.data ALIGN(4K) : { *(.boot.data) }
    .boot.bss ALIGN(4K) (NOLOAD) : { *(.boot.bss) }

    . = ALIGN(4K);
    . += KERNEL_VMA;

    .text ALIGN(4K) : AT(ADDR(.text) - KERNEL_VMA)
    {
        __text_start = .;
        *(.text .text.*)
    }
    .rodata ALIGN(4K) : AT(ADDR(.rodata) - KERNEL_VMA)
    {
        __rodata_start = .;
        *(.rodata .rodata.*)
    }
    .data ALIGN(4K) : AT(ADDR(.data) - KERNEL_VMA)
    {
        __data_start = .;
        *(.data .data.*)
    }
    .bss ALIGN(4K) : AT(ADDR(.bss) - KERNEL_VMA)
    {
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4K);
        __kernel_end = .;
    }

    /DISCARD/ : { *(.eh_frame) *(.note .note.*) *(.comment) }
}
