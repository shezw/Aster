/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "image.h"
#include "test_memory.h"
static void pixel(uint32_t actual,uint32_t expected)
{for(unsigned shift=0;shift<32;shift+=8)CHECK(abs((int)((actual>>shift)&255)-(int)((expected>>shift)&255))<=2);}
static AsterNode *find(AsterDocument *d,const char *name)
{for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView id=aster_node_attribute(n,"id",NULL);if(!strcmp(id.data,name))return n;}return NULL;}
static void render(AsterView *v,uint32_t *pixels)
{OK(aster_view_render(v,(AsterDrawTarget){pixels,240,180,240}));}
static size_t ink(uint32_t *p)
{size_t count=0;for(unsigned y=130;y<154;++y)for(unsigned x=10;x<120;++x)if(p[y*240+x]!=0xffffffff)++count;return count;}
static void check_pixels(uint32_t *p)
{
    pixel(p[30*240+30],0xff2060c0);pixel(p[30*240+80],0xffff7f7f);
    pixel(p[10*240+110],0xffffffff);pixel(p[30*240+130],0xff2060c0);
    pixel(p[80*240+30],0xff2060c0);pixel(p[80*240+60],0xffffffff);
    pixel(p[80*240+80],0xff8fafdf);pixel(p[100*240+180],0xff2060c0);
    CHECK(ink(p)>50);pixel(p[140*240+121],0xffffffff);
}
static void object_fitting(Aster *a,AsterView *view,AsterNode *image,uint32_t *p)
{
    const uint32_t blue=0xff2060c0,white=0xffffffff;
    AsterDrawTarget target={p,240,180,240};
    const struct {const char *style;unsigned x,y;uint32_t expected;} cases[]={
        {"object-fit:contain",30,15,white}, /* 80x40 in 40x40: 10px bands */
        {"object-fit:contain;object-position:bottom",30,33,blue},
        {"object-fit:scale-down;width:100px;height:60px",15,35,white},
        {"object-fit:none;object-position:left top",12,12,blue},
        {"object-fit:fill;object-position:12px 8px",15,15,white},
        {"object-fit:cover;object-position:right 5px bottom 2px",48,20,white},
        {"object-fit:cover scale-down;width:100px;height:60px",15,35,white},
        {"object-fit:fill;object-position:200% 50%",12,12,blue}
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){
        OK(aster_node_set_attribute(image,"style",cases[i].style,strlen(cases[i].style)));
        AsterPixelRect damage;OK(aster_view_render_changes(view,target,false,&damage));
        pixel(p[cases[i].y*240+cases[i].x],cases[i].expected);
        pixel(p[30*240+8],white);
        if(i==0){AsterNode *hit=NULL;OK(aster_view_hit_test(view,30,15,&hit));CHECK(hit==image);}
    }
#if SVG_ENABLE && XML_ENABLE
    const char *src="background-overflow.svg",*contain="object-fit:contain";
    OK(aster_node_set_attribute(image,"src",src,strlen(src)));OK(aster_pump(a,64,NULL));
    OK(aster_node_set_attribute(image,"style",contain,strlen(contain)));render(view,p);
    pixel(p[15*240+30],white);pixel(p[30*240+30],0xffff0000);
    OK(aster_node_set_attribute(image,"src","wide.png",8));OK(aster_pump(a,64,NULL));
#else
    (void)a;
#endif
    OK(aster_node_set_attribute(image,"style","",0));render(view,p);check_pixels(p);
}
int main(int argc,char **argv)
{
    CHECK(argc==4);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=calloc(240*180,4);CHECK(pixels);size_t baseline=aster_memory_stats(a).live_bytes;
    for(unsigned cycle=0;cycle<100;++cycle){
        AsterDocument *d;OK(aster_document_create(a,&d));OK(aster_document_load(d,NULL,NULL));OK(aster_pump(a,64,NULL));
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
        config.backend=backend;config.width=240;config.height=180;config.fonts=&font;config.font_count=1;
        AsterView *view;OK(aster_view_create(d,&config,&view));render(view,pixels);check_pixels(pixels);
        AsterNode *jpeg=find(d,"jpeg");CHECK(jpeg && dom_image_bitmap(jpeg));
        pixel(pixels[14*240+174],aster_bitmap_pixels(dom_image_bitmap(jpeg))[4*32+4]);
        if(!cycle){
            const char *sources[]={"orient-6-le.jpg","progressive.jpg","baseline.jpg"};
            for(unsigned i=0;i<3;++i){
                const char *style=i==0?"width:24px;height:32px":"width:32px;height:24px";
                OK(aster_node_set_attribute(jpeg,"style",style,strlen(style)));
                OK(aster_node_set_attribute(jpeg,"src",sources[i],strlen(sources[i])));
                OK(aster_view_update(view));uint64_t revision=d->revision,sheets=d->sheet_changes;
                OK(aster_pump(a,64,NULL));CHECK(revision==d->revision && sheets==d->sheet_changes);
                render(view,pixels);AsterBitmap *b=dom_image_bitmap(jpeg);CHECK(b);
                pixel(pixels[14*240+174],aster_bitmap_pixels(b)[4*aster_bitmap_size(b).width+4]);
            }
        }
        AsterNode *image=find(d,"a"),*rounded=find(d,"round");CHECK(image && rounded);AsterBitmap *bitmap=dom_image_bitmap(image);CHECK(bitmap==dom_image_bitmap(rounded));
        if(!cycle)object_fitting(a,view,image,pixels);
        size_t stable=aster_memory_stats(a).live_bytes,calls=memory.calls;
        for(unsigned frame=0;frame<20;++frame)OK(aster_view_update(view));
        CHECK(memory.calls==calls);
        for(unsigned frame=0;frame<20;++frame){render(view,pixels);CHECK(dom_image_bitmap(image)==bitmap);CHECK(aster_memory_stats(a).live_bytes==stable);}
        if(!cycle)printf("20 steady renders: %zu transient allocation calls, constant live %zu bytes; layout reuse: zero allocations\n",memory.calls-calls,stable);
        if(!cycle){
            AsterNode *fallback=find(d,"fallback"),*hit=NULL;CHECK(fallback);
            OK(aster_view_hit_test(view,20,140,&hit));CHECK(hit==fallback);
            OK(aster_node_set_attribute(fallback,"alt","",0));render(view,pixels);CHECK(!ink(pixels));
            OK(aster_node_set_attribute(fallback,"alt","Offline e\xcc\x81",11));render(view,pixels);check_pixels(pixels);
            OK(aster_node_set_attribute(fallback,"src","wide.png",8));OK(aster_pump(a,64,NULL));render(view,pixels);pixel(pixels[140*240+20],0xff2060c0);
            OK(aster_node_set_attribute(fallback,"src","invalid.png",11));OK(aster_pump(a,64,NULL));render(view,pixels);check_pixels(pixels);
            FILE *file=fopen(argv[3],"wb");CHECK(file);CHECK(fwrite(pixels,4,240*180,file)==240*180);CHECK(!fclose(file));
            for(unsigned update=0;update<100;++update){
                const char *style=update&1?"width:40px":"width:30px";OK(aster_node_set_attribute(image,"style",style,strlen(style)));render(view,pixels);
                CHECK(dom_image_bitmap(image)==bitmap && dom_image_bitmap(rounded)==bitmap);
            }
            OK(aster_view_resize(view,240,180));OK(aster_node_set_attribute(image,"data-rebuild","x",1));OK(aster_view_update(view));
            size_t start=memory.calls;render(view,pixels);size_t allocations=memory.calls-start;CHECK(allocations && allocations<10000);
            for(size_t fail=1;fail<=allocations;++fail){
                OK(aster_node_set_attribute(image,"data-rebuild",fail&1?"x":"y",1));OK(aster_view_update(view));memory.fail_at=memory.calls+fail;
                AsterStatus status=aster_view_render(view,(AsterDrawTarget){pixels,240,180,240});bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;
                CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));render(view,pixels);check_pixels(pixels);CHECK(dom_image_bitmap(image)==bitmap);
            }
            printf("paint allocation failure positions: %zu\n",allocations);
        }
        OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    free(pixels);printf("tracked peak: %zu bytes; external target: %u bytes\n",aster_memory_stats(a).peak_bytes,240*180*4);
    OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);puts("PASS: pixels/alpha/rounded clip/overflow/opacity/rotation,shared decode,stable frames,100 updates,100 lifecycles");return 0;
}
