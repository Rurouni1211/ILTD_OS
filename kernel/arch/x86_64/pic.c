#include "pic.h"
#include "io.h"
#define P1C 0x20
#define P1D 0x21
#define P2C 0xA0
#define P2D 0xA1
void pic_remap(uint8_t a,uint8_t b){uint8_t m1=inb(P1D),m2=inb(P2D);outb(P1C,0x11);io_wait();outb(P2C,0x11);io_wait();outb(P1D,a);io_wait();outb(P2D,b);io_wait();outb(P1D,4);io_wait();outb(P2D,2);io_wait();outb(P1D,1);io_wait();outb(P2D,1);io_wait();outb(P1D,m1);outb(P2D,m2);}
void pic_set_mask(uint8_t i){uint16_t p=i<8?P1D:P2D;uint8_t l=i<8?i:i-8;outb(p,inb(p)|(1u<<l));}
void pic_clear_mask(uint8_t i){uint16_t p=i<8?P1D:P2D;uint8_t l=i<8?i:i-8;outb(p,inb(p)&~(1u<<l));}
void pic_send_eoi(uint8_t i){if(i>=8)outb(P2C,0x20);outb(P1C,0x20);}
