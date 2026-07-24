#ifndef ILTD_MOUSE_H
#define ILTD_MOUSE_H

#include <stdint.h>

int mouse_init(void);
void mouse_set_bounds(int32_t width, int32_t height);
int32_t mouse_x(void);
int32_t mouse_y(void);
uint8_t mouse_buttons(void);
uint64_t mouse_packet_count(void);

#endif
