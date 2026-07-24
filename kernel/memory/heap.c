#include "memory/heap.h"

#include <stddef.h>
#include <stdint.h>

#define HEAP_CAPACITY (2ULL * 1024ULL * 1024ULL)
#define HEAP_ALIGNMENT 16ULL
#define BLOCK_MAGIC 0x48454150424C4F43ULL

typedef struct heap_block {
    uint64_t magic;
    size_t size;
    int free;

    struct heap_block *previous;
    struct heap_block *next;
} heap_block_t;

static uint8_t kernel_heap[HEAP_CAPACITY]
    __attribute__((aligned(HEAP_ALIGNMENT)));

static heap_block_t *first_block = NULL;
static size_t used_bytes = 0;

static size_t align_up(size_t value, size_t alignment) {
    if (alignment == 0) {
        return value;
    }

    size_t remainder = value % alignment;

    if (remainder == 0) {
        return value;
    }

    return value + alignment - remainder;
}

static void memory_zero(void *destination, size_t size) {
    uint8_t *bytes = destination;

    for (size_t index = 0; index < size; index++) {
        bytes[index] = 0;
    }
}

static int valid_block(const heap_block_t *block) {
    if (block == NULL) {
        return 0;
    }

    uintptr_t heap_start = (uintptr_t)&kernel_heap[0];
    uintptr_t heap_end = heap_start + HEAP_CAPACITY;
    uintptr_t address = (uintptr_t)block;

    if (address < heap_start) {
        return 0;
    }

    if (address + sizeof(heap_block_t) > heap_end) {
        return 0;
    }

    return block->magic == BLOCK_MAGIC;
}

static void split_block(heap_block_t *block, size_t requested_size) {
    size_t minimum_remaining =
        sizeof(heap_block_t) + HEAP_ALIGNMENT;

    if (block->size < requested_size + minimum_remaining) {
        return;
    }

    uint8_t *payload = (uint8_t *)(block + 1);

    heap_block_t *new_block =
        (heap_block_t *)(payload + requested_size);

    new_block->magic = BLOCK_MAGIC;
    new_block->size =
        block->size - requested_size - sizeof(heap_block_t);
    new_block->free = 1;
    new_block->previous = block;
    new_block->next = block->next;

    if (block->next != NULL) {
        block->next->previous = new_block;
    }

    block->next = new_block;
    block->size = requested_size;
}

static void merge_with_next(heap_block_t *block) {
    if (!valid_block(block)) {
        return;
    }

    heap_block_t *next = block->next;

    if (!valid_block(next)) {
        return;
    }

    if (!next->free) {
        return;
    }

    block->size += sizeof(heap_block_t) + next->size;
    block->next = next->next;

    if (next->next != NULL) {
        next->next->previous = block;
    }

    next->magic = 0;
    next->size = 0;
    next->free = 0;
    next->previous = NULL;
    next->next = NULL;
}

void heap_init(void) {
    memory_zero(kernel_heap, HEAP_CAPACITY);

    first_block = (heap_block_t *)&kernel_heap[0];

    first_block->magic = BLOCK_MAGIC;
    first_block->size =
        HEAP_CAPACITY - sizeof(heap_block_t);
    first_block->free = 1;
    first_block->previous = NULL;
    first_block->next = NULL;

    used_bytes = 0;
}

void *kmalloc(size_t size) {
    if (first_block == NULL) {
        return NULL;
    }

    if (size == 0) {
        return NULL;
    }

    size = align_up(size, HEAP_ALIGNMENT);

    heap_block_t *current = first_block;

    while (current != NULL) {
        if (!valid_block(current)) {
            return NULL;
        }

        if (current->free && current->size >= size) {
            split_block(current, size);

            current->free = 0;
            used_bytes += current->size;

            return (void *)(current + 1);
        }

        current = current->next;
    }

    return NULL;
}

void *kcalloc(size_t count, size_t size) {
    if (count == 0 || size == 0) {
        return NULL;
    }

    if (count > SIZE_MAX / size) {
        return NULL;
    }

    size_t total_size = count * size;

    void *pointer = kmalloc(total_size);

    if (pointer == NULL) {
        return NULL;
    }

    memory_zero(pointer, total_size);

    return pointer;
}

void *kmalloc_aligned(size_t size, size_t alignment) {
    /*
     * Temporary implementation for Step 5.
     *
     * Normal heap blocks are aligned to 16 bytes.
     * Page-aligned allocation will be added with the
     * virtual-memory manager in Step 6.
     */
    if (alignment == 0 || alignment <= HEAP_ALIGNMENT) {
        return kmalloc(size);
    }

    if ((alignment & (alignment - 1)) != 0) {
        return NULL;
    }

    size_t extra_size = alignment + sizeof(void *);

    if (size > SIZE_MAX - extra_size) {
        return NULL;
    }

    void *raw_pointer = kmalloc(size + extra_size);

    if (raw_pointer == NULL) {
        return NULL;
    }

    uintptr_t raw_address =
        (uintptr_t)raw_pointer + sizeof(void *);

    uintptr_t aligned_address =
        align_up(raw_address, alignment);

    void **metadata =
        (void **)(aligned_address - sizeof(void *));

    *metadata = raw_pointer;

    return (void *)aligned_address;
}

void kfree(void *pointer) {
    if (pointer == NULL) {
        return;
    }

    heap_block_t *block =
        ((heap_block_t *)pointer) - 1;

    if (!valid_block(block)) {
        /*
         * This may be an aligned allocation.
         */
        void **metadata =
            (void **)((uintptr_t)pointer - sizeof(void *));

        void *raw_pointer = *metadata;

        heap_block_t *raw_block =
            ((heap_block_t *)raw_pointer) - 1;

        if (!valid_block(raw_block)) {
            return;
        }

        block = raw_block;
    }

    if (block->free) {
        return;
    }

    block->free = 1;

    if (used_bytes >= block->size) {
        used_bytes -= block->size;
    } else {
        used_bytes = 0;
    }

    merge_with_next(block);

    if (block->previous != NULL &&
        block->previous->free) {
        merge_with_next(block->previous);
    }
}

size_t heap_total_size(void) {
    return HEAP_CAPACITY - sizeof(heap_block_t);
}

size_t heap_used_size(void) {
    return used_bytes;
}

size_t heap_free_size(void) {
    size_t free_bytes = 0;
    heap_block_t *current = first_block;

    while (current != NULL) {
        if (!valid_block(current)) {
            return 0;
        }

        if (current->free) {
            free_bytes += current->size;
        }

        current = current->next;
    }

    return free_bytes;
}

int heap_validate(void) {
    if (!valid_block(first_block)) {
        return 0;
    }

    heap_block_t *current = first_block;
    heap_block_t *previous = NULL;

    uintptr_t heap_start = (uintptr_t)&kernel_heap[0];
    uintptr_t heap_end = heap_start + HEAP_CAPACITY;

    while (current != NULL) {
        if (!valid_block(current)) {
            return 0;
        }

        if (current->previous != previous) {
            return 0;
        }

        uintptr_t block_end =
            (uintptr_t)(current + 1) + current->size;

        if (block_end > heap_end) {
            return 0;
        }

        previous = current;
        current = current->next;
    }

    return 1;
}
