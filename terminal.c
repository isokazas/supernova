#include <stdint.h>
#include <stddef.h>

/* The graphical terminal overrides these before including this file. */
#ifndef VGA_WIDTH
#define VGA_WIDTH 80
#endif
#ifndef VGA_HEIGHT
#define VGA_HEIGHT 25
#endif
#ifndef VGA_MEMORY
#define VGA_MEMORY ((volatile uint16_t *)0xB8000)
#endif
#ifndef VGA_COLOR
#define VGA_COLOR 0x0F
#endif

#define MAX_FILES 32
#define MAX_NAME_LEN 32
#define MAX_CONTENT 256
#define HISTORY_SIZE 16
#define LINE_MAX 128
#define MAX_ARGS 8

typedef struct {
    char name[MAX_NAME_LEN];
    char content[MAX_CONTENT];
    int used;
    int is_dir;
} fake_file_t;

static size_t term_row, term_col;
static fake_file_t fs_table[MAX_FILES];
static char current_dir[MAX_NAME_LEN];
static char history[HISTORY_SIZE][LINE_MAX];
static int history_count, history_next;

static uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}
static void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}
static size_t k_strlen(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }
static int k_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}
static void k_strcpy(char *dst, const char *src, size_t cap) {
    if (!cap) return;
    size_t i = 0;
    while (i + 1 < cap && src[i]) { dst[i] = src[i]; ++i; }
    dst[i] = '\0';
}
static void k_memset(void *dst, int value, size_t n) {
    unsigned char *p = (unsigned char *)dst;
    while (n--) *p++ = (unsigned char)value;
}
static void k_itoa(int value, char *buf, int base) {
    char tmp[32]; unsigned int v; int n = 0, negative = 0;
    if (value < 0 && base == 10) { negative = 1; v = (unsigned int)(-(value + 1)) + 1; }
    else v = (unsigned int)value;
    do { int d = v % (unsigned int)base; tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= (unsigned int)base; } while (v);
    if (negative) tmp[n++] = '-';
    int i = 0; while (n) buf[i++] = tmp[--n]; buf[i] = '\0';
}

static void term_scroll(void) {
    volatile uint16_t *vga = VGA_MEMORY;
    for (size_t y = 1; y < VGA_HEIGHT; ++y)
        for (size_t x = 0; x < VGA_WIDTH; ++x)
            vga[(y - 1) * VGA_WIDTH + x] = vga[y * VGA_WIDTH + x];
    for (size_t x = 0; x < VGA_WIDTH; ++x)
        vga[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = (uint16_t)(' ' | (VGA_COLOR << 8));
    term_row = VGA_HEIGHT - 1;
}
static void term_putc(char c) {
    volatile uint16_t *vga = VGA_MEMORY;
    if (c == '\n') { term_col = 0; ++term_row; }
    else if (c == '\r') term_col = 0;
    else if (c == '\b') {
        if (term_col) --term_col;
        vga[term_row * VGA_WIDTH + term_col] = (uint16_t)(' ' | (VGA_COLOR << 8));
    } else {
        vga[term_row * VGA_WIDTH + term_col] = (uint16_t)((uint8_t)c | (VGA_COLOR << 8));
        if (++term_col >= VGA_WIDTH) { term_col = 0; ++term_row; }
    }
    if (term_row >= VGA_HEIGHT) term_scroll();
}
static void term_print(const char *s) { while (*s) term_putc(*s++); }
static void term_clear(void) {
    volatile uint16_t *vga = VGA_MEMORY;
    for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i)
        vga[i] = (uint16_t)(' ' | (VGA_COLOR << 8));
    term_row = term_col = 0;
}
static fake_file_t *fs_find(const char *name) {
    for (int i = 0; i < MAX_FILES; ++i)
        if (fs_table[i].used && k_strcmp(fs_table[i].name, name) == 0) return &fs_table[i];
    return NULL;
}
static fake_file_t *fs_create(const char *name, int is_dir) {
    if (fs_find(name)) return NULL;
    for (int i = 0; i < MAX_FILES; ++i) if (!fs_table[i].used) {
        fs_table[i].used = 1; fs_table[i].is_dir = is_dir;
        fs_table[i].content[0] = '\0'; k_strcpy(fs_table[i].name, name, MAX_NAME_LEN);
        return &fs_table[i];
    }
    return NULL;
}
static int fs_delete(const char *name) { fake_file_t *f = fs_find(name); if (!f) return -1; f->used = 0; return 0; }
static void print_current_path(void) {
    term_print("A://");
    if (current_dir[0]) { term_print(current_dir); term_putc('/'); }
}
static void history_add(const char *line) {
    k_strcpy(history[history_next], line, LINE_MAX);
    history_next = (history_next + 1) % HISTORY_SIZE;
    if (history_count < HISTORY_SIZE) ++history_count;
}

static void cmd_help(int argc, char **argv) {
    (void)argc; (void)argv;
    term_print("help clr say dir show mkfile rmfile mkfolder rmfolder\n");
    term_print("goto whereami me tasks sysinfo meminfo now past calc ver reboot halt\n");
}
static void cmd_say(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) { if (i > 1) term_putc(' '); term_print(argv[i]); }
    term_putc('\n');
}
static void cmd_dir(int argc, char **argv) {
    (void)argc; (void)argv; int found = 0;
    for (int i = 0; i < MAX_FILES; ++i) if (fs_table[i].used) {
        term_print(fs_table[i].is_dir ? "[dir]  " : "[file] "); term_print(fs_table[i].name); term_putc('\n'); found = 1;
    }
    if (!found) term_print("(empty)\n");
}
static void cmd_mkfile(int argc, char **argv) {
    if (argc < 2) { term_print("usage: mkfile <filename> [content...]\n"); return; }
    fake_file_t *f = fs_create(argv[1], 0);
    if (!f) { term_print("mkfile: exists already or table full\n"); return; }
    size_t n = 0;
    for (int i = 2; i < argc && n + 1 < MAX_CONTENT; ++i) {
        if (i > 2 && n + 1 < MAX_CONTENT) f->content[n++] = ' ';
        for (size_t j = 0; argv[i][j] && n + 1 < MAX_CONTENT; ++j) f->content[n++] = argv[i][j];
    }
    f->content[n] = '\0'; term_print("created: "); term_print(f->name); term_putc('\n');
}
static void cmd_show(int argc, char **argv) {
    if (argc < 2) { term_print("usage: show <filename>\n"); return; }
    fake_file_t *f = fs_find(argv[1]);
    if (!f) term_print("show: no such file\n");
    else if (f->is_dir) term_print("show: is a folder\n");
    else { term_print(f->content); term_putc('\n'); }
}
static void cmd_rmfile(int argc, char **argv) {
    if (argc < 2) { term_print("usage: rmfile <filename>\n"); return; }
    if (!fs_delete(argv[1])) { term_print("removed: "); term_print(argv[1]); term_putc('\n'); }
    else term_print("rmfile: no such file\n");
}
static void cmd_mkfolder(int argc, char **argv) {
    if (argc < 2) { term_print("usage: mkfolder <name>\n"); return; }
    if (fs_create(argv[1], 1)) { term_print("folder created: "); term_print(argv[1]); term_putc('\n'); }
    else term_print("mkfolder: exists already or table full\n");
}
static void cmd_rmfolder(int argc, char **argv) {
    if (argc < 2) { term_print("usage: rmfolder <name>\n"); return; }
    fake_file_t *f = fs_find(argv[1]);
    if (!f || !f->is_dir) { term_print("rmfolder: no such folder\n"); return; }
    fs_delete(argv[1]); term_print("folder removed: "); term_print(argv[1]); term_putc('\n');
}
static void cmd_goto(int argc, char **argv) {
    if (argc < 2) { print_current_path(); term_putc('\n'); return; }
    if (!k_strcmp(argv[1], "/") || !k_strcmp(argv[1], "~")) { current_dir[0] = '\0'; print_current_path(); term_putc('\n'); return; }
    if (!k_strcmp(argv[1], "..")) {
        if (!current_dir[0]) { term_print("goto: already at root\n"); return; }
        int i = (int)k_strlen(current_dir) - 1; while (i > 0 && current_dir[i] != '/') --i; current_dir[i] = '\0';
        print_current_path(); term_putc('\n'); return;
    }
    fake_file_t *f = fs_find(argv[1]);
    if (!f || !f->is_dir) { term_print("goto: no such folder\n"); return; }
    k_strcpy(current_dir, argv[1], sizeof(current_dir)); print_current_path(); term_putc('\n');
}
static void cmd_tasks(int argc, char **argv) {
    (void)argc; (void)argv; term_print("PID  STATE      NAME\n0    running    kernel_main\n1    running    terminal\n");
}
static void cmd_now(int argc, char **argv) {
    (void)argc; (void)argv;
    uint8_t sec = inb(0x71); outb(0x70, 0x00); sec = inb(0x71);
    outb(0x70, 0x02); uint8_t min = inb(0x71);
    outb(0x70, 0x04); uint8_t hour = inb(0x71);
    uint8_t values[3] = {hour, min, sec};
    for (int i = 0; i < 3; ++i) {
        unsigned int v = (unsigned int)((values[i] & 15) + (values[i] >> 4) * 10);
        if (v < 10) term_putc('0'); char b[12]; k_itoa((int)v, b, 10); term_print(b);
        if (i != 2) term_putc(':');
    }
    term_print(" (RTC)\n");
}
static void cmd_past(int argc, char **argv) {
    (void)argc; (void)argv; int start = (history_next - history_count + HISTORY_SIZE) % HISTORY_SIZE;
    for (int i = 0; i < history_count; ++i) { term_print(history[(start + i) % HISTORY_SIZE]); term_putc('\n'); }
}
static void cmd_calc(int argc, char **argv) {
    if (argc != 4) { term_print("usage: calc <a> <+|-|*|/> <b>\n"); return; }
    char *a = argv[1], *b = argv[3]; int sign_a = 1, sign_b = 1, av = 0, bv = 0;
    if (*a == '-') { sign_a = -1; ++a; } if (*b == '-') { sign_b = -1; ++b; }
    while (*a >= '0' && *a <= '9') av = av * 10 + (*a++ - '0');
    while (*b >= '0' && *b <= '9') bv = bv * 10 + (*b++ - '0');
    av *= sign_a; bv *= sign_b; int result; char op = argv[2][0];
    if (op == '+') result = av + bv; else if (op == '-') result = av - bv;
    else if (op == '*') result = av * bv; else if (op == '/') { if (!bv) { term_print("calc: divide by zero\n"); return; } result = av / bv; }
    else { term_print("calc: unknown operator\n"); return; }
    char buf[16]; k_itoa(result, buf, 10); term_print(buf); term_putc('\n');
}
static void terminal_process_line(const char *line) {
    if (!line || !line[0]) return;
    history_add(line);
    static char buf[LINE_MAX]; k_strcpy(buf, line, sizeof(buf));
    char *argv[MAX_ARGS]; int argc = 0; char *p = buf;
    while (*p && argc < MAX_ARGS) { while (*p == ' ') ++p; if (!*p) break; argv[argc++] = p; while (*p && *p != ' ') ++p; if (*p) *p++ = '\0'; }
    if (!argc) return;
#define CMD(name, fn) if (!k_strcmp(argv[0], name)) { fn(argc, argv); return; }
    CMD("help", cmd_help) CMD("say", cmd_say) CMD("dir", cmd_dir)
    CMD("show", cmd_show) CMD("mkfile", cmd_mkfile) CMD("rmfile", cmd_rmfile)
    CMD("mkfolder", cmd_mkfolder) CMD("rmfolder", cmd_rmfolder) CMD("goto", cmd_goto)
    CMD("whereami", cmd_goto) CMD("calc", cmd_calc) CMD("past", cmd_past) CMD("tasks", cmd_tasks) CMD("now", cmd_now)
#undef CMD
    if (!k_strcmp(argv[0], "clr")) { term_clear(); return; }
    if (!k_strcmp(argv[0], "me")) { term_print("root\n"); return; }
    if (!k_strcmp(argv[0], "sysinfo")) { term_print("NovaShell Custom OS | x86\n"); return; }
    if (!k_strcmp(argv[0], "meminfo")) { term_print("fake-fs slots: "); int n = 0; for (int i=0;i<MAX_FILES;++i) n += !!fs_table[i].used; char b[16]; k_itoa(n,b,10); term_print(b); term_print(" / 32\n"); return; }
    if (!k_strcmp(argv[0], "ver")) { term_print("NovaShell v0.1 graphical terminal\n"); return; }
    if (!k_strcmp(argv[0], "halt")) { term_print("System halted.\n"); __asm__ volatile ("cli"); for (;;) __asm__ volatile ("hlt"); }
    if (!k_strcmp(argv[0], "reboot")) { term_print("Rebooting...\n"); while (inb(0x64) & 2) { } outb(0x64, 0xFE); for (;;) __asm__ volatile ("hlt"); }
    term_print(argv[0]); term_print(": command not found (try 'help')\n");
}
static void terminal_print_prompt(void) { print_current_path(); term_print(" > "); }
void terminal_init(void) {
    k_memset(fs_table, 0, sizeof(fs_table)); k_memset(history, 0, sizeof(history));
    history_count = history_next = 0; current_dir[0] = '\0'; term_clear();
    term_print("NovaShell ready. Type 'help' for commands.\n");
}
