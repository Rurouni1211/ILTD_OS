#include "serial.h"
#include "../arch/x86_64/io.h"
#define COM1 0x3F8
void serial_init(void){outb(COM1+1,0);outb(COM1+3,0x80);outb(COM1,3);outb(COM1+1,0);outb(COM1+3,3);outb(COM1+2,0xC7);outb(COM1+4,0x0B);}
void serial_putc(char c){if(c=='\n')serial_putc('\r');while((inb(COM1+5)&0x20)==0)__asm__ volatile("pause");outb(COM1,(uint8_t)c);}
void serial_write(const char*s){if(!s)return;while(*s)serial_putc(*s++);}
void serial_write_hex(uint64_t v){static const char d[]="0123456789ABCDEF";serial_write("0x");for(int s=60;s>=0;s-=4)serial_putc(d[(v>>s)&15]);}
void serial_write_u64(uint64_t v){char b[21];int i=20;b[i]=0;if(!v){serial_putc('0');return;}while(v&&i)b[--i]=(char)('0'+v%10),v/=10;serial_write(&b[i]);}
