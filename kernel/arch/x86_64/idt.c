#include "idt.h"
#include "pic.h"
#include "io.h"
#include "../../debug/serial.h"
#include <stdint.h>
#include <stddef.h>
struct __attribute__((packed)) idt_entry{uint16_t lo,sel;uint8_t ist,attr;uint16_t mid;uint32_t hi,res;};
struct __attribute__((packed)) idt_ptr{uint16_t limit;uint64_t base;};
static struct idt_entry idt[256];static struct idt_ptr ip;static irq_handler_t handlers[16];extern void*isr_stub_table[];
static const char*names[32]={"Divide by zero","Debug","NMI","Breakpoint","Overflow","Bound range","Invalid opcode","Device unavailable","Double fault","Coprocessor overrun","Invalid TSS","Segment missing","Stack fault","General protection fault","Page fault","Reserved","x87 FP","Alignment check","Machine check","SIMD FP","Virtualization","Control protection","Reserved","Reserved","Reserved","Reserved","Reserved","Reserved","Hypervisor injection","VMM communication","Security","Reserved"};
static void gate(uint8_t v,void*h){uint64_t a=(uint64_t)h;idt[v].lo=a&0xffff;idt[v].sel=8;idt[v].ist=0;idt[v].attr=0x8E;idt[v].mid=(a>>16)&0xffff;idt[v].hi=(a>>32)&0xffffffff;idt[v].res=0;}
void idt_init(void){for(int i=0;i<256;i++)gate(i,isr_stub_table[i]);for(int i=0;i<16;i++)handlers[i]=0;ip.limit=sizeof(idt)-1;ip.base=(uint64_t)idt;__asm__ volatile("lidt %0"::"m"(ip));}
void irq_register_handler(uint8_t i,irq_handler_t h){if(i<16)handlers[i]=h;}
static __attribute__((noreturn)) void panic(struct interrupt_frame*f){cpu_cli();serial_write("\n=== ILTD OS KERNEL PANIC ===\nException: ");if(f->vector<32)serial_write(names[f->vector]);serial_write("\nVector: ");serial_write_u64(f->vector);serial_write("\nError: ");serial_write_hex(f->error_code);serial_write("\nRIP: ");serial_write_hex(f->rip);if(f->vector==14){uint64_t cr2;__asm__ volatile("mov %%cr2,%0":"=r"(cr2));serial_write("\nFault address: ");serial_write_hex(cr2);}serial_write("\n============================\n");for(;;)cpu_hlt();}
void interrupt_dispatch(struct interrupt_frame*f){if(f->vector<32)panic(f);if(f->vector>=32&&f->vector<=47){uint8_t i=f->vector-32;if(handlers[i])handlers[i](f);pic_send_eoi(i);return;}serial_write("Unhandled interrupt\n");}
