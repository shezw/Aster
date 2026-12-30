/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "test_memory.h"
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView s=aster_node_attribute(n,"id",NULL);
    if(s.length==strlen(id) && !memcmp(s.data,id,s.length))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){AsterNode *r=find(c,id);if(r)return r;}
    return NULL;
}
static void hit(AsterView *v,unsigned x,unsigned y,AsterNode *want)
{ AsterNode *n;OK(aster_view_hit_test(v,x,y,&n));CHECK(n==want); }
static void relative_text(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    const char html[]="<!doctype html><style>body{margin:0;font-family:Test;font-size:20px;line-height:30px;background-color:white}"
        "#t{position:relative}</style><span id=t>AB</span><span>ZZ</span>";
    AsterDocument *d;OK(aster_document_create(a,&d));AsterHTMLParser *p;
    OK(aster_html_parser_create(d,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig c;aster_view_config_init(&c);c.width=160;c.height=120;c.backend=backend;c.fonts=&font;c.font_count=1;
    AsterView *v;OK(aster_view_create(d,&c,&v));AsterDrawTarget target={pixels,160,120,160};
    OK(aster_view_render(v,target));uint32_t *expected=malloc(160*120*4);CHECK(expected);memcpy(expected,pixels,160*120*4);
    AsterNode *t=find(aster_document_node(d),"t");AsterRect before;OK(aster_view_node_rect(v,t,&before));
    for(unsigned y=0;y<35;++y)for(unsigned x=0;x<26;++x){expected[(y+40)*160+x+20]=pixels[y*160+x];expected[y*160+x]=0xffffffff;}
    const char style[]="left:20px;top:40px";OK(aster_node_set_attribute(t,"style",style,sizeof(style)-1));
    OK(aster_view_render(v,target));CHECK(!memcmp(expected,pixels,160*120*4));
    AsterRect after;OK(aster_view_node_rect(v,t,&after));CHECK(after.x==before.x+20 && after.y==before.y+40 && after.width==before.width);
    hit(v,25,50,t);free(expected);OK(aster_document_destroy(d));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    size_t baseline=aster_memory_stats(a).live_bytes;
    uint32_t *pixels=calloc(160*120,sizeof(*pixels));CHECK(pixels);
    AsterDrawTarget target={pixels,160,120,160};
    relative_text(a,backend,pixels);CHECK(aster_memory_stats(a).live_bytes==baseline);
    for(unsigned cycle=0;cycle<100;++cycle){
        const char html[]="<!doctype html><style>body{margin:0;height:600px;background-color:white}"
            "#s{position:relative;width:100px;height:70px;overflow:hidden;border:2px solid black}"
            "#flow{width:180px;height:180px;background-color:#ddd}"
            "#abs{position:absolute;left:50px;top:45px;width:40px;height:30px;background-color:red}"
            "#fixed{position:fixed;left:110px;top:10px;width:30px;height:20px;background-color:blue}"
            "#fixedchild{position:absolute;left:5px;top:5px;width:10px;height:10px;background-color:lime}"
            "#escape{position:absolute;left:120px;top:90px;width:25px;height:20px;background-color:purple}"
            "#clip{width:5px;height:5px;overflow:hidden}"
            "</style><div id=s><div id=abs></div><div id=flow></div><div id=fixed><div id=fixedchild></div></div></div>"
            "<div id=clip><div id=escape></div></div>";
        AsterDocument *d;OK(aster_document_create(a,&d));AsterHTMLParser *p;
        OK(aster_html_parser_create(d,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
        AsterViewConfig c;aster_view_config_init(&c);c.width=160;c.height=120;c.backend=backend;c.fonts=&font;c.font_count=1;
        AsterView *v;OK(aster_view_create(d,&c,&v));
        AsterNode *root=aster_document_node(d),*s=find(root,"s"),*absolute=find(root,"abs"),*fixed=find(root,"fixed"),*child=find(root,"fixedchild"),*escape=find(root,"escape");
        OK(aster_view_render(v,target));
        CHECK(pixels[50*160+60]==0xffff0000);hit(v,60,50,absolute);
        CHECK(pixels[12*160+112]==0xff0000ff);hit(v,112,12,fixed);
        CHECK(pixels[18*160+118]==0xff00ff00);hit(v,118,18,child);
        CHECK(pixels[95*160+125]==0xff800080);hit(v,125,95,escape);
        OK(aster_view_scroll_to(v,s,20,30));OK(aster_view_render(v,target));
        CHECK(pixels[20*160+35]==0xffff0000);hit(v,35,20,absolute);
        CHECK(pixels[12*160+112]==0xff0000ff);hit(v,112,12,fixed);
        AsterRect r;OK(aster_view_node_rect(v,absolute,&r));CHECK(r.x==32 && r.y==17);
        OK(aster_view_scroll_to(v,NULL,0,50));OK(aster_view_render(v,target));
        OK(aster_view_node_rect(v,fixed,&r));CHECK(r.x==110 && r.y==10);
        CHECK(pixels[12*160+112]==0xff0000ff);hit(v,112,12,fixed);
        OK(aster_view_node_rect(v,escape,&r));CHECK(r.y==40);CHECK(pixels[45*160+125]==0xff800080);hit(v,125,45,escape);
        for(unsigned k=0;k<10;++k){
            OK(aster_view_resize(v,160+k,120+k));OK(aster_view_update(v));
            OK(aster_view_node_rect(v,fixed,&r));CHECK(r.x==110 && r.y==10);
        }
        if(!cycle){
            /* Fail every allocation of a cold layout, then require retry and
             * full document cleanup. Includes positioned/inline geometry. */
            OK(aster_view_resize(v,160,120));size_t start=memory.calls;OK(aster_view_update(v));size_t count=memory.calls-start;
            printf("position layout allocations: %zu\n",count);
            for(size_t fail=1;fail<=count;++fail){
                OK(aster_view_resize(v,160+(unsigned)(fail&1),120));memory.fail_at=memory.calls+fail;
                AsterStatus result=aster_view_update(v);memory.fail_at=0;
                CHECK(result==ASTER_OK || result==ASTER_NOMEM);OK(aster_view_update(v));
            }
        }
        OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS: positioned pixels/hits, clipping escape, nested fixed, viewport/container scrolling, resize, OOM retry, 100 lifecycles");return 0;
}
