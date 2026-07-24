#ifndef ILTD_HEAP_H
#define ILTD_HEAP_H

#include <stddef.h>
#include <stdint.h>

void heap_init(void);

void *kmalloc(size_t size);
void *kcalloc(size_t count, size_t size);
void *kmalloc_aligned(size_t size, size_t alignment);

void kfree(void *pointer);

size_t heap_total_size(void);
size_t heap_used_size(void);
size_t heap_free_size(void);

int heap_validate(void);

#endif
