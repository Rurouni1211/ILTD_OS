#include "pci/pci.h"
#include "arch/x86_64/io.h"
#define MAX_DEV 64
static pci_device_t devs[MAX_DEV];static uint16_t count;
uint32_t pci_read32(uint8_t b,uint8_t s,uint8_t f,uint8_t o){uint32_t a=0x80000000u|((uint32_t)b<<16)|((uint32_t)s<<11)|((uint32_t)f<<8)|(o&0xFC);outl(0xCF8,a);return inl(0xCFC);}
void pci_write32(uint8_t b,uint8_t s,uint8_t f,uint8_t o,uint32_t v){uint32_t a=0x80000000u|((uint32_t)b<<16)|((uint32_t)s<<11)|((uint32_t)f<<8)|(o&0xFC);outl(0xCF8,a);outl(0xCFC,v);}
void pci_init(void){count=0;for(uint16_t b=0;b<256;b++)for(uint8_t s=0;s<32;s++){uint32_t id=pci_read32((uint8_t)b,s,0,0);if((id&0xFFFF)==0xFFFF)continue;uint8_t funcs=(pci_read32((uint8_t)b,s,0,0x0C)&0x00800000u)?8:1;for(uint8_t f=0;f<funcs&&count<MAX_DEV;f++){id=pci_read32((uint8_t)b,s,f,0);if((id&0xFFFF)==0xFFFF)continue;uint32_t cls=pci_read32((uint8_t)b,s,f,8);devs[count]=(pci_device_t){(uint8_t)b,s,f,(uint16_t)id,(uint16_t)(id>>16),(uint8_t)(cls>>24),(uint8_t)(cls>>16),pci_read32((uint8_t)b,s,f,0x10)};count++;}}}
uint16_t pci_device_count(void){return count;}const pci_device_t*pci_device_at(uint16_t i){return i<count?&devs[i]:0;}
