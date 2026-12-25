#ifndef MEMORY_H
#define MEMORY_H

#include <stddef.h>
#include <stdint.h>
#include "boot_info.h"

#define PAGE_SIZE 4096u

int page_allocator_init(const e820_map_t *map,
                        uint64_t kernel_start, uint64_t kernel_end,
                        uint64_t framebuffer_start, uint64_t framebuffer_size);
void *page_alloc(void);
void *page_alloc_contiguous(size_t pages);
int page_free(void *address);
int page_free_contiguous(void *address, size_t pages);
size_t page_count_free(void);

#endif
