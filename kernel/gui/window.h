#ifndef ILTD_WINDOW_H
#define ILTD_WINDOW_H

#include <stdint.h>

/* Steps 12-14: lock screen, desktop shell, and navigable file manager. */
void wm_init(void);
void wm_create_demo_windows(void);
void wm_handle_key(char character);
void wm_update(void);
void wm_render(void);
int wm_is_locked(void);
void wm_open_application(const char *name);

#endif
