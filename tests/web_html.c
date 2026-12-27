#include <assert.h>
#include <string.h>
#include "desktop.h"

static browser_t page;

int main(void) {
    web_render_html(&page,"<head>hidden</head><H1>Atak &amp; web</H1>"
        "<p>Merhaba   <b>dünya</b></p><li>Liste</li>"
        "<script>alert(1)</script><style>bad</style><!--hidden-->"
        "<blockquote>Not</blockquote><a class='x' HREF = 'https://example.com/'>Git</a>");
    assert(page.count==5 && page.selected==-1);
    assert(page.rows[0].kind==WEB_HEADING && !strcmp(page.rows[0].label,"Atak & web"));
    assert(!strcmp(page.rows[1].label,"Merhaba dünya"));
    assert(page.rows[2].kind==WEB_ITEM && page.rows[3].kind==WEB_QUOTE);
    assert(!strcmp(page.rows[4].url,"https://example.com/"));
    web_render_html(&page,"<a href='javascript:x'>X</a><a href='file:///x'>Y</a>"
        "<a href='https://x\nQanother'>Z</a><a href='unfinished");
    assert(page.count==3);
    for (int i=0;i<page.count;i++) assert(!page.rows[i].url[0]);
    web_render_html(&page,"<p>A<br>B</p>\xe2\x82");
    assert(page.count==3 && !strcmp(page.rows[2].label,"??"));
    char many[4097];
    for (int i=0;i<4096;i+=4) memcpy(many+i,"x<p>",4);
    many[4096]=0;
    web_render_html(&page,many);
    assert(page.count==WEB_ROWS && !page.rows[WEB_ROWS-1].url[0]);
    web_render_html(&page,"");
    assert(page.count==0);
    return 0;
}
