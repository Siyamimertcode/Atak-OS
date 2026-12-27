#include <assert.h>
#include "desktop.h"

static void test_layout(int w, int h) {
    assert(web_page_rows(574)==14);
    assert(web_page_rows(894)==26);
    assert(web_page_rows(120)==1);
    window_t win={.x=20,.y=45,.w=w-40,.type=WIN_TYPE_PUSULA};
    assert(ui_window_action(&win,w-96,65)==UI_ZOOM);
    assert(ui_window_action(&win,w-69,65)==UI_MINIMIZE);
    assert(ui_window_action(&win,w-42,65)==UI_CLOSE);
    assert(ui_window_action(&win,w-96,46)==UI_NONE);
    assert(ui_window_action(&win,w-83,65)==UI_NONE);
    assert(ui_window_action(&win,35,65)==UI_NONE);
    if (!ui_classic) assert(ui_hit_test(w,h,0,146,20)==UI_STATUS);
    ui_rect_t panel=ui_system_bounds(h);
    assert(panel.y>=0 && panel.y+panel.h<=h-ui_bottom());
    for (int i=UI_APPS;i<=UI_SHUTDOWN;i++) {
        ui_rect_t r=ui_system_item(h,i);
        assert(ui_hit_test(w,h,MENU_SYSTEM,r.x+4,r.y+14)==i);
    }
    for (int i=UI_CANCEL;i<=UI_CONFIRM;i++) {
        ui_rect_t r=ui_power_button(w,h,i);
        assert(ui_hit_test(w,h,MENU_RESTART,r.x+5,r.y+10)==i);
        assert(ui_hit_test(w,h,MENU_SHUTDOWN,r.x+5,r.y+10)==i);
    }
    assert(ui_hit_test(w,h,MENU_SHUTDOWN,20,15)==UI_NONE);
    ui_rect_t menu = ui_menu_bounds(w,h);
    assert(menu.y>0 && menu.y+menu.h<h-ui_bottom());
    ui_open_menu(MENU_APPS);
    assert(ui_hit_test(w,h,ui_menu,menu.x,menu.y)==UI_MENU_PANEL);
    for (int i=0; i<=UI_NETWORK; i++) {
        ui_rect_t r=ui_bar_item(w,h,i);
        assert(r.x>=0 && r.x+r.w<=w && r.y+r.h<=h);
        if (i==UI_START && !ui_classic) {
            assert(ui_hit_test(w,h,0,r.x+r.w/2,r.y+30)==UI_START);
            assert(ui_hit_test(w,h,0,r.x,r.y)==UI_NONE);
            assert(ui_hit_test(w,h,0,r.x+r.w-1,r.y+r.h-1)==UI_NONE);
            continue;
        }
        assert(ui_hit_test(w,h,0,r.x,r.y)==i);
        assert(ui_hit_test(w,h,1,r.x+r.w-1,r.y+r.h-1)==i);
    }
    for (int i=0; i<APP_COUNT; i++) {
        ui_rect_t r=ui_menu_item(w,h,i);
        assert(ui_hit_test(w,h,1,r.x+20,r.y+20)==i);
        assert(ui_hit_test(w,h,0,r.x+20,r.y+20)==UI_NONE);
        assert(ui_hit_test(w,h,1,r.x,r.y+r.h)==UI_MENU_PANEL);
    }
    ui_rect_t control=ui_control_item(w,h,1);
    assert(ui_hit_test(w,h,MENU_CONTROL,control.x,control.y)==UI_CLASSIC);
    ui_rect_t tools=ui_control_item(w,h,4);
    assert(ui_hit_test(w,h,MENU_CONTROL,tools.x,tools.y)==UI_TOOLS);
    if (w>=1024) {
        ui_rect_t panel=ui_tools_bounds(w,h);
        assert(panel.x>=0 && panel.y>=STATUS_HEIGHT && panel.y+panel.h<=h-ui_bottom());
        ui_rect_t widget=ui_widget_bounds(w);
        assert(widget.x>=128 && widget.x+widget.w<w);
    }
    for (int i=0; i<64; i++) {
        ui_rect_t cell=ui_desktop_cell(h,i);
        assert(cell.y+cell.h<=h-ui_bottom());
        for (int j=0; j<i; j++)
            assert(!ui_contains(ui_desktop_cell(h,j),cell.x,cell.y));
    }
}

volatile int gui_needs_redraw;

static void calculate(const char* keys, int expected, int error) {
    calculator_input('C');
    while (*keys) calculator_input(*keys++);
    assert(calc_error==error);
    if (!error) assert(calc_value==expected);
}

int main(void) {
    for (ui_classic=0;ui_classic<=1;ui_classic++) {
        test_layout(640,480);
        test_layout(800,600);
        test_layout(1024,768);
        test_layout(1280,1024);
        test_layout(1600,900);
        test_layout(1920,1080);
        assert(ui_desktop_cell(1024,5).y < ui_desktop_cell(1024,0).y);
        shortcut_slots[0]=0;
        shortcut_slots[5]=1;
        test_layout(1024,768);
        shortcut_slots[0]=1;
        shortcut_slots[5]=0;
    }
    assert(calendar_days(2000,2)==29 && calendar_days(2100,2)==28);
    assert(calendar_first(2026,12)==1 && calendar_first(2024,1)==0);
    calculate("42*3=",126,0);
    calculate("8/0=",0,1);
    calculate("7-12=",-5,0);
    calculate("9999999999",0,1);
    calculate("65536*65536=",0,1);
    return 0;
}
