/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "test_memory.h"
#include "view_internal.h"
#include "../src/text/layout_cache.h"
#include <math.h>
static const char html[]="<!doctype html><style>body{margin:0;font-family:Test;font-size:20px;line-height:30px;background-color:#eef}"
    "#box{width:200px;padding:10px;border:2px solid #456;border-radius:12px;background-color:white}"
    "#badge{display:inline-block;width:30px;height:20px;background-color:red;border-radius:5px}span{color:#235}</style>"
    "<div id=box>Alpha <span>beta</span> <span id=badge></span><div id=data>0123456789</div></div>";
static bool flex_scene,inline_scene,float_scene;
static AsterDocument *document(Aster *a)
{
    AsterDocument *d; OK(aster_document_create(a,&d)); AsterHTMLParser *p; OK(aster_html_parser_create(d,NULL,NULL,&p));
    OK(aster_html_parser_feed(p,html,sizeof(html)-1,!flex_scene && !inline_scene && !float_scene));
    if (flex_scene) {
        const char css[]="<style>#box{display:flex;flex-wrap:wrap;align-items:stretch;gap:3px}#badge{flex:1 0 30px;align-self:center}#data{flex:1 0 100px}</style>"
            "<div style='display:inline-flex;flex-flow:column wrap;height:30px'>"
            "<div style='width:40px;height:20px'>x</div><div style='width:60px;height:20px'>y</div></div>";
        OK(aster_html_parser_feed(p,css,sizeof(css)-1,true));
    }
    if (inline_scene) {
        const char extra[]="<div style='width:100px'><span style='padding:2px 3px;border:1px solid #204080;background-color:#ccffdd'>hello world hello</span></div>"
            "<span style='padding:3px 5px'><span style='padding:2px 7px;border:1px solid'></span></span>"
            "<div style='width:100px'><span>before<span><div style='width:50px;height:20px;margin:5px'></div></span>after</span></div>";
        OK(aster_html_parser_feed(p,extra,sizeof(extra)-1,true));
    }
    if (float_scene) {
        const char extra[]="<section style='display:flow-root;width:150px'><i style='float:left;width:43px;height:24px'></i>"
            "<i style='float:right;width:24px;height:52px'></i><div>text wraps around both float boxes across their lower edges</div>"
            "<div style='clear:both'>clear</div></section>";
        OK(aster_html_parser_feed(p,extra,sizeof(extra)-1,true));
    }
    OK(aster_html_parser_destroy(p)); return d;
}
static AsterViewConfig configuration(AsterBackend backend)
{
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig config; aster_view_config_init(&config); config.backend=backend; config.width=320; config.height=180; config.fonts=&font; config.font_count=1; return config;
}
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView value=aster_node_attribute(n,"id",NULL); if (value.length==strlen(id) && !memcmp(value.data,id,value.length)) return n;
    for (AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)) { AsterNode *found=find(c,id); if (found) return found; }
    return NULL;
}
typedef struct { Aster *owner; AsterDocument *document; AsterView *view; AsterNode *node; size_t count; bool close; } RectVisit;
static AsterStatus visit_rect(void *opaque,const AsterRect *rect)
{
    RectVisit *visit=opaque; ++visit->count; CHECK(isfinite(rect->width));
    CHECK(aster_view_update(visit->view)==ASTER_BUSY); CHECK(aster_view_destroy(visit->view)==ASTER_BUSY);
    AsterBoxMetrics metrics; CHECK(aster_view_node_metrics(visit->view,visit->node,&metrics)==ASTER_BUSY);
    CHECK(aster_view_resize(visit->view,123,45)==ASTER_BUSY); CHECK(aster_document_destroy(visit->document)==ASTER_BUSY);
    if (visit->close) { aster_close(visit->owner); return ASTER_OK; }
    OK(aster_node_set_attribute(visit->node,"data-visited","yes",3)); return ASTER_LIMIT;
}
static void behavior(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    AsterDocument *d=document(a); AsterViewConfig config=configuration(backend); AsterView *view,*duplicate=(void *)1;
    OK(aster_view_create(d,&config,&view)); CHECK(aster_view_create(d,&config,&duplicate)==ASTER_BUSY && !duplicate);
    OK(aster_view_update(view)); AsterNode *box=find(aster_document_node(d),"box"),*data=find(aster_document_node(d),"data"); CHECK(box && data);
    AsterRect rect; OK(aster_view_node_rect(view,box,&rect)); CHECK(fabs(rect.width-224)<.001 && rect.x==0 && rect.y==0);
    AsterBoxMetrics metrics; OK(aster_view_node_metrics(view,box,&metrics));
    CHECK(metrics.offset.width==224 && metrics.client.width==220 && metrics.client.x==2 && metrics.offset_parent);
    RectVisit visit={a,d,view,box,0,false};
    CHECK(aster_view_node_rects(view,box,visit_rect,&visit)==ASTER_LIMIT && visit.count==1); OK(aster_view_update(view));
    AsterDrawTarget target={pixels,320,180,320}; OK(aster_view_render(view,target));
    CHECK(pixels[179*320+319]==0xffeeeeff); /* Body background is propagated to the canvas. */
    CHECK(pixels[5*320+100]==0xffffffff && pixels[1*320+100]==0xff445566);
    size_t stable=aster_memory_stats(a).live_bytes;
    for (unsigned i=0;i<100;++i) { OK(aster_view_render(view,target)); CHECK(aster_memory_stats(a).live_bytes==stable); }
    AsterNode *text=aster_node_first_child(data); CHECK(aster_node_type(text)==ASTER_NODE_TEXT);
    size_t states[100]={0},cached[100]={0},warm_cache[100]={0},warm_live[100]={0};
    for (unsigned i=0;i<1000;++i) {
        char value[11]; snprintf(value,sizeof(value),"%010u",i%100); OK(aster_node_set_data(text,value,10));
        OK(aster_view_render(view,target));
        TextLayoutCacheStats cache=text_layout_cache_stats(view->text);size_t live=aster_memory_stats(a).live_bytes;
        CHECK(cache.bytes<=cache.limit && cache.limit==512*1024 && live>=cache.bytes);
        CHECK(view->text_img_bytes<=2u*1024u*1024u && view->text_img_count<=256u);
        if(i<100){states[i]=live;cached[i]=cache.bytes;}
        else{
            /* First encounters legitimately populate bounded text layout and
             * desktop/MCU text-image LRUs. Require every non-cache live byte
             * to match when text-image cache is inactive, and require exact
             * live-byte and cache stability across cycles once warmed. */
            if(!view->text_img_count)CHECK(live-cache.bytes==states[i%100]-cached[i%100]);
            if(i<200){warm_cache[i%100]=cache.bytes;warm_live[i%100]=live;}
            else{CHECK(cache.bytes==warm_cache[i%100]);CHECK(live==warm_live[i%100]);}
            if(i==100)printf("mutation cache warmup: live=%zu -> %zu; cache=%zu -> %zu; text_img=%zu (%u); other-live=%zu\n",
                             states[0],live,cached[0],cache.bytes,view->text_img_bytes,view->text_img_count,live-cache.bytes);
        }
    }
    /* The old layout retains detached DOM nodes until its next rebuild. */
    size_t count=aster_document_node_count(d); OK(aster_node_remove(data)); aster_document_collect(d); CHECK(aster_document_node_count(d)==count);
    OK(aster_view_update(view)); aster_document_collect(d); CHECK(aster_document_node_count(d)==count-2);
    OK(aster_view_render(view,target)); OK(aster_view_resize(view,300,180)); target.width=300; OK(aster_view_render(view,target));
    OK(aster_view_destroy(view)); OK(aster_view_create(d,&config,&view)); OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320}));
    OK(aster_document_destroy(d));
}
static void faults(Aster *a,AsterBackend backend,TestMemory *memory,uint32_t *pixels)
{
    AsterViewConfig config=configuration(backend); size_t baseline=aster_memory_stats(a).live_bytes;
    const char *names[]={"create","layout","paint"};
    for (unsigned operation=0;operation<3;++operation) {
        size_t reached=0,optional=0;
        for (size_t fail=1;fail<10000;++fail) {
            AsterDocument *d=document(a); AsterView *view=NULL;
            if (operation) OK(aster_view_create(d,&config,&view));
            if (operation==2) OK(aster_view_update(view));
            memory->fail_at=memory->calls+fail;
            AsterStatus status=operation==0 ? aster_view_create(d,&config,&view) : operation==1 ? aster_view_update(view) :
                aster_view_render(view,(AsterDrawTarget){pixels,320,180,320});
            bool injected=memory->calls>=memory->fail_at; memory->fail_at=0;
            if (status!=ASTER_NOMEM && status!=ASTER_OK) fprintf(stderr,"%s fault %zu: %s\n",names[operation],fail,aster_status_string(status));
            CHECK(status==ASTER_NOMEM || status==ASTER_OK); CHECK(injected || status==ASTER_OK);
            if (injected && status==ASTER_OK) ++optional;
            if (!view) OK(aster_view_create(d,&config,&view));
            OK(aster_view_update(view)); OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320}));
            OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_bytes==baseline);
            if (!injected) { reached=fail-1; break; }
        }
        CHECK(reached); printf("view %s recovered allocations=%zu optional=%zu\n",names[operation],reached,optional); fflush(stdout);
    }
}
static void reordered_paint(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    const char source[]="<!doctype html><style>body{margin:0}#box{display:flex;width:200px}#a,#b{width:60px;height:60px}"
        "#a{order:1;background-color:red}#b{order:0;margin-right:-30px;background-color:blue}</style>"
        "<div id=box><div id=a></div><div id=b></div></div>";
    AsterDocument *d; OK(aster_document_create(a,&d)); AsterHTMLParser *parser;
    OK(aster_html_parser_create(d,NULL,NULL,&parser)); OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true)); OK(aster_html_parser_destroy(parser));
    AsterViewConfig config=configuration(backend); AsterView *view; OK(aster_view_create(d,&config,&view));
    OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320}));
    CHECK(pixels[10*320+10]==0xff0000ff && pixels[10*320+40]==0xffff0000);
    AsterRect r; OK(aster_view_node_rect(view,find(aster_document_node(d),"a"),&r)); CHECK(r.x==30 && r.width==60);
    OK(aster_view_node_rect(view,find(aster_document_node(d),"b"),&r)); CHECK(r.x==0 && r.width==60);
    OK(aster_document_destroy(d));
}
static void inline_paint(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    const char source[]="<!doctype html><style>body{margin:0;font-family:Test;font-size:20px;line-height:50px}"
        "#a{padding:3px 5px;border:2px solid #123456;background-color:#abcdef}</style><span id=a></span><div style='height:10px;background-color:blue'></div>";
    AsterDocument *d; OK(aster_document_create(a,&d)); AsterHTMLParser *parser;
    OK(aster_html_parser_create(d,NULL,NULL,&parser)); OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true)); OK(aster_html_parser_destroy(parser));
    AsterViewConfig config=configuration(backend); AsterView *view; OK(aster_view_create(d,&config,&view));
    OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320})); AsterRect r;
    OK(aster_view_node_rect(view,find(aster_document_node(d),"a"),&r)); CHECK(r.x==0 && r.y==6 && r.width==14 && r.height==37);
    CHECK(pixels[20*320+1]==0xff123456 && pixels[20*320+3]==0xffabcdef && pixels[20*320+13]==0xff123456);
    CHECK(pixels[20*320+14]==0xffffffff && pixels[50*320+10]==0xff0000ff);
    OK(aster_document_destroy(d));
    const char sliced[]="<!doctype html><style>body{margin:0;font-family:Test;font-size:20px;line-height:50px}"
        "div{width:70px}span{color:transparent;padding:3px 5px;border:2px solid #123456;background-color:#abcdef}</style>"
        "<div><span>hello world hello</span></div>";
    OK(aster_document_create(a,&d)); OK(aster_html_parser_create(d,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,sliced,sizeof(sliced)-1,true)); OK(aster_html_parser_destroy(parser));
    OK(aster_view_create(d,&config,&view)); OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320}));
    /* box-decoration-break:slice keeps the left border only on the first
     * fragment, the right only on the last; vertical edges repeat per line. */
    CHECK(pixels[20*320]==0xff123456 && pixels[20*320+52]==0xffabcdef);
    CHECK(pixels[70*320]==0xffabcdef && pixels[70*320+52]==0xffabcdef);
    CHECK(pixels[120*320]==0xffabcdef && pixels[120*320+52]==0xff123456);
    for (unsigned y=7;y<150;y+=50) CHECK(pixels[y*320+20]==0xff123456);
    CHECK(pixels[70*320+55]==0xffffffff); OK(aster_document_destroy(d));
}
static void metrics_modes(Aster *a,AsterBackend backend)
{
    for (unsigned quirks=0;quirks<2;++quirks) {
        AsterDocument *d; OK(aster_document_create(a,&d)); AsterHTMLParser *parser;
        OK(aster_html_parser_create(d,NULL,NULL,&parser));
        if (!quirks) OK(aster_html_parser_feed(parser,"<!doctype html>",15,false));
        const char source[]="<html id=root><body id=body style='margin:0;width:100px;height:20px;padding:5px;border:3px solid'></body></html>";
        OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true)); OK(aster_html_parser_destroy(parser));
        AsterViewConfig config=configuration(backend); AsterView *view; OK(aster_view_create(d,&config,&view));
        AsterBoxMetrics metrics; AsterNode *root=find(aster_document_node(d),"root"),*body=find(aster_document_node(d),"body");
        OK(aster_view_node_metrics(view,root,&metrics)); CHECK(!metrics.offset_parent && metrics.client.width==320);
        CHECK(metrics.client.height==(quirks ? 36 : 180));
        OK(aster_view_node_metrics(view,body,&metrics)); CHECK(!metrics.offset_parent && !metrics.offset.x && !metrics.offset.y);
        CHECK(metrics.client.x==3 && metrics.client.y==3 && metrics.client.width==(quirks ? 320 : 110) && metrics.client.height==(quirks ? 180 : 30));
        OK(aster_document_destroy(d));
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==3 || argc==4); flex_scene=argc==4 && !strcmp(argv[3],"flex");
    inline_scene=argc==4 && !strcmp(argv[3],"inline");float_scene=argc==4 && !strcmp(argv[3],"float");
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1])); size_t baseline=aster_memory_stats(a).live_bytes;
    uint32_t *pixels=calloc(320*180,sizeof(*pixels)); CHECK(pixels);
    behavior(a,backend,pixels); CHECK(aster_memory_stats(a).live_bytes==baseline);
    if (flex_scene) { reordered_paint(a,backend,pixels); CHECK(aster_memory_stats(a).live_bytes==baseline); }
    if (inline_scene) { inline_paint(a,backend,pixels); metrics_modes(a,backend); CHECK(aster_memory_stats(a).live_bytes==baseline); }
    for (unsigned i=0;i<100;++i) {
        AsterDocument *d=document(a); AsterViewConfig config=configuration(backend); AsterView *view;
        OK(aster_view_create(d,&config,&view)); OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320}));
        OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    faults(a,backend,&memory,pixels);
    AsterDocument *d=document(a); AsterViewConfig config=configuration(backend); AsterView *view;
    OK(aster_view_create(d,&config,&view)); OK(aster_view_render(view,(AsterDrawTarget){pixels,320,180,320}));
    RectVisit visit={a,d,view,find(aster_document_node(d),"box"),0,true};
    CHECK(aster_view_node_rects(view,visit.node,visit_rect,&visit)==ASTER_CLOSED && visit.count==1);
    free(pixels); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Aster document view lifecycle, mutation and allocation recovery: PASS"); return 0;
}
