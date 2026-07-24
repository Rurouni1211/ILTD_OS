#ifndef ILTD_SPEAKER_H
#define ILTD_SPEAKER_H
#include <stdint.h>
void speaker_init(void);void speaker_tone(uint32_t hz);void speaker_off(void);void speaker_beep(uint32_t hz,uint32_t ms);
#endif
