#ifndef ILTD_GRAPHICS_H
#define ILTD_GRAPHICS_H

#include <stdint.h>
#include "limine.h"

int gfx_init(struct limine_framebuffer *framebuffer);
uint32_t gfx_width(void);
uint32_t gfx_height(void);
uint32_t gfx_rgb(uint8_t red, uint8_t green, uint8_t blue);
void gfx_clear(uint32_t colour);
void gfx_put_pixel(int32_t x, int32_t y, uint32_t colour);
void gfx_fill_rect(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t colour);
void gfx_draw_rect(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t colour);
void gfx_draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t colour);
void gfx_draw_char(int32_t x, int32_t y, char character, uint32_t colour, uint32_t scale);
void gfx_draw_text(int32_t x, int32_t y, const char *text, uint32_t colour, uint32_t scale);
void gfx_draw_cursor(int32_t x, int32_t y, uint32_t colour, uint32_t outline);
void gfx_present(void);

#endif
