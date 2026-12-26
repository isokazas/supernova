#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "heap.h"
#include "memory.h"

#define TEST_POOL_PAGES 64
static _Alignas(PAGE_SIZE) uint8_t page_pool[TEST_POOL_PAGES * PAGE_SIZE];
static uint8_t page_used[TEST_POOL_PAGES];

void *page_alloc_contiguous(size_t pages) {
    if (!pages || pages > TEST_POOL_PAGES) return NULL;
    size_t run = 0;
    for (size_t i = 0; i < TEST_POOL_PAGES; ++i) {
        if (!page_used[i]) {
            if (++run == pages) {
                size_t first = i + 1 - pages;
                for (size_t j = first; j <= i; ++j) page_used[j] = 1;
                return &page_pool[first * PAGE_SIZE];
            }
        } else {
            run = 0;
        }
    }
    return NULL;
}

int main(void) {
    assert(heap_init());
    size_t initial_free = heap_free_bytes();

    uint8_t *a = (uint8_t *)malloc(64);
    uint8_t *b = (uint8_t *)malloc(128);
    assert(a && b && (uintptr_t)a % 8 == 0 && (uintptr_t)b % 8 == 0);
    a[0] = 0xA5;
    b[0] = 0x5A;
    free(a);
    free(b);
    assert(heap_free_bytes() == initial_free);

    uint8_t *zeroed = (uint8_t *)calloc(32, 1);
    assert(zeroed);
    for (size_t i = 0; i < 32; ++i) assert(zeroed[i] == 0);
    free(zeroed);
    assert(heap_free_bytes() == initial_free);

    void *large = malloc(70000);
    assert(large);
    free(large);
    assert(heap_free_bytes() > initial_free);
    assert(!calloc((size_t)-1, 2));
    puts("heap tests passed");
    return 0;
}
