#include "pit.h"
#include "idt.h"
#include "pic.h"
#include "io.h"
#define PIT0 0x40
#define PITCMD 0x43
#define BASE 1193182u
static volatile uint64_t ticks;static uint32_t hz=100;
static void handler(struct interrupt_frame*f){(void)f;ticks++;}
void pit_init(uint32_t f){if(f<19)f=19;if(f>1000)f=1000;hz=f;uint32_t d=BASE/f;if(!d)d=1;irq_register_handler(0,handler);outb(PITCMD,0x36);outb(PIT0,d&0xff);outb(PIT0,(d>>8)&0xff);pic_clear_mask(0);}
uint64_t pit_ticks(void){return ticks;}
void pit_sleep_ms(uint64_t ms){uint64_t n=(ms*hz+999)/1000;if(!n)n=1;uint64_t target=ticks+n;while(ticks<target)cpu_hlt();}
