#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "memory.h"

static e820_map_t map;

static void set_entry(uint32_t index, uint64_t base, uint64_t length,
                     uint32_t type) {
    map.entries[index].base = base;
    map.entries[index].length = length;
    map.entries[index].type = type;
    map.entries[index].attributes = 1;
}

int main(void) {
    map.count = 1;
    map.entry_size = E820_ENTRY_SIZE;
    set_entry(0, 0, 32 * 1024 * 1024, 1);
    assert(page_allocator_init(&map, 0x100000, 0x180000, 0x200000, 0x20000));
    assert(page_count_free() == 7776);

    void *page = page_alloc();
    assert((uintptr_t)page == 0x180000);
    assert(page_count_free() == 7775);
    assert(page_free(page));
    assert(!page_free(page));
    assert(!page_free((void *)(uintptr_t)0x100000));
    assert(!page_free((void *)(uintptr_t)0x180001));

    void *run = page_alloc_contiguous(3);
    assert((uintptr_t)run == 0x180000);
    assert(page_count_free() == 7773);
    assert(!page_free_contiguous(run, 4));
    assert(page_free_contiguous(run, 3));
    assert(!page_free_contiguous(run, 3));
    assert(page_count_free() == 7776);

    map.count = 3;
    set_entry(0, 0, 2 * 1024 * 1024, 1);
    set_entry(1, 2 * 1024 * 1024, 2 * 1024 * 1024, 2);
    set_entry(2, 4 * 1024 * 1024, 2 * 1024 * 1024, 1);
    assert(page_allocator_init(&map, 0x100000, 0x100000, 0, 0));
    assert(page_count_free() == 768);
    run = page_alloc_contiguous(257);
    assert((uintptr_t)run == 4 * 1024 * 1024);
    assert(page_free_contiguous(run, 257));

    map.count = 0;
    assert(!page_allocator_init(&map, 0, 0, 0, 0));
    puts("memory allocator tests passed");
    return 0;
}
