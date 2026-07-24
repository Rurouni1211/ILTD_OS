#define LIMINE_API_REVISION 2

#include "limine.h"

#include <stdint.h>
#include <stddef.h>

#include "arch/x86_64/io.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/pic.h"
#include "arch/x86_64/pit.h"
#include "memory/pmm.h"
#include "debug/serial.h"
#include "memory/heap.h"
#include "memory/vmm.h"
#include "drivers/keyboard.h"
#include "drivers/mouse.h"
#include "graphics/graphics.h"
#include "graphics/boot_splash.h"
#include "fs/vfs.h"
#include "gui/window.h"
#include "drivers/ata.h"
#include "fs/fat32.h"
#include "task/scheduler.h"
#include "user/usermode.h"
#include "audio/speaker.h"
#include "pci/pci.h"
#include "net/network.h"

/* =========================================================
 * Limine requests
 * ========================================================= */

__attribute__((used, section(".requests_start_marker")))
static volatile LIMINE_REQUESTS_START_MARKER

__attribute__((used, section(".requests")))
static volatile LIMINE_BASE_REVISION(2)

__attribute__((used, section(".requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".requests")))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".requests_end_marker")))
static volatile LIMINE_REQUESTS_END_MARKER

/* =========================================================
 * Framebuffer
 * ========================================================= */

static struct limine_framebuffer *framebuffer = NULL;

/* =========================================================
 * Kernel helpers
 * ========================================================= */

static __attribute__((noreturn)) void halt_forever(void) {
    for (;;) {
        cpu_hlt();
    }
}

static void initialize_framebuffer(void) {
    if (framebuffer_request.response == NULL) {
        serial_write("[WARN] No framebuffer response\n");
        return;
    }

    if (framebuffer_request.response->framebuffer_count == 0) {
        serial_write("[WARN] No framebuffer available\n");
        return;
    }

    framebuffer =
        framebuffer_request.response->framebuffers[0];

    if (framebuffer == NULL) {
        serial_write("[WARN] Framebuffer pointer is null\n");
        return;
    }

    if (framebuffer->address == NULL) {
        serial_write("[WARN] Framebuffer address is null\n");
        framebuffer = NULL;
        return;
    }

    if (framebuffer->width == 0 ||
        framebuffer->height == 0) {
        serial_write("[WARN] Invalid framebuffer size\n");
        framebuffer = NULL;
        return;
    }

    if (framebuffer->width > 8192 ||
        framebuffer->height > 8192) {
        serial_write("[WARN] Framebuffer dimensions too large\n");
        framebuffer = NULL;
        return;
    }

    if (framebuffer->bpp != 32) {
        serial_write("[WARN] Only 32-bit framebuffer supported\n");
        framebuffer = NULL;
        return;
    }

    serial_write("[OK] Framebuffer initialized: ");
    serial_write_u64(framebuffer->width);
    serial_write(" x ");
    serial_write_u64(framebuffer->height);
    serial_write("\n");
}

static void test_physical_memory_manager(void) {
    uint64_t page_a = pmm_alloc_page();
    uint64_t page_b = pmm_alloc_page();
    uint64_t page_c = pmm_alloc_page();

    serial_write("[PMM TEST] Page A = ");
    serial_write_hex(page_a);
    serial_write("\n");

    serial_write("[PMM TEST] Page B = ");
    serial_write_hex(page_b);
    serial_write("\n");

    serial_write("[PMM TEST] Page C = ");
    serial_write_hex(page_c);
    serial_write("\n");

    if (page_a == 0 ||
        page_b == 0 ||
        page_c == 0) {
        serial_write("[FAIL] PMM returned a null page\n");
        halt_forever();
    }

    if (page_a == page_b ||
        page_a == page_c ||
        page_b == page_c) {
        serial_write("[FAIL] PMM returned duplicate pages\n");
        halt_forever();
    }

    serial_write("[OK] Physical page allocation test passed\n");

    pmm_free_page(page_b);

    serial_write("[OK] Page B freed\n");

    serial_write("[INFO] Total pages: ");
    serial_write_u64(pmm_total_pages());
    serial_write("\n");

    serial_write("[INFO] Used pages: ");
    serial_write_u64(pmm_used_pages());
    serial_write("\n");

    serial_write("[INFO] Free pages: ");
    serial_write_u64(pmm_free_pages());
    serial_write("\n");
}

/* =========================================================
 * Kernel entry
 * ========================================================= */

static void test_kernel_heap(void) {
    serial_write("[TEST] Initializing kernel heap\n");

    heap_init();

    if (!heap_validate()) {
        serial_write("[FAIL] Initial heap validation failed\n");
        halt_forever();
    }

    void *allocation_a = kmalloc(64);
    void *allocation_b = kmalloc(256);
    void *allocation_c = kcalloc(32, sizeof(uint64_t));

    serial_write("[HEAP] Allocation A = ");
    serial_write_hex((uint64_t)(uintptr_t)allocation_a);
    serial_write("\n");

    serial_write("[HEAP] Allocation B = ");
    serial_write_hex((uint64_t)(uintptr_t)allocation_b);
    serial_write("\n");

    serial_write("[HEAP] Allocation C = ");
    serial_write_hex((uint64_t)(uintptr_t)allocation_c);
    serial_write("\n");

    if (allocation_a == NULL ||
        allocation_b == NULL ||
        allocation_c == NULL) {
        serial_write("[FAIL] Heap allocation failed\n");
        halt_forever();
    }

    if (allocation_a == allocation_b ||
        allocation_a == allocation_c ||
        allocation_b == allocation_c) {
        serial_write("[FAIL] Heap returned duplicate addresses\n");
        halt_forever();
    }

    serial_write("[HEAP] Total bytes: ");
    serial_write_u64(heap_total_size());
    serial_write("\n");

    serial_write("[HEAP] Used bytes: ");
    serial_write_u64(heap_used_size());
    serial_write("\n");

    serial_write("[HEAP] Free bytes: ");
    serial_write_u64(heap_free_size());
    serial_write("\n");

    kfree(allocation_b);
    kfree(allocation_a);
    kfree(allocation_c);

    if (!heap_validate()) {
        serial_write("[FAIL] Heap validation after free failed\n");
        halt_forever();
    }

    serial_write("[OK] Kernel heap allocation test passed\n");
}


static void test_virtual_memory_manager(void) {
    const uint64_t test_virtual_address = 0xFFFFA00000000000ULL;
    const uint64_t test_value = 0x494C54444F53564DULL;
    uint64_t test_physical_address = pmm_alloc_page();

    serial_write("[TEST] Virtual memory mapping\n");

    if (test_physical_address == 0) {
        serial_write("[FAIL] VMM test physical allocation failed\n");
        halt_forever();
    }

    if (!vmm_map_page(
            test_virtual_address,
            test_physical_address,
            VMM_WRITABLE)) {
        serial_write("[FAIL] VMM map failed\n");
        pmm_free_page(test_physical_address);
        halt_forever();
    }

    volatile uint64_t *mapped_pointer =
        (volatile uint64_t *)(uintptr_t)test_virtual_address;

    *mapped_pointer = test_value;

    uint64_t translated = vmm_translate(test_virtual_address);

    serial_write("[VMM] Virtual: ");
    serial_write_hex(test_virtual_address);
    serial_write(" Physical: ");
    serial_write_hex(translated);
    serial_write("\n");

    if (*mapped_pointer != test_value ||
        translated != test_physical_address) {
        serial_write("[FAIL] VMM read/write or translation test failed\n");
        halt_forever();
    }

    if (!vmm_unmap_page(test_virtual_address)) {
        serial_write("[FAIL] VMM unmap failed\n");
        halt_forever();
    }

    if (vmm_translate(test_virtual_address) != 0) {
        serial_write("[FAIL] VMM address remained mapped\n");
        halt_forever();
    }

    pmm_free_page(test_physical_address);
    serial_write("[OK] Virtual memory manager test passed\n");
}

void kmain(void) {
    cpu_cli();

    serial_init();

    serial_write("\n");
    serial_write("========================================\n");
    serial_write("            ILTD OS CORE\n");
    serial_write("       Steps 2 through 22 build\n");
    serial_write("========================================\n");

    if (!LIMINE_BASE_REVISION_SUPPORTED) {
        serial_write("[FATAL] Unsupported Limine base revision\n");
        halt_forever();
    }

    initialize_framebuffer();

    /* Step 2: Global Descriptor Table */
    gdt_init();

    serial_write("[OK] GDT loaded\n");

    /* Step 2: Interrupt Descriptor Table and exceptions */
    idt_init();

    serial_write("[OK] IDT and CPU exceptions installed\n");

    /* Step 3: Remap the legacy PIC */
    pic_remap(0x20, 0x28);

    /*
     * Mask all IRQs first.
     * Drivers will unmask only the lines they need.
     */
    for (uint8_t irq = 0; irq < 16; irq++) {
        pic_set_mask(irq);
    }

    serial_write("[OK] PIC remapped to vectors 32-47\n");

    /* Step 3: Configure PIT timer at 100 Hz */
    pit_init(100);

    serial_write("[OK] PIT configured at 100 Hz\n");

    /* Step 4: Physical memory manager */
    if (memmap_request.response == NULL) {
        serial_write("[FATAL] Limine memory map missing\n");
        halt_forever();
    }

    pmm_init(memmap_request.response);

    serial_write("[OK] Physical memory manager initialized\n");

    test_physical_memory_manager();
    test_kernel_heap();

    if (hhdm_request.response == NULL ||
        !vmm_init(hhdm_request.response)) {
        serial_write("[FATAL] HHDM/VMM initialization failed\n");
        halt_forever();
    }

    serial_write("[OK] Virtual memory manager initialized\n");
    serial_write("[VMM] HHDM offset: ");
    serial_write_hex(vmm_hhdm_offset());
    serial_write("\n[VMM] Root table: ");
    serial_write_hex(vmm_root_table());
    serial_write("\n");
    test_virtual_memory_manager();

    keyboard_init();
    serial_write("[OK] PS/2 keyboard IRQ1 initialized\n");

    if (mouse_init()) {
        serial_write("[OK] PS/2 mouse IRQ12 initialized\n");
    } else {
        serial_write("[WARN] PS/2 mouse initialization failed\n");
    }

    /*
     * Interrupts must be enabled before pit_sleep_ms().
     * Otherwise the timer tick count never increases.
     */
    cpu_sti();

    serial_write("[OK] Hardware interrupts enabled\n");

    /*
     * Start graphics and show the real boot image before any desktop UI.
     * All diagnostics remain on the serial port; nothing is drawn as
     * coloured status lines in the QEMU display.
     */
    if (!gfx_init(framebuffer)) {
        serial_write("[FATAL] Graphics library initialization failed\n");
        halt_forever();
    }
    serial_write("[OK] Graphics library and backbuffer initialized\n");

    const struct limine_file *boot_image = NULL;
    if (module_request.response != NULL) {
        for (uint64_t i = 0;
             i < module_request.response->module_count;
             i++) {
            const struct limine_file *candidate =
                module_request.response->modules[i];

            if (candidate != NULL &&
                candidate->cmdline != NULL &&
                candidate->cmdline[0] == 'j') {
                boot_image = candidate;
                break;
            }
        }

        if (boot_image == NULL &&
            module_request.response->module_count > 0) {
            boot_image = module_request.response->modules[0];
        }
    }

    if (boot_image == NULL) {
        serial_write("[WARN] JARVIS boot image module was not loaded\n");
    } else {
        serial_write("[OK] JARVIS boot image module loaded\n");
        boot_splash_show(framebuffer, boot_image);
    }


    serial_write("\n");
    serial_write("========================================\n");
    serial_write("      ILTD OS CORE IS RUNNING\n");
    serial_write(" Steps 2 through 22 are now active\n");
    serial_write("========================================\n");

    /*
     * Exception test:
     *
     * Uncomment this line and rebuild:
     *
     * __asm__ volatile ("ud2");
     *
     * You should get an Invalid Opcode kernel panic
     * in the serial output.
     */

    /* Step 18: cooperative round-robin task registry. */
    scheduler_init();
    (void)scheduler_create("desktop-shell", 0);
    (void)scheduler_create("file-service", 0);
    (void)scheduler_create("network-service", 0);
    serial_write("[OK] Step 18 scheduler initialized\n");

    /* Step 19: ring-3 context model and syscall ABI milestone. */
    usermode_init();
    serial_write("[OK] Step 19 user-mode context initialized\n");

    /* Step 20: PC speaker. */
    speaker_init();
    speaker_beep(1046, 70);
    serial_write("[OK] Step 20 PC speaker initialized\n");

    /* Step 21: PCI enumeration and RTL8139 discovery. */
    pci_init();
    network_init();
    serial_write("[OK] Step 21 PCI/network layer initialized\n");

    /* Step 10: in-memory virtual filesystem. */
    /* Step 16: ATA PIO disk (primary master). */
    if (ata_init()) {
        /* Step 17: mount the FAT32 volume at sector zero. */
        if (!fat32_mount()) {
            serial_write("[WARN] FAT32 volume not mounted; run the disk-image tool\n");
        }
    } else {
        serial_write("[WARN] Steps 16-17 unavailable without the writable IDE disk\n");
    }

    vfs_init();
    if (!vfs_mkdir("/SYSTEM") ||
        !vfs_mkdir("/HOME") ||
        !vfs_mkdir("/HOME/DOCUMENTS") ||
        !vfs_mkdir("/HOME/PICTURES") ||
        !vfs_create("/README.TXT") ||
        !vfs_create("/SYSTEM/VERSION.TXT") ||
        !vfs_create("/HOME/DOCUMENTS/NOTES.TXT") ||
        !vfs_create("/HOME/DOCUMENTS/ROADMAP.TXT")) {
        serial_write("[FATAL] VFS demo tree creation failed\n");
        halt_forever();
    }
    static const char readme[] = "WELCOME TO ILTD OS\n\nUSE THE FILE MANAGER TO BROWSE FILES.";
    static const char version[] = "ILTD OS STEP 14";
    static const char notes[] = "HELLO FROM THE ILTD OS IN MEMORY FILE SYSTEM.";
    static const char roadmap[] = "NEXT: TERMINAL COMMANDS, DISK DRIVER, AND FAT32.";
    vfs_write("/README.TXT", readme, sizeof(readme) - 1U);
    vfs_write("/SYSTEM/VERSION.TXT", version, sizeof(version) - 1U);
    vfs_write("/HOME/DOCUMENTS/NOTES.TXT", notes, sizeof(notes) - 1U);
    vfs_write("/HOME/DOCUMENTS/ROADMAP.TXT", roadmap, sizeof(roadmap) - 1U);
    serial_write("[OK] In-memory VFS initialized\n");

    /* Steps 12-14: lock screen, desktop shell, and file manager. */
    mouse_set_bounds((int32_t)gfx_width(), (int32_t)gfx_height());
    wm_init();
    wm_create_demo_windows();
    wm_render();
    gfx_present();
    serial_write("[OK] Step 12 lock screen initialized\n");
    serial_write("[OK] Step 13 desktop shell initialized\n");
    serial_write("[OK] Step 14 navigable file manager initialized\n");
    serial_write("[INFO] Login password: iltd\n");

    uint64_t last_frame_tick = pit_ticks();
    uint64_t last_schedule_tick = last_frame_tick;
    for (;;) {
        while (keyboard_has_char()) {
            wm_handle_key(keyboard_get_char());
        }

        wm_update();

        uint64_t now = pit_ticks();
        if (now != last_schedule_tick) {
            last_schedule_tick = now;
            scheduler_tick(now);
        }
        if (now - last_frame_tick >= 3ULL) {
            last_frame_tick = now;
            wm_render();
            gfx_present();
        }

        cpu_hlt();
    }
}
