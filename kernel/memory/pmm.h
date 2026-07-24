#ifndef ILTD_PMM_H
#define ILTD_PMM_H
#include <stdint.h>
#include "../limine.h"
#define PMM_PAGE_SIZE 4096ull
void pmm_init(struct limine_memmap_response*);uint64_t pmm_alloc_page(void);void pmm_free_page(uint64_t);uint64_t pmm_total_pages(void);uint64_t pmm_free_pages(void);uint64_t pmm_used_pages(void);
#endif
