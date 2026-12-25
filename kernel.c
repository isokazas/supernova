#include <stdint.h>

typedef struct {
    uint16_t pitch;
    uint16_t width;
    uint16_t height;
    uint16_t bits_per_pixel;
    uint32_t framebuffer;
    uint8_t valid;
} video_boot_info_t;

#define VGA ((volatile uint16_t*)0xB8000)
#define VIDEO_BOOT_INFO ((volatile const video_boot_info_t*)0x0600)

static char fallback_message[] = "VBE 640x400 unavailable";

static void show_text_fallback(void) {
    for (uint32_t i = 0; fallback_message[i]; i++) {
        VGA[i] = (uint16_t)(fallback_message[i] | (0x0F << 8));
    }
}

static void draw_test_pattern(const volatile video_boot_info_t* video) {
    volatile uint8_t* framebuffer =
        (volatile uint8_t*)(uintptr_t)video->framebuffer;

    for (uint32_t y = 0; y < video->height; y++) {
        for (uint32_t x = 0; x < video->width; x++) {
            uint8_t color = (uint8_t)(1 + (x / 80) + 8 * (y / 50));
            framebuffer[y * video->pitch + x] = color;
        }
    }
}

void kernel_main(void) {
    const volatile video_boot_info_t* video = VIDEO_BOOT_INFO;

    if (!video->valid || video->width != 640 || video->height != 400 ||
        video->bits_per_pixel != 8 || video->pitch < video->width ||
        video->framebuffer == 0) {
        show_text_fallback();
    } else {
        draw_test_pattern(video);
    }

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
