/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_paint.h"
#include "background_sample.h"
#include "../src/graphics/gfx_internal.h"
#include "computed_store.h"
#include "test_memory.h"
#include <math.h>
enum {W=240,H=180};
static uint64_t now=1;
static uint64_t clock_ns(void *unused){(void)unused;return now;}
static const CssNumericContext numeric={.font_size=16,.root_font_size=16,.viewport_width=W,.viewport_height=H,.percent_basis=1};
static uint32_t find(AsterView *v,const char *id)
{for(uint32_t i=1;i<v->count;++i){AsterStringView name=aster_node_attribute(v->nodes[i].node,"id",NULL);if(name.data&&!strcmp(name.data,id))return i;}CHECK(false);return 0;}
static AsterView *create(Aster *a,AsterBackend backend,const char *style,const char *body,AsterDocument **out)
{
    char source[8192];int length=snprintf(source,sizeof(source),"<!doctype html><html id=root><style>body{margin:0}#target{position:absolute;left:20px;top:20px;width:100px;height:80px}%s</style><body id=body>%s",style,body);
    CHECK(length>0&&(size_t)length<sizeof(source));OK(aster_document_create(a,out));AsterHTMLParser *parser;
    OK(aster_html_parser_create(*out,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,source,(size_t)length,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=W;c.height=H;c.backend=backend;c.fonts=&font;c.font_count=1;AsterView *v;OK(aster_view_create(*out,&c,&v));OK(aster_view_update(v));return v;
}
/* Exercise real view/computed ownership before public CSS declarations are
 * enabled. No global capability override and no duplicate drawing model. */
static void property(AsterView *v,uint32_t index,CssProperty property,const char *text)
{
    CssSyntax syntax={0};OK(css_tokenize(v->owner,text,strlen(text),false,&syntax));CssBackgroundList *list=NULL;
    OK(css_background_compute(v->owner,property,false,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&numeric,v->nodes[index].node,&list));
    css_syntax_destroy(&syntax);CssComputed *style=(CssComputed *)v->nodes[index].style;OK(css_computed_make_writable(style));
    CssComputedValue *value=css_computed_mutable_values(style)+property;
    if(value->kind==CSS_COMPUTED_BACKGROUND)css_background_release(value->data.background);
    *value=(CssComputedValue){.kind=CSS_COMPUTED_BACKGROUND,.data.background=list};v->paint_dirty=true;
}
static void ready(AsterView *v)
{OK(view_background_resources_sync(v));OK(aster_pump(v->owner,128,NULL));}
static void render(AsterView *v,uint32_t *pixels)
{OK(aster_view_render(v,(AsterDrawTarget){pixels,W,H,W}));}
static void pixel_at(uint32_t actual,uint32_t expected,int line)
{for(unsigned shift=0;shift<32;shift+=8){int delta=abs((int)((actual>>shift)&255)-(int)((expected>>shift)&255));if(delta>2)fprintf(stderr,"line %d pixel %08x expected %08x\n",line,actual,expected);CHECK(delta<=2);}}
#define pixel(actual,expected) pixel_at(actual,expected,__LINE__)
static void equal(const uint32_t *a,const uint32_t *b)
{for(unsigned i=0;i<W*H;++i)pixel(a[i],b[i]);}
static DomImageAsset *asset(AsterView *v,uint32_t index)
{return view_background_resource(v,view_background_list(v->nodes[index].style,CSS_BACKGROUND_IMAGE)->images,0);}
/* End-to-end author declarations, resource loading and style mutation. */
static void authored_background(Aster *a,AsterBackend backend)
{
    AsterDocument *doc;
    AsterView *view=create(a,backend,
        "@supports (background-size:1px 1px){#target{background:linear-gradient(to right,red 50%,blue 50%) left top / 20px 20px repeat}}",
        "<div id=target></div>",&doc);
    uint32_t pixels[W*H];
    render(view,pixels);
    pixel(pixels[26*W+25],0xffff0000);
    pixel(pixels[26*W+35],0xff0000ff);
    pixel(pixels[26*W+45],0xffff0000);
    uint32_t target=find(view,"target");
    const char css[]="background: white url(pixels.png) left top / 1px 1px repeat";
    OK(aster_node_set_attribute(view->nodes[target].node,"style",css,sizeof(css)-1));
    OK(aster_view_update(view));
    OK(aster_pump(a,128,NULL));
    render(view,pixels);
    /* Average of opaque red, half-alpha green, transparent and white over white. */
    pixel(pixels[26*W+25],0xffdfbf9f);
    OK(aster_document_destroy(doc));
}
/* Gallery 05 and 07 through authored CSS and the production View, including
 * the repeated-stop coordinate that the old integrator skipped. The oracle
 * integrates a single pixel independently of Aster and either vendor. */
static void band_coverage(Aster *a,AsterBackend backend)
{
    const char *style[]={
        "#target{left:0;top:0;width:320px;height:112px;background-image:linear-gradient(30deg,#182435 0% 49.8%,#f2bd74 49.8% 50.2%,#253443 50.2% 100%)}",
        "#target{left:0;top:0;width:320px;height:112px;background-image:repeating-linear-gradient(31deg,#182435 0px .6px,#efb774 .6px 1.2px)}"
    };
    uint32_t pixels[W*H];
    for(unsigned scene=0;scene<2;scene++){
        AsterDocument *doc=NULL;AsterView *view=create(a,backend,style[scene],"<div id=target></div>",&doc);
        render(view,pixels);
        for(AsterDrawNode *n=view->graphics->nodes;n;n=n->next_all)CHECK(n->kind!=ASTER_NODE_RASTER);
        double angle=(30.+scene)*acos(-1.)/180.,dx=sin(angle),dy=-cos(angle);
        double length=320*dx-112*dy;
        const int probes[][2]={{219,102},{160,56},{159,56},{158,55},{140,44},{170,62}};
        for(size_t p=0;p<sizeof(probes)/sizeof(*probes);p++){
            int x=probes[p][0],y=probes[p][1];unsigned sum[3]={0};
            for(int sy=0;sy<64;sy++)for(int sx=0;sx<64;sx++){
                double t=(x+(sx+.5)/64-160)*dx+(y+(sy+.5)/64-56)*dy+length*.5;
                uint32_t color=scene?(fmod(t,1.2)<.6?0x182435:0xefb774):
                    (t<length*.498?0x182435:t<length*.502?0xf2bd74:0x253443);
                for(unsigned c=0;c<3;c++)sum[c]+=(color>>(8*c))&255;
            }
            for(unsigned c=0;c<3;c++){
                int got=(pixels[y*W+x]>>(8*c))&255,expected=(int)((sum[c]+2048)/4096);
                CHECK(abs(got-expected)<=(scene?5:14));
            }
        }
        OK(aster_document_destroy(doc));
    }
}
static void semantics(Aster *a,AsterBackend backend)
{
    AsterDocument *doc;uint32_t p[W*H];AsterView *v=create(a,backend,"", "<div id=target></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,red,blue)");render(v,p);
    pixel(p[30*W+20],0xfffe0001);pixel(p[30*W+69],0xff81007e);pixel(p[30*W+119],0xff0100fe);pixel(p[30*W+120],0xffffffff);
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,red .25px,blue .25px)");render(v,p);
    pixel(p[30*W+20],0xff4000bf);pixel(p[30*W+21],0xff0000ff);
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,rgba(255,0,0,.5) .25px,rgba(0,0,255,.25) .25px)");render(v,p);
    pixel(p[30*W+20],0xffcfafdf);
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,color(srgb 1 0 0),blue)");render(v,p);
    pixel(p[30*W+69],0xff8e53a1);
    property(v,target,CSS_BACKGROUND_IMAGE,"radial-gradient(circle at 50.5px 30.5px,red .25px,blue .25px)");render(v,p);
    pixel(p[50*W+70],0xff3200cd);pixel(p[50*W+71],0xff0000ff);
    property(v,target,CSS_BACKGROUND_IMAGE,"radial-gradient(circle at 50.5px 30.5px,rgba(255,0,0,.5) .25px,rgba(0,0,255,.25) .25px)");render(v,p);
    pixel(p[50*W+70],0xffccb3e6);
    property(v,target,CSS_BACKGROUND_IMAGE,"radial-gradient(circle .25px at 50.5px 30.5px,red,blue)");render(v,p);
    /* Integral of 1-r/R over a complete disk is pi*R^2/3. */
    pixel(p[50*W+70],0xff1100ee);pixel(p[50*W+71],0xff0000ff);
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,red .1px,blue .2px)");render(v,p);
    pixel(p[30*W+20],0xff2600d9);
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(rgba(255,0,0,.5),rgba(255,0,0,.5)),linear-gradient(blue,blue)");
    property(v,target,CSS_BACKGROUND_SIZE,"50px 40px,auto");property(v,target,CSS_BACKGROUND_REPEAT,"no-repeat");render(v,p);
    pixel(p[30*W+30],0xff80007f);pixel(p[70*W+90],0xff0000ff);
    property(v,target,CSS_BACKGROUND_IMAGE,"radial-gradient(circle 20px at 50% 50%,red,blue)");property(v,target,CSS_BACKGROUND_SIZE,"auto");render(v,p);
    pixel(p[59*W+69],0xfff60009);pixel(p[30*W+30],0xff0000ff);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png)");property(v,target,CSS_BACKGROUND_POSITION,"center");ready(v);render(v,p);
    CHECK(asset(v,target));pixel(p[40*W+30],0xff2060c0);pixel(p[39*W+30],0xffffffff);pixel(p[79*W+109],0xff2060c0);pixel(p[80*W+109],0xffffffff);
    property(v,target,CSS_BACKGROUND_SIZE,"30px 20px");property(v,target,CSS_BACKGROUND_REPEAT,"space no-repeat");property(v,target,CSS_BACKGROUND_POSITION,"left top");render(v,p);
    pixel(p[25*W+49],0xff2060c0);pixel(p[25*W+52],0xffffffff);pixel(p[25*W+55],0xff2060c0);pixel(p[25*W+90],0xff2060c0);
    property(v,target,CSS_BACKGROUND_REPEAT,"round");render(v,p);pixel(p[25*W+52],0xff2060c0);pixel(p[99*W+119],0xff2060c0);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(''),url(missing.png),linear-gradient(red,red)");ready(v);render(v,p);pixel(p[30*W+30],0xffff0000);
    OK(aster_document_destroy(doc));
    v=create(a,backend,"#target{border:10px solid transparent;padding:10px;border-radius:20px;background:blue}","<div id=target></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(red,red)");property(v,target,CSS_BACKGROUND_CLIP,"content-box");render(v,p);
    pixel(p[30*W+40],0xffffffff);pixel(p[40*W+40],0xffff0000);pixel(p[60*W+60],0xffff0000);
    property(v,target,CSS_BACKGROUND_CLIP,"padding-box");render(v,p);pixel(p[30*W+30],0xffffffff);pixel(p[40*W+40],0xffff0000);
    OK(aster_document_destroy(doc));
    v=create(a,backend,"#target{width:0;height:0;padding:20px;border:10px solid transparent;border-radius:50px;background-color:red}","<div id=target></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_CLIP,"content-box");render(v,p);for(unsigned i=0;i<W*H;++i)pixel(p[i],0xffffffff);OK(aster_document_destroy(doc));
}
static void canvas(Aster *a,AsterBackend backend)
{
    uint32_t p[W*H];AsterDocument *doc;AsterView *v=create(a,backend,"html{height:400px;transform:translateX(30px)}body{margin:30px;width:60px;height:100px;transform:translateX(10px)}","",&doc);
    uint32_t body=find(v,"body"),root=find(v,"root");property(v,body,CSS_BACKGROUND_IMAGE,"linear-gradient(red,red)");
    property(v,body,CSS_BACKGROUND_SIZE,"20px 20px");property(v,body,CSS_BACKGROUND_POSITION,"right top");property(v,body,CSS_BACKGROUND_REPEAT,"no-repeat");render(v,p);
    CHECK(v->paint_canvas==body);pixel(p[10*W+230],0xffff0000);pixel(p[10*W+210],0xffffffff);
    /* A failed URL is still a non-none computed root image: no body propagation. */
    property(v,root,CSS_BACKGROUND_IMAGE,"url(missing.png)");ready(v);render(v,p);CHECK(v->paint_canvas==root);pixel(p[10*W+230],0xffffffff);
    OK(aster_document_destroy(doc));
}
static void scrolling(Aster *a,AsterBackend backend)
{
    uint32_t p[W*H],before[W*H];AsterDocument *doc;AsterView *v=create(a,backend,"body{height:600px}#target{width:200px;height:500px}","<div id=target></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(red,blue)");property(v,target,CSS_BACKGROUND_ATTACHMENT,"fixed");render(v,p);memcpy(before,p,sizeof(p));
    struct ViewBackgroundDraw *draw=v->background_draws;CHECK(draw);OK(aster_view_scroll_to(v,NULL,0,40));render(v,p);
    CHECK(draw==v->background_draws);pixel(p[60*W+60],before[60*W+60]);pixel(p[100*W+60],before[100*W+60]);
    property(v,target,CSS_BACKGROUND_ATTACHMENT,"scroll");render(v,p);CHECK(p[60*W+60]!=before[60*W+60]);OK(aster_document_destroy(doc));
    /* A transformed element treats fixed as scroll without changing CSSOM. */
    v=create(a,backend,"#target{transform:translate(15px,10px)}","<div id=target></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(red,blue)");property(v,target,CSS_BACKGROUND_ATTACHMENT,"fixed");render(v,p);memcpy(before,p,sizeof(p));
    property(v,target,CSS_BACKGROUND_ATTACHMENT,"scroll");render(v,p);equal(p,before);OK(aster_document_destroy(doc));
}
static void resources(Aster *a,TestMemory *m,AsterBackend backend)
{
    AsterDocument *doc;uint32_t p[W*H];AsterView *v=create(a,backend,"", "<div id=target></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png)");ready(v);render(v,p);DomImageAsset *shared=asset(v,target);CHECK(shared);
    /* Measure the transaction that adds two consumers, then fail each of its
     * allocations while keeping the previous completed resource usable. */
    property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png),url(pixels.png),url(baseline.jpg)");size_t calls=m->calls;
    OK(view_background_resources_sync(v));size_t positions=m->calls-calls;CHECK(positions>5&&positions<200);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png)");OK(view_background_resources_sync(v));
    CHECK(!doc->pending_images);size_t stable=m->bytes;
    for(size_t failure=1;failure<=positions;++failure){
        property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png),url(pixels.png),url(baseline.jpg)");
        m->fail_at=m->calls+failure;AsterStatus status=view_background_resources_sync(v);bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(status==ASTER_OK||(injected&&status==ASTER_NOMEM));CHECK(asset(v,target)==shared);
        if(status!=ASTER_OK)CHECK(!doc->pending_images);
        property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png)");OK(view_background_resources_sync(v));CHECK(!doc->pending_images&&m->bytes==stable);
    }
    printf("background resource transaction OOM positions=%zu\n",positions);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(pixels.png),url(baseline.jpg)");OK(view_background_resources_sync(v));CHECK(doc->pending_images==2);
    /* Destroy before deferred reads complete, including the old retained graph. */
    OK(aster_document_destroy(doc));OK(aster_pump(a,128,NULL));
}
static void paint_failures(AsterView *v,TestMemory *m,uint32_t *pixels,const char *label)
{
    uint32_t reference[W*H];memcpy(reference,pixels,sizeof(reference));v->paint_dirty=true;size_t calls=m->calls;render(v,pixels);
    size_t positions=m->calls-calls,stable=m->bytes;CHECK(positions>5&&positions<2000);
    for(size_t failure=1;failure<=positions;++failure){v->paint_dirty=true;m->fail_at=m->calls+failure;
        AsterStatus status=view_prepare_paint(v);if(status==ASTER_OK)status=aster_graphics_render(v->graphics,(AsterColor){255,255,255,255});
        bool injected=m->calls>=m->fail_at;m->fail_at=0;CHECK(status==ASTER_OK||(injected&&status==ASTER_NOMEM));
        v->dirty=false;v->paint_dirty=true;OK(view_prepare_paint(v));OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));equal(pixels,reference);CHECK(m->bytes==stable);
    }
    printf("background %s OOM positions=%zu\n",label,positions);
}
static void local(Aster *a,TestMemory *m,AsterBackend backend)
{
    uint32_t p[W*H],reference[W*H];AsterDocument *doc;
    const char *style="#target{width:100px;height:100px;box-sizing:border-box;overflow:hidden;border:1px solid black;padding:20px;background-color:blue}#content{width:400px;height:400px}";
    AsterView *v=create(a,backend,style,"<div id=target><div id=content></div></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_ATTACHMENT,"local");property(v,target,CSS_BACKGROUND_CLIP,"content-box");render(v,p);
    /* WPT local-attachment-content-box-scroll dimensions: padding area 98,
     * scrollable padding area 440, content starts at 41 and ends at 441. */
    pixel(p[30*W+30],0xffffffff);pixel(p[50*W+50],0xff0000ff);
    ViewScrollDraw *records=v->scroll_draws;size_t stable=m->bytes;
    const unsigned offsets[]={40,0,400,260};
    for(unsigned i=0;i<4;++i){OK(aster_view_scroll_to(v,v->nodes[target].node,offsets[i],offsets[i]));render(v,p);CHECK(v->scroll_draws==records);
        double offset=fmin(offsets[i],342);for(unsigned y=22;y<119;++y)for(unsigned x=22;x<119;++x)
            pixel(p[y*W+x],x+.5>=41-offset&&x+.5<441-offset&&y+.5>=41-offset&&y+.5<441-offset?0xff0000ff:0xffffffff);
    }
    OK(aster_view_scroll_to(v,v->nodes[target].node,0,0));OK(aster_pump(a,128,NULL));render(v,p);CHECK(m->bytes==stable);paint_failures(v,m,p,"local color");OK(aster_document_destroy(doc));
    v=create(a,backend,style,"<div id=target><div id=content></div></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,red,blue)");property(v,target,CSS_BACKGROUND_ATTACHMENT,"local");render(v,p);memcpy(reference,p,sizeof(p));
    pixel(p[60*W+60],0xffe80017);ViewScrollDraw *binding=v->scroll_draws;CHECK(binding);
    OK(aster_view_scroll_to(v,v->nodes[target].node,40,40));render(v,p);CHECK(binding==v->scroll_draws);pixel(p[60*W+60],0xffd1002e);paint_failures(v,m,p,"local gradient");OK(aster_document_destroy(doc));
    v=create(a,backend,"#target{width:100px;height:100px;box-sizing:border-box;overflow:hidden;border:1px solid black;padding:20px;direction:rtl}#content{width:400px;height:400px}","<div id=target><div id=content></div></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(to left,red,blue)");property(v,target,CSS_BACKGROUND_ATTACHMENT,"local");render(v,p);
    for(unsigned y=22;y<119;++y)for(unsigned x=22;x<119;++x)pixel(p[y*W+x],reference[y*W+139-x]);
    OK(aster_document_destroy(doc));
    /* Overflow clip has no scrolling mechanism; local is equivalent to scroll. */
    v=create(a,backend,"#target{overflow:clip}#content{width:400px;height:400px}","<div id=target><div id=content></div></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(red,blue)");property(v,target,CSS_BACKGROUND_ATTACHMENT,"local");render(v,p);memcpy(reference,p,sizeof(p));
    property(v,target,CSS_BACKGROUND_ATTACHMENT,"scroll");render(v,p);equal(p,reference);OK(aster_document_destroy(doc));
    v=create(a,backend,"#target{width:100px;height:100px;box-sizing:border-box;overflow:hidden;border:1px solid black;padding:20px;border-radius:35px;background-color:blue}#content{width:400px;height:400px}","<div id=target><div id=content></div></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_ATTACHMENT,"local");property(v,target,CSS_BACKGROUND_CLIP,"content-box");render(v,p);memcpy(reference,p,sizeof(p));
    OK(aster_view_scroll_to(v,v->nodes[target].node,40,40));render(v,p);equal(p,reference);pixel(p[60*W+30],0xffffffff);pixel(p[60*W+60],0xff0000ff);OK(aster_document_destroy(doc));
}
static void fragments(Aster *a,TestMemory *m,AsterBackend backend)
{
    uint32_t p[W*H];AsterDocument *doc;const char *body="<div id=wrap><span id=ink><i></i><i></i><i></i><i></i></span></div>";
    for(unsigned direction=0;direction<3;++direction){char style[512];snprintf(style,sizeof(style),"#wrap{position:absolute;left:20px;top:20px;width:90px;font-family:Test;font-size:16px;line-height:30px;direction:%s}#ink{direction:%s}i{display:inline-block;width:40px;height:20px}",direction?"rtl":"ltr",direction==2?"ltr":direction?"rtl":"ltr");
        AsterView *v=create(a,backend,style,body,&doc);uint32_t index=find(v,"ink");property(v,index,CSS_BACKGROUND_IMAGE,"linear-gradient(to right,red,blue)");render(v,p);
        const ViewNode *n=v->nodes+index;uint32_t first=n->fragment_first,second=v->fragments[first].next;CHECK(second!=UINT32_MAX&&v->fragments[second].next==UINT32_MAX);
        const ViewFragment *f=v->fragments+first,*s=v->fragments+second;CHECK(fabs(f->rect.width-80)<.01 && fabs(s->rect.width-80)<.01);
        for(unsigned row=0;row<2;++row){const ViewFragment *fragment=row?s:f;unsigned x=(unsigned)ceil(fragment->rect.x)+10,y=(unsigned)(fragment->rect.y+fragment->rect.height*.5);
            double offset=(direction==1?(1-row):row)*80,ratio=(offset+x+.5-fragment->rect.x)/160;
            uint32_t expected=0xff000000|((uint32_t)lround(255*(1-ratio))<<16)|(uint32_t)lround(255*ratio);pixel(p[y*W+x],expected);}
        property(v,index,CSS_BACKGROUND_IMAGE,"url(wide.png)");property(v,index,CSS_BACKGROUND_SIZE,"20px 100%");property(v,index,CSS_BACKGROUND_REPEAT,"no-repeat");ready(v);render(v,p);
        for(unsigned row=0;row<2;++row){const ViewFragment *fragment=row?s:f;unsigned x=(unsigned)ceil(fragment->rect.x)+10,y=(unsigned)(fragment->rect.y+fragment->rect.height*.5);
            pixel(p[y*W+x],row==(direction==1?1u:0u)?0xff2060c0:0xffffffff);}
        if(!direction)paint_failures(v,m,p,"inline image");
        OK(aster_document_destroy(doc));
    }
    AsterView *v=create(a,backend,"#wrap{position:absolute;left:20px;top:20px;width:90px;font-family:Test;font-size:16px;line-height:30px}#ink{border-radius:80px / 10px}i{display:inline-block;width:40px;height:20px}",body,&doc);uint32_t index=find(v,"ink");
    property(v,index,CSS_BACKGROUND_IMAGE,"linear-gradient(red,red)");render(v,p);const ViewFragment *f=v->fragments+v->nodes[index].fragment_first;
    unsigned x=(unsigned)(f->rect.x+40),y=(unsigned)ceil(f->rect.y);pixel(p[y*W+x],0xffffffff);pixel(p[(y+4)*W+x],0xffff0000);
    paint_failures(v,m,p,"inline radius");OK(aster_document_destroy(doc));
}
static void current_color(Aster *a,TestMemory *m,AsterBackend backend)
{
    uint32_t p[W*H];AsterDocument *doc;AsterView *v=create(a,backend,"@keyframes c{from{color:red}to{color:blue}}#target{animation:c 1s linear both}","<div id=target></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(currentColor,currentColor)");render(v,p);pixel(p[30*W+30],0xffff0000);
    struct ViewBackgroundDraw *draw=v->background_draws;ViewNode *nodes=v->nodes;size_t bytes=m->bytes;
    for(unsigned i=0;i<100;++i){now+=10000000;render(v,p);CHECK(draw==v->background_draws && nodes==v->nodes && m->bytes==bytes);}
    pixel(p[30*W+30],0xff0000ff);OK(aster_document_destroy(doc));
}
static void lifetime(Aster *a,TestMemory *m,AsterBackend backend)
{
    size_t base=m->bytes;uint32_t p[W*H],reference[W*H];
    for(unsigned cycle=0;cycle<100;++cycle){AsterDocument *doc;AsterView *v=create(a,backend,"", "<div id=target></div>",&doc);uint32_t target=find(v,"target");
        property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png),linear-gradient(red,blue)");ready(v);render(v,p);DomImageAsset *shared=asset(v,target);CHECK(shared);memcpy(reference,p,sizeof(p));
        size_t stable=m->bytes,calls=m->calls;OK(aster_view_update(v));CHECK(m->calls==calls);render(v,p);CHECK(m->bytes==stable);equal(p,reference);
        if(!cycle){
            for(unsigned i=0;i<100;++i){property(v,target,CSS_BACKGROUND_IMAGE,"url(wide.png),linear-gradient(red,blue)");ready(v);render(v,p);CHECK(asset(v,target)==shared);equal(p,reference);CHECK(m->bytes==stable);}
            v->paint_dirty=true;calls=m->calls;render(v,p);size_t positions=m->calls-calls;CHECK(positions>10&&positions<2000);
            for(size_t failure=1;failure<=positions;++failure){v->paint_dirty=true;m->fail_at=m->calls+failure;
                AsterStatus status=view_prepare_paint(v);if(status==ASTER_OK)status=aster_graphics_render(v->graphics,(AsterColor){255,255,255,255});
                bool injected=m->calls>=m->fail_at;m->fail_at=0;CHECK(status==ASTER_OK||(injected&&status==ASTER_NOMEM));
                /* Test private paint recovery without replacing injected computed values. */
                v->dirty=false;v->paint_dirty=true;OK(view_prepare_paint(v));OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));equal(p,reference);
            }
            printf("background paint OOM positions=%zu stable=%zu\n",positions,stable);
            property(v,target,CSS_BACKGROUND_IMAGE,"none");ready(v);CHECK(!v->background_resources);
            /* Resource eviction does not invalidate the old retained graph. */
            OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));equal(p,reference);
            render(v,p);pixel(p[30*W+30],0xffffffff);CHECK(!v->background_draws);
        }
        OK(aster_document_destroy(doc));CHECK(m->bytes==base);
    }
}
/* Both sizes must paint the same two active viewport bars. Only the area
 * covered by the repeated background varies between measurements. */
static const char bounded_body[]="<div id=target></div><div style='position:absolute;left:12000px;top:10000px;width:1px;height:1px'></div>";
static void bounded(Aster *a,TestMemory *m,AsterBackend backend)
{
    uint32_t p[W*H];size_t baseline=m->bytes,retained[2];
    for(unsigned i=0;i<2;++i){AsterDocument *doc;AsterView *v=create(a,backend,i?"#target{width:10000px;height:8000px}":"#target{width:100px;height:80px}",bounded_body,&doc);uint32_t target=find(v,"target");
        property(v,target,CSS_BACKGROUND_IMAGE,"linear-gradient(red,red)");property(v,target,CSS_BACKGROUND_SIZE,".001px .001px");render(v,p);
        pixel(p[30*W+30],0xffff0000);retained[i]=m->bytes-baseline;OK(aster_document_destroy(doc));CHECK(m->bytes==baseline);}
    printf("background 100x80 / 10000x8000 tiny tiles retained=%zu/%zu target_excluded\n",retained[0],retained[1]);
    CHECK(retained[1]<=retained[0]+4096);
}
#if SVG_ENABLE && XML_ENABLE
static void vector_first_paint(Aster *a,TestMemory *m,AsterBackend backend,bool repeat)
{
    size_t base=m->bytes,positions=0;uint32_t pixels[W*H],reference[W*H];
    for(size_t failure=0;failure<=positions;++failure){AsterDocument *doc;
        AsterView *v=create(a,backend,"","<div id=target></div>",&doc);uint32_t target=find(v,"target");
        property(v,target,CSS_BACKGROUND_IMAGE,"url(background-fluid.svg)");property(v,target,CSS_BACKGROUND_REPEAT,repeat?"repeat":"no-repeat");ready(v);
        OK(aster_graphics_target(v->graphics,(AsterDrawTarget){pixels,W,H,W}));size_t calls=m->calls;
        if(failure)m->fail_at=calls+failure;
        AsterStatus status=view_prepare_paint(v);if(status==ASTER_OK)status=aster_graphics_render(v->graphics,(AsterColor){255,255,255,255});
        bool injected=failure && m->calls>=m->fail_at;m->fail_at=0;
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));
        if(!failure){positions=m->calls-calls;CHECK(positions>100 && positions<3000);memcpy(reference,pixels,sizeof(reference));}
        else{v->dirty=false;v->paint_dirty=true;OK(view_prepare_paint(v));OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));equal(pixels,reference);}
        OK(aster_document_destroy(doc));CHECK(m->bytes==base);
    }
    printf("background SVG %s first paint OOM positions=%zu\n",repeat?"repeated":"single",positions);
}
static void vector_repeat(Aster *a,TestMemory *m,AsterBackend backend)
{
    uint32_t p[W*H],reference[W*H];AsterDocument *doc;size_t base=m->bytes;
    AsterView *v=create(a,backend,"", "<div id=target></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-natural.svg)");ready(v);render(v,p);
    pixel(p[25*W+25],0xff2060c0);pixel(p[35*W+45],0xffff0000);pixel(p[35*W+105],0xff2060c0);pixel(p[75*W+45],0xffff0000);
    paint_failures(v,m,p,"SVG repeated");
    property(v,target,CSS_BACKGROUND_REPEAT,"repeat-x");render(v,p);pixel(p[75*W+45],0xffffffff);pixel(p[35*W+45],0xffff0000);
    property(v,target,CSS_BACKGROUND_SIZE,"30px 20px");property(v,target,CSS_BACKGROUND_REPEAT,"space no-repeat");render(v,p);
    pixel(p[30*W+35],0xffff0000);pixel(p[30*W+52],0xffffffff);pixel(p[30*W+70],0xffff0000);pixel(p[50*W+35],0xffffffff);
    property(v,target,CSS_BACKGROUND_REPEAT,"round");render(v,p);pixel(p[30*W+35],0xffff0000);pixel(p[50*W+70],0xffff0000);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-alpha.svg)");property(v,target,CSS_BACKGROUND_SIZE,"20px 20px");property(v,target,CSS_BACKGROUND_REPEAT,"repeat");ready(v);render(v,p);
    pixel(p[25*W+25],0xffff7f7f);memcpy(reference,p,sizeof(p));size_t stable=m->bytes;
    for(unsigned i=0;i<100;++i){render(v,p);equal(p,reference);CHECK(m->bytes==stable);}
    property(v,target,CSS_BACKGROUND_IMAGE,"none");ready(v);OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));equal(p,reference);
    OK(aster_document_destroy(doc));CHECK(m->bytes==base);
    size_t retained[2];
    for(unsigned i=0;i<2;++i){v=create(a,backend,i?"#target{width:1000000px;height:800000px}":"#target{width:10000px;height:8000px}","<div id=target></div>",&doc);target=find(v,"target");
        property(v,target,CSS_BACKGROUND_IMAGE,"url(background-fluid.svg)");ready(v);render(v,p);pixel(p[25*W+25],0xff2060c0);
        retained[i]=m->bytes-base;OK(aster_document_destroy(doc));CHECK(m->bytes==base);}
    CHECK(retained[1]<=retained[0]+8192);printf("background SVG repeat 10000x8000 / 1000000x800000 retained=%zu/%zu target_excluded\n",retained[0],retained[1]);
    v=create(a,backend,"","<div id=target></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-overflow.svg)");property(v,target,CSS_BACKGROUND_SIZE,".001px .001px");ready(v);render(v,p);
    for(unsigned y=20;y<100;++y)for(unsigned x=20;x<120;++x)pixel(p[y*W+x],0xffff0000);
    OK(aster_document_destroy(doc));CHECK(m->bytes==base);
}
static void vectors(Aster *a,TestMemory *m,AsterBackend backend)
{
    uint32_t p[W*H],reference[W*H];AsterDocument *doc;size_t base=m->bytes;
    AsterView *v=create(a,backend,"", "<div id=target></div>",&doc);uint32_t target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-natural.svg)");property(v,target,CSS_BACKGROUND_REPEAT,"no-repeat");
    property(v,target,CSS_BACKGROUND_POSITION,"center");ready(v);render(v,p);
    pixel(p[40*W+30],0xff2060c0);pixel(p[39*W+30],0xffffffff);pixel(p[60*W+60],0xffff0000);pixel(p[80*W+100],0xffffffff);
    CHECK(dom_image_asset_vector(asset(v,target)) && !dom_image_asset_bitmap(asset(v,target)));
    property(v,target,CSS_BACKGROUND_SIZE,"cover");render(v,p);pixel(p[20*W+20],0xff2060c0);pixel(p[60*W+60],0xffff0000);
    property(v,target,CSS_BACKGROUND_SIZE,"auto");property(v,target,CSS_BACKGROUND_IMAGE,"url(background-ratio.svg)");ready(v);render(v,p);
    pixel(p[35*W+20],0xff2060c0);pixel(p[34*W+20],0xffffffff);pixel(p[60*W+60],0xffff0000);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-fluid.svg)");ready(v);render(v,p);pixel(p[20*W+20],0xff2060c0);pixel(p[99*W+119],0xff2060c0);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-width.svg)");ready(v);render(v,p);pixel(p[20*W+30],0xff2060c0);pixel(p[20*W+29],0xffffffff);
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-overflow.svg)");ready(v);render(v,p);
    pixel(p[40*W+30],0xffff0000);pixel(p[39*W+40],0xffffffff);pixel(p[60*W+29],0xffffffff);pixel(p[60*W+110],0xffffffff);
    paint_failures(v,m,p,"SVG no-repeat");memcpy(reference,p,sizeof(p));
    property(v,target,CSS_BACKGROUND_IMAGE,"none");ready(v);CHECK(!v->background_resources);
    /* All SVG data were copied into the retained graph, which survives cache
     * eviction without holding the document or style environment alive. */
    OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));equal(p,reference);
    render(v,p);pixel(p[60*W+60],0xffffffff);OK(aster_document_destroy(doc));CHECK(m->bytes==base);
    v=create(a,backend,"body{height:600px}#target{width:200px;height:500px}","<div id=target></div>",&doc);target=find(v,"target");
    property(v,target,CSS_BACKGROUND_IMAGE,"url(background-fluid.svg)");property(v,target,CSS_BACKGROUND_REPEAT,"no-repeat");
    property(v,target,CSS_BACKGROUND_ATTACHMENT,"fixed");ready(v);render(v,p);memcpy(reference,p,sizeof(p));
    struct ViewBackgroundDraw *draw=v->background_draws;
    /* Nonzero scrolling owns a lazy scroll record; returning to zero releases
     * it. Compare repeated occurrences of each state, not unlike lifetimes. */
    size_t stable[2];OK(aster_view_scroll_to(v,NULL,0,40));render(v,p);stable[0]=m->bytes;
    OK(aster_view_scroll_to(v,NULL,0,0));render(v,p);stable[1]=m->bytes;CHECK(stable[0]>stable[1] && stable[0]-stable[1]<256);
    for(unsigned i=0;i<100;++i){OK(aster_view_scroll_to(v,NULL,0,i%2?0:40));render(v,p);
        CHECK(draw==v->background_draws && m->bytes==stable[i%2]);pixel(p[80*W+80],reference[80*W+80]);}
    OK(aster_document_destroy(doc));CHECK(m->bytes==base);
    size_t retained[2];
    for(unsigned i=0;i<2;++i){v=create(a,backend,i?"#target{width:10000px;height:8000px}":"#target{width:100px;height:80px}",bounded_body,&doc);target=find(v,"target");
        property(v,target,CSS_BACKGROUND_IMAGE,"url(background-fluid.svg)");property(v,target,CSS_BACKGROUND_REPEAT,"no-repeat");ready(v);render(v,p);
        pixel(p[25*W+25],0xff2060c0);retained[i]=m->bytes-base;OK(aster_document_destroy(doc));CHECK(m->bytes==base);}
    CHECK(retained[1]<=retained[0]+8192);printf("background SVG 100x80 / 10000x8000 retained=%zu/%zu target_excluded\n",retained[0],retained[1]);
}
#endif
static void page(Aster *a,AsterBackend backend,const char *output)
{
    AsterDocument *doc;OK(aster_document_create(a,&doc));OK(aster_document_load(doc,NULL,NULL));OK(aster_pump(a,128,NULL));
    AsterViewConfig config;aster_view_config_init(&config);config.width=W;config.height=H;config.backend=backend;
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};config.fonts=&font;config.font_count=1;
    AsterView *v;OK(aster_view_create(doc,&config,&v));OK(aster_view_update(v));
    for(uint32_t i=1;i<v->count;++i)for(CssProperty prop=CSS_BACKGROUND_IMAGE;prop<=CSS_BACKGROUND_CLIP;++prop){
        char key[64];snprintf(key,sizeof(key),"data-%s",css_property_name(prop));AsterStringView text=aster_node_attribute(v->nodes[i].node,key,NULL);
        if(text.length)property(v,i,prop,text.data);
    }
    ready(v);
    for(uint32_t i=1;i<v->count;++i){AsterStringView text=aster_node_attribute(v->nodes[i].node,"data-scroll",NULL);if(!text.length)continue;
        double x,y;CHECK(sscanf(text.data,"%lf,%lf",&x,&y)==2);OK(aster_view_scroll_to(v,v->nodes[i].node,x,y));}
    uint32_t pixels[W*H];render(v,pixels);FILE *file=fopen(output,"wb");CHECK(file);CHECK(fwrite(pixels,4,W*H,file)==W*H);CHECK(!fclose(file));
    OK(aster_document_destroy(doc));
}
/* Equal resolved stop colors exercise both a mutable native brush and a
 * static native brush. Each
 * timing is the first full render of an independent scene, with a warm font. */
static void player_brush_probe(Aster *a,AsterBackend backend)
{
    const uint32_t width=1280;
    AsterPlatform platform=aster_posix_platform();
    for(unsigned shape=0;shape<2;shape++){
        uint32_t height=shape?126:75;
        uint32_t *pixels[2]={calloc((size_t)width*height,4),calloc((size_t)width*height,4)};
        CHECK(pixels[0] && pixels[1]);
        for(unsigned pass=0;pass<8;pass++){
            for(unsigned order=0;order<2;order++){
                unsigned literal=(pass+order)%2;
                const char *colors=shape?(literal?"#723b26,#161613":"currentColor,#161613"):
                        (literal?"transparent,#723b26":"transparent,currentColor");
                char css[256];
                snprintf(css,sizeof(css),"#target{left:0;top:0;width:%upx;height:%upx;color:#723b26;background-image:linear-gradient(to bottom,%s)}",width,height,colors);
                AsterDocument *doc=NULL;AsterView *v=create(a,backend,css,"<div id=target></div>",&doc);
                OK(aster_view_resize(v,width,height));OK(aster_view_update(v));
                uint64_t start=platform.now_ns(platform.context);
                OK(aster_view_render(v,(AsterDrawTarget){pixels[literal],width,height,width}));
                uint64_t elapsed=platform.now_ns(platform.context)-start;
                unsigned rasters=0,brushes=0;
                for(AsterDrawNode *n=v->graphics->nodes;n;n=n->next_all){
                    rasters+=n->kind==ASTER_NODE_RASTER;
                    brushes+=n->kind==ASTER_NODE_PATH && n->style.fill.kind==ASTER_BRUSH_LINEAR;
                }
                CHECK(brushes==1 && !rasters);
                printf("%u,%u,%s,%llu,%u,%u\n",height,pass,literal?"literal":"currentColor",(unsigned long long)elapsed,brushes,rasters);
                OK(aster_document_destroy(doc));
            }
            unsigned delta=0;
            for(size_t i=0;i<(size_t)width*height;i++)for(unsigned shift=0;shift<32;shift+=8){
                unsigned d=(unsigned)abs((int)((pixels[0][i]>>shift)&255)-(int)((pixels[1][i]>>shift)&255));
                if(d>delta)delta=d;
            }
            CHECK(delta<=3);
        }
        free(pixels[0]);free(pixels[1]);
    }
}
void gradient_detail(Aster *,AsterBackend,const char *);
void gradient_gallery(Aster *,AsterBackend,const char *);
int main(int argc,char **argv)
{
    CHECK(argc==3||argc==4||argc==5);(void)test_instance;TestMemory m={0};AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    config.platform.context=&m;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;config.platform.now_ns=clock_ns;
    Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,argv[1]));size_t base=m.bytes;AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    if(argc==5 && !strcmp(argv[3],"--gradient-detail")){gradient_detail(a,backend,argv[4]);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);return 0;}
    if(argc==5){CHECK(!strcmp(argv[3],"--gradient-gallery"));gradient_gallery(a,backend,argv[4]);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);return 0;}
    if(argc==4 && !strcmp(argv[3],"--player-brush-probe")){
        player_brush_probe(a,backend);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);return 0;
    }
    if(argc==4){page(a,backend,argv[3]);CHECK(m.bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);puts("PASS private page export; allocation account clear");return 0;}
    authored_background(a,backend);band_coverage(a,backend);semantics(a,backend);canvas(a,backend);scrolling(a,backend);local(a,&m,backend);fragments(a,&m,backend);current_color(a,&m,backend);resources(a,&m,backend);lifetime(a,&m,backend);bounded(a,&m,backend);CHECK(m.bytes==base);
#if SVG_ENABLE && XML_ENABLE
    vectors(a,&m,backend);vector_repeat(a,&m,backend);vector_first_paint(a,&m,backend,false);vector_first_paint(a,&m,backend,true);CHECK(m.bytes==base);
#endif
    OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);puts("PASS private page backgrounds: layers, geometry, images, clipping, root/body, fixed, currentColor, ownership, OOM, 100 cycles");return 0;
}
