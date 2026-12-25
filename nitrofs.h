#ifndef NITROFS_H
#define NITROFS_H

#include <stddef.h>
#include <stdint.h>

#define NITROFS_MAX_FILES 16
#define NITROFS_NAME_MAX 23
#define NITROFS_MAX_FILE_SIZE 4096

typedef enum {
    NITROFS_OK = 0,
    NITROFS_ERR_IO = -1,
    NITROFS_ERR_CORRUPT = -2,
    NITROFS_ERR_INVALID = -3,
    NITROFS_ERR_EXISTS = -4,
    NITROFS_ERR_NOT_FOUND = -5,
    NITROFS_ERR_FULL = -6,
    NITROFS_ERR_TOO_LARGE = -7,
    NITROFS_ERR_BUFFER_SMALL = -8
} nitrofs_result_t;

int nitrofs_init(void);
int nitrofs_create(const char *name, const void *contents, uint32_t size);
int nitrofs_delete(const char *name);
int nitrofs_read(const char *name, void *buffer, size_t capacity,
                 uint32_t *bytes_read);
size_t nitrofs_file_count(void);
int nitrofs_get_file(size_t index, char *name, size_t name_capacity,
                     uint32_t *size);
const char *nitrofs_result_string(int result);

#endif
