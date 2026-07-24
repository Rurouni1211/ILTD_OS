#include "memory/vmm.h"

#include <stddef.h>
#include <stdint.h>

#include "memory/pmm.h"

#define ENTRY_ADDRESS_MASK 0x000FFFFFFFFFF000ULL
#define ENTRY_HUGE_PAGE    (1ULL << 7)
#define TABLE_ENTRY_COUNT  512ULL

static uint64_t hhdm_offset_value = 0;
static uint64_t root_table_physical = 0;
static int initialized = 0;

static uint64_t read_cr3(void) {
    uint64_t value;
    __asm__ volatile("mov %%cr3, %0" : "=r"(value));
    return value;
}

static void invalidate_page(uint64_t virtual_address) {
    __asm__ volatile("invlpg (%0)" : : "r"(virtual_address) : "memory");
}

static uint64_t *physical_to_virtual(uint64_t physical_address) {
    if (!initialized) {
        return NULL;
    }

    return (uint64_t *)(uintptr_t)(physical_address + hhdm_offset_value);
}

static void zero_page(uint64_t physical_address) {
    uint64_t *page = physical_to_virtual(physical_address);

    if (page == NULL) {
        return;
    }

    for (uint64_t index = 0; index < TABLE_ENTRY_COUNT; index++) {
        page[index] = 0;
    }
}

static uint64_t table_index(uint64_t virtual_address, uint8_t shift) {
    return (virtual_address >> shift) & 0x1FFULL;
}

static uint64_t *next_table(uint64_t *table, uint64_t index, int create) {
    uint64_t entry = table[index];

    if ((entry & VMM_PRESENT) != 0) {
        if ((entry & ENTRY_HUGE_PAGE) != 0) {
            return NULL;
        }

        return physical_to_virtual(entry & ENTRY_ADDRESS_MASK);
    }

    if (!create) {
        return NULL;
    }

    uint64_t new_table_physical = pmm_alloc_page();

    if (new_table_physical == 0) {
        return NULL;
    }

    zero_page(new_table_physical);
    table[index] = new_table_physical | VMM_PRESENT | VMM_WRITABLE;

    return physical_to_virtual(new_table_physical);
}

int vmm_init(const struct limine_hhdm_response *hhdm_response) {
    if (hhdm_response == NULL) {
        return 0;
    }

    hhdm_offset_value = hhdm_response->offset;
    root_table_physical = read_cr3() & ENTRY_ADDRESS_MASK;

    if (root_table_physical == 0) {
        hhdm_offset_value = 0;
        return 0;
    }

    initialized = 1;
    return 1;
}

int vmm_map_page(
    uint64_t virtual_address,
    uint64_t physical_address,
    uint64_t flags
) {
    if (!initialized) {
        return 0;
    }

    if ((virtual_address & (VMM_PAGE_SIZE - 1ULL)) != 0 ||
        (physical_address & (VMM_PAGE_SIZE - 1ULL)) != 0) {
        return 0;
    }

    uint64_t *pml4 = physical_to_virtual(root_table_physical);

    if (pml4 == NULL) {
        return 0;
    }

    uint64_t *pdpt = next_table(
        pml4,
        table_index(virtual_address, 39),
        1
    );

    if (pdpt == NULL) {
        return 0;
    }

    uint64_t *pd = next_table(
        pdpt,
        table_index(virtual_address, 30),
        1
    );

    if (pd == NULL) {
        return 0;
    }

    uint64_t *pt = next_table(
        pd,
        table_index(virtual_address, 21),
        1
    );

    if (pt == NULL) {
        return 0;
    }

    uint64_t page_index = table_index(virtual_address, 12);

    if ((pt[page_index] & VMM_PRESENT) != 0) {
        return 0;
    }

    pt[page_index] =
        (physical_address & ENTRY_ADDRESS_MASK) |
        flags |
        VMM_PRESENT;

    invalidate_page(virtual_address);
    return 1;
}

int vmm_unmap_page(uint64_t virtual_address) {
    if (!initialized) {
        return 0;
    }

    if ((virtual_address & (VMM_PAGE_SIZE - 1ULL)) != 0) {
        return 0;
    }

    uint64_t *pml4 = physical_to_virtual(root_table_physical);

    if (pml4 == NULL) {
        return 0;
    }

    uint64_t *pdpt = next_table(
        pml4,
        table_index(virtual_address, 39),
        0
    );

    if (pdpt == NULL) {
        return 0;
    }

    uint64_t *pd = next_table(
        pdpt,
        table_index(virtual_address, 30),
        0
    );

    if (pd == NULL) {
        return 0;
    }

    uint64_t *pt = next_table(
        pd,
        table_index(virtual_address, 21),
        0
    );

    if (pt == NULL) {
        return 0;
    }

    uint64_t page_index = table_index(virtual_address, 12);

    if ((pt[page_index] & VMM_PRESENT) == 0) {
        return 0;
    }

    pt[page_index] = 0;
    invalidate_page(virtual_address);
    return 1;
}

uint64_t vmm_translate(uint64_t virtual_address) {
    if (!initialized) {
        return 0;
    }

    uint64_t *pml4 = physical_to_virtual(root_table_physical);

    if (pml4 == NULL) {
        return 0;
    }

    uint64_t pml4_entry = pml4[table_index(virtual_address, 39)];

    if ((pml4_entry & VMM_PRESENT) == 0) {
        return 0;
    }

    uint64_t *pdpt = physical_to_virtual(pml4_entry & ENTRY_ADDRESS_MASK);

    if (pdpt == NULL) {
        return 0;
    }

    uint64_t pdpt_entry = pdpt[table_index(virtual_address, 30)];

    if ((pdpt_entry & VMM_PRESENT) == 0) {
        return 0;
    }

    if ((pdpt_entry & ENTRY_HUGE_PAGE) != 0) {
        return (pdpt_entry & 0x000FFFFFC0000000ULL) |
               (virtual_address & 0x3FFFFFFFULL);
    }

    uint64_t *pd = physical_to_virtual(pdpt_entry & ENTRY_ADDRESS_MASK);

    if (pd == NULL) {
        return 0;
    }

    uint64_t pd_entry = pd[table_index(virtual_address, 21)];

    if ((pd_entry & VMM_PRESENT) == 0) {
        return 0;
    }

    if ((pd_entry & ENTRY_HUGE_PAGE) != 0) {
        return (pd_entry & 0x000FFFFFFFE00000ULL) |
               (virtual_address & 0x1FFFFFULL);
    }

    uint64_t *pt = physical_to_virtual(pd_entry & ENTRY_ADDRESS_MASK);

    if (pt == NULL) {
        return 0;
    }

    uint64_t pt_entry = pt[table_index(virtual_address, 12)];

    if ((pt_entry & VMM_PRESENT) == 0) {
        return 0;
    }

    return (pt_entry & ENTRY_ADDRESS_MASK) |
           (virtual_address & 0xFFFULL);
}

uint64_t vmm_hhdm_offset(void) {
    return hhdm_offset_value;
}

uint64_t vmm_root_table(void) {
    return root_table_physical;
}
