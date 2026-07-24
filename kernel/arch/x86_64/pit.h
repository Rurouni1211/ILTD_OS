#ifndef ILTD_PIT_H
#define ILTD_PIT_H
#include <stdint.h>
void pit_init(uint32_t);uint64_t pit_ticks(void);void pit_sleep_ms(uint64_t);
#endif
