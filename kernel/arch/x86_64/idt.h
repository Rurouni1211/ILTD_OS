#ifndef ILTD_IDT_H
#define ILTD_IDT_H
#include <stdint.h>
struct interrupt_frame{uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,vector,error_code,rip,cs,rflags,rsp,ss;};
typedef void(*irq_handler_t)(struct interrupt_frame*);
void idt_init(void);void irq_register_handler(uint8_t,irq_handler_t);void interrupt_dispatch(struct interrupt_frame*);
#endif
