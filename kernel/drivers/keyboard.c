#include "drivers/keyboard.h"

#include <stddef.h>
#include <stdint.h>

#include "arch/x86_64/idt.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/pic.h"
#include "debug/serial.h"

#define KEYBOARD_DATA_PORT 0x60
#define KEYBOARD_BUFFER_SIZE 128U

static volatile char input_buffer[KEYBOARD_BUFFER_SIZE];
static volatile uint32_t buffer_read_index = 0;
static volatile uint32_t buffer_write_index = 0;
static volatile uint8_t last_scancode_value = 0;
static int left_shift = 0;
static int right_shift = 0;
static int caps_lock = 0;
static int extended_code = 0;

static const char normal_map[128] = {
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
    [0x0E] = '\b', [0x0F] = '\t', [0x10] = 'q', [0x11] = 'w',
    [0x12] = 'e', [0x13] = 'r', [0x14] = 't', [0x15] = 'y',
    [0x16] = 'u', [0x17] = 'i', [0x18] = 'o', [0x19] = 'p',
    [0x1A] = '[', [0x1B] = ']', [0x1C] = '\n', [0x1E] = 'a',
    [0x1F] = 's', [0x20] = 'd', [0x21] = 'f', [0x22] = 'g',
    [0x23] = 'h', [0x24] = 'j', [0x25] = 'k', [0x26] = 'l',
    [0x27] = ';', [0x28] = '\'', [0x29] = '`', [0x2B] = '\\',
    [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c', [0x2F] = 'v',
    [0x30] = 'b', [0x31] = 'n', [0x32] = 'm', [0x33] = ',',
    [0x34] = '.', [0x35] = '/', [0x39] = ' '
};

static const char shifted_map[128] = {
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
    [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
    [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
    [0x0E] = '\b', [0x0F] = '\t', [0x10] = 'Q', [0x11] = 'W',
    [0x12] = 'E', [0x13] = 'R', [0x14] = 'T', [0x15] = 'Y',
    [0x16] = 'U', [0x17] = 'I', [0x18] = 'O', [0x19] = 'P',
    [0x1A] = '{', [0x1B] = '}', [0x1C] = '\n', [0x1E] = 'A',
    [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F', [0x22] = 'G',
    [0x23] = 'H', [0x24] = 'J', [0x25] = 'K', [0x26] = 'L',
    [0x27] = ':', [0x28] = '"', [0x29] = '~', [0x2B] = '|',
    [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C', [0x2F] = 'V',
    [0x30] = 'B', [0x31] = 'N', [0x32] = 'M', [0x33] = '<',
    [0x34] = '>', [0x35] = '?', [0x39] = ' '
};

static int is_letter(char character) {
    return character >= 'a' && character <= 'z';
}

static void push_character(char character) {
    uint32_t next_index =
        (buffer_write_index + 1U) % KEYBOARD_BUFFER_SIZE;

    if (next_index == buffer_read_index) {
        return;
    }

    input_buffer[buffer_write_index] = character;
    buffer_write_index = next_index;
}

static void serial_write_character(char character) {
    char text[2];
    text[0] = character;
    text[1] = '\0';
    serial_write(text);
}

static void keyboard_irq(struct interrupt_frame *frame) {
    (void)frame;

    uint8_t scancode = inb(KEYBOARD_DATA_PORT);
    last_scancode_value = scancode;

    if (scancode == 0xE0) {
        extended_code = 1;
        return;
    }

    if (scancode == 0x2A) {
        left_shift = 1;
        return;
    }

    if (scancode == 0x36) {
        right_shift = 1;
        return;
    }

    if (scancode == 0xAA) {
        left_shift = 0;
        return;
    }

    if (scancode == 0xB6) {
        right_shift = 0;
        return;
    }

    if (scancode == 0x3A) {
        caps_lock = !caps_lock;
        return;
    }

    if ((scancode & 0x80U) != 0U) {
        extended_code = 0;
        return;
    }

    if (extended_code) {
        extended_code = 0;
        return;
    }

    if (scancode >= 128U) {
        return;
    }

    int shift_active = left_shift || right_shift;
    char character = shift_active ? shifted_map[scancode] : normal_map[scancode];

    if (character == '\0') {
        return;
    }

    if (caps_lock && is_letter(normal_map[scancode])) {
        character = shift_active ? normal_map[scancode] : shifted_map[scancode];
    }

    push_character(character);
    serial_write_character(character);
}

void keyboard_init(void) {
    buffer_read_index = 0;
    buffer_write_index = 0;
    last_scancode_value = 0;
    left_shift = 0;
    right_shift = 0;
    caps_lock = 0;
    extended_code = 0;

    irq_register_handler(1, keyboard_irq);
    pic_clear_mask(1);
}

int keyboard_has_char(void) {
    return buffer_read_index != buffer_write_index;
}

char keyboard_get_char(void) {
    if (!keyboard_has_char()) {
        return '\0';
    }

    char character = input_buffer[buffer_read_index];
    buffer_read_index =
        (buffer_read_index + 1U) % KEYBOARD_BUFFER_SIZE;

    return character;
}

uint8_t keyboard_last_scancode(void) {
    return last_scancode_value;
}
