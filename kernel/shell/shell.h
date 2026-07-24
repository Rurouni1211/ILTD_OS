#ifndef ILTD_SHELL_H
#define ILTD_SHELL_H
#include <stddef.h>
void shell_init(void);
void shell_handle_key(char character);
const char *shell_buffer(void);
size_t shell_length(void);
#endif
