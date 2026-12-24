static void draw_code(int x,int y) {
    ui_draw_panel_flat(x+29,y+94,600,326,14,UI_SURFACE_0,255,UI_BORDER_SOFT,255);
    static const char* lines[1202];
    int count=1;
    lines[0]=kit.code;
    for (const char* p=kit.code;*p;p++)
        if (*p=='\n' || p-lines[count-1]>=55) lines[count++]=p+1;
    int first=count>15?count-15:0;
    for (int i=first;i<count;i++) {
        int top=y+110+(i-first)*20;
        vbe_draw_int(x+39,top,i+1,UI_TEXT_SUBTLE);
        const char* p=lines[i];
        const char* end=i+1<count?lines[i+1]:kit.code+strlen(kit.code);
        int col=0,comment=0,quote=0;
        while (p<end && *p!='\n') {
            if (!quote && !strncmp(p,"//",2)) comment=1;
            int word=(*p>='a' && *p<='z') || (*p>='A' && *p<='Z') || *p=='_';
            const char* start=p++;
            while (word && p<end && ((*p>='a' && *p<='z') || (*p>='A' && *p<='Z') || *p=='_')) p++;
            char token[58];
            memcpy(token,start,p-start);
            token[p-start]=0;
            int keyword=!strcmp(token,"int") || !strcmp(token,"void") || !strcmp(token,"if") ||
                        !strcmp(token,"return") || !strcmp(token,"for") || !strcmp(token,"while");
            uint32_t color=comment?UI_TEXT_SUBTLE:quote || *start=='"'?UI_SUCCESS:keyword?UI_ACCENT_ALT:
                           (*start>='0' && *start<='9')?UI_WARNING:UI_TEXT;
            if (*start=='"') quote=!quote;
            draw_label(x+86+col*9,top,token,color,536-9*col);
            col+=p-start;
        }
        if (i==count-1) vbe_fill_rect(x+86+col*9,top-2,2,17,UI_ACCENT);
    }
}

static void draw_tools(void) {
    ui_rect_t p=ui_tools_bounds(mode_info->width,mode_info->height);
    int x=p.x,y=p.y;
    glass(p,24);
    const char* tabs[]={"Asistan","Tasks","Clock","Paint","Code"};
    for (int i=0;i<TOOL_COUNT;i++)
        ui_draw_chip(x+20+i*115,y+18,110,42,i==kit.page?UI_ACCENT_DEEP:UI_SURFACE_1,UI_TEXT,tabs[i]);
    ui_draw_chip(x+600,y+18,40,42,UI_SURFACE_1,UI_TEXT,"X");
    if (kit.page==TOOL_ASSISTANT || kit.page==TOOL_TASKS) {
        int tasks=kit.page==TOOL_TASKS;
        ui_draw_panel_flat(x+30,y+92,486,48,14,UI_SURFACE_0,255,UI_ACCENT_ALT,255);
        const char* input=kit.input;
        while (*input && text_width(input)>446) {
            input++;
            while ((*input&0xc0)==0x80) input++;
        }
        draw_label(x+46,y+110,*input?input:tasks?"Yeni görev":"Atak Asistan   /   Yerel komut yazın",
                   *input?UI_TEXT:UI_TEXT_MUTED,454);
        ui_draw_chip(x+526,y+92,100,48,UI_ACCENT,UI_TEXT_DARK,tasks?"Ekle":"Çalıştır");
        if (tasks) {
            for (int i=0;i<kit.task_count;i++) {
                int top=y+154+46*i, done=kit.tasks[i][0]=='1';
                ui_draw_chip(x+30,top,40,38,UI_SURFACE_1,UI_SUCCESS,done?"x":" ");
                draw_label(x+86,top+12,kit.tasks[i]+1,done?UI_TEXT_SUBTLE:UI_TEXT,465);
                if (done) ui_draw_chip(x+562,top,64,38,UI_SURFACE_1,UI_TEXT_MUTED,"Sil");
            }
            if (!kit.task_count) vbe_draw_string(x+32,y+180,"Henüz görev yok.",UI_TEXT_MUTED);
        } else {
            const char* examples[]={"İndirilenleri aç","Yeni not","RAM kullanımı","Koyu tema","Görevler","Ayarlar"};
            for (int i=0;i<6;i++)
                ui_draw_chip(x+30+i%2*299,y+188+i/2*80,287,66,UI_SURFACE_2,UI_TEXT,examples[i]);
            vbe_draw_string(x+32,y+454,"Web araması için örnek   /   ara İstanbul",UI_TEXT_MUTED);
        }
    } else if (kit.page==TOOL_CLOCK) {
        uint32_t elapsed=kit.elapsed+(kit.running?timer_ticks-kit.start:0);
        vbe_draw_string(x+36,y+112,"Kronometre   /   saniye",UI_TEXT_MUTED);
        vbe_draw_int(x+36,y+152,elapsed/100,UI_ACCENT_ALT);
        ui_draw_chip(x+35,y+196,284,48,UI_ACCENT_DEEP,UI_TEXT,kit.running?"Duraklat":"Başlat");
        ui_draw_chip(x+329,y+196,284,48,UI_SURFACE_2,UI_TEXT,"Sıfırla");
        vbe_draw_string(x+36,y+282,"Zamanlayıcı   /   kalan saniye",UI_TEXT_MUTED);
        vbe_draw_int(x+36,y+316,kit.timer?(kit.deadline-timer_ticks+99)/100:0,UI_SUCCESS);
        const char* choices[]={"1 dk","5 dk","25 dk","İptal"};
        for (int i=0;i<4;i++) ui_draw_chip(x+35+147*i,y+348,136,48,UI_SURFACE_2,UI_TEXT,choices[i]);
    } else {
        if (kit.page==TOOL_PAINT) {
            const uint32_t colors[]={0xffffff,0x11243c,0x1674ee,0x22c5b4,0xff5757,0xffb238,0x934fea,0x84c949};
            for (int j=0;j<80;j++) for (int i=0;i<150;i++)
                vbe_fill_rect(x+29+i*4,y+100+j*4,4,4,colors[kit.canvas[j*150+i]&7]);
            for (int i=0;i<8;i++) {
                if (kit.brush==i) vbe_draw_rounded_rect(x+28+50*i,y+442,42,42,21,UI_ACCENT_ALT,255);
                vbe_draw_rounded_rect(x+33+50*i,y+447,32,32,16,colors[i],255);
            }
        } else {
            draw_code(x,y);
            vbe_draw_string(x+32,y+458,CODE_PATH,UI_TEXT_MUTED);
        }
        ui_draw_chip(x+480,y+444,148,46,UI_ACCENT_DEEP,UI_TEXT,"Kaydet   Ctrl+S");
    }
}
