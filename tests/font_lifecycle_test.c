/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "gfx_internal.h"
#include "test_memory.h"
#include "../src/text/unicode.h"
#include <math.h>
static const char *latin="NotoSans-Regular.ttf";
static void cold_unicode(Aster *a,TestMemory *memory)
{
    size_t baseline=aster_memory_stats(a).live_bytes,required=0;
    for(size_t offset=0;!offset || offset<=required;++offset){
        AsterText *t=NULL;size_t begin=memory->calls;if(offset)memory->fail_at=begin+offset;
        AsterStatus status=aster_text_create(a,4096,&t);
        bool injected=offset && memory->calls>=memory->fail_at;memory->fail_at=0;
        if(!offset)required=memory->calls-begin;
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));
        if(status!=ASTER_OK){CHECK(!t);CHECK(aster_memory_stats(a).live_bytes==baseline);OK(aster_text_create(a,4096,&t));}
        /* This is the view's first category query, with no font, layout or
         * vendor scope. It must be correct, allocation-free and retryable. */
        size_t before=memory->calls;
        CHECK(aster_text_ignorable(0x200d) && aster_text_ignorable(0xfeff));
        CHECK(aster_text_ignorable(0xfe0f) && aster_text_ignorable(0xe0100));
        CHECK(!aster_text_ignorable('A') && !aster_text_ignorable(0x301));
        CHECK(memory->calls==before);aster_text_destroy(t);
        CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    printf("cold Unicode initialization allocation failures recovered=%zu\n",required);
}
static AsterTextLayout *shape(AsterText *t,const char *s,const uint32_t *ids,size_t n)
{
    AsterTextStyle style={.size=24,.fonts=ids,.font_count=n};AsterTextLayout *l=NULL;
    OK(aster_text_layout(t,s,strlen(s),&style,&l));return l;
}
static void lifecycle(Aster *a,AsterText *t)
{
    uint32_t first,middle,last,replacement,id;
    OK(aster_text_add_font(t,latin,&first));OK(aster_text_add_font(t,latin,&middle));OK(aster_text_add_font(t,latin,&last));
    CHECK(first==0 && middle==1 && last==2);
    AsterTextLayout *l=shape(t,"A",&middle,1);CHECK(aster_text_glyphs(l)[0].font==middle);
    CHECK(aster_text_remove_font(t,middle)==ASTER_BUSY);aster_text_layout_destroy(l);
    OK(aster_text_remove_font(t,middle));CHECK(!aster_text_font_present(t,middle));CHECK(aster_text_font_present(t,last));
    CHECK(aster_text_font_count(t)==2);OK(aster_text_font_at(t,1,&id));CHECK(id==last);
    CHECK(aster_text_font_at(t,2,&id)==ASTER_NOT_FOUND && id==UINT32_MAX);
    OK(aster_text_add_font(t,latin,&replacement));CHECK(replacement!=middle && (replacement&31)==middle);
    AsterTextStyle stale={.size=24,.fonts=&middle,.font_count=1};l=NULL;
    CHECK(aster_text_layout(t,"A",1,&stale,&l)==ASTER_INVALID && !l);
    CHECK(aster_text_remove_font(t,middle)==ASTER_NOT_FOUND);
    AsterGraphics *g=NULL;AsterStatus status=aster_graphics_create(a,ASTER_ROMAN,&g);
    if(status==ASTER_UNSUPPORTED)status=aster_graphics_create(a,ASTER_CAIRO,&g);
    if(status==ASTER_UNSUPPORTED)status=aster_graphics_create(a,ASTER_THORVG,&g);OK(status);
    for(int i=0;i<100;++i){
        l=shape(t,"cache recycle",&replacement,1);AsterImage *image=NULL;
        OK(aster_text_image(l,g,(AsterColor){255,255,255,255},&image,NULL,NULL));
        OK(aster_image_destroy(image));aster_text_layout_destroy(l);OK(aster_text_remove_font(t,replacement));
        size_t released=aster_memory_stats(a).live_bytes;aster_text_trim_cache(t);
        CHECK(aster_memory_stats(a).live_bytes==released); /* remove purged that face's raster cache */
        static size_t stable=0;if(i)CHECK(released==stable);stable=released;
        uint32_t old=replacement;OK(aster_text_add_font(t,latin,&replacement));CHECK(old!=replacement);
    }
    aster_graphics_destroy(g);OK(aster_text_remove_font(t,replacement));OK(aster_text_remove_font(t,last));
    OK(aster_text_remove_font(t,first));CHECK(!aster_text_font_count(t));
    uint32_t ids[32];for(size_t i=0;i<32;++i)OK(aster_text_add_font(t,latin,&ids[i]));
    CHECK(aster_text_add_font(t,latin,&id)==ASTER_LIMIT && id==UINT32_MAX);
    for(size_t i=0;i<32;++i)OK(aster_text_remove_font(t,ids[i]));
}
static void coverage(AsterText *t)
{
    uint32_t base,limited;OK(aster_text_add_font(t,latin,&base));
    /* Unsorted/overlapping descriptors merge; caller storage is copied. */
    AsterFontRange ranges[]={{'B','B'},{'A','A'},{'A','B'}};
    AsterFontOptions options={.ranges=ranges,.range_count=3};
    OK(aster_text_add_font_source(t,latin,&options,&limited));ranges[0]=(AsterFontRange){0,0};
    bool covered=false;
    OK(aster_text_font_covers_text(t,limited,"AB",2,&covered));CHECK(covered);
    OK(aster_text_font_covers_text(t,limited,"AC",2,&covered));CHECK(!covered);
    OK(aster_text_font_covers_text(t,limited,"A\xe2\x80\x8d",4,&covered));CHECK(covered);
    CHECK(aster_text_font_covers_text(t,UINT32_MAX,"A",1,&covered)==ASTER_INVALID && !covered);
    AsterTextLayout *l=shape(t,"ABC",&limited,1);const AsterGlyph *glyph=aster_text_glyphs(l);
    CHECK(aster_text_metrics(l).glyphs==3 && glyph[0].font==limited && glyph[1].font==limited && glyph[2].font==base);
    aster_text_layout_destroy(l);l=shape(t,"AB",NULL,0);
    CHECK(aster_text_glyphs(l)[0].font==base);aster_text_layout_destroy(l);
    OK(aster_text_remove_font(t,base));
    AsterTextStyle style={.size=24};l=NULL;
    CHECK(aster_text_layout(t,"A",1,&style,&l)==ASTER_INVALID && !l); /* no implicit web font fallback */
    l=shape(t,"A",&limited,1);aster_text_layout_destroy(l);
    l=shape(t,"C",&limited,1);CHECK(!aster_text_glyphs(l)[0].glyph);aster_text_layout_destroy(l);
    OK(aster_text_remove_font(t,limited));
    ranges[0]=(AsterFontRange){2,1};options.range_count=1;uint32_t bad=0;
    CHECK(aster_text_add_font_source(t,latin,&options,&bad)==ASTER_INVALID && bad==UINT32_MAX);
}
static void memory_font(Aster *a,AsterText *t,const char *path)
{
    AsterResource *resource=NULL;OK(aster_resource_open(a,path,&resource));size_t length=(size_t)aster_resource_size(resource);
    unsigned char *bytes=malloc(length);CHECK(bytes);size_t read=0;OK(aster_resource_read(resource,bytes,length,&read));
    CHECK(read==length);aster_resource_close(resource);
    uint32_t id;OK(aster_text_add_font_memory(t,bytes,length,NULL,&id));memset(bytes,0,length);free(bytes);
    AsterTextLayout *l=shape(t,strstr(path,"Icons")?"home":"e\xcc\x81 ffi",&id,1);CHECK(aster_text_glyphs(l)[0].glyph);aster_text_layout_destroy(l);
    OK(aster_text_remove_font(t,id));
}
static void check_home(AsterTextLayout *layout,float size)
{
    const AsterGlyph *glyphs=aster_text_glyphs(layout);
#if MCU_OPTIMIZE
    CHECK(aster_text_metrics(layout).glyphs==4);
    float advance=roundf(size*.3f*64)/64;
    for(unsigned i=0;i<4;i++)CHECK(glyphs[i].glyph==5+i && glyphs[i].cluster==i && glyphs[i].advance==advance);
    CHECK(aster_text_metrics(layout).width==4*advance);
#else
    CHECK(aster_text_metrics(layout).glyphs==1 && glyphs[0].glyph==2 && aster_text_metrics(layout).width==size);
#endif
}
static void icons(Aster *a,AsterText *t)
{
    uint32_t ids[2];OK(aster_text_add_font(t,"AsterIcons.ttf",&ids[0]));OK(aster_text_add_font(t,"AsterIcons.otf",&ids[1]));
    AsterGraphics *g=NULL;AsterStatus status=aster_graphics_create(a,ASTER_ROMAN,&g);
    if(status==ASTER_UNSUPPORTED)status=aster_graphics_create(a,ASTER_CAIRO,&g);
    if(status==ASTER_UNSUPPORTED)status=aster_graphics_create(a,ASTER_THORVG,&g);OK(status);
    const float sizes[]={12,24,48,96};
    for(size_t size=0;size<4;++size){
        AsterImage *images[2]={0};float xs[2],ys[2];
        for(size_t face=0;face<2;++face){
            AsterTextStyle style={.size=sizes[size],.fonts=&ids[face],.font_count=1};AsterTextLayout *l;
            OK(aster_text_layout(t,"home",4,&style,&l));
            check_home(l,sizes[size]);aster_text_layout_destroy(l);
            OK(aster_text_layout(t,"\xee\x80\x80\xee\x80\x81\xee\x80\x82",9,&style,&l));
            CHECK(aster_text_metrics(l).glyphs==3 && aster_text_metrics(l).width==3*sizes[size]);
            for(unsigned i=0;i<3;++i)CHECK(aster_text_glyphs(l)[i].font==ids[face] && aster_text_glyphs(l)[i].glyph==i+2);
            OK(aster_text_image(l,g,(AsterColor){120,60,240,180},&images[face],&xs[face],&ys[face]));
            aster_text_layout_destroy(l);
        }
        AsterImageSize one=aster_image_size(images[0]),two=aster_image_size(images[1]);
        fprintf(stderr,"icons size=%g ttf=%ux%u at %g,%g otf=%ux%u at %g,%g\n",sizes[size],one.width,one.height,xs[0],ys[0],two.width,two.height,xs[1],ys[1]);
        CHECK(abs((int)one.width-(int)two.width)<=2 && abs((int)one.height-(int)two.height)<=2 && fabsf(xs[0]-xs[1])<=2 && fabsf(ys[0]-ys[1])<=2);
        /* Production rasterization uses TrueType/CFF hinting, so equivalent
         * outlines need not have equal pixels. Verify bidirectional contour
         * distance in baseline coordinates, allowing two pixels for grid
         * fitting plus fractional placement. Advance/glyph identities above
         * remain exact. The backend consumes this same shared bitmap. */
        for(unsigned side=0;side<2;++side){
            AsterImage *from=images[side],*to=images[1-side];size_t ink=0;
            for(uint32_t y=0;y<from->height;++y)for(uint32_t x=0;x<from->width;++x){
                if((from->pixels[(size_t)y*from->width+x]>>24)<90)continue;++ink;bool near=false;
                int tx=(int)x+(int)(xs[side]-xs[1-side]),ty=(int)y+(int)(ys[side]-ys[1-side]);
                for(int dy=-2;dy<=2 && !near;++dy)for(int dx=-2;dx<=2;++dx){
                    int px=tx+dx,py=ty+dy;if(px>=0 && py>=0 && (uint32_t)px<to->width && (uint32_t)py<to->height &&
                        (to->pixels[(size_t)py*to->width+(uint32_t)px]>>24)>=90){near=true;break;}}
                CHECK(near);
            }
            CHECK(ink);
        }
        OK(aster_image_destroy(images[0]));OK(aster_image_destroy(images[1]));
    }
    aster_graphics_destroy(g);OK(aster_text_remove_font(t,ids[0]));OK(aster_text_remove_font(t,ids[1]));
}
static void faults(const char *path,const char *font)
{
    for(int mode=0;mode<2;++mode){size_t reached=0;
        for(size_t fail=1;fail<1000;++fail){
            TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,path));size_t mount=aster_memory_stats(a).live_bytes;
            AsterText *t;OK(aster_text_create(a,4096,&t));AsterFontRange range={'A','Z'};
            AsterFontOptions options={.ranges=&range,.range_count=1};
            AsterResource *r;OK(aster_resource_open(a,font,&r));size_t n=(size_t)aster_resource_size(r),read=0;
            void *data=malloc(n);CHECK(data);OK(aster_resource_read(r,data,n,&read));CHECK(read==n);aster_resource_close(r);
            uint32_t id;memory.fail_at=memory.calls+fail;
            AsterStatus s=mode?aster_text_add_font_memory(t,data,n,&options,&id):aster_text_add_font_source(t,font,&options,&id);
            bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;
            CHECK(s==(injected?ASTER_NOMEM:ASTER_OK));
            if(injected)CHECK(id==UINT32_MAX && !aster_text_font_count(t));else OK(aster_text_remove_font(t,id));
            OK(aster_text_add_font_memory(t,data,n,&options,&id));free(data);
            AsterTextLayout *l=shape(t,"ABC",&id,1);aster_text_layout_destroy(l);OK(aster_text_remove_font(t,id));
            aster_text_destroy(t);CHECK(aster_memory_stats(a).live_bytes==mount);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
            if(!injected){reached=fail-1;break;}
        }
        CHECK(reached);printf("%s %s recovered allocation failures=%zu\n",font,mode?"memory":"stream",reached);
    }
}
static void shaping_faults(const char *path)
{
    const char *names[]={"AsterIcons.ttf","AsterIcons.otf"};
    for(unsigned face=0;face<2;++face)for(unsigned restricted=0;restricted<2;++restricted){size_t reached=0;
        for(size_t fail=1;fail<1000;++fail){
            TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,path));AsterText *t;
            OK(aster_text_create(a,4096,&t));AsterFontRange range={0,0x10ffff};AsterFontOptions options={.ranges=&range,.range_count=restricted};uint32_t id;
            OK(aster_text_add_font_source(t,names[face],&options,&id));AsterTextStyle style={.size=24,.fonts=&id,.font_count=1};
            AsterTextLayout *l=NULL;memory.fail_at=memory.calls+fail;AsterStatus status=aster_text_layout(t,"home",4,&style,&l);
            bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;
            CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));aster_text_layout_destroy(l);
            l=shape(t,"home",&id,1);check_home(l,24);
            aster_text_layout_destroy(l);aster_text_destroy(t);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
            if(!injected){reached=fail-1;break;}
        }
        CHECK(reached);printf("%s restricted=%u recovered cold-shaping failures=%zu\n",names[face],restricted,reached);
    }
}
typedef struct {TestMemory memory;size_t reads,fail;} FontIO;
static AsterStatus read_fault(void *context,void *file,uint64_t offset,void *buffer,size_t capacity,size_t *read)
{
    FontIO *io=context;if(++io->reads==io->fail){*read=0;return ASTER_IO;}
    return aster_posix_platform().file_read_at(NULL,file,offset,buffer,capacity,read);
}
static void shaping_io(const char *path)
{
    const char *names[]={"AsterIcons.ttf","AsterIcons.otf"};
    for(unsigned face=0;face<2;++face){size_t required=0;
        for(size_t offset=0;!offset || offset<=required;++offset){
            FontIO io={0};AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
            config.platform.context=&io;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;config.platform.file_read_at=read_fault;
            Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,path));AsterText *t;OK(aster_text_create(a,4096,&t));
            uint32_t id;OK(aster_text_add_font(t,names[face],&id));AsterTextStyle style={.size=24,.fonts=&id,.font_count=1};
            size_t start=io.reads;if(offset)io.fail=start+offset;AsterTextLayout *l=NULL;
            AsterStatus status=aster_text_layout(t,"home",4,&style,&l);bool injected=offset && io.reads>=io.fail;io.fail=0;
            if(!offset)required=io.reads-start;
            CHECK(status==(injected?ASTER_IO:ASTER_OK));aster_text_layout_destroy(l);
            l=shape(t,"home",&id,1);check_home(l,24);
            aster_text_layout_destroy(l);aster_text_destroy(t);OK(aster_destroy(a));CHECK(!io.memory.bytes && !io.memory.blocks);
        }
        CHECK(required);printf("%s recovered cold-shaping read failures=%zu\n",names[face],required);
    }
}
int main(int argc,char **argv)
{
    if(argc==4 && !strcmp(argv[1],"--measure")){
        TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[2]));
        AsterText *text;OK(aster_text_create(a,4096,&text));
        AsterMemoryStats before=aster_memory_stats(a);uint32_t id;
        OK(aster_text_add_font(text,argv[3],&id));AsterMemoryStats loaded=aster_memory_stats(a);
        printf("font=%s before_live=%zu before_peak=%zu loaded_live=%zu loaded_peak=%zu\n",
               argv[3],before.live_bytes,before.peak_bytes,loaded.live_bytes,loaded.peak_bytes);
        OK(aster_text_remove_font(text,id));aster_text_destroy(text);OK(aster_destroy(a));
        CHECK(!memory.bytes && !memory.blocks);return 0;
    }
    CHECK(argc==2);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    cold_unicode(a,&memory);
    AsterText *t;OK(aster_text_create(a,64*1024,&t));lifecycle(a,t);coverage(t);icons(a,t);memory_font(a,t,latin);memory_font(a,t,"AsterIcons.otf");
    uint32_t otf;OK(aster_text_add_font(t,"NotoSansCJKsc-Regular.otf",&otf));
    AsterTextLayout *l=shape(t,"中文",&otf,1);CHECK(aster_text_glyphs(l)[0].glyph);aster_text_layout_destroy(l);OK(aster_text_remove_font(t,otf));
    aster_text_destroy(t);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);faults(argv[1],latin);shaping_faults(argv[1]);shaping_io(argv[1]);
#if WOFF2_ENABLE
    faults(argv[1],"AsterIcons-ttf.woff2");faults(argv[1],"AsterIcons-otf.woff2");
#endif
    puts("Aster dynamic font lifecycle: PASS");return 0;
}
