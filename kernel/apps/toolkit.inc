/* Built-in tools share the native input loop. No commands are passed to a shell. */
toolkit_t kit;
#define TASK_PATH "/home/user/Tasks.txt"
#define PAINT_PATH "/home/user/Paint.atk"

static void tool_init(void) {
    char text[512];
    if (!fs_read_file(TASK_PATH,text,sizeof(text))) {
        char* line=text;
        for (char* p=text;*p && kit.task_count<7;p++) {
            if (*p!='\n') continue;
            *p=0;
            if (p-line>1 && p-line<70) strcpy(kit.tasks[kit.task_count++],line);
            line=p+1;
        }
    }
    fs_read_file(CODE_PATH,kit.code,sizeof(kit.code));
    fs_read_file_raw(PAINT_PATH,kit.canvas,0,sizeof(kit.canvas));
    kit.brush=1;
}

void tool_open(int page) {
    kit.page=page;
    kit.input[0]=0;
    ui_open_menu(MENU_TOOLS);
}

static void save_tasks(void) {
    char text[512];
    int pos=0;
    for (int i=0;i<kit.task_count;i++) {
        strcpy(text+pos,kit.tasks[i]);
        pos+=strlen(kit.tasks[i]);
        text[pos++]='\n';
    }
    text[pos]=0;
    if (fs_write_file(TASK_PATH,text)) ui_notify("Görevler kaydedilemedi");
}

static void save_tool(void) {
    int err=kit.page==TOOL_PAINT ?
        fs_write_file_raw(PAINT_PATH,kit.canvas,sizeof(kit.canvas)) :
        fs_write_file(CODE_PATH,kit.code);
    ui_notify(err?"Kayıt başarısız":kit.page==TOOL_PAINT?PAINT_PATH:CODE_PATH);
}

static void assistant_run(void) {
    const char* q=kit.input;
    if (!*q) return;
    ui_open_menu(0);
    if (matches(q,"indirilen") || matches(q,"çöp") || matches(q,"dosyalar")) {
        const char* path=matches(q,"indirilen")?"/home/user/Downloads":
                         matches(q,"çöp")?FS_TRASH:"/home/user";
        if (fs_find_node(path)<0) fs_create_dir(path);
        int index=fs_find_node(path);
        if (index<0) { ui_notify("Klasör açılamadı"); return; }
        desktop_select(WIN_TYPE_EXPLORER);
        explorer_open_dir(index);
    } else if (matches(q,"koyu") || matches(q,"açık tema")) {
        ui_light=!matches(q,"koyu");
        display_save();
    } else if (matches(q,"ram") || matches(q,"bellek") || matches(q,"cpu"))
        desktop_select(WIN_TYPE_MONITOR);
    else if (matches(q,"not")) desktop_select(WIN_TYPE_ATAKPAD);
    else if (matches(q,"terminal")) desktop_select(WIN_TYPE_TERMINAL);
    else if (matches(q,"ayar")) desktop_select(WIN_TYPE_SETTINGS);
    else if (matches(q,"görev")) tool_open(TOOL_TASKS);
    else if (matches(q,"saat")) tool_open(TOOL_CLOCK);
    else if (matches(q,"paint") || matches(q,"çiz")) tool_open(TOOL_PAINT);
    else if (matches(q,"kod")) tool_open(TOOL_CODE);
    else if (!strncmp(q,"ara ",4) && q[4]) {
        desktop_select(WIN_TYPE_PUSULA);
        navigate(q+4,1);
    } else {
        ui_notify("Komut bulunamadı. Web için ara yazın.");
    }
}

static void tool_key(int code,int ctrl,char ch) {
    if (code==1) { ui_open_menu(0); return; }
    if (code==15) { tool_open((kit.page+1)%TOOL_COUNT); return; }
    if (kit.page==TOOL_CODE || kit.page==TOOL_PAINT) {
        if (ctrl && code==31) save_tool();
        else if (kit.page==TOOL_CODE) {
            if (code==14) erase(kit.code);
            else if (code==28) {
                int n=strlen(kit.code);
                if (n<1200) { kit.code[n]='\n'; kit.code[n+1]=0; }
            } else if (!ctrl) append(kit.code,sizeof(kit.code),ch);
        }
        return;
    }
    if (kit.page==TOOL_CLOCK) return;
    if (code==14) erase(kit.input);
    else if (code==28) {
        if (kit.page==TOOL_ASSISTANT) assistant_run();
        else if (kit.task_count==7) ui_notify("Önce tamamlanan görevleri temizleyin");
        else if (kit.input[0]) {
            char* row=kit.tasks[kit.task_count++];
            row[0]='0';
            strcpy(row+1,kit.input);
            kit.input[0]=0;
            save_tasks();
        }
    } else append(kit.input,kit.page==TOOL_TASKS?69:sizeof(kit.input),ch);
}

static void clock_action(int item) {
    if (item==0) {
        if (kit.running) kit.elapsed+=timer_ticks-kit.start;
        else kit.start=timer_ticks;
        kit.running=!kit.running;
    } else if (item==1) kit.running=kit.elapsed=0;
    else if (item==5) kit.timer=0;
    else {
        kit.timer=1;
        kit.deadline=timer_ticks+(item==2?1:item==3?5:25)*6000;
    }
}

void tool_click(int x,int y,int pressed) {
    if (kit.page==TOOL_PAINT && x>=29 && x<629 && y>=100 && y<420) {
        int px=(x-29)/4,py=(y-100)/4;
        for (int i=py-1;i<=py+1;i++) for (int j=px-1;j<=px+1;j++)
            if (i>=0 && j>=0 && i<80 && j<150) kit.canvas[i*150+j]=kit.brush;
        return;
    }
    if (!pressed) return;
    if (x<0 || y<0 || x>=658 || y>=518 || (x>=600 && y<65)) { ui_open_menu(0); return; }
    if (y>=18 && y<60 && x>=20 && x<595) { tool_open((x-20)/115); return; }
    if (kit.page==TOOL_CLOCK && x>=35 && x<623) {
        if (y>=196 && y<244) clock_action((x-35)/294);
        if (y>=348 && y<396) clock_action(2+(x-35)/147);
    } else if (kit.page==TOOL_TASKS || kit.page==TOOL_ASSISTANT) {
        if (x>=526 && y>=92 && y<140) tool_key(28,0,0);
        else if (kit.page==TOOL_TASKS && y>=154 && y<154+46*kit.task_count) {
            int i=(y-154)/46;
            if (x>=562 && kit.tasks[i][0]=='1') {
                kit.task_count--;
                for (;i<kit.task_count;i++) strcpy(kit.tasks[i],kit.tasks[i+1]);
            } else kit.tasks[i][0]=kit.tasks[i][0]=='1'?'0':'1';
            save_tasks();
        } else if (kit.page==TOOL_ASSISTANT && y>=188 && y<428 && x>=30 && x<628) {
            const char* examples[]={"İndirilenleri aç","Yeni not","RAM kullanımı","Koyu tema","Görevler","Ayarlar"};
            strcpy(kit.input,examples[(y-188)/80*2+(x-30)/299]);
            assistant_run();
        }
    } else if (y>=444 && y<490) {
        if (x>=480) save_tool();
        else if (kit.page==TOOL_PAINT && x>=30 && x<430) kit.brush=(x-30)/50;
    }
}
