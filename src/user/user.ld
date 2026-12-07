OUTPUT_FORMAT("elf64-x86-64")
ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    . = 0;

    .text : ALIGN(4096)
    {
        *(.text .text.*)
    } :text

    .rodata : ALIGN(4096)
    {
        /* A pinned byte keeps the segment present for -shared images whose
         * only read-only data is ld's synthesized .dynsym, so that segment
         * starts on a page boundary instead of right after .text. */
        BYTE(0)
        *(.rodata .rodata.*)
    } :rodata

    /* A -shared link lets ld synthesize .dynsym/.dynstr/.gnu.hash after
     * .text; with no other read-only content ld started that segment at the
     * unaligned end of .text and zxe-pack rejected the image.  The BYTE(0)
     * above pins the segment at a page boundary; these rules keep any real
     * input sections in the same place. */
    .dynsym : ALIGN(8) { *(.dynsym) } :rodata
    .dynstr : ALIGN(1) { *(.dynstr) } :rodata
    .gnu.hash : ALIGN(8) { *(.gnu.hash) } :rodata
    .hash : ALIGN(8) { *(.hash) } :rodata
    .gnu.version : ALIGN(2) { *(.gnu.version) } :rodata
    .gnu.version_r : ALIGN(8) { *(.gnu.version_r) } :rodata
    .rela.dyn : ALIGN(8) { *(.rela.dyn) } :rodata
    .rela.plt : ALIGN(8) { *(.rela.plt) } :rodata

    /* Newer lld rejects mixing SHT_DYNAMIC with PROGBITS inputs in one
     * output section, so the dynamic table gets its own header while still
     * living in the writable PT_LOAD segment. */
    .dynamic : ALIGN(4096)
    {
        *(.dynamic)
    } :data

    .data : ALIGN(4096)
    {
        *(.got .got.* .got.plt)
        *(.data .data.*)
    } :data

    .bss (NOLOAD) : ALIGN(4096)
    {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    /DISCARD/ :
    {
        *(.comment)
        *(.note .note.*)
        *(.eh_frame)
    }
}
