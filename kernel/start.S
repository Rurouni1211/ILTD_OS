// kernel/start.S (Limine x86_64 entry, safe)
.global _start
.extern kmain

.section .text
_start:
    // Set up a known-good stack
    lea stack_top(%rip), %rsp
    andq $-16, %rsp
    xor %rbp, %rbp

    // Call C kernel main
    call kmain

1:
    hlt
    jmp 1b

.section .bss
.balign 16
stack:
    .skip 65536
stack_top:
