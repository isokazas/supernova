#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>

#define GFX_WIDTH 320
#define GFX_HEIGHT 200
#define GFX_SCALE 2
#define VBE_WIDTH (GFX_WIDTH * GFX_SCALE)
#define VBE_HEIGHT (GFX_HEIGHT * GFX_SCALE)
#define GFX_FRAME_BYTES (GFX_WIDTH * GFX_HEIGHT)
#define VIDEO_BOOT_INFO_ADDRESS 0x0600

typedef struct {
    uint16_t pitch;
    uint16_t width;
    uint16_t height;
    uint16_t bits_per_pixel;
    uint32_t framebuffer;
    uint8_t valid;
} video_boot_info_t;

#define COLOR_BLACK 0x00
#define COLOR_BLUE 0x01
#define COLOR_GREEN 0x02
#define COLOR_CYAN 0x03
#define COLOR_RED 0x04
#define COLOR_MAGENTA 0x05
#define COLOR_BROWN 0x06
#define COLOR_LIGHT_GRAY 0x07
#define COLOR_DARK_GRAY 0x08
#define COLOR_LIGHT_BLUE 0x09
#define COLOR_LIGHT_GREEN 0x0A
#define COLOR_LIGHT_CYAN 0x0B
#define COLOR_LIGHT_RED 0x0C
#define COLOR_LIGHT_MAGENTA 0x0D
#define COLOR_YELLOW 0x0E
#define COLOR_WHITE 0x0F

int gfx_init(void);
void gfx_present(void);
void gfx_clear(uint8_t color);
void gfx_put_pixel(int x, int y, uint8_t color);
void gfx_fill_rect(int x, int y, int w, int h, uint8_t color);
void gfx_draw_rect(int x, int y, int w, int h, uint8_t border, uint8_t fill);
void gfx_draw_char(int x, int y, char c, uint8_t fg, uint8_t bg);
void gfx_draw_string(int x, int y, const char *text, uint8_t fg, uint8_t bg);

#endif
