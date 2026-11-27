/* Zhaoxu OS - early kernel entry (64-bit, higher half) */

/* The combined OS_5P image has an 85 MiB bss; Limine's own stack can land
 * inside the zeroed image.  Run limine_boot_prepare() on a stack that is
 * part of the loaded image before switching to the reserved window. */
.section .bss
.align 16
boot_stack_bottom:
    .skip 16384
boot_stack_top:

.section .text.entry
.global _start
.extern kernel_main
.extern limine_boot_prepare

_start:
    cli
    lea boot_stack_top(%rip), %rsp
    xor %rbp, %rbp
    /* Limine enters with its own page tables.  Build the identity map and
     * boot_info first, then switch to the kernel's reserved stack. */
    call limine_boot_prepare
    test %rax, %rax
    jz 2f
    mov %rax, %rdi
    movabs $0xffffffff87f00000, %rsp
    xor %rbp, %rbp
    call kernel_main

2:
    cli
    hlt
    jmp 2b

1:
    cli
    hlt
    jmp 1b
