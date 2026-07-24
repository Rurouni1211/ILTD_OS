#include "graphics/graphics.h"

#include <stddef.h>
#include <stdint.h>

#define GFX_MAX_WIDTH 1920U
#define GFX_MAX_HEIGHT 1080U

static struct limine_framebuffer *frontbuffer;
static uint32_t backbuffer[GFX_MAX_WIDTH * GFX_MAX_HEIGHT];
static uint32_t screen_width;
static uint32_t screen_height;

static uint8_t glyph_row(char c, uint32_t row) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');

    /* Five-bit-wide, seven-row glyphs. */
    switch (c) {
        case 'A': { static const uint8_t g[7]={14,17,17,31,17,17,17}; return g[row]; }
        case 'B': { static const uint8_t g[7]={30,17,17,30,17,17,30}; return g[row]; }
        case 'C': { static const uint8_t g[7]={14,17,16,16,16,17,14}; return g[row]; }
        case 'D': { static const uint8_t g[7]={30,17,17,17,17,17,30}; return g[row]; }
        case 'E': { static const uint8_t g[7]={31,16,16,30,16,16,31}; return g[row]; }
        case 'F': { static const uint8_t g[7]={31,16,16,30,16,16,16}; return g[row]; }
        case 'G': { static const uint8_t g[7]={14,17,16,23,17,17,14}; return g[row]; }
        case 'H': { static const uint8_t g[7]={17,17,17,31,17,17,17}; return g[row]; }
        case 'I': { static const uint8_t g[7]={31,4,4,4,4,4,31}; return g[row]; }
        case 'J': { static const uint8_t g[7]={7,2,2,2,18,18,12}; return g[row]; }
        case 'K': { static const uint8_t g[7]={17,18,20,24,20,18,17}; return g[row]; }
        case 'L': { static const uint8_t g[7]={16,16,16,16,16,16,31}; return g[row]; }
        case 'M': { static const uint8_t g[7]={17,27,21,21,17,17,17}; return g[row]; }
        case 'N': { static const uint8_t g[7]={17,25,21,19,17,17,17}; return g[row]; }
        case 'O': { static const uint8_t g[7]={14,17,17,17,17,17,14}; return g[row]; }
        case 'P': { static const uint8_t g[7]={30,17,17,30,16,16,16}; return g[row]; }
        case 'Q': { static const uint8_t g[7]={14,17,17,17,21,18,13}; return g[row]; }
        case 'R': { static const uint8_t g[7]={30,17,17,30,20,18,17}; return g[row]; }
        case 'S': { static const uint8_t g[7]={15,16,16,14,1,1,30}; return g[row]; }
        case 'T': { static const uint8_t g[7]={31,4,4,4,4,4,4}; return g[row]; }
        case 'U': { static const uint8_t g[7]={17,17,17,17,17,17,14}; return g[row]; }
        case 'V': { static const uint8_t g[7]={17,17,17,17,17,10,4}; return g[row]; }
        case 'W': { static const uint8_t g[7]={17,17,17,21,21,21,10}; return g[row]; }
        case 'X': { static const uint8_t g[7]={17,17,10,4,10,17,17}; return g[row]; }
        case 'Y': { static const uint8_t g[7]={17,17,10,4,4,4,4}; return g[row]; }
        case 'Z': { static const uint8_t g[7]={31,1,2,4,8,16,31}; return g[row]; }
        case '0': { static const uint8_t g[7]={14,17,19,21,25,17,14}; return g[row]; }
        case '1': { static const uint8_t g[7]={4,12,4,4,4,4,14}; return g[row]; }
        case '2': { static const uint8_t g[7]={14,17,1,2,4,8,31}; return g[row]; }
        case '3': { static const uint8_t g[7]={30,1,1,14,1,1,30}; return g[row]; }
        case '4': { static const uint8_t g[7]={2,6,10,18,31,2,2}; return g[row]; }
        case '5': { static const uint8_t g[7]={31,16,16,30,1,1,30}; return g[row]; }
        case '6': { static const uint8_t g[7]={14,16,16,30,17,17,14}; return g[row]; }
        case '7': { static const uint8_t g[7]={31,1,2,4,8,8,8}; return g[row]; }
        case '8': { static const uint8_t g[7]={14,17,17,14,17,17,14}; return g[row]; }
        case '9': { static const uint8_t g[7]={14,17,17,15,1,1,14}; return g[row]; }
        case '.': { static const uint8_t g[7]={0,0,0,0,0,12,12}; return g[row]; }
        case ':': { static const uint8_t g[7]={0,12,12,0,12,12,0}; return g[row]; }
        case '-': { static const uint8_t g[7]={0,0,0,31,0,0,0}; return g[row]; }
        case '_': { static const uint8_t g[7]={0,0,0,0,0,0,31}; return g[row]; }
        case '/': { static const uint8_t g[7]={1,2,2,4,8,8,16}; return g[row]; }
        case '>': { static const uint8_t g[7]={16,8,4,2,4,8,16}; return g[row]; }
        case '<': { static const uint8_t g[7]={1,2,4,8,4,2,1}; return g[row]; }
        case '[': { static const uint8_t g[7]={14,8,8,8,8,8,14}; return g[row]; }
        case ']': { static const uint8_t g[7]={14,2,2,2,2,2,14}; return g[row]; }
        case '!': { static const uint8_t g[7]={4,4,4,4,4,0,4}; return g[row]; }
        case '?': { static const uint8_t g[7]={14,17,1,2,4,0,4}; return g[row]; }
        case ' ': return 0;
        default: { static const uint8_t g[7]={31,17,2,4,0,4,0}; return g[row]; }
    }
}

int gfx_init(struct limine_framebuffer *framebuffer) {
    if (framebuffer == NULL || framebuffer->address == NULL || framebuffer->bpp != 32) return 0;
    if (framebuffer->width == 0 || framebuffer->height == 0) return 0;
    if (framebuffer->width > GFX_MAX_WIDTH || framebuffer->height > GFX_MAX_HEIGHT) return 0;
    frontbuffer = framebuffer;
    screen_width = (uint32_t)framebuffer->width;
    screen_height = (uint32_t)framebuffer->height;
    gfx_clear(0);
    return 1;
}

uint32_t gfx_width(void) { return screen_width; }
uint32_t gfx_height(void) { return screen_height; }
uint32_t gfx_rgb(uint8_t r, uint8_t g, uint8_t b) { return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b; }

void gfx_put_pixel(int32_t x, int32_t y, uint32_t colour) {
    if (x < 0 || y < 0 || (uint32_t)x >= screen_width || (uint32_t)y >= screen_height) return;
    backbuffer[(uint32_t)y * screen_width + (uint32_t)x] = colour;
}

void gfx_clear(uint32_t colour) {
    uint64_t count = (uint64_t)screen_width * screen_height;
    for (uint64_t i = 0; i < count; i++) backbuffer[i] = colour;
}

void gfx_fill_rect(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t colour) {
    if (width <= 0 || height <= 0) return;
    int32_t x0 = x < 0 ? 0 : x;
    int32_t y0 = y < 0 ? 0 : y;
    int32_t x1 = x + width;
    int32_t y1 = y + height;
    if (x1 > (int32_t)screen_width) x1 = (int32_t)screen_width;
    if (y1 > (int32_t)screen_height) y1 = (int32_t)screen_height;
    for (int32_t py = y0; py < y1; py++) {
        uint32_t *row = &backbuffer[(uint32_t)py * screen_width];
        for (int32_t px = x0; px < x1; px++) row[px] = colour;
    }
}

void gfx_draw_rect(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t colour) {
    gfx_fill_rect(x, y, width, 1, colour);
    gfx_fill_rect(x, y + height - 1, width, 1, colour);
    gfx_fill_rect(x, y, 1, height, colour);
    gfx_fill_rect(x + width - 1, y, 1, height, colour);
}

void gfx_draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t colour) {
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int32_t sx = x0 < x1 ? 1 : -1;
    int32_t dy_abs = y1 > y0 ? y1 - y0 : y0 - y1;
    int32_t dy = -dy_abs;
    int32_t sy = y0 < y1 ? 1 : -1;
    int32_t error = dx + dy;
    for (;;) {
        gfx_put_pixel(x0, y0, colour);
        if (x0 == x1 && y0 == y1) break;
        int32_t twice = error * 2;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}

void gfx_draw_char(int32_t x, int32_t y, char c, uint32_t colour, uint32_t scale) {
    if (scale == 0) scale = 1;
    for (uint32_t row = 0; row < 7; row++) {
        uint8_t bits = glyph_row(c, row);
        for (uint32_t column = 0; column < 5; column++) {
            if ((bits & (1U << (4U - column))) != 0U) {
                gfx_fill_rect(x + (int32_t)(column * scale), y + (int32_t)(row * scale), (int32_t)scale, (int32_t)scale, colour);
            }
        }
    }
}

void gfx_draw_text(int32_t x, int32_t y, const char *text, uint32_t colour, uint32_t scale) {
    if (text == NULL) return;
    int32_t start_x = x;
    int32_t advance = (int32_t)(6U * (scale == 0 ? 1 : scale));
    int32_t line = (int32_t)(9U * (scale == 0 ? 1 : scale));
    while (*text) {
        if (*text == '\n') { x = start_x; y += line; }
        else { gfx_draw_char(x, y, *text, colour, scale); x += advance; }
        text++;
    }
}

void gfx_draw_cursor(int32_t x, int32_t y, uint32_t colour, uint32_t outline) {
    static const uint16_t shape[16] = {
        0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00,
        0xFF80,0xFC00,0xCC00,0x8600,0x0600,0x0300,0x0300,0x0000
    };
    for (int32_t row = 0; row < 16; row++) {
        for (int32_t col = 0; col < 16; col++) {
            if (shape[row] & (1U << (15 - col))) {
                int edge = row == 0 || col == 0 || !(shape[row] & (1U << (15 - (col > 0 ? col - 1 : col))));
                gfx_put_pixel(x + col, y + row, edge ? outline : colour);
            }
        }
    }
}

void gfx_present(void) {
    if (frontbuffer == NULL) return;
    for (uint32_t y = 0; y < screen_height; y++) {
        uint32_t *destination = (uint32_t *)((uint8_t *)frontbuffer->address + (uint64_t)y * frontbuffer->pitch);
        uint32_t *source = &backbuffer[(uint64_t)y * screen_width];
        for (uint32_t x = 0; x < screen_width; x++) destination[x] = source[x];
    }
}
