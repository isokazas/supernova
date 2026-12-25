#include <stdint.h>
#include <stddef.h>
#include "memory.h"

#define MAX_PHYSICAL_ADDRESS 0x100000000ULL
#define PHYSICAL_PAGE_COUNT  0x100000
#define BITMAP_BYTES         (PHYSICAL_PAGE_COUNT / 8)
#define FIRST_ALLOCATABLE_PAGE (0x100000 / PAGE_SIZE)

static uint8_t usable_bitmap[BITMAP_BYTES];
static uint8_t allocated_bitmap[BITMAP_BYTES];
static size_t free_pages;
static int allocator_ready;

static int bitmap_test(const uint8_t *bitmap, uint32_t page) {
    return (bitmap[page >> 3] >> (page & 7)) & 1;
}

static void bitmap_set(uint8_t *bitmap, uint32_t page) {
    bitmap[page >> 3] |= (uint8_t)(1u << (page & 7));
}

static void bitmap_clear(uint8_t *bitmap, uint32_t page) {
    bitmap[page >> 3] &= (uint8_t)~(1u << (page & 7));
}

static void expose_range(uint64_t start, uint64_t end) {
    uint32_t first = (uint32_t)((start + PAGE_SIZE - 1) / PAGE_SIZE);
    uint32_t last = (uint32_t)(end / PAGE_SIZE);
    if (first < FIRST_ALLOCATABLE_PAGE) first = FIRST_ALLOCATABLE_PAGE;
    if (last > PHYSICAL_PAGE_COUNT) last = PHYSICAL_PAGE_COUNT;
    for (uint32_t page = first; page < last; ++page) {
        if (!bitmap_test(usable_bitmap, page)) {
            bitmap_set(usable_bitmap, page);
            bitmap_clear(allocated_bitmap, page);
            ++free_pages;
        }
    }
}

static void reserve_range(uint64_t start, uint64_t end) {
    if (start >= MAX_PHYSICAL_ADDRESS) return;
    if (end > MAX_PHYSICAL_ADDRESS) end = MAX_PHYSICAL_ADDRESS;
    uint32_t first = (uint32_t)(start / PAGE_SIZE);
    uint32_t last = (uint32_t)((end + PAGE_SIZE - 1) / PAGE_SIZE);
    if (last > PHYSICAL_PAGE_COUNT) last = PHYSICAL_PAGE_COUNT;
    for (uint32_t page = first; page < last; ++page) {
        if (bitmap_test(usable_bitmap, page) &&
            !bitmap_test(allocated_bitmap, page)) {
            --free_pages;
        }
        bitmap_clear(usable_bitmap, page);
        bitmap_set(allocated_bitmap, page);
    }
}

int page_allocator_init(const e820_map_t *map,
                        uint64_t kernel_start, uint64_t kernel_end,
                        uint64_t framebuffer_start, uint64_t framebuffer_size) {
    if (!map || !map->count || map->count > E820_MAP_MAX_ENTRIES ||
        map->entry_size < 20 || map->entry_size > sizeof(e820_entry_t) ||
        kernel_end < kernel_start) {
        return 0;
    }

    for (size_t i = 0; i < BITMAP_BYTES; ++i) {
        usable_bitmap[i] = 0;
        allocated_bitmap[i] = 0xFF;
    }
    free_pages = 0;
    allocator_ready = 0;

    const uint8_t *entries = (const uint8_t *)map + sizeof(map->count) + sizeof(map->entry_size);
    for (uint32_t i = 0; i < map->count; ++i) {
        const e820_entry_t *entry =
            (const e820_entry_t *)(entries + (size_t)i * map->entry_size);
        if (entry->type != 1 || !entry->length ||
            entry->base >= MAX_PHYSICAL_ADDRESS) {
            continue;
        }
        uint64_t end = entry->base + entry->length;
        if (end < entry->base || end > MAX_PHYSICAL_ADDRESS) {
            end = MAX_PHYSICAL_ADDRESS;
        }
        expose_range(entry->base, end);
    }

    reserve_range(0, 0x100000);
    reserve_range(kernel_start, kernel_end);
    if (framebuffer_size &&
        framebuffer_start < MAX_PHYSICAL_ADDRESS &&
        framebuffer_size <= MAX_PHYSICAL_ADDRESS - framebuffer_start) {
        reserve_range(framebuffer_start, framebuffer_start + framebuffer_size);
    }

    allocator_ready = free_pages != 0;
    return allocator_ready;
}

void *page_alloc(void) {
    if (!allocator_ready) return NULL;
    for (uint32_t page = FIRST_ALLOCATABLE_PAGE;
         page < PHYSICAL_PAGE_COUNT; ++page) {
        if (bitmap_test(usable_bitmap, page) &&
            !bitmap_test(allocated_bitmap, page)) {
            bitmap_set(allocated_bitmap, page);
            --free_pages;
            return (void *)(uintptr_t)(page * PAGE_SIZE);
        }
    }
    return NULL;
}

void *page_alloc_contiguous(size_t pages) {
    if (!allocator_ready || !pages || pages > PHYSICAL_PAGE_COUNT) return NULL;
    size_t run = 0;
    uint32_t first = FIRST_ALLOCATABLE_PAGE;
    for (uint32_t page = FIRST_ALLOCATABLE_PAGE;
         page < PHYSICAL_PAGE_COUNT; ++page) {
        if (bitmap_test(usable_bitmap, page) &&
            !bitmap_test(allocated_bitmap, page)) {
            if (!run) first = page;
            if (++run == pages) {
                for (uint32_t allocated = first; allocated <= page; ++allocated)
                    bitmap_set(allocated_bitmap, allocated);
                free_pages -= pages;
                return (void *)(uintptr_t)(first * PAGE_SIZE);
            }
        } else {
            run = 0;
        }
    }
    return NULL;
}

int page_free(void *address) {
    uintptr_t physical = (uintptr_t)address;
    if (!allocator_ready || physical % PAGE_SIZE ||
        physical >= MAX_PHYSICAL_ADDRESS) {
        return 0;
    }
    uint32_t page = (uint32_t)(physical / PAGE_SIZE);
    if (page < FIRST_ALLOCATABLE_PAGE ||
        !bitmap_test(usable_bitmap, page) ||
        !bitmap_test(allocated_bitmap, page)) {
        return 0;
    }
    bitmap_clear(allocated_bitmap, page);
    ++free_pages;
    return 1;
}

int page_free_contiguous(void *address, size_t pages) {
    uintptr_t physical = (uintptr_t)address;
    if (!allocator_ready || !pages || physical % PAGE_SIZE ||
        physical >= MAX_PHYSICAL_ADDRESS ||
        pages > PHYSICAL_PAGE_COUNT - physical / PAGE_SIZE) {
        return 0;
    }
    uint32_t first = (uint32_t)(physical / PAGE_SIZE);
    if (first < FIRST_ALLOCATABLE_PAGE) return 0;
    for (size_t i = 0; i < pages; ++i) {
        uint32_t page = first + (uint32_t)i;
        if (!bitmap_test(usable_bitmap, page) ||
            !bitmap_test(allocated_bitmap, page)) {
            return 0;
        }
    }
    for (size_t i = 0; i < pages; ++i)
        bitmap_clear(allocated_bitmap, first + (uint32_t)i);
    free_pages += pages;
    return 1;
}

size_t page_count_free(void) {
    return allocator_ready ? free_pages : 0;
}
