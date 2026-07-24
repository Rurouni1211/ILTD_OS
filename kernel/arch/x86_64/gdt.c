#include "gdt.h"
#include <stdint.h>
struct __attribute__((packed)) gdt_entry{uint16_t limit_low,base_low;uint8_t base_mid,access,gran,base_high;};
struct __attribute__((packed)) gdt_ptr{uint16_t limit;uint64_t base;};
static struct gdt_entry gdt[5];static struct gdt_ptr gp;extern void gdt_load(const struct gdt_ptr*);
static void set(int i,uint32_t b,uint32_t l,uint8_t a,uint8_t f){gdt[i].base_low=b&0xffff;gdt[i].base_mid=(b>>16)&0xff;gdt[i].base_high=(b>>24)&0xff;gdt[i].limit_low=l&0xffff;gdt[i].gran=((l>>16)&15)|(f&0xf0);gdt[i].access=a;}
void gdt_init(void){set(0,0,0,0,0);set(1,0,0,0x9A,0x20);set(2,0,0,0x92,0);set(3,0,0,0xFA,0x20);set(4,0,0,0xF2,0);gp.limit=sizeof(gdt)-1;gp.base=(uint64_t)gdt;gdt_load(&gp);}
