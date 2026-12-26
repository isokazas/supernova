#include "desktop.h"
#include "graphics.h"
#include "heap.h"
#include "memory.h"
#include "nitrofs.h"

extern uint8_t __kernel_start;
extern uint8_t __kernel_end;

static int memory_init(void) {
    const e820_map_t *map = (const e820_map_t *)E820_MAP_ADDRESS;
    const volatile video_boot_info_t *video =
        (const volatile video_boot_info_t *)VIDEO_BOOT_INFO_ADDRESS;
    uint64_t framebuffer_size = 0;
    if (video->valid) {
        framebuffer_size = (uint64_t)video->pitch * video->height;
    }
    if (!page_allocator_init(map,
                             (uintptr_t)&__kernel_start,
                             (uintptr_t)&__kernel_end,
                             video->framebuffer,
                             framebuffer_size)) {
        return 0;
    }
    return heap_init();
}

static void show_video_fallback(void) {
    static const char message[] = "VBE 640x400 unavailable";
    volatile uint16_t *text = (volatile uint16_t *)0xB8000;
    for (uint32_t i = 0; message[i]; ++i) {
        text[i] = (uint16_t)(message[i] | (0x0F << 8));
    }
}

void kernel_main(void) {
    if (!gfx_init()) {
        show_video_fallback();
        for (;;) __asm__ volatile ("hlt");
    }
    if (!memory_init()) {
        gfx_clear(COLOR_BLACK);
        gfx_draw_string(12, 12, "MEMORY INIT FAILED", COLOR_WHITE, COLOR_BLACK);
        gfx_present();
        for (;;) __asm__ volatile ("hlt");
    }
    if (nitrofs_init() != NITROFS_OK) {
        gfx_clear(COLOR_BLACK);
        gfx_draw_string(12, 12, "NITROFS INIT FAILED", COLOR_WHITE, COLOR_BLACK);
        gfx_draw_string(12, 28, "DISK ERROR OR UNKNOWN FORMAT", COLOR_WHITE, COLOR_BLACK);
        gfx_present();
        for (;;) __asm__ volatile ("hlt");
    }
    desktop_init();
    desktop_run();
    for (;;) __asm__ volatile ("hlt");
}
