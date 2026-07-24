#include "drivers/mouse.h"

#include <stdint.h>

#include "arch/x86_64/idt.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/pic.h"
#include "debug/serial.h"

#define PS2_DATA_PORT 0x60
#define PS2_STATUS_PORT 0x64
#define PS2_COMMAND_PORT 0x64

#define PS2_STATUS_OUTPUT_FULL (1U << 0)
#define PS2_STATUS_INPUT_FULL  (1U << 1)
#define PS2_STATUS_MOUSE_DATA  (1U << 5)

#define PS2_TIMEOUT 100000U

static volatile uint8_t packet[3];
static volatile uint8_t packet_index = 0;
static volatile int32_t current_x = 0;
static volatile int32_t current_y = 0;
static volatile uint8_t current_buttons = 0;
static volatile uint64_t completed_packets = 0;
static volatile int32_t maximum_x = 1279;
static volatile int32_t maximum_y = 799;

static int wait_input_clear(void) {
    for (uint32_t count = 0; count < PS2_TIMEOUT; count++) {
        if ((inb(PS2_STATUS_PORT) & PS2_STATUS_INPUT_FULL) == 0U) {
            return 1;
        }
    }

    return 0;
}

static int wait_output_full(void) {
    for (uint32_t count = 0; count < PS2_TIMEOUT; count++) {
        if ((inb(PS2_STATUS_PORT) & PS2_STATUS_OUTPUT_FULL) != 0U) {
            return 1;
        }
    }

    return 0;
}

static int controller_command(uint8_t command) {
    if (!wait_input_clear()) {
        return 0;
    }

    outb(PS2_COMMAND_PORT, command);
    return 1;
}

static int controller_write_data(uint8_t value) {
    if (!wait_input_clear()) {
        return 0;
    }

    outb(PS2_DATA_PORT, value);
    return 1;
}

static int controller_read_data(uint8_t *value) {
    if (value == 0 || !wait_output_full()) {
        return 0;
    }

    *value = inb(PS2_DATA_PORT);
    return 1;
}

static int mouse_write(uint8_t value) {
    uint8_t response;

    if (!controller_command(0xD4)) {
        return 0;
    }

    if (!controller_write_data(value)) {
        return 0;
    }

    if (!controller_read_data(&response)) {
        return 0;
    }

    return response == 0xFA;
}

static void flush_output_buffer(void) {
    for (uint32_t count = 0; count < 32U; count++) {
        if ((inb(PS2_STATUS_PORT) & PS2_STATUS_OUTPUT_FULL) == 0U) {
            return;
        }

        (void)inb(PS2_DATA_PORT);
    }
}

static void mouse_irq(struct interrupt_frame *frame) {
    (void)frame;

    uint8_t status = inb(PS2_STATUS_PORT);

    if ((status & PS2_STATUS_OUTPUT_FULL) == 0U ||
        (status & PS2_STATUS_MOUSE_DATA) == 0U) {
        return;
    }

    uint8_t value = inb(PS2_DATA_PORT);

    if (packet_index == 0U && (value & 0x08U) == 0U) {
        return;
    }

    packet[packet_index] = value;
    packet_index++;

    if (packet_index < 3U) {
        return;
    }

    packet_index = 0;

    if ((packet[0] & 0xC0U) != 0U) {
        return;
    }

    int32_t delta_x = (int32_t)(int8_t)packet[1];
    int32_t delta_y = (int32_t)(int8_t)packet[2];

    current_x += delta_x;
    current_y -= delta_y;

    if (current_x < 0) current_x = 0;
    if (current_y < 0) current_y = 0;
    if (current_x > maximum_x) current_x = maximum_x;
    if (current_y > maximum_y) current_y = maximum_y;

    current_buttons = packet[0] & 0x07U;
    completed_packets++;
}

int mouse_init(void) {
    uint8_t configuration;

    packet_index = 0;
    current_x = 0;
    current_y = 0;
    current_buttons = 0;
    completed_packets = 0;

    flush_output_buffer();

    if (!controller_command(0xA8)) {
        serial_write("[WARN] PS/2 mouse port could not be enabled\n");
        return 0;
    }

    if (!controller_command(0x20) ||
        !controller_read_data(&configuration)) {
        serial_write("[WARN] PS/2 controller configuration read failed\n");
        return 0;
    }

    configuration |= 0x02U;
    configuration &= (uint8_t)~0x20U;

    if (!controller_command(0x60) ||
        !controller_write_data(configuration)) {
        serial_write("[WARN] PS/2 controller configuration write failed\n");
        return 0;
    }

    if (!mouse_write(0xF6)) {
        serial_write("[WARN] PS/2 mouse defaults command failed\n");
        return 0;
    }

    if (!mouse_write(0xF4)) {
        serial_write("[WARN] PS/2 mouse streaming command failed\n");
        return 0;
    }

    irq_register_handler(12, mouse_irq);

    /* IRQ12 reaches the CPU through the slave PIC and master IRQ2. */
    pic_clear_mask(2);
    pic_clear_mask(12);

    return 1;
}

void mouse_set_bounds(int32_t width, int32_t height) {
    if (width > 0) maximum_x = width - 1;
    if (height > 0) maximum_y = height - 1;
    current_x = maximum_x / 2;
    current_y = maximum_y / 2;
}

int32_t mouse_x(void) {
    return current_x;
}

int32_t mouse_y(void) {
    return current_y;
}

uint8_t mouse_buttons(void) {
    return current_buttons;
}

uint64_t mouse_packet_count(void) {
    return completed_packets;
}
