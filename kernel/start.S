.global _start
.extern kmain
.section .text
_start:
 cli
 lea stack_top(%rip),%rsp
 andq $-16,%rsp
 xorq %rbp,%rbp
 call kmain
1: hlt
 jmp 1b
.section .bss
.balign 16
stack:
 .skip 65536
stack_top:
