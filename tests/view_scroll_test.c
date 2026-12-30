/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "test_memory.h"
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView s=aster_node_attribute(n,"id",NULL);
    if (s.length==strlen(id) && !memcmp(s.data,id,s.length)) return n;
    for (AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)) { AsterNode *r=find(c,id); if (r) return r; }
    return NULL;
}
/* Keep all reference pixels, including stationary border, thumb and overlay.
 * The two runs use separate documents and the same fractional scroll offsets. */
static void compare_scroll_frames(Aster *a,AsterBackend backend,TestMemory *memory)
{
    const char html[]="<!doctype html><style>body{margin:0}#s{position:relative;width:110px;height:65px;"
        "border:2px solid black;overflow:auto}p{height:27px;margin:0;border-top:1px solid red}"
        "#cover{position:absolute;left:50px;top:12px;width:22px;height:18px;background:blue}</style>"
        "<div id=s><p>one</p><p id=m>two</p><p>three</p><p>four</p><p>five</p><p>six</p>"
        "<p>seven</p><p>eight</p><p>nine</p></div><div id=cover></div>";
    const double offsets[]={0,8,16.5,28,15,80,92.75,114,96,4,22.5,55};
    enum {width=160,height=120,stride=165,count=sizeof(offsets)/sizeof(offsets[0])};
    uint32_t *reference=calloc(count*height*stride,sizeof(*reference));
    uint32_t *pixels=calloc(height*stride,sizeof(*pixels));
    size_t reference_calls[count];bool saved=false;
    CHECK(reference && pixels);
    for(unsigned pass=0;pass<2;++pass){
        AsterDocument *d;AsterHTMLParser *p;
        OK(aster_document_create(a,&d));OK(aster_html_parser_create(d,NULL,NULL,&p));
        OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
        const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
        AsterViewConfig config;aster_view_config_init(&config);
        config.backend=backend;config.fonts=&font;config.font_count=1;
        config.width=width;config.height=height;config.scroll_overscan_pixels=pass?32:0;
        AsterView *v;OK(aster_view_create(d,&config,&v));
        AsterNode *scroller=find(aster_document_node(d),"s"),*item=find(scroller,"m");
        CHECK(scroller && item);
        memset(pixels,0,height*stride*sizeof(*pixels));
        for(unsigned step=0;step<count;++step){
            if(step==7)OK(aster_node_set_attribute(item,"style","color:green",11));
            OK(aster_view_scroll_to(v,scroller,0,offsets[step]));
            if(pass && step==5)memory->fail_at=memory->calls+1;
            AsterPixelRect changed;size_t calls=memory->calls;
            OK(aster_view_render_changes(v,(AsterDrawTarget){pixels,width,height,stride},step==0,&changed));
            memory->fail_at=0;
            aster_view_presented(v);
            size_t allocations=memory->calls-calls;
            uint32_t *expected=reference+step*stride*height;
            if(!pass){reference_calls[step]=allocations;memcpy(expected,pixels,stride*height*sizeof(*pixels));}
            else{
                CHECK(!memcmp(expected,pixels,stride*height*sizeof(*pixels)));
                if(step>=2 && step<=4 && allocations<reference_calls[step])saved=true;
            }
        }
        OK(aster_document_destroy(d));
    }
    CHECK(saved);free(reference);free(pixels);
}
int main(int argc,char **argv)
{
    CHECK(argc==3); TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    size_t baseline=aster_memory_stats(a).live_bytes;
    uint32_t *pixels=calloc(160*120,sizeof(*pixels)); CHECK(pixels); /* External target, separately owned. */
    AsterDrawTarget target={pixels,160,120,160};
    compare_scroll_frames(a,backend,&memory);
    for (unsigned cycle=0;cycle<100;++cycle) {
        const char html[]="<!doctype html><style>body{margin:0}#s{width:80px;height:50px;border:2px solid #000;overflow:hidden;background-color:white}"
            "#c{width:200px;height:150px;background-color:red}#blue{margin-left:60px;margin-top:0;width:30px;height:150px;background-color:blue}</style>"
            "<div id=s><div id=c><div id=blue></div></div></div>";
        AsterDocument *d; OK(aster_document_create(a,&d)); AsterHTMLParser *p;
        OK(aster_html_parser_create(d,NULL,NULL,&p)); OK(aster_html_parser_feed(p,html,sizeof(html)-1,true)); OK(aster_html_parser_destroy(p));
        static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
        AsterViewConfig config; aster_view_config_init(&config); config.width=160; config.height=120;config.backend=backend;config.fonts=&font;config.font_count=1;
        AsterView *v; OK(aster_view_create(d,&config,&v));
        AsterNode *s=find(aster_document_node(d),"s"),*c=find(aster_document_node(d),"c");CHECK(s && c);
        OK(aster_view_render(v,target));CHECK(pixels[10*160+10]==0xffff0000 && pixels[10*160+70]==0xff0000ff && pixels[10*160+90]==0xffffffff);
        AsterScrollMetrics m;OK(aster_view_scroll_metrics(v,s,&m));CHECK(m.width==200 && m.height==150);
        size_t stable=aster_memory_stats(a).live_bytes;
        memory.fail_at=memory.calls+1;CHECK(aster_view_scroll_to(v,s,50,20)==ASTER_NOMEM);memory.fail_at=0;
        OK(aster_view_scroll_metrics(v,s,&m));CHECK(!m.x && !m.y && aster_memory_stats(a).live_bytes==stable);
        OK(aster_view_scroll_to(v,s,50,20));OK(aster_view_render(v,target));
        CHECK(pixels[10*160+10]==0xffff0000 && pixels[10*160+20]==0xff0000ff && pixels[10*160+50]==0xffff0000);
        CHECK(pixels[10*160+1]==0xff000000 && pixels[10*160+83]==0xff000000 && pixels[10*160+90]==0xffffffff);
        CHECK(pixels[53*160+20]==0xff000000 && pixels[60*160+20]==0xffffffff);
        AsterRect r;OK(aster_view_node_rect(v,c,&r));CHECK(r.x==-48 && r.y==-18);
        AsterBoxMetrics b;OK(aster_view_node_metrics(v,c,&b));CHECK(b.offset.x==2 && b.offset.y==2);
        size_t calls=aster_memory_stats(a).allocation_calls;
        for (unsigned j=0;j<1000;++j) OK(aster_view_scroll_to(v,s,1+j%100,1+j%80));
        CHECK(aster_memory_stats(a).allocation_calls==calls); /* No per-scroll heap allocation. */
        if (!cycle) {
            size_t usage[20]={0};
            for (unsigned j=0;j<1000;++j) {
                OK(aster_view_scroll_to(v,s,1+j%20,1+j%20)); OK(aster_view_render(v,target));
                if (j<20) usage[j]=aster_memory_stats(a).live_bytes;
                else CHECK(aster_memory_stats(a).live_bytes==usage[j%20]);
            }
        }
        const char reduced[]="height:60px;overflow:hidden"; OK(aster_node_set_attribute(c,"style",reduced,sizeof(reduced)-1));OK(aster_view_scroll_metrics(v,s,&m));CHECK(m.y==10);
        OK(aster_view_scroll_to(v,s,0,0));OK(aster_view_render(v,target));
        OK(aster_view_scroll_to(v,s,10,10));OK(aster_node_remove(s));OK(aster_view_update(v));aster_document_collect(d);
        OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS: scroll range, stationary clips, retained paint updates, zero-allocation movement, OOM rollback and 100 lifecycles");return 0;
}
