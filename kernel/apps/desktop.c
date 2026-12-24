#include "desktop.h"
#include "string.h"
#include "mouse.h"
#include "editor.h"
#include "net.h"
#include "rtc.h"
#include "fs.h"
#include "usermode.h"

extern void outb(uint16_t port, uint8_t value);
extern uint8_t inb(uint16_t port);
extern volatile uint32_t timer_ticks;
extern void desktop_select(int item);
extern disk_fs_node_t dir_cache[MAX_FILES];
extern void explorer_begin_rename_selected(void);
extern void explorer_open_selected(void);
extern void explorer_open_dir(int dir);

const char* const app_names[APP_COUNT] = {
    "Terminal","Dosyalar","Atak Not","Yılan","Ayarlar","Atak Search",
    "Hesap Makinesi","Takvim","Sistem İzleyici"
};
int ui_classic, ui_opaque, ui_menu, ui_matches[APP_COUNT], ui_match_count, ui_choice;
char ui_filter[48];
int calendar_month, calendar_year, file_offset;
uint32_t probe_ip;
int probe_status;
browser_t browser;

static void erase(char* text) {
    int end = strlen(text);
    if (!end) return;
    while (--end && ((unsigned char)text[end] & 0xc0) == 0x80) {}
    text[end] = 0;
}

static void append(char* text, int cap, char ch) {
    int end = strlen(text);
    if ((unsigned char)ch >= 32 && end + ((unsigned char)ch>=192 ? 2 : 1) < cap) {
        text[end] = ch;
        text[end+1] = 0;
    }
}

static int fold(const char** s) {
    unsigned char c = *(*s)++;
    if (c >= 'A' && c <= 'Z') return c+32;
    if (c>=192 && **s) {
        unsigned char b = *(*s)++;
        if (c==196) return b>=176 ? 'i' : 'g';
        if (c==197) return 's';
        if (c==195) return (b|32)==167 ? 'c' : (b|32)==182 ? 'o' : 'u';
    }
    return c;
}

static int matches(const char* name, const char* query) {
    for (; *name; name++) {
        const char* a=name;
        const char* b=query;
        while (*a && *b) {
            if (fold(&a)!=fold(&b)) goto next;
        }
        if (!*b) return 1;
next:   ;
    }
    return 0;
}

static void filter_apps(void) {
    ui_match_count=ui_choice=0;
    for (int i=0;i<APP_COUNT;i++)
        if (matches(app_names[i],ui_filter)) ui_matches[ui_match_count++]=i;
}

void ui_open_menu(int menu) {
    ui_menu=menu;
    ui_filter[0]=0;
    filter_apps();
    gui_needs_redraw=1;
}

int calc_value, calc_error;
char calc_op;
const char calc_keys[]="C<%/789*456-123+00==";
static int accumulator, fresh=1;

void calculator_input(char key) {
    if (key=='C' || key=='c') {
        calc_value=accumulator=calc_error=calc_op=0;
        fresh=1;
    } else if (calc_error) return;
    else if (key=='<') calc_value/=10;
    else if (key>='0' && key<='9') {
        int next=fresh ? 0 : calc_value;
        if (__builtin_mul_overflow(next,10,&next) ||
            __builtin_add_overflow(next,key-'0',&next)) calc_error=1;
        else calc_value=next;
        fresh=0;
    } else if (key=='+' || key=='-' || key=='*' || key=='/' || key=='%' || key=='=') {
        if (calc_op && (!fresh || key=='=')) {
            int n=calc_value;
            if (calc_op=='+') calc_error=__builtin_add_overflow(accumulator,n,&calc_value);
            if (calc_op=='-') calc_error=__builtin_sub_overflow(accumulator,n,&calc_value);
            if (calc_op=='*') calc_error=__builtin_mul_overflow(accumulator,n,&calc_value);
            if (calc_op=='/' || calc_op=='%') {
                if (!n || (accumulator==INT32_MIN && n==-1)) calc_error=1;
                else calc_value=calc_op=='/' ? accumulator/n : accumulator%n;
            }
        }
        accumulator=calc_value;
        calc_op=key=='=' ? 0 : key;
        fresh=1;
    }
}

int calendar_days(int year,int month) {
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month-1]+(month==2 && year%4==0 && (year%100!=0 || year%400==0));
}

int calendar_first(int year,int month) {
    int previous=year-1;
    int n=previous+previous/4-previous/100+previous/400;
    for (int i=1;i<month;i++) n+=calendar_days(year,i);
    return n%7;
}

static void change_month(int delta) {
    if (!delta) {
        calendar_year=2000+get_year();
        calendar_month=get_month();
        if (calendar_month<1 || calendar_month>12) calendar_month=1;
    } else {
        int index=calendar_year*12+calendar_month-1+delta;
        if (index<1900*12 || index>=2200*12) return;
        calendar_year=index/12;
        calendar_month=index%12+1;
    }
}

enum { UART = 0x2f8 };
static int uart_present;
static void web_error(const char* message) {
    browser.loading=browser.count=browser.offset=0;
    strcpy(browser.title,message);
    gui_needs_redraw=1;
}

static void navigate(const char* address, int remember) {
    if (browser.loading || !address[0] || strlen(address)>=sizeof(browser.address)) return;
    if (address!=browser.address) strcpy(browser.address,address);
    if (remember) {
        if (browser.history_count==12) {
            for (int i=1;i<12;i++) strcpy(browser.history[i-1],browser.history[i]);
            browser.history_count--;
        }
        strcpy(browser.history[browser.history_count++],browser.address);
    }
    browser.count=browser.offset=browser.selected=0;
    browser.replace=browser.loading=1;
    browser.started=timer_ticks;
    strcpy(browser.title,"Bağlanıyor...");
    if (!uart_present) { web_error("Atak Search için Atak OS 2.0.cmd ile başlatın."); return; }
    const char* p=browser.address;
    for (int c='Q';; c=*p ? *p++ : '\n') {
        int limit=10000;
        while (!(inb(UART+5)&32) && --limit) {}
        if (!limit) { web_error("Bağlantı kurulamadı."); return; }
        outb(UART,c);
        if (c=='\n') break;
    }
}

static void web_home(void) {
    if (browser.loading) return;
    browser.address[0]=0;
    browser.title[0]=0;
    browser.count=browser.offset=browser.replace=browser.selected=0;
}

static void web_back(void) {
    if (browser.loading) return;
    if (browser.history_count) browser.history_count--;
    if (browser.history_count) navigate(browser.history[browser.history_count-1],0);
    else web_home();
}

static void scroll_web(int delta) {
    int next=browser.offset+delta;
    if (next>browser.count-WEB_PAGE) next=browser.count-WEB_PAGE;
    browser.offset=next<0 ? 0 : next;
    browser.selected=browser.offset;
}

static void receive(char* line) {
    if (!browser.loading) return;
    char* label=line+1;
    if (*line=='E') {
        browser.loading=0;
        gui_needs_redraw=1;
    } else if (*line=='D' && strlen(label)<sizeof(browser.title)) {
        strcpy(browser.title,label);
    } else if ((*line=='L'||*line=='P') && browser.count<WEB_ROWS) {
        char* url=label;
        while (*url && *url!='\t') url++;
        if (*url) *url++=0;
        web_row_t* row=&browser.rows[browser.count];
        if (strlen(url)>=sizeof(row->url) || strlen(label)>=sizeof(row->label)) return;
        strcpy(row->label,label);
        strcpy(row->url,*line=='L' ? url : "");
        browser.count++;
    }
}

static int number(const char* text,int count,int radix) {
    int n=0;
    while (count--) {
        int c=*text++;
        int digit=c>='a' && c<='f' ? c-'a'+10 : c>='0' && c<='9' ? c-'0' : -1;
        if (digit<0 || digit>=radix) return -1;
        n=n*radix+digit;
    }
    return n;
}

void desktop_init(void) {
    change_month(0);
    uart_present=inb(UART+5)!=255;
    if (!uart_present) return;
    outb(UART+1,0);
    outb(UART+3,0x80);
    outb(UART,1);
    outb(UART+1,0);
    outb(UART+3,3);
    outb(UART+2,0xc7);
    outb(UART+4,3);
}

static void scroll_files(int delta);

void desktop_poll(void) {
    static char line[448];
    static unsigned used;
    keyboard_poll();
    if (file_offset) scroll_files(0);
    if (!uart_present || (editor_running && (editor_input_key || editor_special_key))) return;
    if (browser.loading && timer_ticks-browser.started>2400)
        web_error("Zaman aşımı. Atak OS 2.0.cmd bağlantısını kontrol edin.");
    /* Let QEMU refill the small UART FIFO without sleeping for a timer tick
       between bursts. Limit work per frame and preserve individual key events. */
    unsigned idle=0, keys=0;
    for (int i=0; i<200000; i++) {
        if (!(inb(UART+5)&1)) {
            if (i==0 || ++idle>=512) break;
            continue;
        }
        idle=0;
        char c=inb(UART);
        if (c!='\n') {
            if (used<sizeof(line)) line[used++]=c;
            continue;
        }
        unsigned len=used;
        used=0;
        if (!len || len>=sizeof(line)) continue;
        line[len]=0;
        if (*line=='M' && len==10) {
            mouse_absolute(number(line+2,4,10),number(line+6,4,10),line[1]-'0');
            break; /* Present button transitions in separate frames. */
        } else if (*line=='K' && len>=4 && len<=8) {
            int code=number(line+1,2,16);
            if (code<0 || code>127) continue;
            for (unsigned j=4; j==4 || j<len; j++)
                keyboard_dispatch(code,line[3]=='1',line[j]);
            if (code==28 || ++keys==16 || editor_running) break;
        } else receive(line);
    }
}

static void scroll_files(int delta) {
    int count=0;
    for (int i=0;i<MAX_FILES;i++)
        if (dir_cache[i].flags && dir_cache[i].parent_index==user_explorer_state.current_dir) count++;
    int next=file_offset+delta;
    if (next>count-5) next=count-5;
    file_offset=next<0 ? 0 : next;
}

static void probe(void) {
    probe_ip=0;
    probe_status=net_resolve_ipv4("example.com",&probe_ip)==NET_OK ? 1 : -1;
}

int desktop_key(int code,int ctrl,char ch,int app) {
    gui_needs_redraw=1;
    if (ctrl && code==57) ui_open_menu(ui_menu==MENU_APPS ? 0 : MENU_APPS);
    else if (ctrl && (code==20 || code==38 || code==49 || code==18)) {
        ui_open_menu(0);
        desktop_select(code==20 ? WIN_TYPE_TERMINAL : code==38 ? WIN_TYPE_PUSULA :
                       code==18 ? WIN_TYPE_EXPLORER : WIN_TYPE_ATAKPAD);
        if (code==38) { browser.replace=1; browser.selected=-1; }
    } else if (ui_menu || app<0) {
        if (code==1) ui_open_menu(0);
        else if (ui_menu!=MENU_CONTROL) {
            if (!ui_menu && !ch) return 1;
            if (!ui_menu) ui_open_menu(MENU_APPS);
            if (code==28 && ui_match_count) {
                desktop_select(ui_matches[ui_choice]);
                ui_open_menu(0);
            } else if (code==72 && ui_choice) ui_choice--;
            else if (code==80 && ui_choice+1<ui_match_count) ui_choice++;
            else if (code==14 || ch) {
                if (code==14) erase(ui_filter);
                else append(ui_filter,sizeof(ui_filter),ch);
                filter_apps();
            }
        }
    } else if (app==WIN_TYPE_PUSULA) {
        if (browser.loading) return 1;
        if (code==1) web_back();
        else if (code==73 || code==72) scroll_web(code==73 ? -WEB_PAGE : -1);
        else if (code==81 || code==80) scroll_web(code==81 ? WEB_PAGE : 1);
        else if (code==15 && browser.count) {
            for (int i=1;i<=browser.count;i++) {
                int n=(browser.selected+i)%browser.count;
                if (!browser.rows[n].url[0]) continue;
                browser.offset=n/WEB_PAGE*WEB_PAGE;
                browser.selected=n;
                browser.replace=1;
                break;
            }
        } else if (code==28) {
            if (browser.replace && browser.selected>=0 && browser.selected<browser.count && browser.rows[browser.selected].url[0])
                navigate(browser.rows[browser.selected].url,1);
            else navigate(browser.address,1);
        } else if (code==14 || ch) {
            if (browser.replace) browser.address[0]=0;
            browser.replace=0;
            if (code==14) erase(browser.address);
            else append(browser.address,sizeof(browser.address),ch);
        }
    } else if (app==WIN_TYPE_CALC) calculator_input(code==28?'=':code==14?'<':code==1?'C':ch);
    else if (app==WIN_TYPE_CALENDAR && (code==75 || code==77 || code==71)) change_month(code==75?-1:code==77?1:0);
    else if (app==WIN_TYPE_MONITOR && code==28) probe();
    else if (app==WIN_TYPE_EXPLORER) {
        if (code==72 || code==80 || code==73 || code==81)
            scroll_files(code==72?-1:code==80?1:code==73?-5:5);
        if (code==60) explorer_begin_rename_selected();
        if (code==28) explorer_open_selected();
        if (code==14 && user_explorer_state.current_dir>=0)
            explorer_open_dir(dir_cache[user_explorer_state.current_dir].parent_index);
    } else return 0;
    return 1;
}

void desktop_click(window_t* win,int mx,int my) {
    int x,y,w,h;
    vbe_get_window_client_rect(win,&x,&y,&w,&h);
    x=mx-x; y=my-y;
    if (x<0 || y<0 || x>=w || y>=h) return;
    if (win->type==WIN_TYPE_CALC && y>=88 && x>=8 && x<w-8 && y<h-8) {
        int i=(y-88)/((h-96)/5), j=(x-8)/((w-16)/4);
        if (i<5 && j<4) calculator_input(calc_keys[4*i+j]);
    } else if (win->type==WIN_TYPE_CALENDAR && y<60) {
        change_month(x<72 ? -1 : x>w-72 ? 1 : 0);
    } else if (win->type==WIN_TYPE_MONITOR && y>=h-60) probe();
    else if (win->type==WIN_TYPE_PUSULA && !browser.loading) {
        if (y<56) {
            if (x<68) web_back();
            else if (x<144) web_home();
            else if (x>w-84) navigate(browser.address,1);
            else { browser.replace=1; browser.selected=-1; }
        } else if (y>=h-54) {
            if (x<120) scroll_web(-WEB_PAGE);
            if (x>w-120) scroll_web(WEB_PAGE);
        }
        else if (!browser.title[0]) {
            if (y>=188 && y<242) {
                const char* quick[]={"https://tr.wikipedia.org/","https://example.com/","https://www.kernel.org/"};
                navigate(quick[x*3/w],1);
            } else if (y>=310 && y<310+6*30) {
                int idx=browser.history_count-1-(y-310)/30;
                if (idx>=0) navigate(browser.history[idx],1);
            }
        } else if (y>=106 && y<106+WEB_PAGE*26) {
            int idx=browser.offset+(y-106)/26;
            if (idx<browser.count && browser.rows[idx].url[0]) navigate(browser.rows[idx].url,1);
        }
    }
    gui_needs_redraw=1;
}
