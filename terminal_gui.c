#include <stdint.h>
#include "graphics.h"
#include "terminal_gui.h"

#define TERM_COLS 48
#define TERM_ROWS 17
#define VGA_WIDTH TERM_COLS
#define VGA_HEIGHT TERM_ROWS
#define VGA_COLOR 0x0F
static volatile uint16_t terminal_cells[TERM_COLS * TERM_ROWS];
#define VGA_MEMORY terminal_cells
#include "terminal.c"

static int initialized;
static char input_line[LINE_MAX];
static unsigned int input_length;

static uint8_t color_from_vga(unsigned int color) {
    static const uint8_t colors[16] = {
        COLOR_BLACK, COLOR_BLUE, COLOR_GREEN, COLOR_CYAN,
        COLOR_RED, COLOR_MAGENTA, COLOR_BROWN, COLOR_LIGHT_GRAY,
        COLOR_DARK_GRAY, COLOR_LIGHT_BLUE, COLOR_LIGHT_GREEN, COLOR_LIGHT_CYAN,
        COLOR_LIGHT_RED, COLOR_LIGHT_MAGENTA, COLOR_YELLOW, COLOR_WHITE
    };
    return colors[color & 15];
}

void terminal_gui_init(void) {
    /* Preserve the shell buffer, filesystem, cwd, and history when reopened. */
    if (initialized) return;
    initialized = 1;
    input_length = 0;
    input_line[0] = '\0';
    terminal_init();
    terminal_print_prompt();
}

void terminal_gui_input(char c) {
    if (c == '\n') {
        term_putc('\n');
        input_line[input_length] = '\0';
        terminal_process_line(input_line);
        input_length = 0;
        input_line[0] = '\0';
        terminal_print_prompt();
    } else if (c == '\b') {
        if (input_length) {
            --input_length;
            input_line[input_length] = '\0';
            term_putc('\b');
        }
    } else if (c >= 32 && c <= 126 && input_length < LINE_MAX - 1) {
        input_line[input_length++] = c;
        input_line[input_length] = '\0';
        term_putc(c);
    }
}

void terminal_gui_draw(int x, int y, int columns, int rows) {
    if (columns < 0 || rows < 0) return;
    if (columns > TERM_COLS) columns = TERM_COLS;
    if (rows > TERM_ROWS) rows = TERM_ROWS;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {
            uint16_t cell = terminal_cells[row * TERM_COLS + col];
            char ch = (char)(cell & 0xFF);
            uint8_t attr = (uint8_t)(cell >> 8);
            if (ch < 32 || ch > 122) ch = ' ';
            gfx_draw_char(x + col * 6, y + row * 8, ch,
                          color_from_vga(attr & 0x0F), color_from_vga((attr >> 4) & 0x07));
        }
    }
}
