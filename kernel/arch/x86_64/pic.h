#ifndef ILTD_PIC_H
#define ILTD_PIC_H
#include <stdint.h>
void pic_remap(uint8_t,uint8_t);void pic_set_mask(uint8_t);void pic_clear_mask(uint8_t);void pic_send_eoi(uint8_t);
#endif
