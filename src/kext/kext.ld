/*
 * OS_5P kext payload layout.  Slot 0 of the kext window; one slot per image.
 * Keep every section inside the 16 MiB slot and keep the entry inside .text.
 */
OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(kext_main)

SECTIONS
{
    . = 0xffffffff88000000;

    .text : {
        *(.text.kext_main)
        *(.text*)
    }

    .rodata : {
        *(.rodata*)
    }

    .data : {
        *(.data*)
    }

    .bss : {
        *(.bss*)
        *(COMMON)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
