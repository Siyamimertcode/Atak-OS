#include "desktop.h"
#include "string.h"

/* Local reader: bounded output, no resource loads or executable content. */
typedef struct {
    browser_t* page;
    char link[240];
    int kind, used, space, columns;
} reader_t;

static int space(char c) {
    return c==' ' || c=='\t' || c=='\r' || c=='\n';
}

static int matches(const char* p, size_t n, const char* name) {
    if (strlen(name)!=n) return 0;
    for (size_t i=0;i<n;i++) {
        char c=p[i];
        if (c>='A' && c<='Z') c+='a'-'A';
        if (c!=name[i]) return 0;
    }
    return 1;
}

static void finish(reader_t* r) {
    if (r->used) r->page->count++;
    r->used=r->columns=r->space=0;
}

static void emit(reader_t* r, const char* text, int bytes) {
    if (r->columns+r->space>=52 || r->used+r->space+bytes>=184) finish(r);
    if (r->page->count>=WEB_ROWS) return;
    web_row_t* row=&r->page->rows[r->page->count];
    if (!r->used) {
        row->kind=r->kind;
        strcpy(row->url,r->link);
    } else if (r->space) {
        row->label[r->used++]=' ';
        r->columns++;
    }
    r->space=0;
    memcpy(row->label+r->used,text,bytes);
    r->used+=bytes;
    row->label[r->used]=0;
    r->columns++;
}

static void read_link(reader_t* r, const char* p, const char* end) {
    r->link[0]=0;
    while (p<end) {
        while (p<end && space(*p)) p++;
        const char* name=p;
        while (p<end && !space(*p) && *p!='=') p++;
        int href=matches(name,p-name,"href");
        while (p<end && space(*p)) p++;
        if (p==end || *p!='=') continue;
        p++;
        while (p<end && space(*p)) p++;
        char quote=p<end && (*p=='"' || *p=='\'') ? *p++ : 0;
        const char* value=p;
        while (p<end && (quote ? *p!=quote : !space(*p))) p++;
        size_t n=p-value;
        if (quote && p<end) p++;
        if (!href || n>=sizeof(r->link)) continue;
        if (!((n>8 && !strncmp(value,"https://",8)) ||
              (n>7 && !strncmp(value,"http://",7)))) return;
        for (size_t i=0;i<n;i++) if ((unsigned char)value[i]<=32) return;
        memcpy(r->link,value,n);
        r->link[n]=0;
        return;
    }
}

void web_render_html(browser_t* page, const char* source) {
    reader_t r={.page=page};
    const char* hidden=0;
    page->count=page->offset=page->loading=0;
    page->selected=-1;
    const char* p=source;
    while (*p && page->count<WEB_ROWS) {
        if (!strncmp(p,"<!--",4)) {
            p+=4;
            while (*p && strncmp(p,"-->",3)) p++;
            if (*p) p+=3;
            continue;
        }
        if (*p=='<' && p[1] && !space(p[1])) {
            p++;
            int close=*p=='/';
            if (close) p++;
            const char* name=p;
            while (*p && !space(*p) && *p!='>' && *p!='/') p++;
            size_t n=p-name;
            const char* attrs=p;
            char quote=0;
            while (*p && (quote || *p!='>')) {
                if (quote && *p==quote) quote=0;
                else if (!quote && (*p=='"' || *p=='\'')) quote=*p;
                p++;
            }
            if (!*p) break;
            const char* end=p++;
            if (hidden) {
                if (close && matches(name,n,hidden)) hidden=0;
                continue;
            }
            static const char* const skip[]={"head","script","style","template","svg","title"};
            for (unsigned i=0;!close && i<sizeof(skip)/sizeof(skip[0]);i++)
                if (matches(name,n,skip[i])) hidden=skip[i];
            if (hidden) continue;
            if (matches(name,n,"a")) {
                finish(&r);
                if (close) r.link[0]=0;
                else read_link(&r,attrs,end);
            } else if (matches(name,n,"br")) finish(&r);
            else {
                int kind=WEB_TEXT;
                if (n==2 && (*name=='h' || *name=='H') && name[1]>='1' && name[1]<='6') kind=WEB_HEADING;
                else if (matches(name,n,"li")) kind=WEB_ITEM;
                else if (matches(name,n,"blockquote")) kind=WEB_QUOTE;
                else if (!matches(name,n,"p") && !matches(name,n,"div")) continue;
                finish(&r);
                r.kind=close ? WEB_TEXT : kind;
            }
            continue;
        }
        if (hidden) { p++; continue; }
        if (space(*p)) { r.space=r.used!=0; p++; continue; }
        if (*p=='&') {
            static const char* const entities[]={"&amp;","&lt;","&gt;","&quot;","&#39;","&nbsp;"};
            unsigned i=0;
            for (;i<6;i++) if (!strncmp(p,entities[i],strlen(entities[i]))) break;
            if (i<6) {
                emit(&r,"&<>\"' "+i,1);
                p+=strlen(entities[i]);
                continue;
            }
        }
        unsigned char first=*p;
        int bytes=first<128 ? 1 : first<194 ? 0 : first<224 ? 2 : first<240 ? 3 : first<=244 ? 4 : 0;
        for (int i=1;i<bytes;i++) if ((p[i]&0xc0)!=0x80) bytes=0;
        if (!bytes || first<32) { emit(&r,"?",1); p++; }
        else { emit(&r,p,bytes); p+=bytes; }
    }
    finish(&r);
    if (*p) {
        web_row_t* last=&page->rows[WEB_ROWS-1];
        last->kind=WEB_TEXT;
        last->url[0]=0;
        strcpy(last->label,"Önizleme sınırına ulaşıldı.");
    }
}
