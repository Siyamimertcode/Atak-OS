#ifndef DESKTOP_LAYOUT_H
#define DESKTOP_LAYOUT_H
#include "vbe.h"

enum {
    BAR_HEIGHT = 60, DOCK_HEIGHT = 98, STATUS_HEIGHT = 40,
    APP_COUNT = WIN_TYPE_MONITOR + 1,
    DESKTOP_SHORTCUTS = 6, DESKTOP_CELL_W = 128, DESKTOP_CELL_H = 100,
    UI_NONE = -1, UI_START = APP_COUNT, UI_CLOCK, UI_NETWORK, UI_MENU_PANEL,
    UI_SEARCH, UI_TOOLS, UI_CLASSIC, UI_GLASS, UI_STATUS
};
enum { MENU_CLOSED, MENU_APPS, MENU_CONTROL, MENU_TOOLS };
typedef struct { int x, y, w, h; } ui_rect_t;
extern int ui_classic, ui_opaque, ui_menu, ui_matches[APP_COUNT], ui_match_count, ui_choice;
extern char ui_filter[48];
extern const char* const app_names[APP_COUNT];

static inline int ui_contains(ui_rect_t r, int x, int y) {
    return x >= r.x && y >= r.y && x < r.x+r.w && y < r.y+r.h;
}

static inline int ui_resizable(int app) {
    return app==WIN_TYPE_ATAKPAD || app==WIN_TYPE_EXPLORER || app==WIN_TYPE_PUSULA;
}

static inline int ui_bottom(void) { return ui_classic ? BAR_HEIGHT : DOCK_HEIGHT; }

static inline ui_rect_t ui_dock(int w, int h) {
    int width = (w >= 740 ? 68 : 56) * (APP_COUNT+1) + 34;
    return (ui_rect_t){(w-width)/2,h-94,width,78};
}

static inline ui_rect_t ui_bar_item(int w, int h, int item) {
    if (ui_classic) {
        int y = h-BAR_HEIGHT+8;
        if (item == UI_START) return (ui_rect_t){12,y,142,44};
        if (item == UI_CLOCK) return (ui_rect_t){w-122,y,110,44};
        if (item == UI_NETWORK) return (ui_rect_t){w-170,y,44,44};
        int step = w < 830 ? (w-342)/APP_COUNT : 54;
        return (ui_rect_t){172+item*step,y,step-2,44};
    }
    if (item == UI_CLOCK) return (ui_rect_t){w-238,3,150,34};
    if (item == UI_NETWORK) return (ui_rect_t){w-82,3,66,34};
    if (item == UI_SEARCH) return w<700 ? (ui_rect_t){w/2-69,5,116,30} : (ui_rect_t){w/2-98,5,196,30};
    if (item == UI_STATUS) return (ui_rect_t){12,3,112,34};
    static const int order[] = {4,1,3,8,9,2,5,6,7,0};
    ui_rect_t dock = ui_dock(w,h);
    int step = (dock.w-34)/(APP_COUNT+1);
    return (ui_rect_t){dock.x+12+order[item]*step+(item==UI_START?0:12),dock.y+5,step-2,66};
}

static inline ui_rect_t ui_menu_bounds(int w, int h) {
    int height = h-ui_bottom()-60;
    if (height>524) height=524;
    return (ui_rect_t){ui_classic ? 12 : (w-416)/2,ui_classic ? h-BAR_HEIGHT-height-10 : 50,416,height};
}

static inline ui_rect_t ui_menu_item(int w, int h, int i) {
    ui_rect_t p = ui_menu_bounds(w,h);
    int step = (p.h-64)/APP_COUNT;
    return (ui_rect_t){p.x+12,p.y+56+i*step,p.w-24,step-2};
}

static inline ui_rect_t ui_tools_bounds(int w,int h) {
    return (ui_rect_t){(w-658)/2,(h-518)/2-15,658,518};
}

static inline ui_rect_t ui_control_bounds(int w, int h) {
    return (ui_rect_t){w-344,ui_classic?h-382:50,328,310};
}

static inline ui_rect_t ui_control_item(int w, int h, int i) {
    ui_rect_t p = ui_control_bounds(w,h);
    return (ui_rect_t){p.x+16,p.y+48+i*54,p.w-32,48};
}

static inline int ui_over_bar(int w, int h, int x, int y) {
    return ui_classic ? y>=h-BAR_HEIGHT : y<STATUS_HEIGHT || ui_contains(ui_dock(w,h),x,y);
}

static inline int ui_launcher_contains(ui_rect_t r, int x, int y) {
    /* Match the transparent, upright emblem rather than its square bounds. */
    int dx = x - (r.x + r.w/2);
    int dy = y - (r.y + 5);
    if (dx < 0) dx = -dx;
    return dy >= 2 && dy < 51 && dx*49 <= 25*(dy-2);
}

static inline int ui_hit_test(int w, int h, int menu, int x, int y) {
    if (ui_over_bar(w,h,x,y)) {
        if (!ui_classic && ui_contains(ui_bar_item(w,h,UI_STATUS),x,y)) return UI_START;
        if (!ui_classic && ui_contains(ui_bar_item(w,h,UI_SEARCH),x,y)) return UI_SEARCH;
        for (int i=0; i<=UI_NETWORK; i++) {
            ui_rect_t r = ui_bar_item(w,h,i);
            if (i == UI_START && !ui_classic) {
                if (ui_launcher_contains(r,x,y)) return i;
            } else if (ui_contains(r,x,y)) return i;
        }
    } else if (menu==MENU_APPS && ui_contains(ui_menu_bounds(w,h),x,y)) {
        for (int i=0; i<ui_match_count; i++)
            if (ui_contains(ui_menu_item(w,h,i),x,y)) return ui_matches[i];
        return UI_MENU_PANEL;
    } else if (menu==MENU_CONTROL && ui_contains(ui_control_bounds(w,h),x,y)) {
        const int actions[] = {WIN_TYPE_MONITOR, UI_CLASSIC, UI_GLASS, WIN_TYPE_SETTINGS,UI_TOOLS};
        for (int i=0;i<5;i++)
            if (ui_contains(ui_control_item(w,h,i),x,y)) return actions[i];
        return UI_MENU_PANEL;
    }
    return UI_NONE;
}

extern int ui_widget, ui_motion, ui_light;
extern int workspace, app_space[APP_COUNT];
void switch_space(int delta);
extern unsigned char shortcut_slots[DESKTOP_SHORTCUTS];
static inline int ui_here(const window_t* win) {
    return app_space[win->type]==workspace;
}
static inline ui_rect_t ui_widget_bounds(int width) {
    return (ui_rect_t){width-282,ui_classic?24:64,258,148};
}

static inline ui_rect_t ui_desktop_cell(int height, int index) {
    if (index>=0 && index<DESKTOP_SHORTCUTS) index=shortcut_slots[index];
    int start = ui_classic ? 16 : 62;
    int rows = (height-ui_bottom()-start)/DESKTOP_CELL_H;
    if (rows < 1) rows = 1;
    return (ui_rect_t){8+index/rows*DESKTOP_CELL_W,start+index%rows*DESKTOP_CELL_H,
                       DESKTOP_CELL_W,DESKTOP_CELL_H};
}
#endif
