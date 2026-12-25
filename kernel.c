#include "desktop.h"
#include "graphics.h"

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
    desktop_init();
    desktop_run();
    for (;;) __asm__ volatile ("hlt");
}
