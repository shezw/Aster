/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/image.h"
#include "test_memory.h"
static void failures(Aster *a,TestMemory *m,const char *name,size_t baseline)
{
    size_t count=0;
    for(size_t fail=1;fail<200;++fail){
        m->fail_at=m->calls+fail;AsterBitmap *b=NULL;
        AsterStatus s=aster_bitmap_load_png(a,name,&b);bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(s==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!b);aster_bitmap_release(b);
        CHECK(aster_memory_stats(a).live_bytes==baseline);
        if(!injected){count=fail-1;break;}
    }
    CHECK(count);printf("%s: all %zu bitmap allocation failures release\n",name,count);
}
static void memory_input(Aster *a,TestMemory *m)
{
    unsigned char *data;size_t length;OK(aster_resource_read_all(a,"pixels.png",4096,&data,&length));
    size_t baseline=aster_memory_stats(a).live_bytes;AsterBitmap *b=NULL;
    for(size_t fail=1;fail<100;++fail){
        m->fail_at=m->calls+fail;AsterStatus status=aster_bitmap_decode_png(a,data,length,&b);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(!injected){const uint32_t expected[]={0xffff0000,0x80008000,0,0xffffffff};
            CHECK(!memcmp(aster_bitmap_pixels(b),expected,sizeof(expected)));}
        aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);
        if(!injected)break;CHECK(fail<99);
    }
    CHECK(aster_bitmap_decode_png(a,NULL,0,&b)==ASTER_CORRUPT && !b);
    CHECK(aster_bitmap_decode_png(a,data,25,&b)==ASTER_CORRUPT && !b);
    CHECK(aster_bitmap_decode_png(a,"invalid",7,&b)==ASTER_CORRUPT && !b);
    CHECK(aster_memory_stats(a).live_bytes==baseline);aster_free(a,data);
}
static void png_transforms(Aster *a)
{
    AsterBitmap *bitmap=NULL;
    OK(aster_bitmap_load_png(a,"palette-adam7.png",&bitmap));
    CHECK(aster_bitmap_size(bitmap).width==9 && aster_bitmap_size(bitmap).height==7);
    const uint32_t colors[]={0,0x80015070,0xffffeebb};
    for(unsigned y=0;y<7;++y)for(unsigned x=0;x<9;++x)
        CHECK(aster_bitmap_pixels(bitmap)[y*9+x]==colors[(x+2*y)%3]);
    aster_bitmap_release(bitmap);
    OK(aster_bitmap_load_png(a,"gray16.png",&bitmap));
    const uint32_t gray16[]={0xff000000,0xff808080,0xffffffff};
    CHECK(!memcmp(aster_bitmap_pixels(bitmap),gray16,sizeof(gray16)));
    aster_bitmap_release(bitmap);
    OK(aster_bitmap_load_png(a,"gray1.png",&bitmap));
    const uint32_t gray1[]={0xff000000,0xffffffff,0xff000000,0xffffffff};
    CHECK(!memcmp(aster_bitmap_pixels(bitmap),gray1,sizeof(gray1)));
    aster_bitmap_release(bitmap);
}
int main(int argc,char **argv)
{
    CHECK(argc==2);TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,argv[1]));size_t baseline=aster_memory_stats(a).live_bytes;
    AsterBitmap *b=NULL;OK(aster_bitmap_load_png(a,"pixels.png",&b));AsterImageSize size=aster_bitmap_size(b);CHECK(size.width==2 && size.height==2);
    const uint32_t expected[]={0xffff0000,0x80008000,0,0xffffffff};CHECK(!memcmp(aster_bitmap_pixels(b),expected,sizeof(expected)));
    size_t calls=m.calls;for(unsigned i=0;i<100;++i){OK(aster_bitmap_retain(b));aster_bitmap_release(b);}CHECK(m.calls==calls);
    aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);
    CHECK(aster_bitmap_load_png(a,"missing.png",&b)==ASTER_NOT_FOUND && !b);
    CHECK(aster_bitmap_load_png(a,"truncated.png",&b)==ASTER_CORRUPT && !b);
    CHECK(aster_bitmap_load_png(a,"invalid.png",&b)==ASTER_CORRUPT && !b);
    png_transforms(a);
    memory_input(a,&m);CHECK(aster_memory_stats(a).live_bytes==baseline);
    failures(a,&m,"pixels.png",baseline);failures(a,&m,"image-0.png",baseline);
    for(unsigned i=0;i<100;++i){OK(aster_bitmap_load_png(a,"image-0.png",&b));CHECK(aster_bitmap_size(b).width==256);aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);}
    OK(aster_bitmap_load_png(a,"image-0.png",&b));aster_close(a);CHECK(aster_bitmap_size(b).height==256);aster_bitmap_release(b);
    CHECK(aster_bitmap_load_png(a,"pixels.png",&b)==ASTER_CLOSED && !b);
    CHECK(aster_bitmap_decode_png(a,"invalid",7,&b)==ASTER_CLOSED && !b);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS: headless bitmap pixels, refcount, malformed input, OOM,100 lifecycles,close");return 0;
}
