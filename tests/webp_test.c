/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/image.h"
#include "test_memory.h"

#if ASTER_WEBP_ENABLE
static void verify_pixels(Aster *a,AsterBitmap *bitmap,const char *file)
{
    AsterImageSize size=aster_bitmap_size(bitmap);
    CHECK(size.width==9 && size.height==5);
    unsigned char *expected;
    size_t length;
    OK(aster_resource_read_all(a,file,9*5*4,&expected,&length));
    CHECK(length==9*5*4);
    for(size_t i=0;i<length/4;++i){
        const unsigned char *p=expected+4*i;
        unsigned alpha=p[3];
        uint32_t pixel=(alpha<<24)|(((p[0]*alpha+127)/255)<<16)|
                       (((p[1]*alpha+127)/255)<<8)|((p[2]*alpha+127)/255);
        CHECK(aster_bitmap_pixels(bitmap)[i]==pixel);
    }
    aster_free(a,expected);
}

static void fail_allocations(Aster *a,TestMemory *memory,const char *file)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    for(size_t n=1;n<=150;++n){
        AsterBitmap *bitmap=NULL;
        memory->fail_at=memory->calls+n;
        AsterStatus status=aster_bitmap_load(a,file,&bitmap);
        bool failed=memory->calls>=memory->fail_at;
        memory->fail_at=0;
        CHECK(status==(failed?ASTER_NOMEM:ASTER_OK));
        CHECK(failed==(bitmap==NULL));
        aster_bitmap_release(bitmap);
        CHECK(aster_memory_stats(a).live_bytes==baseline);
        if(!failed)return;
    }
    CHECK(false);
}
#endif

int main(int argc,char **argv)
{
    CHECK(argc==3);
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    OK(aster_mount(a,argv[1]));
    size_t baseline=aster_memory_stats(a).live_bytes;
    const char *names[]={"opaque","alpha-lossy","alpha-lossless"};
    for(unsigned i=0;i<3;++i){
        char file[48];
        snprintf(file,sizeof(file),"%s.webp",names[i]);
        unsigned char *bytes;
        size_t length;
        OK(aster_resource_read_all(a,file,4096,&bytes,&length));
        AsterBitmap *bitmap=NULL;
        CHECK(aster_bitmap_load_png(a,file,&bitmap)==ASTER_UNSUPPORTED && !bitmap);
        CHECK(aster_bitmap_decode_png(a,bytes,length,&bitmap)==ASTER_UNSUPPORTED && !bitmap);
#if ASTER_WEBP_ENABLE
        char raw[48];
        snprintf(raw,sizeof(raw),"%s.rgba",names[i]);
        OK(aster_bitmap_load(a,file,&bitmap));
        verify_pixels(a,bitmap,raw);
        aster_bitmap_release(bitmap);
        OK(aster_bitmap_decode(a,bytes,length,&bitmap));
        verify_pixels(a,bitmap,raw);
        aster_bitmap_release(bitmap);
        CHECK(aster_bitmap_decode(a,bytes,length-1,&bitmap)==ASTER_CORRUPT && !bitmap);
        fail_allocations(a,&memory,file);
#else
        CHECK(aster_bitmap_load(a,file,&bitmap)==ASTER_UNSUPPORTED && !bitmap);
        CHECK(aster_bitmap_decode(a,bytes,length,&bitmap)==ASTER_UNSUPPORTED && !bitmap);
#endif
        aster_free(a,bytes);
        CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    AsterBitmap *bitmap=NULL;
    CHECK(aster_bitmap_load(a,"animated.webp",&bitmap)==ASTER_UNSUPPORTED && !bitmap);
    CHECK(aster_memory_stats(a).live_bytes==baseline);
#if ASTER_WEBP_ENABLE
    CHECK(aster_bitmap_load(a,"budget.webp",&bitmap)==ASTER_NOMEM && !bitmap);
    unsigned char *bytes;
    size_t length;
    OK(aster_resource_read_all(a,"budget.webp",4096,&bytes,&length));
    CHECK(aster_bitmap_decode(a,bytes,length,&bitmap)==ASTER_NOMEM && !bitmap);
    aster_free(a,bytes);
    CHECK(aster_memory_stats(a).live_bytes==baseline);
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
    a=test_instance(&memory);
    OK(aster_mount(a,argv[2]));
    baseline=aster_memory_stats(a).live_bytes;
    CHECK(aster_bitmap_load(a,"opaque.webp",&bitmap)==ASTER_CORRUPT && !bitmap);
    CHECK(aster_memory_stats(a).live_bytes==baseline);
#endif
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
