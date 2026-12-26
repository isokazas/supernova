#ifndef HEAP_H
#define HEAP_H

#include <stddef.h>

int heap_init(void);
size_t heap_free_bytes(void);

void *malloc(size_t size);
void free(void *ptr);
void *calloc(size_t count, size_t size);

#endif
