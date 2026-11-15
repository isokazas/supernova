#include <stddef.h>
#include <stdint.h>
#include "graphics.h"
#include "terminal_gui.h"

#define TERM_COLS 80
#define TERM_ROWS 25
#define LINE_CAP 128
#define MAX_FILES 32
#define NAME_CAP 32
#define CONTENT_CAP 256

typedef struct {
    char name[NAME_CAP];
    char content[CONTENT_CAP];
    int used;
    int directory;
} gui_file_t;

/* The graphical shell owns a software text grid; it never touches B8000. */
static char cells[TERM_ROWS][TERM_COLS];
static unsigned int term_row, term_col;
static char input_line[LINE_CAP];
static size_t input_length;
static gui_file_t files[MAX_FILES];
static char current_dir[NAME_CAP];
static char history[8][LINE_CAP];
static unsigned int history_count, history_next;

static size_t str_len(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }
static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a == (unsigned char)*b;
}
static void str_copy(char *dst, const char *src, size_t cap) {
    if (!cap) return;
    size_t i = 0;
    while (i + 1 < cap && src[i]) { dst[i] = src[i]; ++i; }
    dst[i] = '\0';
}
static void clear_cells(void) {
    for (unsigned int r = 0; r < TERM_ROWS; ++r)
        for (unsigned int c = 0; c < TERM_COLS; ++c) cells[r][c] = ' ';
    term_row = term_col = 0;
}
static void scroll(void) {
    for (unsigned int r = 1; r < TERM_ROWS; ++r)
        for (unsigned int c = 0; c < TERM_COLS; ++c) cells[r - 1][c] = cells[r][c];
    for (unsigned int c = 0; c < TERM_COLS; ++c) cells[TERM_ROWS - 1][c] = ' ';
    term_row = TERM_ROWS - 1;
}
static void putc_term(char ch) {
    if (ch == '\r') { term_col = 0; return; }
    if (ch == '\n') { term_col = 0; ++term_row; }
    else if (ch == '\b') {
        if (term_col) --term_col;
        cells[term_row][term_col] = ' ';
    } else {
        cells[term_row][term_col++] = ch;
    }
    if (term_col >= TERM_COLS) { term_col = 0; ++term_row; }
    if (term_row >= TERM_ROWS) scroll();
}
static void print(const char *s) { while (*s) putc_term(*s++); }
static void print_uint(unsigned int value) {
    char buf[12]; unsigned int n = 0;
    if (!value) { putc_term('0'); return; }
    while (value && n < sizeof(buf)) { buf[n++] = (char)('0' + value % 10); value /= 10; }
    while (n) putc_term(buf[--n]);
}
static gui_file_t *find_file(const char *name) {
    for (int i = 0; i < MAX_FILES; ++i)
        if (files[i].used && str_eq(files[i].name, name)) return &files[i];
    return NULL;
}
static void prompt(void) {
    print("A://");
    if (current_dir[0]) { print(current_dir); putc_term('/'); }
    print(" > ");
}
static void add_history(const char *line) {
    str_copy(history[history_next], line, LINE_CAP);
    history_next = (history_next + 1) % 8;
    if (history_count < 8) ++history_count;
}
static void execute(char *line) {
    char *args[8]; int argc = 0; char *p = line;
    while (*p && argc < 8) {
        while (*p == ' ') ++p;
        if (!*p) break;
        args[argc++] = p;
        while (*p && *p != ' ') ++p;
        if (*p) *p++ = '\0';
    }
    if (!argc) return;
    add_history(line);

    if (str_eq(args[0], "help")) {
        print("help say dir mkfile show rmfile mkfolder rmfolder\n");
        print("goto whereami me tasks sysinfo meminfo now past calc ver clr\n");
    } else if (str_eq(args[0], "say")) {
        for (int i = 1; i < argc; ++i) { if (i > 1) putc_term(' '); print(args[i]); }
        putc_term('\n');
    } else if (str_eq(args[0], "clr")) {
        clear_cells();
    } else if (str_eq(args[0], "dir")) {
        int found = 0;
        for (int i = 0; i < MAX_FILES; ++i) if (files[i].used) {
            print(files[i].directory ? "[dir]  " : "[file] "); print(files[i].name); putc_term('\n'); found = 1;
        }
        if (!found) print("(empty)\n");
    } else if (str_eq(args[0], "mkfile") || str_eq(args[0], "mkfolder")) {
        if (argc < 2) { print("usage: mkfile/mkfolder <name>\n"); return; }
        if (find_file(args[1])) { print("already exists\n"); return; }
        gui_file_t *f = NULL;
        for (int i = 0; i < MAX_FILES; ++i) if (!files[i].used) { f = &files[i]; break; }
        if (!f) { print("filesystem table full\n"); return; }
        f->used = 1; f->directory = str_eq(args[0], "mkfolder");
        str_copy(f->name, args[1], NAME_CAP); f->content[0] = '\0';
        if (!f->directory) {
            size_t n = 0;
            for (int i = 2; i < argc && n + 1 < CONTENT_CAP; ++i) {
                if (i > 2 && n + 1 < CONTENT_CAP) f->content[n++] = ' ';
                for (size_t j = 0; args[i][j] && n + 1 < CONTENT_CAP; ++j) f->content[n++] = args[i][j];
            }
            f->content[n] = '\0';
        }
        print(f->directory ? "folder created: " : "created: "); print(f->name); putc_term('\n');
    } else if (str_eq(args[0], "show")) {
        gui_file_t *f = argc > 1 ? find_file(args[1]) : NULL;
        if (!f) print("show: no such file\n");
        else if (f->directory) print("show: is a folder\n");
        else { print(f->content); putc_term('\n'); }
    } else if (str_eq(args[0], "rmfile") || str_eq(args[0], "rmfolder")) {
        gui_file_t *f = argc > 1 ? find_file(args[1]) : NULL;
        if (!f) print("not found\n");
        else { f->used = 0; print("removed: "); print(args[1]); putc_term('\n'); }
    } else if (str_eq(args[0], "whereami")) {
        print("A://"); if (current_dir[0]) { print(current_dir); putc_term('/'); } putc_term('\n');
    } else if (str_eq(args[0], "goto")) {
        if (argc < 2 || str_eq(args[1], "/") || str_eq(args[1], "~")) current_dir[0] = '\0';
        else if (str_eq(args[1], "..")) { if (!current_dir[0]) print("goto: already at root\n"); else current_dir[0] = '\0'; }
        else { gui_file_t *f = find_file(args[1]); if (!f || !f->directory) print("goto: no such folder\n"); else str_copy(current_dir, args[1], NAME_CAP); }
    } else if (str_eq(args[0], "me")) print("root\n");
    else if (str_eq(args[0], "sysinfo")) print("SupernovaOS | x86 | VGA graphics\n");
    else if (str_eq(args[0], "ver")) print("NovaShell v0.1 graphical terminal\n");
    else if (str_eq(args[0], "meminfo")) print("Memory allocator: early development\n");
    else if (str_eq(args[0], "tasks")) print("PID 0  kernel (running)\n");
    else if (str_eq(args[0], "now")) print("Use the CLOCK app for the RTC display.\n");
    else if (str_eq(args[0], "past")) {
        unsigned int start = (history_next + 8 - history_count) % 8;
        for (unsigned int i = 0; i < history_count; ++i) { print(history[(start + i) % 8]); putc_term('\n'); }
    } else if (str_eq(args[0], "calc")) {
        if (argc != 4) print("usage: calc <a> <+|-|*|/> <b>\n");
        else {
            int a = 0, b = 0, sign_a = 1, sign_b = 1; char *pa = args[1], *pb = args[3];
            if (*pa == '-') { sign_a = -1; ++pa; } if (*pb == '-') { sign_b = -1; ++pb; }
            while (*pa >= '0' && *pa <= '9') a = a * 10 + (*pa++ - '0');
            while (*pb >= '0' && *pb <= '9') b = b * 10 + (*pb++ - '0');
            a *= sign_a; b *= sign_b; int result = 0; char op = args[2][0];
            if (op == '+') result = a + b; else if (op == '-') result = a - b;
            else if (op == '*') result = a * b; else if (op == '/' && b) result = a / b;
            else { print(op == '/' ? "calc: divide by zero\n" : "calc: unknown operator\n"); return; }
            if (result < 0) { putc_term('-'); print_uint((unsigned int)(-result)); } else print_uint((unsigned int)result);
            putc_term('\n');
        }
    } else { print(args[0]); print(": command not found (try 'help')\n"); }
}

void terminal_gui_init(void) {
    clear_cells(); input_length = 0; input_line[0] = '\0'; current_dir[0] = '\0';
    for (int i = 0; i < MAX_FILES; ++i) files[i].used = 0;
    history_count = history_next = 0;
    print("NovaShell graphical terminal. Type help.\n"); prompt();
}

void terminal_gui_input(char c) {
    if (c == '\n') {
        putc_term('\n'); input_line[input_length] = '\0'; execute(input_line);
        input_length = 0; input_line[0] = '\0'; prompt();
    } else if (c == '\b') {
        if (input_length) { --input_length; input_line[input_length] = '\0'; putc_term('\b'); }
    } else if (c >= 32 && c <= 126 && input_length < LINE_CAP - 1) {
        input_line[input_length++] = c; input_line[input_length] = '\0'; putc_term(c);
    }
}

void terminal_gui_draw(int x, int y, int columns, int rows) {
    if (columns < 0 || rows < 0) return;
    if (columns > TERM_COLS) columns = TERM_COLS;
    if (rows > TERM_ROWS) rows = TERM_ROWS;
    /* Explicitly paint every cell black first; spaces must never become boxes. */
    gfx_fill_rect(x, y, columns * 6, rows * 8, COLOR_BLACK);
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {
            char ch = cells[row][col];
            if (ch != ' ' && ch != '\0')
                gfx_draw_char(x + col * 6, y + row * 8, ch, COLOR_WHITE, COLOR_BLACK);
        }
    }
}
