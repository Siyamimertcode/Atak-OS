#ifndef ATAK_DESKTOP_H
#define ATAK_DESKTOP_H
#include "desktop_layout.h"
enum { WEB_ROWS = 96, WEB_PAGE = 15 };
typedef struct { char label[184], url[240]; } web_row_t;
typedef struct {
    char address[240], title[184], history[12][240];
    web_row_t rows[WEB_ROWS];
    int count, offset, loading, history_count, replace, selected;
    uint32_t started;
} browser_t;

extern browser_t browser;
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
