#include "audio/speaker.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/pit.h"
void speaker_init(void){speaker_off();}
void speaker_tone(uint32_t hz){if(hz<20)hz=20;if(hz>20000)hz=20000;uint32_t d=1193182u/hz;outb(0x43,0xB6);outb(0x42,(uint8_t)d);outb(0x42,(uint8_t)(d>>8));uint8_t v=inb(0x61);if((v&3)!=3)outb(0x61,v|3);}
void speaker_off(void){outb(0x61,inb(0x61)&0xFC);}
void speaker_beep(uint32_t hz,uint32_t ms){speaker_tone(hz);pit_sleep_ms(ms);speaker_off();}
