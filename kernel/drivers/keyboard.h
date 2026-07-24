#ifndef ILTD_KEYBOARD_H
#define ILTD_KEYBOARD_H

#include <stdint.h>

void keyboard_init(void);
int keyboard_has_char(void);
char keyboard_get_char(void);
uint8_t keyboard_last_scancode(void);

#endif
