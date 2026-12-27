/* Native shell and utilities share the compositor's font and surface primitives. */
static const char* months[]={"Ocak","Şubat","Mart","Nisan","Mayıs","Haziran",
                              "Temmuz","Ağustos","Eylül","Ekim","Kasım","Aralık"};

/* Sample before compositing so the blur never reads its own output. */
static void blur_backdrop(ui_rect_t r, int radius) {
    static uint32_t samples[145][245];
    if (r.w>1920 || r.h>1080 || r.w<1 || r.h<1) return;
    for (int j=0;j<=r.h/8+1;j++) for (int i=0;i<=r.w/8+1;i++) {
        unsigned red=0,green=0,blue=0;
        for (int y=-6;y<=6;y+=4) for (int x=-6;x<=6;x+=4) {
            int px=r.x+i*8+x, py=r.y+j*8+y;
            if (px<0) px=0;
            if (py<0) py=0;
            if (px>=mode_info->width) px=mode_info->width-1;
            if (py>=mode_info->height) py=mode_info->height-1;
            uint32_t c=vbe_get_pixel(px,py);
            red+=(c>>16)&255;
            green+=(c>>8)&255;
            blue+=c&255;
        }
        samples[j][i]=((red/16)<<16)|((green/16)<<8)|(blue/16);
    }
    for (int y=0;y<r.h;y++) for (int x=0;x<r.w;x++) {
        int dx=x<radius?radius-x:x>=r.w-radius?x-r.w+radius+1:0;
        int dy=y<radius?radius-y:y>=r.h-radius?y-r.h+radius+1:0;
        if (dx*dx+dy*dy>radius*radius) continue;
        int i=x/8,j=y/8,weight=(x%8)*32;
        uint32_t a=vbe_mix_color(samples[j][i+1],samples[j][i],weight);
        uint32_t b=vbe_mix_color(samples[j+1][i+1],samples[j+1][i],weight);
        vbe_put_pixel(r.x+x,r.y+y,vbe_mix_color(b,a,(y%8)*32));
    }
}

static void glass(ui_rect_t r, int radius) {
    if (!ui_opaque) blur_backdrop(r,radius);
    vbe_draw_shadow(r.x,r.y,r.w,r.h,radius);
    vbe_draw_rounded_rect(r.x,r.y,r.w,r.h,radius,0xcfeaff,ui_opaque?255:108);
    vbe_draw_rounded_rect(r.x+1,r.y+1,r.w-2,r.h-2,radius-1,TONE(0x07162d,0xe8f4ff),ui_opaque?255:189);
    vbe_draw_rounded_rect(r.x+2,r.y+2,r.w-4,r.h-4,radius-2,0x81afff,ui_opaque?0:18);
}

static void draw_system_widget(void) {
    ui_rect_t p=ui_widget_bounds(mode_info->width);
    glass(p,22);
    int x=p.x+20,y=p.y+18;
    unsigned total=paging_total_frames(),used=paging_used_frames();
    int percent[]={process_busy_percent(),total?(int)(used*100/total):0};
    draw_tile(WIN_TYPE_MONITOR,x,y,24);
    vbe_draw_string(x+36,y+6,"Sistem",UI_TEXT);
    vbe_draw_string(x+188,y+6,">",UI_TEXT_MUTED);
    for (int i=0;i<2;i++) {
        int top=y+42+i*43;
        uint32_t color=i?UI_ACCENT_ALT:UI_SUCCESS;
        int value=percent[i]>100?100:percent[i];
        vbe_draw_string(x,top,i?"RAM":"CPU",UI_TEXT_MUTED);
        vbe_draw_string(x+164,top,"%",color);
        vbe_draw_int(x+180,top,value,color);
        vbe_draw_rounded_rect(x,top+21,216,6,3,UI_SURFACE_3,255);
        if (value) vbe_draw_rounded_rect(x,top+21,216*value/100,6,3,color,255);
    }
}

static void draw_dock(window_t* list,int count,int active,int hover) {
    int w=mode_info->width,h=mode_info->height;
    ui_rect_t dock=ui_dock(w,h);
    glass(dock,26);
    ui_rect_t start=ui_bar_item(w,h,UI_START);
    vbe_fill_rect_alpha(start.x+start.w+6,dock.y+18,1,42,UI_TEXT_MUTED,140);
    for (int i=0;i<=UI_START;i++) {
        ui_rect_t r=ui_bar_item(w,h,i);
        int hot=hover==i;
        int cx=r.x+r.w/2;
        int icon=hot?62:52;
        int top=r.y+57-icon;
        if (hot) {
            const char* tip=i==UI_START?"Uygulamalar":app_names[i];
            int size=text_width(tip)+30;
            ui_draw_chip(cx-size/2,dock.y-44,size,32,UI_SURFACE_1,UI_TEXT,tip);
        }
        if (i==UI_START) {
            draw_logo(cx-icon/2,top,icon);
        } else {
            if (i!=WIN_TYPE_PUSULA) vbe_draw_rounded_rect(cx-icon/2,top+3,icon,icon,icon*28/100,0x020a1d,88);
            draw_tile(i,cx-icon/2,top,icon);
        }
        for (int j=0;j<count;j++) {
            if (!ui_here(&list[j]) || (int)list[j].type!=i || !list[j].visible) continue;
            int focus=j==active && !list[j].minimized;
            int size=focus?18:6;
            vbe_draw_rounded_rect(cx-size/2,r.y+61,size,4,2,focus?UI_ACCENT_ALT:UI_TEXT,255);
        }
    }
    vbe_fill_rect_alpha(0,0,w,40,TONE(0x07162d,0xe8f4ff),ui_opaque?255:210);
    vbe_fill_rect_alpha(0,39,w,1,0xffffff,50);
    if (hover==UI_STATUS || ui_menu==MENU_SYSTEM)
        vbe_draw_rounded_rect(8,3,176,34,11,UI_ACCENT,ui_menu==MENU_SYSTEM?70:42);
    draw_logo(15,4,32);
    for (int j=0;j<5;j++) {
        int dy=ui_menu==MENU_SYSTEM?4-j:j;
        vbe_fill_rect(166+j,17+dy,2,2,UI_TEXT_MUTED);
        vbe_fill_rect(174-j,17+dy,2,2,UI_TEXT_MUTED);
    }
    draw_mask(57,3,ui_brand,204,32,UI_TEXT);
    if (w>850) {
        vbe_fill_rect(188,12,1,16,UI_BORDER_STRONG);
        draw_label(204,14,active>=0?app_names[list[active].type]:workspace==1?"Masaüstü 2":workspace==2?"Masaüstü 3":"Masaüstü",UI_TEXT,w/2-322);
    }
    ui_rect_t search=ui_bar_item(w,h,UI_SEARCH);
    vbe_draw_rounded_rect(search.x,search.y,search.w,search.h,15,TONE(0xc3e2ff,0x184370),hover==UI_SEARCH?80:33);
    int lx=search.x+15;
    vbe_draw_rounded_rect(lx,12,13,13,6,UI_TEXT,255);
    vbe_draw_rounded_rect(lx+2,14,9,9,4,UI_SURFACE_2,255);
    for (int j=0;j<6;j++) vbe_fill_rect(lx+10+j,22+j,2,2,UI_TEXT);
    vbe_draw_string(lx+30,14,search.w>=180?"Uygulama ara":"Ara",UI_TEXT);
    ui_rect_t clock=ui_bar_item(w,h,UI_CLOCK);
    ui_rect_t net=ui_bar_item(w,h,UI_NETWORK);
    if (hover==UI_NETWORK || hover==UI_CLOCK || ui_menu==MENU_CONTROL) {
        ui_rect_t r=hover==UI_CLOCK?clock:net;
        vbe_draw_rounded_rect(r.x,r.y,r.w,r.h,12,0xffffff,40);
    }
    char time[]="00:00";
    time[0]+=get_hour()/10; time[1]+=get_hour()%10;
    time[3]+=get_minute()/10; time[4]+=get_minute()%10;
    vbe_draw_int(clock.x+5,14,get_day(),UI_TEXT);
    if (get_month()>=1 && get_month()<=12)
        draw_label(clock.x+28,14,months[get_month()-1],UI_TEXT,68);
    vbe_draw_string(clock.x+99,14,time,UI_TEXT);
    for (int i=0;i<4;i++)
        vbe_draw_rounded_rect(net.x+6+5*i,23-i*4,3,5+i*4,1,net_is_configured()?UI_SUCCESS:UI_TEXT_SUBTLE,255);
    for (int i=0;i<2;i++) {
        vbe_draw_rounded_rect(net.x+36,12+10*i,23,6,3,UI_TEXT,255);
        vbe_draw_rounded_rect(net.x+38+13*i,13+10*i,5,4,2,UI_SURFACE_0,255);
    }
}

static void draw_power_mark(int cx,int cy,int restart,uint32_t color) {
    for (int y=-9;y<=9;y++) for (int x=-9;x<=9;x++) {
        int d=x*x+y*y;
        if (d<49 || d>81) continue;
        if (restart ? (x>2 && y<0) : (x>=-3 && x<=3 && y<0)) continue;
        vbe_put_pixel(cx+x,cy+y,color);
    }
    if (restart) {
        for (int i=0;i<5;i++) vbe_fill_rect(cx+i,cy-12+i,1,9-2*i,color);
    } else vbe_fill_rect(cx-1,cy-10,3,11,color);
}

static void draw_system_menu(int hover) {
    int h=mode_info->height;
    ui_rect_t p=ui_system_bounds(h);
    glass(p,20);
    draw_logo(p.x+18,p.y+12,44);
    vbe_draw_string(p.x+74,p.y+17,"Atak OS A2",UI_TEXT);
    vbe_draw_string(p.x+74,p.y+38,"Atak Kernel",UI_TEXT_MUTED);
    ui_draw_chip(p.x+222,p.y+18,86,28,UI_SURFACE_2,UI_ACCENT_ALT,"Sistem");
    const char* labels[]={"Uygulamalar","Sistem Ayarları","Sistem İzleyici","Yeniden Başlat","Bilgisayarı Kapat"};
    int focus=hover>=UI_APPS && hover<=UI_SHUTDOWN ? hover : ui_choice;
    for (int i=UI_APPS;i<=UI_SHUTDOWN;i++) {
        ui_rect_t r=ui_system_item(h,i);
        if (i==UI_APPS || i==UI_RESTART)
            vbe_fill_rect_alpha(r.x+10,r.y-7,r.w-20,1,UI_BORDER_STRONG,190);
        uint32_t color=i==UI_SHUTDOWN?UI_DANGER:UI_TEXT;
        if (i==focus) vbe_draw_rounded_rect(r.x,r.y,r.w,r.h,12,i==UI_SHUTDOWN?UI_DANGER:UI_ACCENT,i==UI_SHUTDOWN?34:46);
        if (i==UI_APPS) {
            for (int n=0;n<4;n++) vbe_draw_rounded_rect(r.x+17+11*(n%2),r.y+12+11*(n/2),9,9,3,UI_ACCENT_ALT,255);
        } else if (i<UI_RESTART) draw_tile(i==UI_SETTINGS?WIN_TYPE_SETTINGS:WIN_TYPE_MONITOR,r.x+13,r.y+8,28);
        else draw_power_mark(r.x+27,r.y+22,i==UI_RESTART,i==UI_RESTART?UI_ACCENT_ALT:UI_DANGER);
        vbe_draw_string(r.x+56,r.y+16,labels[i-UI_APPS],color);
        if (i==UI_APPS) vbe_draw_string(r.x+214,r.y+16,"Ctrl+Space",UI_TEXT_MUTED);
        else if (i==focus) vbe_draw_string(r.x+r.w-26,r.y+16,">",color);
    }
}

static void draw_power_dialog(int hover) {
    int w=mode_info->width,h=mode_info->height;
    int restart=ui_menu==MENU_RESTART;
    uint32_t color=restart?UI_ACCENT_ALT:UI_DANGER;
    ui_rect_t p=ui_power_bounds(w,h);
    vbe_fill_rect_alpha(0,0,w,h,0x020b18,126);
    glass(p,22);
    vbe_draw_rounded_rect(p.x+22,p.y+20,42,42,16,color,42);
    draw_power_mark(p.x+43,p.y+41,restart,color);
    vbe_draw_string(p.x+78,p.y+35,restart?"Yeniden başlatılsın mı?":"Bilgisayar kapatılsın mı?",UI_TEXT);
    vbe_draw_string(p.x+24,p.y+79,"Kaydedilmemiş değişiklikler kaybolacak.",UI_TEXT);
    vbe_draw_string(p.x+24,p.y+103,"RAM oturumundaki dosyalar silinecek.",UI_TEXT_MUTED);
    for (int i=UI_CANCEL;i<=UI_CONFIRM;i++) {
        ui_rect_t b=ui_power_button(w,h,i);
        int focused=i==ui_choice;
        if (focused) vbe_draw_rounded_rect(b.x-3,b.y-3,b.w+6,b.h+6,15,UI_ACCENT_ALT,225);
        ui_draw_chip(b.x,b.y,b.w,b.h,i==UI_CANCEL?UI_SURFACE_2:color,
                     i==UI_CANCEL?UI_TEXT:ui_light?0xffffff:UI_TEXT_DARK,
                     i==UI_CANCEL?"Vazgeç":restart?"Yeniden Başlat":"Kapat");
        if (i==hover) vbe_draw_rounded_rect(b.x,b.y,b.w,b.h,12,0xffffff,35);
    }
}

static void draw_launcher(int hover) {
    int w=mode_info->width,h=mode_info->height;
    ui_rect_t p=ui_menu_bounds(w,h);
    glass(p,21);
    ui_draw_panel_flat(p.x+12,p.y+12,p.w-24,38,14,UI_SURFACE_0,255,UI_ACCENT,200);
    int len=draw_label(p.x+26,p.y+25,*ui_filter?ui_filter:"Uygulama ara",
                       *ui_filter?UI_TEXT:UI_TEXT_MUTED,304);
    vbe_fill_rect(p.x+25+(*ui_filter?len+3:0),p.y+21,2,20,UI_ACCENT_ALT);
    vbe_draw_string(p.x+p.w-58,p.y+25,"Esc",UI_TEXT_SUBTLE);
    if (!ui_match_count) vbe_draw_string(p.x+32,p.y+90,"Uygulama bulunamadı.",UI_TEXT);
    for (int i=0;i<ui_match_count;i++) {
        int app=ui_matches[i];
        ui_rect_t r=ui_menu_item(w,h,i);
        if (hover==app || i==ui_choice)
            vbe_draw_rounded_rect(r.x,r.y,r.w,r.h,12,hover==app?UI_SURFACE_3:UI_ACCENT_DEEP,255);
        int size=r.h>40?34:r.h-4;
        draw_tile(app,r.x+10,r.y+(r.h-size)/2,size);
        vbe_draw_string(r.x+56,r.y+r.h/2-5,app_names[app],UI_TEXT);
        const char* shortcut=app==WIN_TYPE_PUSULA?"Ctrl+L":app==WIN_TYPE_TERMINAL?"Ctrl+T":
                             app==WIN_TYPE_ATAKPAD?"Ctrl+N":app==WIN_TYPE_EXPLORER?"Ctrl+E":"";
        vbe_draw_string(r.x+r.w-76,r.y+r.h/2-5,shortcut,UI_TEXT_MUTED);
    }
}

static void draw_controls(int hover) {
    int w=mode_info->width,h=mode_info->height;
    ui_rect_t p=ui_control_bounds(w,h);
    glass(p,22);
    draw_mask(p.x+20,p.y+8,ui_control,204,32,UI_TEXT);
    const char* labels[]={"Ağ ve sistem","Masaüstü","Saydamlık","Tercihler","Atak Araçları"};
    const char* values[]={net_is_configured()?"Bağlı":"Bağlı değil",ui_classic?"Klasik":"Yüzen Dock",
                          ui_opaque?"Kapalı":"Açık","Ayarlar","Ctrl+J"};
    const int actions[]={WIN_TYPE_MONITOR,UI_CLASSIC,UI_GLASS,WIN_TYPE_SETTINGS,UI_TOOLS};
    for (int i=0;i<5;i++) {
        ui_rect_t r=ui_control_item(w,h,i);
        vbe_draw_rounded_rect(r.x,r.y,r.w,r.h,14,actions[i]==hover?UI_SURFACE_3:UI_SURFACE_1,255);
        vbe_draw_string(r.x+14,r.y+18,labels[i],UI_TEXT);
        vbe_draw_string(r.x+r.w-16-text_width(values[i]),r.y+18,values[i],UI_ACCENT_ALT);
    }

}

static void draw_browser(int x,int y,int w,int h) {
    int step=(w-152)/TAB_COUNT;
    const char* names[]={"Sekme 1","Sekme 2","Sekme 3","Gizli"};
    for (int i=0;i<TAB_COUNT;i++) {
        ui_draw_chip(x+4+i*step,y+6,step-4,34,i==current_tab?UI_ACCENT_DEEP:UI_SURFACE_1,
                     UI_TEXT,i==3 || !tabs[i].title[0]?names[i]:tabs[i].title);
    }
    ui_draw_chip(x+w-148,y+6,62,34,UI_SURFACE_2,UI_TEXT,"İndir");
    ui_draw_chip(x+w-80,y+6,74,34,UI_SURFACE_2,UI_TEXT,"Temizle");
    int rows=web_page_rows(h);
    y+=42; h-=42;
    ui_draw_chip(x+6,y+10,32,36,UI_SURFACE_2,browser.position?UI_TEXT:UI_TEXT_SUBTLE,"<");
    ui_draw_chip(x+42,y+10,32,36,UI_SURFACE_2,browser.position<browser.history_count?UI_TEXT:UI_TEXT_SUBTLE,">");
    ui_draw_chip(x+78,y+10,64,36,UI_SURFACE_2,UI_TEXT,"Ana");
    ui_draw_panel_flat(x+148,y+10,w-300,36,16,UI_SURFACE_0,255,UI_ACCENT,255);
    ui_draw_chip(x+w-146,y+10,62,36,UI_SURFACE_2,UI_TEXT,"Yenile");
    const char* address=browser.address;
    while (*address && text_width(address)>w-336) {
        address++;
        while ((*address&0xc0)==0x80) address++;
    }
    if (browser.replace && browser.selected<0 && *address)
        vbe_draw_rounded_rect(x+160,y+17,text_width(address)+8,22,5,UI_ACCENT_DEEP,255);
    int len=draw_label(x+164,y+22,*address?address:"Atak Search veya web adresi",*address?UI_TEXT:UI_TEXT_MUTED,w-336);
    if (!browser.loading && !browser.replace) vbe_fill_rect(x+162+(*address?len+4:0),y+18,2,20,UI_ACCENT_ALT);
    ui_draw_chip(x+w-80,y+10,74,36,UI_ACCENT,UI_TEXT_DARK,"Git");
    if (!browser.title[0]) {
        draw_tile(WIN_TYPE_PUSULA,x+30,y+90,52);
        draw_mask(x+100,y+85,ui_pusula,204,32,UI_TEXT);
        vbe_draw_string(x+100,y+127,"Türkçe Vikipedi, yerel dizin ve geçmişte ara.",UI_TEXT_MUTED);
        const char* quick[]={"Vikipedi","Bağlantı testi","Atak rehberi"};
        for (int i=0;i<3;i++)
            ui_draw_chip(x+10+i*w/3,y+188,w/3-20,54,UI_SURFACE_2,UI_ACCENT_ALT,quick[i]);
        if (current_tab==TAB_COUNT-1) {
            draw_label(x+24,y+276,"Geçmiş kaydedilmez. İndirilen metinler diskte kalır.",UI_TEXT,w-48);
        } else {
            vbe_draw_string(x+24,y+276,"Son ziyaretler",UI_TEXT);
            vbe_draw_string(x+w/2+24,y+276,"Favoriler    /    Ctrl+D",UI_TEXT);
            for (int i=0;i<5;i++) {
                if (i<recent.count) draw_label(x+24,y+318+i*30,recent.items[i],UI_ACCENT_ALT,w/2-44);
                if (i<favorites.count) draw_label(x+w/2+24,y+318+i*30,favorites.items[i],UI_ACCENT_ALT,w/2-44);
            }
        }
        draw_label(x+24,y+h-32,"Ctrl+L   Adres     Ctrl+1-4   Sekme     Ctrl+W   Temizle",UI_TEXT_SUBTLE,w-48);
        return;
    }
    draw_label(x+20,y+73,browser.title,UI_ACCENT_ALT,w-48);
    for (int i=0;i<rows && i+browser.offset<browser.count;i++) {
        int n=browser.offset+i;
        web_row_t* row=&browser.rows[n];
        int top=y+106+i*26;
        if (*row->url && browser.selected==n)
            vbe_draw_rounded_rect(x+10,top,w-20,26,9,UI_ACCENT_DEEP,255);
        if (*row->url) vbe_draw_string(x+18,top+7,">",UI_ACCENT_ALT);
        uint32_t color=UI_TEXT;
        if (*row->url) color=UI_ACCENT_ALT;
        else if (row->kind==WEB_HEADING) {
            vbe_fill_rect(x+20,top+5,4,18,UI_ACCENT_ALT);
            color=UI_ACCENT_ALT;
        } else if (row->kind==WEB_ITEM) {
            vbe_draw_rounded_rect(x+21,top+11,6,6,3,UI_SUCCESS,255);
        } else if (row->kind==WEB_QUOTE) {
            vbe_fill_rect(x+21,top+3,2,21,UI_WARNING);
            color=UI_TEXT_MUTED;
        }
        draw_label(x+40,top+7,row->label,color,w-60);
    }
    ui_draw_chip(x+14,y+h-48,100,36,UI_SURFACE_2,browser.offset?UI_TEXT:UI_TEXT_SUBTLE,"Önceki");
    ui_draw_chip(x+w-114,y+h-48,100,36,UI_SURFACE_2,browser.offset+rows<browser.count?UI_TEXT:UI_TEXT_SUBTLE,"Sonraki");
    if (browser.loading) vbe_draw_string(x+w/2-50,y+h-35,"Yükleniyor...",UI_ACCENT_ALT);
    else if (browser.count) {
        vbe_draw_int(x+w/2-40,y+h-35,browser.offset+1,UI_TEXT);
        vbe_draw_string(x+w/2-8,y+h-35,"/",UI_TEXT_MUTED);
        vbe_draw_int(x+w/2+14,y+h-35,browser.count,UI_TEXT);
    }
}

static void draw_calendar(int x,int y,int w) {
    const char* days[]={"Pzt","Sal","Çar","Per","Cum","Cmt","Paz"};
    ui_draw_chip(x+12,y+12,48,36,UI_SURFACE_2,UI_TEXT,"<");
    ui_draw_chip(x+w-60,y+12,48,36,UI_SURFACE_2,UI_TEXT,">");
    vbe_draw_string(x+144,y+24,months[calendar_month-1],UI_TEXT);
    vbe_draw_int(x+232,y+24,calendar_year,UI_ACCENT_ALT);
    int step=(w-26)/7;
    for (int i=0;i<7;i++) vbe_draw_string(x+26+i*step,y+76,days[i],UI_TEXT_MUTED);
    int first=calendar_first(calendar_year,calendar_month);
    for (int i=1;i<=calendar_days(calendar_year,calendar_month);i++) {
        int index=first+i-1, cx=x+12+index%7*step, cy=y+102+index/7*41;
        int today=i==get_day() && calendar_month==get_month() && calendar_year==2000+get_year();
        if (today) vbe_draw_rounded_rect(cx+9,cy,36,36,18,UI_ACCENT,255);
        vbe_draw_int(cx+(i<10?23:18),cy+12,i,today?UI_TEXT_DARK:UI_TEXT);
    }
}

static void draw_ip(int x,int y,uint32_t ip) {
    char s[16];
    int n=0;
    for (int i=3;i>=0;i--) {
        int v=(ip>>(8*i))&255;
        if (v>=100) s[n++]='0'+v/100;
        if (v>=10) s[n++]='0'+v/10%10;
        s[n++]='0'+v%10;
        if (i) s[n++]='.';
    }
    s[n]=0;
    vbe_draw_string(x,y,s,UI_TEXT);
}

static void draw_monitor(int x,int y,int w,int h) {
    static process_snapshot_entry_t list[32];
    int n=process_snapshot(list,32);
    net_ipv4_config_t config={0};
    net_get_ipv4_config(&config);
    unsigned used=paging_used_frames(),total=paging_total_frames();
    vbe_draw_string(x+20,y+22,"Bellek  (MiB)",UI_TEXT_MUTED);
    vbe_draw_int(x+152,y+22,used/256,UI_TEXT);
    vbe_draw_string(x+204,y+22,"/",UI_TEXT_MUTED);
    vbe_draw_int(x+224,y+22,total/256,UI_TEXT);
    vbe_draw_string(x+376,y+22,"Süre (sn)",UI_TEXT_MUTED);
    vbe_draw_int(x+466,y+22,timer_ticks/100,UI_TEXT);
    vbe_draw_rounded_rect(x+20,y+57,w-40,8,4,UI_SURFACE_3,255);
    if (total) vbe_draw_rounded_rect(x+20,y+57,(w-40)*used/total,8,4,UI_ACCENT,255);
    vbe_draw_string(x+20,y+92,"İşlemler",UI_TEXT_MUTED);
    vbe_draw_int(x+112,y+92,n,UI_ACCENT_ALT);
    for (int i=0;i<n && i<9;i++) {
        vbe_draw_int(x+20,y+125+i*25,list[i].pid,UI_TEXT_SUBTLE);
        draw_label(x+75,y+125+i*25,list[i].name,UI_TEXT,172);
    }
    int rx=x+282;
    vbe_draw_string(rx,y+92,config.configured?"IPv4 bağlantısı etkin":"IPv4 bağlantısı yok",config.configured?UI_SUCCESS:UI_WARNING);
    const char* labels[]={"IP","Ağ geçidi","DNS","Maske"};
    uint32_t ips[]={config.ip_addr,config.gateway,config.dns_server,config.netmask};
    for (int i=0;i<4;i++) {
        vbe_draw_string(rx,y+130+i*30,labels[i],UI_TEXT_MUTED);
        draw_ip(rx+105,y+130+i*30,ips[i]);
    }
    vbe_draw_string(rx,y+278,"example.com",UI_TEXT_MUTED);
    if (probe_status>0) draw_ip(rx,y+309,probe_ip);
    else vbe_draw_string(rx,y+309,probe_status?"DNS yanıtı alınamadı":"Test bekliyor",probe_status?UI_WARNING:UI_TEXT);
    ui_draw_chip(x+18,y+h-56,w-36,42,UI_ACCENT_DEEP,UI_TEXT,"DNS testi çalıştır    /    Enter");
}

static void draw_utility(window_t* win) {
    int x,y,w,h;
    vbe_get_window_client_rect(win,&x,&y,&w,&h);
    vbe_draw_rounded_rect(x,y,w,h,12,UI_SURFACE_0,255);
    if (win->type==WIN_TYPE_PUSULA) draw_browser(x,y,w,h);
    if (win->type==WIN_TYPE_CALENDAR) draw_calendar(x,y,w);
    if (win->type==WIN_TYPE_MONITOR) draw_monitor(x,y,w,h);
    if (win->type!=WIN_TYPE_CALC) return;
    char op[]={calc_op,0};
    vbe_draw_string(x+18,y+14,"Tam sayı",UI_TEXT_SUBTLE);
    vbe_draw_string(x+w-48,y+40,op,UI_ACCENT_ALT);
    if (calc_error) vbe_draw_string(x+20,y+50,"İşlem geçersiz. C ile temizle.",UI_WARNING);
    else vbe_draw_int(x+20,y+50,calc_value,UI_TEXT);
    int cw=(w-16)/4,ch=(h-96)/5;
    for (int i=0;i<20;i++) {
        if (i==17 || i==19) continue;
        char label[]={calc_keys[i],0};
        ui_draw_chip(x+10+(i%4)*cw,y+90+i/4*ch,cw*(i>=16?2:1)-5,ch-5,
                     i==18?UI_ACCENT:(i%4==3?UI_ACCENT_DEEP:UI_SURFACE_2),
                     i==18?UI_TEXT_DARK:UI_TEXT,label);
    }
}
