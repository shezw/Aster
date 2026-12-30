/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "test_memory.h"
#include <math.h>
static uint64_t now=1;
static uint64_t clock_ns(void *context){(void)context;return now;}
static void pixel_tolerance(const uint32_t *p,unsigned x,unsigned y,uint32_t want,int tolerance)
{uint32_t actual=p[y*240+x];for(unsigned shift=0;shift<32;shift+=8){int error=abs((int)((actual>>shift)&255)-(int)((want>>shift)&255));if(error>tolerance)fprintf(stderr,"pixel %u,%u expected=%08x actual=%08x\n",x,y,want,actual);CHECK(error<=tolerance);}}
static void pixel(const uint32_t *p,unsigned x,unsigned y,uint32_t want)
{pixel_tolerance(p,x,y,want,2);}
static AsterNode *find(AsterDocument *d,const char *id)
{for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView value=aster_node_attribute(n,"id",NULL);if(value.data&&!strcmp(value.data,id))return n;}return NULL;}
static void check(const uint32_t *p)
{
    pixel(p,30,30,0xffffffff);pixel(p,65,30,0xffff0000);pixel(p,20,20,0xffffffff); /* Transparent outer interior is knocked out. */
    pixel(p,90,30,0xffff0000);pixel(p,110,30,0xff0000ff);pixel(p,123,30,0xff0000ff); /* Inset over blue background. */
    pixel(p,160,30,0xff00ff00);pixel(p,205,30,0xffff0000);pixel(p,215,30,0xff0000ff); /* First shadow on top. */
    pixel(p,30,90,0xffffffff);CHECK(p[90*240+65]!=0xffffffff);pixel(p,110,110,0xff0000ff);
    pixel(p,3,155,0xffff0000); /* Offscreen box has onscreen shadow. */
}
static void animated(Aster *a,AsterBackend backend)
{
    const char source[]="<!doctype html><style>body{margin:0}@keyframes ink{from{color:rgba(255,0,0,0)}to{color:blue}}div{position:absolute;left:20px;top:20px;width:40px;height:40px;box-shadow:15px 0 4px;animation:ink 1s linear both}</style><div></div>";
    AsterDocument *doc;OK(aster_document_create(a,&doc));AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);config.width=240;config.height=180;config.backend=backend;config.fonts=&font;config.font_count=1;
    AsterView *view;OK(aster_view_create(doc,&config,&view));uint32_t pixels[240*180];AsterDrawTarget target={pixels,240,180,240};
    OK(aster_view_render(view,target));pixel(pixels,66,35,0xffffffff);CHECK(view->shadow_draws);
    ViewNode *nodes=view->nodes;struct ViewShadowDraw *record=view->shadow_draws;
    now+=500000000;OK(aster_view_render(view,target));CHECK(view->nodes==nodes&&view->shadow_draws==record);CHECK(pixels[35*240+66]!=0xffffffff);
    now+=500000000;OK(aster_view_render(view,target));CHECK(view->nodes==nodes&&view->shadow_draws==record);pixel(pixels,66,35,0xff0000ff);
    OK(aster_document_destroy(doc));
}
static void fragmented(Aster *a,AsterBackend backend)
{
    /* The middle fragment has no real left or right edge. Test both shadow
     * kinds and both progression directions using actual layout fragments. */
    for(unsigned rtl=0;rtl<2;++rtl)for(unsigned inset=0;inset<2;++inset){
        char source[1024];int length=snprintf(source,sizeof(source),
            "<!doctype html><style>body{margin:0}div{position:absolute;left:30px;top:8px;width:180px;font-size:20px;font-family:Test;line-height:48px;direction:%s}span{color:transparent;border-radius:8px;box-shadow:6px 0 8px 3px red %s,-6px 0 8px 3px red %s}</style><div><span id=fragment>aaaaaa<br>aaaaaa<br>aaaaaa</span></div>",
            rtl?"rtl":"ltr",inset?"inset":"",inset?"inset":"");
        CHECK(length>0&&(size_t)length<sizeof(source));
        AsterDocument *doc;OK(aster_document_create(a,&doc));AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
        OK(aster_html_parser_feed(parser,source,(size_t)length,true));OK(aster_html_parser_destroy(parser));
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
        config.width=240;config.height=180;config.backend=backend;config.fonts=&font;config.font_count=1;
        AsterView *view;OK(aster_view_create(doc,&config,&view));uint32_t pixels[240*180];OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));
        AsterNode *element=find(doc,"fragment");ViewNode *node=NULL;
        for(size_t i=0;i<view->count;++i)if(view->nodes[i].node==element)node=&view->nodes[i];
        CHECK(node);const ViewFragment *parts[3];unsigned count=0;
        for(uint32_t f=node->fragment_first;f!=UINT32_MAX;f=view->fragments[f].next)if(view->fragments[f].line&&view->fragments[f].rect.width>0){
            if(getenv("ASTER_SHADOW_FRAGMENT_TRACE")){AsterRect r=view->fragments[f].rect;fprintf(stderr,"fragment rtl=%u inset=%u line=%u edges=%u rect=%g,%g,%g,%g\n",rtl,inset,view->fragments[f].line,view->fragments[f].edges,r.x,r.y,r.width,r.height);}
            CHECK(count<3);parts[count++]=&view->fragments[f];}
        CHECK(count==3);AsterRect r=parts[1]->rect;CHECK(r.width>50&&r.height>20);
        unsigned left=(unsigned)ceil(r.x),right=(unsigned)floor(r.x+r.width),y=(unsigned)(r.y+r.height*.5),center=(unsigned)(r.x+r.width*.5);
        pixel(pixels,left-4,y,0xffffffff);pixel(pixels,right+4,y,0xffffffff);
        if(inset){pixel(pixels,left+2,y,pixels[y*240+center]);pixel(pixels,right-3,y,pixels[y*240+center]);}
        else{
            unsigned above=(unsigned)floor(r.y)-2;CHECK(pixels[above*240+center]!=0xffffffff);
            pixel(pixels,left+2,above,pixels[above*240+center]);pixel(pixels,right-3,above,pixels[above*240+center]);
        }
        /* Slicing must not erase the genuine beginning/end shadows. */
        for(unsigned end=0;end<2;++end){AsterRect edge=parts[end?2:0]->rect;
            bool is_left=rtl?end!=0:end==0;
            unsigned ey=(unsigned)(edge.y+edge.height*.5);
            unsigned ex=inset?(is_left?(unsigned)ceil(edge.x)+2:(unsigned)floor(edge.x+edge.width)-3):
                (is_left?(unsigned)floor(edge.x)-3:(unsigned)ceil(edge.x+edge.width)+2);
            CHECK(pixels[ey*240+ex]!=0xffffffff);
        }
        OK(aster_document_destroy(doc));
    }
}
static void fractional(Aster *a,AsterBackend backend)
{
    /* Independent pixel-area oracle on flat edges. Keep geometry fractional:
     * the rectangle ends at x=60.75, the translated shadow at x=70.75. */
    const char source[]="<!doctype html><style>body{margin:0}div{position:absolute;left:20.25px;top:20.75px;width:40.5px;height:30.5px;box-shadow:10px 0 red}</style><div></div>";
    AsterDocument *doc;OK(aster_document_create(a,&doc));AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=240;config.height=180;config.backend=backend;config.fonts=&font;config.font_count=1;
    AsterView *view;OK(aster_view_create(doc,&config,&view));uint32_t pixels[240*180];OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));
    pixel(pixels,59,30,0xffffffff);pixel(pixels,60,30,0xffffbfbf);pixel(pixels,61,30,0xffff0000);
    pixel(pixels,70,30,0xffff4040);pixel(pixels,71,30,0xffffffff);
    /* Cairo's horizontal-edge coverage is quantized; allow 6/255 on these
     * fractional AA pixels, not on interior or fully uncovered pixels. */
    pixel_tolerance(pixels,65,20,0xffffbfbf,6);pixel_tolerance(pixels,65,51,0xffffbfbf,6);
    OK(aster_document_destroy(doc));
}
int main(int argc,char **argv)
{
    CHECK(argc==4);TestMemory m={0};(void)test_instance;AsterConfig cfg;aster_config_init(&cfg);cfg.platform=aster_posix_platform();cfg.platform.context=&m;cfg.platform.allocate=test_allocate;cfg.platform.deallocate=test_free;cfg.platform.now_ns=clock_ns;
    Aster *a;OK(aster_create(&cfg,&a));OK(aster_mount(a,argv[1]));size_t base=m.bytes;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));uint32_t pixels[240*180];
    const char html[]="<!doctype html><style>body{margin:0}div{position:absolute;width:40px;height:40px;top:20px}#outer{left:20px;box-shadow:10px 0 red}#inset{left:90px;background-color:blue;box-shadow:10px 0 red inset}#multiple{left:160px;background-color:lime;box-shadow:10px 0 red,20px 0 blue}#blur{left:20px;top:80px;box-shadow:10px 0 8px red}#inner-blur{left:90px;top:80px;background-color:blue;box-shadow:4px 4px 8px red inset}#offscreen{left:-100px;top:150px;width:20px;height:10px;box-shadow:100px 0 red}</style><div id=outer></div><div id=inset></div><div id=multiple></div><div id=blur></div><div id=inner-blur></div><div id=offscreen></div>";
    for(unsigned cycle=0;cycle<20;++cycle){
        AsterDocument *doc;OK(aster_document_create(a,&doc));AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
        OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
        config.width=240;config.height=180;config.backend=backend;config.fonts=&font;config.font_count=1;
        AsterView *view;OK(aster_view_create(doc,&config,&view));OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));check(pixels);
        size_t stable=m.bytes,calls=m.calls;for(unsigned i=0;i<10;++i)OK(aster_view_update(view));CHECK(m.calls==calls);
        for(unsigned i=0;i<10;++i){OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));CHECK(m.bytes==stable);}
        if(!cycle){FILE *f=fopen(argv[3],"wb");CHECK(f&&fwrite(pixels,4,240*180,f)==240*180);CHECK(!fclose(f));
            AsterNode *outer=find(doc,"outer");CHECK(outer);uint64_t revision=css_document_geometry_revision(view->styles);
            const char style[]="box-shadow:10px 0 green";OK(aster_node_set_attribute(outer,"style",style,sizeof(style)-1));
            OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));pixel(pixels,65,30,0xff008000);CHECK(css_document_geometry_revision(view->styles)==revision);
            OK(aster_node_set_attribute(outer,"style","",0));OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));
            view->paint_dirty=true;size_t begin=m.calls;OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));size_t allocations=m.calls-begin;CHECK(allocations&&allocations<5000);
            for(size_t fail=1;fail<=allocations;++fail){if(getenv("ASTER_SHADOW_FAULT_TRACE"))fprintf(stderr,"paint failure %zu/%zu\n",fail,allocations);view->paint_dirty=true;m.fail_at=m.calls+fail;
                AsterStatus status=aster_view_render(view,(AsterDrawTarget){pixels,240,180,240});bool injected=m.calls>=m.fail_at;m.fail_at=0;
                CHECK(status==ASTER_OK || (injected&&status==ASTER_NOMEM));OK(aster_view_render(view,(AsterDrawTarget){pixels,240,180,240}));check(pixels);}
            printf("shadow paint failure positions=%zu\n",allocations);
        }
        OK(aster_document_destroy(doc));CHECK(m.bytes==base);
    }
    animated(a,backend);CHECK(m.bytes==base);
    fragmented(a,backend);CHECK(m.bytes==base);
    fractional(a,backend);CHECK(m.bytes==base);
    printf("PASS shadow order/outer knockout/inset/blur/offscreen ink/paint-only invalidation/currentColor animation/fragment slice LTR+RTL/20 lifecycles; peak=%zu\n",aster_memory_stats(a).peak_bytes);
    OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);return 0;
}
