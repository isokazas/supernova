#ifndef BOOT_INFO_H
#define BOOT_INFO_H

#include <stdint.h>

#define VIDEO_BOOT_INFO_ADDRESS 0x0600
#define E820_MAP_ADDRESS 0x0700
#define E820_MAP_MAX_ENTRIES 32
#define E820_ENTRY_SIZE 24

typedef struct {
    uint16_t pitch;
    uint16_t width;
    uint16_t height;
    uint16_t bits_per_pixel;
    uint32_t framebuffer;
    uint8_t valid;
} video_boot_info_t;

typedef struct __attribute__((packed)) {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t attributes;
} e820_entry_t;

typedef struct {
    uint32_t count;
    uint32_t entry_size;
    e820_entry_t entries[E820_MAP_MAX_ENTRIES];
} e820_map_t;

#endif
