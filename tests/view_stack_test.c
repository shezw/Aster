/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "test_memory.h"
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView s=aster_node_attribute(n,"id",NULL);if(s.length==strlen(id)&&!memcmp(s.data,id,s.length))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){AsterNode *r=find(c,id);if(r)return r;}return NULL;
}
static AsterDocument *document(Aster *a,const char *html)
{
    AsterDocument *d;OK(aster_document_create(a,&d));AsterHTMLParser *p;OK(aster_html_parser_create(d,NULL,NULL,&p));
    OK(aster_html_parser_feed(p,html,strlen(html),true));OK(aster_html_parser_destroy(p));return d;
}
static AsterView *view(AsterDocument *d,AsterBackend backend)
{
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=160;c.height=120;c.backend=backend;c.fonts=&font;c.font_count=1;AsterView *v;OK(aster_view_create(d,&c,&v));return v;
}
static void pixel(uint32_t actual,uint32_t expected)
{ for(unsigned shift=0;shift<24;shift+=8)CHECK(abs((int)((actual>>shift)&255)-(int)((expected>>shift)&255))<=2); }
static void opacity_text(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    const char *html="<!doctype html><style>body{margin:0;font-family:Test;font-size:20px;line-height:30px;width:90px}"
        "#p{background-color:#ff0000;border:1px solid #400}#inner{position:relative;left:-12px;color:blue;background-color:#0f0}"
        "</style><span id=p>AB <span id=inner>CD</span> EF GH IJ KL</span>";
    AsterDocument *d=document(a,html);AsterView *v=view(d,backend);AsterDrawTarget target={pixels,160,120,160};OK(aster_view_render(v,target));
    uint32_t *reference=malloc(160*120*4);CHECK(reference);memcpy(reference,pixels,160*120*4);
    AsterNode *p=find(aster_document_node(d),"p");OK(aster_node_set_attribute(p,"style","opacity:.5",10));OK(aster_view_render(v,target));
    size_t colored=0;for(size_t i=0;i<160*120;++i){uint32_t expected=0xff000000;
        for(unsigned shift=0;shift<24;shift+=8)expected|=((((reference[i]>>shift)&255)+255)/2)<<shift;
        pixel(pixels[i],expected);colored+=reference[i]!=0xffffffff;}
    CHECK(colored>500);free(reference);OK(aster_document_destroy(d));
}
typedef struct { AsterNode *nodes[16];size_t count; } Hits;
static bool record(void *opaque,AsterNode *n)
{
    Hits *h=opaque;CHECK(h->count<16);for(size_t i=0;i<h->count;++i)CHECK(h->nodes[i]!=n);h->nodes[h->count++]=n;return true;
}
static void outlines(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    const char *html="<!doctype html><style>body{margin:0;background:white}#clip{position:absolute;left:10px;top:10px;width:100px;height:80px;overflow:hidden}"
        "#subject{position:absolute;left:0;top:20px;width:64px;height:30px;overflow:hidden;background:lime;color:red;outline:4px solid;outline-offset:2px}"
        "</style><div id=clip><div id=subject></div></div>";
    AsterDocument *d=document(a,html);AsterView *v=view(d,backend);
    AsterDrawTarget target={pixels,160,120,160};OK(aster_view_render(v,target));aster_view_presented(v);
    AsterNode *n=find(aster_document_node(d),"subject"),*hit;
    pixel(pixels[24*160+30],0xffff0000);pixel(pixels[29*160+30],0xffffffff);
    pixel(pixels[33*160+30],0xff00ff00);pixel(pixels[33*160+9],0xffffffff);
    OK(aster_view_hit_test(v,30,24,&hit));CHECK(hit!=n);
    const char *styles[]={"outline:6px double blue;outline-offset:inset","outline:3px dotted red",
        "outline:3px dashed red","outline:4px ridge gray","outline:4px inset gray","outline:none"};
    for(unsigned i=0;i<sizeof(styles)/sizeof(styles[0]);++i){
        OK(aster_node_set_attribute(n,"style",styles[i],strlen(styles[i])));
        AsterPixelRect changed;OK(aster_view_render_changes(v,target,false,&changed));CHECK(changed.width);
        aster_view_presented(v);
        if(i==0){pixel(pixels[24*160+30],0xffffffff);pixel(pixels[30*160+30],0xff0000ff);
            pixel(pixels[32*160+30],0xff00ff00);pixel(pixels[35*160+30],0xff0000ff);}
        if(i==1 || i==2){
            unsigned marks=0;
            for(unsigned x=12;x<72;++x)if((pixels[26*160+x]&0x00ffff)<0x008080)++marks;
            CHECK(marks>5 && marks<58);
        }
        if(i==3 || i==4){
            CHECK(pixels[25*160+30]!=pixels[64*160+30]);
            CHECK(pixels[25*160+30]!=0xffffffff && pixels[64*160+30]!=0xffffffff);
        }
        if(i==5)pixel(pixels[27*160+30],0xffffffff);
    }
    OK(aster_document_destroy(d));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=calloc(160*120,4);CHECK(pixels);size_t baseline=aster_memory_stats(a).live_bytes;
    opacity_text(a,backend,pixels);CHECK(aster_memory_stats(a).live_bytes==baseline);
    outlines(a,backend,pixels);CHECK(aster_memory_stats(a).live_bytes==baseline);
    const char *html="<!doctype html><style>body{margin:0;height:600px}#s{position:relative;opacity:.5;width:100px;height:90px;overflow:hidden}"
        "#flow{width:200px;height:200px}#a,#b{position:absolute;width:60px;height:60px}"
        "#a{left:30px;top:30px;background-color:red;z-index:1}#b{left:60px;top:30px;background-color:blue;z-index:3}"
        "#f{position:fixed;left:110px;top:10px;width:40px;height:30px;background-color:green;z-index:2}"
        "</style><div id=s><div id=flow></div><div id=a></div><div id=f></div><div id=b></div></div>";
    for(unsigned cycle=0;cycle<100;++cycle){
        AsterDocument *d=document(a,html);AsterView *v=view(d,backend);AsterDrawTarget target={pixels,160,120,160};OK(aster_view_render(v,target));
        AsterNode *root=aster_document_node(d),*s=find(root,"s"),*b=find(root,"b"),*f=find(root,"f"),*an=find(root,"a");
        pixel(pixels[40*160+40],0xffff7f7f);pixel(pixels[40*160+70],0xff7f7fff);pixel(pixels[20*160+120],0xff7fbf7f);
        Hits hits={0};OK(aster_view_hit_nodes(v,70,40,record,&hits));CHECK(hits.count>=3 && hits.nodes[0]==b && hits.nodes[1]==an);
        OK(aster_view_scroll_to(v,s,10,10));OK(aster_view_render(v,target));
        size_t calls=aster_memory_stats(a).allocation_calls;
        for(unsigned j=0;j<1000;++j)OK(aster_view_scroll_to(v,s,1+j%20,1+j%20));
        CHECK(aster_memory_stats(a).allocation_calls==calls);
        OK(aster_view_scroll_to(v,s,20,20));OK(aster_view_render(v,target));
        pixel(pixels[15*160+15],0xffff7f7f);pixel(pixels[15*160+45],0xff7f7fff);pixel(pixels[20*160+120],0xff7fbf7f);
        AsterNode *hit;OK(aster_view_hit_test(v,45,15,&hit));CHECK(hit==b);OK(aster_view_hit_test(v,120,20,&hit));CHECK(hit==f);
        OK(aster_view_scroll_to(v,NULL,0,40));OK(aster_view_render(v,target));pixel(pixels[20*160+120],0xff7fbf7f);
        OK(aster_view_hit_test(v,120,20,&hit));CHECK(hit==f);
        if(!cycle){
            /* Cold retained paint OOM: layout already exists. Retry must repair
             * graphics/effect ownership, even after partial opacity groups. */
            OK(aster_node_set_attribute(s,"data-rebuild","1",1));OK(aster_view_update(v));size_t start=memory.calls;
            OK(aster_view_render(v,target));size_t allocations=memory.calls-start;printf("stack paint allocations: %zu\n",allocations);
            for(size_t fail=1;fail<=allocations;++fail){
                OK(aster_node_set_attribute(s,"data-rebuild",(fail&1)?"0":"1",1));OK(aster_view_update(v));memory.fail_at=memory.calls+fail;
                AsterStatus status=aster_view_render(v,target);memory.fail_at=0;CHECK(status==ASTER_OK || status==ASTER_NOMEM);
                OK(aster_view_render(v,target));pixel(pixels[20*160+120],0xff7fbf7f);
            }
        }
        OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
    puts("PASS: multiline inline opacity, ordered/deduplicated hits, split effect scroll updates, fixed opacity, paint OOM and 100 lifecycles");return 0;
}
