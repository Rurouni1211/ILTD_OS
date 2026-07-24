#ifndef ILTD_USERMODE_H
#define ILTD_USERMODE_H
#include <stdint.h>
void usermode_init(void);
int usermode_ready(void);
uint32_t usermode_demo_pid(void);
const char *usermode_status(void);
#endif
