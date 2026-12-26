#include <stdint.h>
#include <stddef.h>
#include "heap.h"
#include "memory.h"

#define HEAP_MAGIC 0x4E495452u
#define HEAP_ALIGNMENT 8u
#define HEAP_GROWTH_PAGES 16u

typedef struct heap_block {
    struct heap_block *next;
    size_t size;
    uint32_t magic;
    uint32_t free;
} heap_block_t;

static heap_block_t *blocks;

static size_t header_size(void) {
    return (sizeof(heap_block_t) + HEAP_ALIGNMENT - 1) & ~(HEAP_ALIGNMENT - 1);
}

static void insert_block(heap_block_t *block) {
    heap_block_t **position = &blocks;
    while (*position &&
           (uintptr_t)*position < (uintptr_t)block) {
        position = &(*position)->next;
    }
    block->next = *position;
    *position = block;
}

static int add_region(size_t pages) {
    void *region = page_alloc_contiguous(pages);
    if (!region) return 0;

    heap_block_t *block = (heap_block_t *)region;
    block->size = pages * PAGE_SIZE - header_size();
    block->magic = HEAP_MAGIC;
    block->free = 1;
    insert_block(block);
    return 1;
}

int heap_init(void) {
    blocks = NULL;
    return add_region(HEAP_GROWTH_PAGES) || add_region(1);
}

static void coalesce(void) {
    heap_block_t *block = blocks;
    while (block && block->next) {
        heap_block_t *next = block->next;
        uintptr_t end = (uintptr_t)block + header_size() + block->size;
        if (block->free && next->free && end == (uintptr_t)next) {
            block->size += header_size() + next->size;
            block->next = next->next;
        } else {
            block = next;
        }
    }
}

void *malloc(size_t size) {
    if (!blocks || !size ||
        size > (size_t)-1 - header_size() - PAGE_SIZE + 1) {
        return NULL;
    }
    size = (size + HEAP_ALIGNMENT - 1) & ~(HEAP_ALIGNMENT - 1);

    for (;;) {
        for (heap_block_t *block = blocks; block; block = block->next) {
            if (!block->free || block->size < size) continue;
            size_t remainder = block->size - size;
            if (remainder >= header_size() + HEAP_ALIGNMENT) {
                heap_block_t *split =
                    (heap_block_t *)((uint8_t *)block + header_size() + size);
                split->size = remainder - header_size();
                split->magic = HEAP_MAGIC;
                split->free = 1;
                split->next = block->next;
                block->next = split;
                block->size = size;
            }
            block->free = 0;
            return (uint8_t *)block + header_size();
        }

        size_t pages = (size + header_size() + PAGE_SIZE - 1) / PAGE_SIZE;
        if (!add_region(pages)) return NULL;
    }
}

void free(void *ptr) {
    if (!ptr) return;
    for (heap_block_t *block = blocks; block; block = block->next) {
        if ((uint8_t *)block + header_size() == (uint8_t *)ptr &&
            block->magic == HEAP_MAGIC && !block->free) {
            block->free = 1;
            coalesce();
            return;
        }
    }
}

void *calloc(size_t count, size_t size) {
    if (size && count > (size_t)-1 / size) return NULL;
    size_t total = count * size;
    uint8_t *memory = (uint8_t *)malloc(total);
    if (memory) {
        for (size_t i = 0; i < total; ++i) memory[i] = 0;
    }
    return memory;
}

size_t heap_free_bytes(void) {
    size_t total = 0;
    for (heap_block_t *block = blocks; block; block = block->next) {
        if (block->free) total += block->size;
    }
    return total;
}
