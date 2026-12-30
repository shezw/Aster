/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "test_memory.h"
typedef struct {TestMemory memory;uint64_t now;} State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView s=aster_node_attribute(n,"id",NULL);if(s.length==strlen(id)&&!memcmp(s.data,id,s.length))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){AsterNode *r=find(c,id);if(r)return r;}return NULL;
}
static void direct(AsterView *v,AsterDrawTarget target,bool cull)
{
    OK(aster_graphics_target(v->graphics,target));aster_graphics_reset(v->graphics);view_paint_clear(v);
    OK(view_paint(v,cull));OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));v->paint_dirty=false;
}
static void compare(AsterView *v,uint32_t *actual,uint32_t *reference,size_t *saved)
{
    AsterDrawTarget target={actual,240,180,240};OK(aster_view_render(v,target));
    size_t reduced=aster_memory_stats(v->owner).live_bytes;
    direct(v,(AsterDrawTarget){reference,240,180,240},false);
    size_t full=aster_memory_stats(v->owner).live_bytes;if(full>reduced && full-reduced>*saved)*saved=full-reduced;
    for(size_t i=0;i<240*180;++i)if(actual[i]!=reference[i]){
        fprintf(stderr,"visibility pixel x=%zu y=%zu optimized=%08x reference=%08x\n",i%240,i/240,actual[i],reference[i]);CHECK(false);
    }
    direct(v,target,true);CHECK(!memcmp(actual,reference,240*180*4));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={.now=1000000000};Aster *a=test_instance(&s.memory);a->config.platform.now_ns=now;
    OK(aster_mount(a,argv[1]));size_t baseline=aster_memory_stats(a).live_bytes;
    uint32_t *actual=calloc(240*180,4),*reference=calloc(240*180,4);CHECK(actual&&reference);
    const char before[]="<!doctype html><style>body{margin:0;font-family:Test;font-size:14px;line-height:20px;background-color:#eee}"
        "#scroll{position:absolute;left:5px;top:5px;width:105px;height:62px;overflow:hidden;opacity:.8;border:1px solid black}"
        ".row{height:20px;background-color:#acf;border-bottom:1px solid #478;box-sizing:border-box}"
        "#escape{position:absolute;top:300px;left:0;width:20px;height:20px;opacity:.5}"
        "#escape>div{position:relative;top:-220px;background-color:green;width:40px;height:25px}"
        "#clip{position:absolute;top:300px;left:50px;width:20px;height:20px;overflow:hidden}"
        "#clip>div{position:fixed;top:80px;left:50px;background-color:red;width:30px;height:25px}"
        "#rot{position:absolute;left:150px;top:30px;width:40px;height:30px;overflow:hidden;transform:rotate(35deg)}"
        "#rot>div{margin-top:-10px;width:80px;height:80px;background-color:#a63}"
        "#hidden{visibility:hidden;position:absolute;left:120px;top:80px;width:60px;height:20px}"
        "#hidden>span{visibility:visible;background-color:#fca}"
        "#single{position:absolute;left:5px;top:130px;width:75px;height:20px;overflow-x:hidden;overflow-y:visible;transform:rotate(-5deg)}"
        "#single>div{position:relative;top:-8px;width:100px;height:40px;background-color:#889}"
        "#tiny{position:absolute;left:220px;top:10px;width:20px;height:20px;overflow:hidden;transform:scale(.01,.5);transform-origin:0 0}#tiny>div{position:relative;left:50px;width:100px;height:20px;background-color:red}"
        "@keyframes enter{from{transform:translateX(0)}to{transform:translateX(-400px)}}"
        "#animated{position:absolute;left:580px;top:115px;width:40px;height:30px;background-color:blue;animation:enter 1s linear forwards}"
        "</style><div id=scroll>";
    const char after[]="</div><div id=escape><div>out</div></div><div id=clip><div></div></div>"
        "<div id=rot><div></div></div><div id=hidden><span>shown</span></div><div id=single><div></div></div><div id=animated></div><div id=tiny><div></div></div>";
    size_t saved=0;
    for(unsigned cycle=0;cycle<3;++cycle){
        s.now=1000000000;AsterDocument *d;OK(aster_document_create(a,&d));AsterHTMLParser *parser;
        OK(aster_html_parser_create(d,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,before,sizeof(before)-1,false));
        for(unsigned i=0;i<100;++i){char row[120];int length=snprintf(row,sizeof(row),"<div class=row id=r%u>row %u <span style='position:relative;left:-2px'>e&#x301;</span></div>",i,i);CHECK(length>0&&(size_t)length<sizeof(row));OK(aster_html_parser_feed(parser,row,(size_t)length,false));}
        OK(aster_html_parser_feed(parser,after,sizeof(after)-1,true));OK(aster_html_parser_destroy(parser));
        const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
        config.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));config.width=240;config.height=180;config.fonts=&font;config.font_count=1;
        AsterView *v;OK(aster_view_create(d,&config,&v));compare(v,actual,reference,&saved);CHECK(v->paint_clipped);
        AsterNode *scroller=find(aster_document_node(d),"scroll");CHECK(scroller);
        for(unsigned offset=0;offset<1900;offset+=137){
            OK(aster_view_scroll_to(v,scroller,0,offset));compare(v,actual,reference,&saved);
        }
        OK(aster_view_scroll_to(v,scroller,0,0));s.now+=500000000;compare(v,actual,reference,&saved);
        s.now+=500000000;compare(v,actual,reference,&saved);CHECK(actual[120*240+190]==0xff0000ff);
        AsterNode *hit=NULL;OK(aster_view_hit_test(v,190,120,&hit));CHECK(hit==find(aster_document_node(d),"animated"));
        /* Failure after scrolling must be retryable without stale culled output. */
        OK(aster_view_scroll_to(v,scroller,0,900));s.memory.fail_at=s.memory.calls+1;
        CHECK(aster_view_render(v,(AsterDrawTarget){actual,240,180,240})==ASTER_NOMEM);s.memory.fail_at=0;
        compare(v,actual,reference,&saved);OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    CHECK(saved>50000);printf("PASS: visible/unpruned exact pixels, scroll, escaped positioned content, rotated/single-axis clips, hidden ancestors, animated entrance, OOM/retry; max_saved=%zu\n",saved);
    free(actual);free(reference);OK(aster_destroy(a));CHECK(!s.memory.bytes&&!s.memory.blocks);return 0;
}
