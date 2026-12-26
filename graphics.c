#include "graphics.h"
#include "memory.h"

static uint8_t *backbuffer;
static volatile uint8_t *framebuffer;
static uint16_t framebuffer_pitch;
static uint16_t screen_width;
static uint16_t screen_height;
static uint8_t pixel_scale;

/* Seven-row, five-pixel glyphs for A-Z and 0-9. Lowercase is uppercased. */
static const uint8_t glyphs[36][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14}
};

int gfx_init(void) {
    const volatile video_boot_info_t *video =
        (const volatile video_boot_info_t *)VIDEO_BOOT_INFO_ADDRESS;
    if (!video->valid || video->bits_per_pixel != 8 ||
        video->framebuffer == 0) {
        return 0;
    }

    if (video->width == 1024 && video->height == 768 &&
        video->pitch >= 1024) {
        screen_width = video->width;
        screen_height = video->height;
        pixel_scale = 1;
    } else if (video->width == 640 && video->height == 400 &&
               video->pitch >= 640) {
        screen_width = 320;
        screen_height = 200;
        pixel_scale = 2;
    } else {
        return 0;
    }

    size_t buffer_size = (size_t)screen_width * screen_height;
    size_t buffer_pages = (buffer_size + PAGE_SIZE - 1) / PAGE_SIZE;
    backbuffer = (uint8_t *)page_alloc_contiguous(buffer_pages);
    if (!backbuffer) return 0;

    framebuffer = (volatile uint8_t *)(uintptr_t)video->framebuffer;
    framebuffer_pitch = video->pitch;
    gfx_clear(COLOR_BLACK);
    gfx_present();
    return 1;
}

int gfx_width(void) {
    return screen_width;
}

int gfx_height(void) {
    return screen_height;
}

int gfx_pixel_scale(void) {
    return pixel_scale;
}

void gfx_present(void) {
    if (pixel_scale == 1) {
        for (uint32_t y = 0; y < screen_height; ++y) {
            volatile uint8_t *destination = framebuffer + y * framebuffer_pitch;
            const uint8_t *source = backbuffer + y * screen_width;
            size_t count = screen_width;
            __asm__ volatile ("cld; rep movsb"
                              : "+D"(destination), "+S"(source), "+c"(count)
                              :
                              : "memory");
        }
        return;
    }

    for (uint32_t y = 0; y < screen_height; ++y) {
        const uint8_t *source = backbuffer + y * screen_width;
        volatile uint16_t *top =
            (volatile uint16_t *)(framebuffer + y * 2 * framebuffer_pitch);
        volatile uint16_t *bottom =
            (volatile uint16_t *)((volatile uint8_t *)top + framebuffer_pitch);
        for (uint32_t x = 0; x < screen_width; ++x) {
            uint16_t color = (uint16_t)(source[x] * 0x0101u);
            top[x] = color;
            bottom[x] = color;
        }
    }
}

void gfx_clear(uint8_t color) {
    if (!backbuffer) return;
    for (int i = 0; i < screen_width * screen_height; ++i)
        backbuffer[i] = color;
}

void gfx_put_pixel(int x, int y, uint8_t color) {
    if (backbuffer && x >= 0 && x < screen_width &&
        y >= 0 && y < screen_height)
        backbuffer[y * screen_width + x] = color;
}

void gfx_fill_rect(int x, int y, int w, int h, uint8_t color) {
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int y1 = y + h > screen_height ? screen_height : y + h;
    int x1 = x + w > screen_width ? screen_width : x + w;
    for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) backbuffer[py * screen_width + px] = color;
}

void gfx_draw_rect(int x, int y, int w, int h, uint8_t border, uint8_t fill) {
    if (w <= 0 || h <= 0) return;
    gfx_fill_rect(x, y, w, h, fill);
    for (int px = x; px < x + w; ++px) {
        gfx_put_pixel(px, y, border);
        gfx_put_pixel(px, y + h - 1, border);
    }
    for (int py = y; py < y + h; ++py) {
        gfx_put_pixel(x, py, border);
        gfx_put_pixel(x + w - 1, py, border);
    }
}

static int glyph_index(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '0' && c <= '9') return 26 + c - '0';
    return -1;
}

static uint8_t punctuation(char c, int row) {
    switch (c) {
        case ' ': return 0;
        case '.': return row == 6 ? 4 : 0;
        case ',': return row == 6 ? 4 : (row == 5 ? 2 : 0);
        case ':': return (row == 2 || row == 5) ? 4 : 0;
        case ';': return row == 2 ? 4 : (row == 5 ? 4 : (row == 6 ? 2 : 0));
        case '-': return row == 3 ? 14 : 0;
        case '_': return row == 6 ? 31 : 0;
        case '/': return (uint8_t)(1u << (row < 5 ? row : 4));
        case '\\': return (uint8_t)(1u << (4 - (row < 5 ? row : 4)));
        case '>': return row == 2 ? 8 : (row == 3 ? 16 : (row == 4 ? 8 : 0));
        case '<': return row == 2 ? 2 : (row == 3 ? 1 : (row == 4 ? 2 : 0));
        case '=': return (row == 2 || row == 4) ? 14 : 0;
        case '+': return row == 3 ? 14 : (row == 1 || row == 2 || row == 4 || row == 5 ? 4 : 0);
        case '*': return row == 2 ? 10 : (row == 3 ? 4 : (row == 4 ? 10 : 0));
        case '!': return row < 5 ? 4 : (row == 6 ? 4 : 0);
        case '?': return row == 0 ? 14 : (row == 1 ? 17 : (row == 2 ? 2 : (row == 3 ? 4 : (row == 6 ? 4 : 0))));
        case '|': return 4;
        case '#': return row == 2 || row == 4 ? 31 : 10;
        case '(': return row == 0 || row == 6 ? 2 : 4;
        case ')': return row == 0 || row == 6 ? 8 : 4;
        case '[': return row == 0 || row == 6 ? 14 : 8;
        case ']': return row == 0 || row == 6 ? 14 : 2;
        case '\'': return row == 0 || row == 1 ? 4 : 0;
        case '"': return row < 2 ? 10 : 0;
        default: return 0;
    }
}

void gfx_draw_char(int x, int y, char c, uint8_t fg, uint8_t bg) {
    int index = glyph_index(c);
    for (int row = 0; row < 7; ++row) {
        uint8_t bits = index >= 0 ? glyphs[index][row] : punctuation(c, row);
        for (int col = 0; col < 5; ++col)
            gfx_put_pixel(x + col, y + row, (bits & (1u << (4 - col))) ? fg : bg);
    }
}

void gfx_draw_string(int x, int y, const char *text, uint8_t fg, uint8_t bg) {
    int origin_x = x;
    while (*text) {
        if (*text == '\n') { y += 9; x = origin_x; }
        else { gfx_draw_char(x, y, *text, fg, bg); x += 6; }
        ++text;
    }
}
