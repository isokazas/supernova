#include "desktop.h"
#include "graphics.h"
#include "input.h"
#include "terminal_gui.h"
#include "ports.h"
#include "heap.h"
#include "memory.h"
#include "nitrofs.h"

#define WINDOW_COUNT 4
#define TASKBAR_H 16
typedef enum { APP_FILES, APP_INFO, APP_CLOCK, APP_TERMINAL } app_id_t;
typedef struct { int x,y,w,h; const char *title; uint8_t color; int visible; } window_t;
static window_t windows[WINDOW_COUNT] = {
    {8,18,304,166,"FILES",COLOR_LIGHT_RED,1},
    {40,34,250,130,"SYSTEM INFO",COLOR_LIGHT_GREEN,1},
    {56,38,220,110,"CLOCK",COLOR_LIGHT_CYAN,0},
    {8,22,304,160,"TERMINAL",COLOR_LIGHT_BLUE,0}
};
static int z_order[WINDOW_COUNT]={1,0,2,3}, focused=APP_FILES;
static int cursor_x, cursor_y;
static int dragging,drag_dx,drag_dy,start_open;
static uint8_t previous_buttons;
static unsigned char last_clock_second=0xFF;
static int mouse_remainder_x, mouse_remainder_y;
static int taskbar_height;
static int file_create_mode;
static char file_name[NITROFS_NAME_MAX + 1];
static size_t file_name_length;
static const char *file_status="CLICK NEW FILE";

static int clamp(int v,int lo,int hi){return v<lo?lo:(v>hi?hi:v);}
static int inside(int x,int y,int rx,int ry,int rw,int rh){return x>=rx&&x<rx+rw&&y>=ry&&y<ry+rh;}
static void front(int app){int p=0;while(p<WINDOW_COUNT&&z_order[p]!=app)++p;if(p==WINDOW_COUNT)return;for(int i=p;i<WINDOW_COUNT-1;++i)z_order[i]=z_order[i+1];z_order[WINDOW_COUNT-1]=app;focused=app;}
static void focus_next(void){for(int n=1;n<=WINDOW_COUNT;++n){int a=(focused+n)%WINDOW_COUNT;if(windows[a].visible){front(a);return;}}}
static void open_app(int app){windows[app].visible=1;front(app);start_open=0;if(app==APP_TERMINAL)terminal_gui_init();}
static unsigned char rtc(uint8_t r){port_byte_out(0x70,(uint8_t)(r|0x80));return port_byte_in(0x71);}
static unsigned char bcd(unsigned char x){return (unsigned char)((x&15)+(x>>4)*10);}

static void draw_memory_stat(window_t*w,int y,const char*label,unsigned int value,const char*unit){
    char text[32],digits[10];int length=0,used=0;
    while(*label&&length<(int)sizeof(text)-1)text[length++]=*label++;
    do{digits[used++]=(char)('0'+value%10);value/=10;}while(value&&used<(int)sizeof(digits));
    while(used&&length<(int)sizeof(text)-1)text[length++]=digits[--used];
    while(*unit&&length<(int)sizeof(text)-1)text[length++]=*unit++;
    text[length]='\0';
    gfx_draw_string(w->x+12,y,text,COLOR_WHITE,COLOR_BLACK);
}

static void draw_files(window_t *w) {
    int button_x = w->x + 8;
    int button_y = w->y + 20;
    gfx_draw_rect(button_x, button_y, 68, 11, COLOR_WHITE, COLOR_LIGHT_RED);
    gfx_draw_string(button_x + 3, button_y + 2,
                    file_create_mode ? "CANCEL" : "NEW FILE",
                    COLOR_WHITE, COLOR_LIGHT_RED);

    if (file_create_mode) {
        gfx_draw_string(w->x + 80, button_y + 2, "NAME:",
                        COLOR_LIGHT_CYAN, COLOR_BLACK);
        gfx_draw_string(w->x + 120, button_y + 2, file_name,
                        COLOR_WHITE, COLOR_BLACK);
        gfx_draw_string(w->x + 120 + (int)file_name_length * 8,
                        button_y + 2, "_", COLOR_YELLOW, COLOR_BLACK);
    } else {
        char count[8];
        size_t value = nitrofs_file_count();
        char digits[4];
        int used = 0, length = 0;
        do {
            digits[used++] = (char)('0' + value % 10);
            value /= 10;
        } while (value && used < (int)sizeof(digits));
        while (used) count[length++] = digits[--used];
        count[length++] = '/';
        count[length++] = '0' + NITROFS_MAX_FILES / 10;
        count[length++] = '0' + NITROFS_MAX_FILES % 10;
        count[length] = '\0';
        gfx_draw_string(w->x + 84, button_y + 2, count,
                        COLOR_WHITE, COLOR_BLACK);
        gfx_draw_string(w->x + 128, button_y + 2, file_status,
                        COLOR_YELLOW, COLOR_BLACK);
    }

    size_t count = nitrofs_file_count();
    if (!count) {
        gfx_draw_string(w->x + 8, w->y + 34, "(empty)",
                        COLOR_LIGHT_GRAY, COLOR_BLACK);
        return;
    }
    for (size_t i = 0; i < count && i < NITROFS_MAX_FILES; ++i) {
        char name[NITROFS_NAME_MAX + 1];
        int result = nitrofs_get_file(i, name, sizeof(name), 0);
        if (result != NITROFS_OK) {
            gfx_draw_string(w->x + 8, w->y + 34 + (int)i * 8,
                            nitrofs_result_string(result),
                            COLOR_RED, COLOR_BLACK);
            return;
        }
        gfx_draw_string(w->x + 8, w->y + 34 + (int)i * 8, name,
                        COLOR_WHITE, COLOR_BLACK);
    }
}

static int valid_file_name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

static void handle_file_key(const input_event_t *e) {
    if (e->character == 27) {
        file_create_mode = 0;
        file_status = "CREATE CANCELLED";
    } else if (e->key == KEY_BACKSPACE) {
        if (file_name_length) file_name[--file_name_length] = '\0';
    } else if (e->key == KEY_ENTER) {
        if (!file_name_length) return;
        int result = nitrofs_create(file_name, 0, 0);
        file_create_mode = 0;
        file_status = result == NITROFS_OK
                          ? "FILE CREATED"
                          : nitrofs_result_string(result);
    } else if (e->character && valid_file_name_char(e->character) &&
               file_name_length < NITROFS_NAME_MAX) {
        file_name[file_name_length++] = e->character;
        file_name[file_name_length] = '\0';
    }
}

static void draw_cursor(void){for(int r=0;r<10;++r)for(int c=0;c<=r/2;++c)gfx_put_pixel(cursor_x+c,cursor_y+r,(r==9||c==0||c==r/2)?COLOR_BLACK:COLOR_WHITE);}
static void draw_clock(window_t*w){unsigned char sb=rtc(0x0B),h=rtc(4),m=rtc(2),s=rtc(0);int pm=(h&0x80)!=0;h&=0x7f;if(!(sb&4)){h=bcd(h);m=bcd(m);s=bcd(s);}if(!(sb&2)){h=(unsigned char)(h%12);if(pm)h+=12;}last_clock_second=s;char t[9]={(char)('0'+h/10),(char)('0'+h%10),':',(char)('0'+m/10),(char)('0'+m%10),':',(char)('0'+s/10),(char)('0'+s%10),0};gfx_draw_string(w->x+70,w->y+42,t,COLOR_WHITE,COLOR_BLACK);gfx_draw_string(w->x+42,w->y+63,"QEMU CMOS CLOCK",COLOR_LIGHT_CYAN,COLOR_BLACK);}
static void draw_window(int a){window_t*w=&windows[a];if(!w->visible)return;gfx_draw_rect(w->x,w->y,w->w,w->h,a==focused?COLOR_YELLOW:COLOR_WHITE,COLOR_DARK_GRAY);gfx_fill_rect(w->x+1,w->y+1,w->w-2,14,w->color);gfx_draw_string(w->x+6,w->y+4,w->title,COLOR_WHITE,w->color);gfx_fill_rect(w->x+w->w-12,w->y+3,8,9,COLOR_RED);gfx_draw_string(w->x+w->w-11,w->y+4,"X",COLOR_WHITE,COLOR_RED);gfx_fill_rect(w->x+3,w->y+18,w->w-6,w->h-21,COLOR_BLACK);
    if(a==APP_FILES)draw_files(w);
    else if(a==APP_INFO){gfx_draw_string(w->x+12,w->y+30,"NITRO OS",COLOR_WHITE,COLOR_BLACK);gfx_draw_string(w->x+12,w->y+45,gfx_width()==1024?"VBE 1024 X 768":"VBE 640 X 400",COLOR_LIGHT_CYAN,COLOR_BLACK);gfx_draw_string(w->x+12,w->y+60,"TAB: FOCUS WINDOWS",COLOR_WHITE,COLOR_BLACK);gfx_draw_string(w->x+12,w->y+75,"ARROWS: MOVE POINTER",COLOR_WHITE,COLOR_BLACK);draw_memory_stat(w,w->y+90,"RAM FREE: ",(unsigned int)(page_count_free()/256)," MB");draw_memory_stat(w,w->y+105,"HEAP FREE: ",(unsigned int)(heap_free_bytes()/1024)," KB");}
    else if(a==APP_CLOCK)draw_clock(w);else terminal_gui_draw(w->x+6,w->y+20,48,17);
}
static int menu_y(void){return gfx_height()-taskbar_height-88;}
static void draw_menu(void){if(!start_open)return;int y=menu_y();gfx_draw_rect(4,y,102,88,COLOR_WHITE,COLOR_DARK_GRAY);gfx_draw_string(12,y+7,"OPEN APP",COLOR_YELLOW,COLOR_DARK_GRAY);gfx_draw_string(12,y+22,"FILES",COLOR_WHITE,COLOR_DARK_GRAY);gfx_draw_string(12,y+36,"TERMINAL",COLOR_WHITE,COLOR_DARK_GRAY);gfx_draw_string(12,y+50,"INFO",COLOR_WHITE,COLOR_DARK_GRAY);gfx_draw_string(12,y+64,"CLOCK",COLOR_WHITE,COLOR_DARK_GRAY);}
static void render(void){int width=gfx_width(),height=gfx_height();gfx_clear(COLOR_BLUE);for(int y=20;y<height-taskbar_height;y+=16)for(int x=(y/16)%2?8:16;x<width;x+=32)gfx_put_pixel(x,y,COLOR_LIGHT_BLUE);for(int i=0;i<WINDOW_COUNT;++i)draw_window(z_order[i]);gfx_fill_rect(0,height-taskbar_height,width,taskbar_height,COLOR_DARK_GRAY);gfx_draw_rect(3,height-14,44,12,COLOR_WHITE,COLOR_LIGHT_BLUE);gfx_draw_string(8,height-11,"START",COLOR_WHITE,COLOR_LIGHT_BLUE);for(int i=0;i<WINDOW_COUNT;++i){int a=z_order[i];if(windows[a].visible){int bx=51+i*65;gfx_fill_rect(bx,height-13,61,10,a==focused?COLOR_LIGHT_BLUE:COLOR_DARK_GRAY);gfx_draw_string(bx+2,height-11,windows[a].title,COLOR_WHITE,a==focused?COLOR_LIGHT_BLUE:COLOR_DARK_GRAY);}}draw_menu();draw_cursor();gfx_present();}
static void click(void){int height=gfx_height();if(inside(cursor_x,cursor_y,3,height-14,44,12)){start_open=!start_open;return;}if(start_open){int y=menu_y();if(inside(cursor_x,cursor_y,4,y+15,102,14))open_app(APP_FILES);else if(inside(cursor_x,cursor_y,4,y+29,102,14))open_app(APP_TERMINAL);else if(inside(cursor_x,cursor_y,4,y+43,102,14))open_app(APP_INFO);else if(inside(cursor_x,cursor_y,4,y+57,102,14))open_app(APP_CLOCK);else start_open=0;return;}for(int i=0;i<WINDOW_COUNT;++i){int a=z_order[i],bx=51+i*65;if(windows[a].visible&&inside(cursor_x,cursor_y,bx,height-taskbar_height,61,taskbar_height)){front(a);return;}}for(int p=WINDOW_COUNT-1;p>=0;--p){int a=z_order[p];window_t*w=&windows[a];if(!w->visible||!inside(cursor_x,cursor_y,w->x,w->y,w->w,w->h))continue;front(a);if(inside(cursor_x,cursor_y,w->x,w->y,w->w,16)){if(cursor_x>=w->x+w->w-14){w->visible=0;if(a==APP_FILES)file_create_mode=0;focus_next();return;}dragging=1;drag_dx=cursor_x-w->x;drag_dy=cursor_y-w->y;return;}if(a==APP_FILES&&inside(cursor_x,cursor_y,w->x+8,w->y+20,68,11)){if(file_create_mode){file_create_mode=0;file_status="CREATE CANCELLED";}else{file_create_mode=1;file_name_length=0;file_name[0]='\0';file_status="";}return;}return;}}
static void mouse(const input_event_t*e){int scale=gfx_pixel_scale();int dx=e->mouse_dx+mouse_remainder_x,dy=e->mouse_dy+mouse_remainder_y;int logical_dx=dx/scale,logical_dy=dy/scale;mouse_remainder_x=dx%scale;mouse_remainder_y=dy%scale;cursor_x=clamp(cursor_x+logical_dx,0,gfx_width()-1);cursor_y=clamp(cursor_y+logical_dy,0,gfx_height()-1);int down=(e->mouse_buttons&1)!=0;if(down&&!(previous_buttons&1))click();if(!down)dragging=0;if(dragging&&down){window_t*w=&windows[focused];w->x=clamp(cursor_x-drag_dx,0,gfx_width()-w->w);w->y=clamp(cursor_y-drag_dy,18,gfx_height()-taskbar_height-w->h);}previous_buttons=e->mouse_buttons;}
static void key(const input_event_t*e){if(focused==APP_FILES&&file_create_mode){handle_file_key(e);return;}if(e->key==KEY_TAB){focus_next();return;}int step=gfx_pixel_scale()==1?8:4;if(e->key==KEY_UP){cursor_y=clamp(cursor_y-step,0,gfx_height()-1);return;}if(e->key==KEY_DOWN){cursor_y=clamp(cursor_y+step,0,gfx_height()-1);return;}if(e->key==KEY_LEFT){cursor_x=clamp(cursor_x-step,0,gfx_width()-1);return;}if(e->key==KEY_RIGHT){cursor_x=clamp(cursor_x+step,0,gfx_width()-1);return;}if(e->key==KEY_CLOSE){windows[focused].visible=0;focus_next();return;}if(focused!=APP_TERMINAL)return;if(e->key==KEY_BACKSPACE)terminal_gui_input('\b');else if(e->key==KEY_ENTER)terminal_gui_input('\n');else if(e->character)terminal_gui_input(e->character);}
void desktop_init(void){focused=APP_FILES;start_open=dragging=0;previous_buttons=0;mouse_remainder_x=mouse_remainder_y=0;taskbar_height=TASKBAR_H;cursor_x=gfx_width()/2;cursor_y=gfx_height()/2;file_create_mode=0;file_name_length=0;file_name[0]='\0';file_status="CLICK NEW FILE";if(gfx_pixel_scale()==1){windows[APP_FILES]=(window_t){16,24,430,360,"FILES",COLOR_LIGHT_RED,1};windows[APP_INFO]=(window_t){468,24,300,210,"SYSTEM INFO",COLOR_LIGHT_GREEN,1};windows[APP_CLOCK]=(window_t){790,24,218,130,"CLOCK",COLOR_LIGHT_CYAN,0};windows[APP_TERMINAL]=(window_t){16,410,992,330,"TERMINAL",COLOR_LIGHT_BLUE,0};}terminal_gui_init();input_init();render();}
void desktop_run(void){input_event_t e;for(;;){int changed=0;if(input_poll(&e)){if(e.type==INPUT_MOUSE)mouse(&e);else if(e.type==INPUT_KEY)key(&e);changed=1;}if(windows[APP_CLOCK].visible&&rtc(0)!=last_clock_second)changed=1;if(changed)render();}}
