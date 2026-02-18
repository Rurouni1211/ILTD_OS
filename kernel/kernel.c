#define LIMINE_API_REVISION 2
#include "limine.h"
#include <stdint.h>
#include <stddef.h>

/* ---------------- Serial (COM1) for debug ---------------- */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static void serial_init(void) {
    outb(0x3F8 + 1, 0x00);
    outb(0x3F8 + 3, 0x80);
    outb(0x3F8 + 0, 0x03);
    outb(0x3F8 + 1, 0x00);
    outb(0x3F8 + 3, 0x03);
    outb(0x3F8 + 2, 0xC7);
    outb(0x3F8 + 4, 0x0B);
}
static void serial_putc(char c) {
    while ((inb(0x3F8 + 5) & 0x20) == 0) {}
    outb(0x3F8, (uint8_t)c);
}
static void serial_print(const char *s) {
    for (; s && *s; s++) serial_putc(*s);
}
static void hcf(void) { for (;;) __asm__ volatile ("hlt"); }

/* ---------------- Limine markers + requests ---------------- */
__attribute__((used, section(".requests")))
static volatile LIMINE_BASE_REVISION(0);

__attribute__((used, section(".requests_start_marker")))
static volatile LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".requests_end_marker")))
static volatile LIMINE_REQUESTS_END_MARKER;

__attribute__((used, section(".requests")))
static volatile struct limine_framebuffer_request fb_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST,
    .revision = 0
};

/* ---------------- Pixel writer using Limine masks ---------------- */
static inline uint64_t pack_rgb(struct limine_framebuffer *fb, uint8_t r, uint8_t g, uint8_t b) {
    uint64_t rv = fb->red_mask_size   ? (r >> (8 - fb->red_mask_size))   : 0;
    uint64_t gv = fb->green_mask_size ? (g >> (8 - fb->green_mask_size)) : 0;
    uint64_t bv = fb->blue_mask_size  ? (b >> (8 - fb->blue_mask_size))  : 0;
    return (rv << fb->red_mask_shift) |
           (gv << fb->green_mask_shift) |
           (bv << fb->blue_mask_shift);
}
static inline void put_pixel(struct limine_framebuffer *fb, uint32_t x, uint32_t y,
                             uint8_t r, uint8_t g, uint8_t b) {
    uint8_t *base = (uint8_t *)(uintptr_t)fb->address;
    uint32_t bytespp = (uint32_t)(fb->bpp / 8);
    if (bytespp == 0) return;
    uint64_t color = pack_rgb(fb, r, g, b);
    uint8_t *p = base + (uint64_t)y * fb->pitch + (uint64_t)x * bytespp;
    for (uint32_t i = 0; i < bytespp; i++) p[i] = (uint8_t)((color >> (i * 8)) & 0xFF);
}
static void fill(struct limine_framebuffer *fb, uint8_t r, uint8_t g, uint8_t b) {
    for (uint32_t y = 0; y < (uint32_t)fb->height; y++)
        for (uint32_t x = 0; x < (uint32_t)fb->width; x++)
            put_pixel(fb, x, y, r, g, b);
}

/* ---------------- Minimal 8x8 font for required characters ----------------
   Each byte is a row, bit7=left ... bit0=right (we'll draw 8 pixels).
   Included: A C D E I L M O S T U W _ (underscore) + space.
*/
static const uint8_t FONT_8x8[][8] = {
    /* ' ' (space) */
    [0] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},

    /* '_' */
    [1] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF},

    /* 'A' */
    [2] = {0x18,0x24,0x42,0x7E,0x42,0x42,0x42,0x00},

    /* 'C' */
    [3] = {0x3C,0x42,0x40,0x40,0x40,0x42,0x3C,0x00},

    /* 'D' */
    [4] = {0x78,0x44,0x42,0x42,0x42,0x44,0x78,0x00},

    /* 'E' */
    [5] = {0x7E,0x40,0x40,0x7C,0x40,0x40,0x7E,0x00},

    /* 'I' */
    [6] = {0x7E,0x18,0x18,0x18,0x18,0x18,0x7E,0x00},

    /* 'L' */
    [7] = {0x40,0x40,0x40,0x40,0x40,0x40,0x7E,0x00},

    /* 'M' */
    [8] = {0x42,0x66,0x5A,0x42,0x42,0x42,0x42,0x00},

    /* 'O' */
    [9] = {0x3C,0x42,0x42,0x42,0x42,0x42,0x3C,0x00},

    /* 'S' */
    [10]= {0x3C,0x42,0x40,0x3C,0x02,0x42,0x3C,0x00},

    /* 'T' */
    [11]= {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00},

    /* 'U' */
    [12]= {0x42,0x42,0x42,0x42,0x42,0x42,0x3C,0x00},

    /* 'W' */
    [13]= {0x42,0x42,0x42,0x42,0x5A,0x66,0x42,0x00},
};

static int font_index(char c) {
    switch (c) {
        case ' ': return 0;
        case '_': return 1;
        case 'A': return 2;
        case 'C': return 3;
        case 'D': return 4;
        case 'E': return 5;
        case 'I': return 6;
        case 'L': return 7;
        case 'M': return 8;
        case 'O': return 9;
        case 'S': return 10;
        case 'T': return 11;
        case 'U': return 12;
        case 'W': return 13;
        default:  return 0; // unknown -> space
    }
}

static void draw_char(struct limine_framebuffer *fb, uint32_t x, uint32_t y, char c,
                      uint8_t fr, uint8_t fg, uint8_t fbk,
                      uint8_t br, uint8_t bg, uint8_t bb) {
    int idx = font_index(c);
    const uint8_t *glyph = FONT_8x8[idx];

    for (uint32_t row = 0; row < 8; row++) {
        uint8_t bits = glyph[row];
        for (uint32_t col = 0; col < 8; col++) {
            uint8_t on = (bits & (0x80 >> col)) != 0;
            uint32_t px = x + col;
            uint32_t py = y + row;
            if (px >= fb->width || py >= fb->height) continue;

            if (on) put_pixel(fb, px, py, fr, fg, fbk);
            else    put_pixel(fb, px, py, br, bg, bb);
        }
    }
}

static void draw_text(struct limine_framebuffer *fb, uint32_t x, uint32_t y, const char *s,
                      uint8_t fr, uint8_t fg, uint8_t fbk,
                      uint8_t br, uint8_t bg, uint8_t bb) {
    uint32_t cx = x;
    for (; s && *s; s++) {
        if (*s == '\n') { y += 10; cx = x; continue; }
        draw_char(fb, cx, y, *s, fr, fg, fbk, br, bg, bb);
        cx += 8; // monospace advance
    }
}

void kmain(void) {
    serial_init();
    serial_print(">>> kmain reached\n");

    if (!fb_request.response || fb_request.response->framebuffer_count < 1) {
        serial_print("fb missing\n");
        hcf();
    }

    struct limine_framebuffer *fb0 = fb_request.response->framebuffers[0];
    serial_print("fb OK\n");

    // background
    fill(fb0, 0, 0, 40); // dark navy

    // big title (just draw it once for now)
    draw_text(
        fb0,
        40, 40,
        "WELCOME TO ILTD_OS",
        255, 255, 0,     // text color: yellow
        0, 0, 40         // background color same as fill
    );

    // small subtitle
    draw_text(
        fb0,
        40, 60,
        "KERNEL BOOTED OK",
        200, 200, 200,   // light gray
        0, 0, 40
    );

    serial_print(">>> drew text, halting\n");
    hcf();
}
