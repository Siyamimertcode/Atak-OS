#ifndef ATAK_DESKTOP_H
#define ATAK_DESKTOP_H
#include "desktop_layout.h"
enum { WEB_ROWS = 96, TAB_COUNT = 4 };
static inline int web_page_rows(int client_height) {
    /* Tabs, navigation and footer stay outside the reading area. */
    int rows=(client_height-42-106-54)/26;
    return rows<1 ? 1 : rows>WEB_ROWS ? WEB_ROWS : rows;
}
enum { WEB_TEXT, WEB_HEADING, WEB_ITEM, WEB_QUOTE };
typedef struct { char label[184], url[240]; uint8_t kind; } web_row_t;
typedef struct {
    char address[240], title[184], history[12][240];
    web_row_t rows[WEB_ROWS];
    int count, offset, loading, history_count, position, replace, selected;
    uint32_t started;
} browser_t;
void web_render_html(browser_t* page, const char* source);

extern browser_t tabs[TAB_COUNT];
extern int current_tab;
#define browser (tabs[current_tab])
typedef struct { char items[12][240]; int count; } web_list_t;
extern web_list_t favorites, recent;
void web_leave(void);
#define CODE_PATH "/home/user/Atak.c"
enum { TOOL_ASSISTANT, TOOL_TASKS, TOOL_CLOCK, TOOL_PAINT, TOOL_CODE, TOOL_COUNT };
typedef struct {
    int page, brush, running, timer, task_count;
    uint32_t start, elapsed, deadline;
    char input[180], tasks[7][70], code[1201];
    unsigned char canvas[150*80];
} toolkit_t;
extern toolkit_t kit;
void tool_click(int x,int y,int pressed);
void tool_open(int page);
extern int settings_page, ui_quiet;
extern char notifications[6][96];
extern uint32_t notice_tick;
void ui_notify(const char* message);
int ui_animating(void);
extern int calc_value, calc_error, calendar_month, calendar_year, file_offset;
extern char calc_op;
extern const char calc_keys[];
extern uint32_t probe_ip;
extern int probe_status;
void ui_open_menu(int menu);
void desktop_poll(void);
int desktop_key(int code, int ctrl, char ch, int app);
void desktop_click(window_t* win, int mx, int my);
void keyboard_dispatch(int code, int ctrl, char c);
void keyboard_poll(void);
void desktop_init(void);
void calculator_input(char key);
int calendar_days(int year, int month);
int calendar_first(int year, int month);
#endif
