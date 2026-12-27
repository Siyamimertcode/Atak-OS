#include "desktop.h"
#include "live.h"
#include "storage.h"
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
int ui_power_request, ui_hot_icon=UI_NONE;
char ui_filter[48];
int calendar_month, calendar_year, file_offset;
uint32_t probe_ip;
int probe_status;
int workspace, app_space[APP_COUNT];
unsigned char shortcut_slots[DESKTOP_SHORTCUTS]={1,2,3,4,5,0};
browser_t tabs[TAB_COUNT];
int current_tab;
web_list_t favorites, recent;
int ui_widget=1, ui_motion=1, ui_light, ui_quiet, settings_page;
char notifications[6][96];
uint32_t notice_tick;

void ui_notify(const char* message) {
    for (int i=5;i>0;i--) strcpy(notifications[i],notifications[i-1]);
    strncpy(notifications[0],message,95);
    notifications[0][95]=0;
    notice_tick=timer_ticks;
    gui_needs_redraw=1;
}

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
    if (menu==MENU_SYSTEM) ui_choice=UI_APPS;
    if (menu==MENU_RESTART || menu==MENU_SHUTDOWN) ui_choice=UI_CANCEL;
    gui_needs_redraw=1;
}

void ui_system_select(int action) {
    if (action==UI_MENU_PANEL) return;
    if (ui_menu==MENU_RESTART || ui_menu==MENU_SHUTDOWN) {
        if (action==UI_CONFIRM) ui_power_request=ui_menu;
        ui_open_menu(MENU_CLOSED);
        return;
    }
    if (ui_menu!=MENU_SYSTEM) return;
    if (action==UI_APPS) ui_open_menu(MENU_APPS);
    else if (action==UI_RESTART) ui_open_menu(MENU_RESTART);
    else if (action==UI_SHUTDOWN) ui_open_menu(MENU_SHUTDOWN);
    else {
        ui_open_menu(MENU_CLOSED);
        if (action==UI_SETTINGS) desktop_select(WIN_TYPE_SETTINGS);
        if (action==UI_MONITOR) desktop_select(WIN_TYPE_MONITOR);
    }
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

/* Only touch COM2 on live systems explicitly provisioned with the web bridge. */
static int web_channel_configured(void) {
#ifdef __x86_64__
    unsigned features;
    __asm__ volatile("cpuid" : "=c"(features) : "a"(1) : "rbx", "rdx");
    if (!(features & (1U<<31))) return 0;
    extern void outw(uint16_t port, uint16_t value);
    outw(0x510,0);
    for (const char* s="QEMU"; *s; s++) if (inb(0x511)!=*s) return 0;
    outw(0x510,0x19); /* fw_cfg file directory, big-endian count. */
    uint32_t count=0;
    for (int i=0;i<4;i++) count=(count<<8)|inb(0x511);
    for (uint32_t i=0;i<count && i<256;i++) {
        char entry[65];
        for (int j=0;j<64;j++) entry[j]=inb(0x511);
        entry[64]=0;
        if (!strcmp(entry+8,"opt/atak/web")) return 1;
    }
#endif
    return 0;
}

static void close_tab(void) {
    memset(&browser,0,sizeof(browser));
    current_tab=0;
}

static void show_guide(void) {
    strcpy(browser.title,"Atak Search   /   Çevrimdışı rehber");
    web_render_html(&browser,
        "<h1>Gezinme</h1>"
        "<li>Ctrl+L   Adres yaz veya ara</li>"
        "<li>Tab ve Enter   Bağlantı seç ve aç</li>"
        "<li>Esc   Önceki sayfaya dön</li>"
        "<h2>Sekmeler ve dosyalar</h2>"
        "<li>Ctrl+1 / 2 / 3   Normal sekmeler</li>"
        "<li>Ctrl+4   Gizli sekme</li>"
        "<li>Ctrl+W   Sekmeyi temizle</li>"
        "<li>Ctrl+D   Favorilere ekle veya çıkar</li>"
        "<li>Ctrl+S   Metni indir</li>"
        "<blockquote>Gizli sekmede indirilen dosyalar diskte kalır.</blockquote>"
        "<h2>Yerel HTML önizlemesi</h2>"
        "<p>Atak Not içinde Ctrl+P ile metni görüntüle.</p>"
        "<a href='https://example.com/'>İnternet bağlantısını dene</a>");
}

static void web_error(const char* message) {
    browser.loading=browser.count=browser.offset=0;
    strcpy(browser.title,message);
    gui_needs_redraw=1;
}

#define FAVORITES "/home/user/favorites.txt"
#define RECENT "/home/user/recent.txt"

static void load_list(web_list_t* list,const char* path) {
    static char text[2881];
    if (fs_read_file(path,text,sizeof(text))) return;
    char* start=text;
    for (char* p=text;*p && list->count<12;p++) {
        if (*p=='\r') return;
        if (*p!='\n') continue;
        *p=0;
        if (p>start && p-start<240) strcpy(list->items[list->count++],start);
        start=p+1;
    }
}

static void update_list(web_list_t* list,const char* path,const char* address,int toggle) {
    if (!*address) return;
    int found=0;
    for (int i=0;i<list->count;i++) if (!strcmp(list->items[i],address)) {
        for (int j=i+1;j<list->count;j++) strcpy(list->items[j-1],list->items[j]);
        list->count--;
        found=1;
        break;
    }
    if (!toggle || !found) {
        if (list->count<12) list->count++;
        for (int i=list->count-1;i>0;i--) strcpy(list->items[i],list->items[i-1]);
        strcpy(list->items[0],address);
    }
    static char text[2881];
    int pos=0;
    for (int i=0;i<list->count;i++) {
        strcpy(text+pos,list->items[i]);
        pos+=strlen(list->items[i]);
        text[pos++]='\n';
    }
    text[pos]=0;
    if (fs_write_file(path,text)) ui_notify("Liste diske yazılamadı");
    else if (toggle) ui_notify(found?"Favorilerden çıkarıldı":"Favorilere eklendi");
}

static void save_page(void) {
    static char text[MAX_TEXT_FILE_SIZE];
    if (!browser.count) { ui_notify("Önce bir sayfa açın"); return; }
    int len=0;
    for (int i=0;i<browser.count;i++) {
        const char* line=browser.rows[i].label;
        if (len+strlen(line)+2>sizeof(text)) { ui_notify("Sayfa metni çok uzun"); return; }
        strcpy(text+len,line);
        len+=strlen(line);
        text[len++]='\n';
    }
    text[len]=0;
    char path[]="/home/user/Downloads/Atak-00.txt";
    if (fs_find_node("/home/user/Downloads")<0) fs_create_dir("/home/user/Downloads");
    for (int i=1;i<100;i++) {
        path[sizeof(path)-7]='0'+i/10;
        path[sizeof(path)-6]='0'+i%10;
        if (fs_find_node(path)>=0) continue;
        if (!fs_write_file(path,text)) { ui_notify(path); return; }
        break;
    }
    ui_notify("Sayfa kaydedilemedi");
}

void web_leave(void) {
    memset(&tabs[TAB_COUNT-1],0,sizeof(browser_t));
    if (current_tab==TAB_COUNT-1) current_tab=0;
}

static void navigate(const char* address, int remember) {
    if (browser.loading || !address[0] || strlen(address)>=sizeof(browser.address)) return;
    if (address!=browser.address) strcpy(browser.address,address);
    if (remember) {
        if (current_tab!=TAB_COUNT-1) update_list(&recent,RECENT,browser.address,0);
        browser.history_count=browser.position;
        if (browser.history_count==12) {
            for (int i=1;i<12;i++) strcpy(browser.history[i-1],browser.history[i]);
            browser.history_count--;
        }
        strcpy(browser.history[browser.history_count++],browser.address);
        browser.position=browser.history_count;
    }
    browser.count=browser.offset=browser.selected=0;
    browser.replace=browser.loading=1;
    browser.started=timer_ticks;
    strcpy(browser.title,"Bağlanıyor...");
    if (!strcmp(browser.address,"atak://help")) { show_guide(); return; }
    if (!strcmp(browser.address,"atak://note")) {
        char note[sizeof(user_atakpad_state.content)+1];
        memcpy(note,user_atakpad_state.content,sizeof(note)-1);
        note[sizeof(note)-1]=0;
        strcpy(browser.title,"Atak Not   /   Yerel HTML önizlemesi");
        web_render_html(&browser,note);
        if (!browser.count) web_error("Atak Not içinde görüntülenecek metin yok.");
        return;
    }
    if (!strncmp(browser.address,"atak:",5)) { web_error("Bu yerel sayfa bulunamadı."); return; }
    if (!uart_present) { web_error(LIVE_BOOT ? "UEFI sürümünde web köprüsü kapalı." : "Atak Search için Atak OS A2.cmd ile başlatın."); return; }
    char request[248];
    strcpy(request,LIVE_BOOT ? "@A3:" : "");
    int start=strlen(request);
    request[start++]=current_tab==TAB_COUNT-1?'I':'Q';
    strcpy(request+start,browser.address);
    for (const char* p=request;;p++) {
        int c=*p ? *p : '\n';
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
    if (browser.position) browser.position--;
    if (browser.position) navigate(browser.history[browser.position-1],0);
    else web_home();
}

static int browser_page_rows(void) {
    extern window_t windows[];
    extern int window_count;
    for (int i=0;i<window_count;i++) {
        if (windows[i].type!=WIN_TYPE_PUSULA) continue;
        int h;
        vbe_get_window_client_rect(&windows[i],0,0,0,&h);
        return web_page_rows(h);
    }
    return 1;
}

static void scroll_web(int delta,int rows) {
    int next=browser.offset+delta;
    if (next>browser.count-rows) next=browser.count-rows;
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
        row->kind=WEB_TEXT;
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

#include "toolkit.inc"

void desktop_init(void) {
    tool_init();
    unsigned char order[DESKTOP_SHORTCUTS];
    int count=fs_read_file_raw("/system/icons.cfg",order,0,sizeof(order));
    /* Preserve the relative order of the five original shortcuts. */
    if (count==DESKTOP_SHORTCUTS-1) {
        for (int i=0;i<count;i++) order[i]++;
        order[count++]=0;
    }
    if (count==DESKTOP_SHORTCUTS) {
        unsigned mask=0;
        for (int i=0;i<DESKTOP_SHORTCUTS;i++)
            if (order[i]<DESKTOP_SHORTCUTS) mask|=1u<<order[i];
        if (mask==(1u<<DESKTOP_SHORTCUTS)-1) memcpy(shortcut_slots,order,sizeof(order));
    }
    load_list(&favorites,FAVORITES);
    load_list(&recent,RECENT);
    change_month(0);
    if (LIVE_BOOT) {
        ui_notify(storage_get_backend()==STORAGE_BACKEND_NVME ?
                  "AtakFS v1 / NVMe" : "RAM oturumu · Dosyalar geçicidir");
        if (!web_channel_configured()) return;
    } else {
        ui_notify("Atak OS A2 oturumu açıldı");
        notice_tick=timer_ticks-500;
    }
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
    int wheel=mouse_poll();
    if (wheel) keyboard_dispatch(wheel<0 ? 72 : 80,0,0);
    keyboard_poll();
    if (kit.timer && (int32_t)(timer_ticks-kit.deadline)>=0) {
        kit.timer=0;
        ui_notify("Atak Clock   /   Süre doldu");
    }
    if (file_offset) scroll_files(0);
    if (!uart_present || (editor_running && (editor_input_key || editor_special_key))) return;
    if (browser.loading && timer_ticks-browser.started>2400)
        web_error("Zaman aşımı. Web bağlantısını kontrol edin.");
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
        if (!LIVE_BOOT && *line=='M' && len==10) {
            mouse_absolute(number(line+2,4,10),number(line+6,4,10),line[1]-'0');
            break; /* Present button transitions in separate frames. */
        } else if (!LIVE_BOOT && *line=='K' && len>=4 && len<=8) {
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
    if (ui_menu==MENU_SYSTEM || ui_menu==MENU_RESTART || ui_menu==MENU_SHUTDOWN) {
        int first=ui_menu==MENU_SYSTEM?UI_APPS:UI_CANCEL;
        int last=ui_menu==MENU_SYSTEM?UI_SHUTDOWN:UI_CONFIRM;
        if (code==1) ui_open_menu(MENU_CLOSED);
        else if (code==28) ui_system_select(ui_choice);
        else if (code==72 || code==75) ui_choice=ui_choice==first?last:ui_choice-1;
        else if (code==80 || code==77 || code==15) ui_choice=ui_choice==last?first:ui_choice+1;
        return 1;
    }
    if (ctrl && code==36) {
        if (ui_menu==MENU_TOOLS) ui_open_menu(0);
        else tool_open(TOOL_ASSISTANT);
        return 1;
    }
    if (ui_menu==MENU_TOOLS) { tool_key(code,ctrl,ch); return 1; }
    if (ctrl && (code==75 || code==77)) {
        switch_space(code==75?-1:1);
        return 1;
    }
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
    } else if (app==WIN_TYPE_ATAKPAD && ctrl && code==25) {
        if (browser.loading) { ui_notify("Sayfanın yüklenmesini bekleyin"); return 1; }
        navigate("atak://note",0);
        desktop_select(WIN_TYPE_PUSULA);
    } else if (app==WIN_TYPE_PUSULA) {
        if (browser.loading) return 1;
        int rows=browser_page_rows();
        if (ctrl && code>=2 && code<2+TAB_COUNT) current_tab=code-2;
        else if (ctrl && code==17) close_tab();
        else if (ctrl && code==19) navigate(browser.address,0);
        else if (ctrl && code==31) save_page();
        else if (ctrl && code==32 && current_tab!=TAB_COUNT-1) update_list(&favorites,FAVORITES,browser.address,1);
        else if (ctrl && code==15) current_tab=(current_tab+1)%TAB_COUNT;
        else if (code==1) web_back();
        else if (code==73 || code==72) scroll_web(code==73 ? -rows : -1,rows);
        else if (code==81 || code==80) scroll_web(code==81 ? rows : 1,rows);
        else if (code==15 && browser.count) {
            for (int i=1;i<=browser.count;i++) {
                int n=(browser.selected+i)%browser.count;
                if (!browser.rows[n].url[0]) continue;
                browser.offset=n/rows*rows;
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
        if (y<42) {
            int step=(w-152)/TAB_COUNT;
            if (x<step*TAB_COUNT) current_tab=x/step;
            else if (x<w-82) save_page();
            else close_tab();
            return;
        }
        int rows=web_page_rows(h);
        y-=42;
        h-=42;
        if (y<56) {
            if (x<40) web_back();
            else if (x<78) {
                if (browser.position<browser.history_count) {
                    browser.position++;
                    navigate(browser.history[browser.position-1],0);
                }
            }
            else if (x<146) web_home();
            else if (x>w-148 && x<=w-84) navigate(browser.address,0);
            else if (x>w-84) navigate(browser.address,1);
            else { browser.replace=1; browser.selected=-1; }
        } else if (y>=h-54) {
            if (x<120) scroll_web(-rows,rows);
            if (x>w-120) scroll_web(rows,rows);
        }
        else if (!browser.title[0]) {
            if (y>=188 && y<242) {
                const char* quick[]={"https://tr.wikipedia.org/","https://example.com/","atak://help"};
                navigate(quick[x*3/w],1);
            } else if (current_tab!=TAB_COUNT-1 && y>=310 && y<460) {
                web_list_t* list=x<w/2?&recent:&favorites;
                int idx=(y-310)/30;
                if (idx<list->count) navigate(list->items[idx],1);
            }
        } else if (y>=106 && y<106+rows*26) {
            int idx=browser.offset+(y-106)/26;
            if (idx<browser.count && browser.rows[idx].url[0]) navigate(browser.rows[idx].url,1);
        }
    }
    gui_needs_redraw=1;
}
