/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/image.h"
#include "jpeg_metadata.h"
#include "test_memory.h"
#include <limits.h>
static void chunked_metadata(Aster *a)
{
    const size_t chunks[]={1,2,3,7,12,127,65536};
    const char *names[]={"orient-7-be.jpg","exif-far.jpg","large-metadata.jpg"};
    for(unsigned f=0;f<3;++f){
        unsigned char *data;size_t length;OK(aster_resource_read_all(a,names[f],2*1024*1024,&data,&length));
        for(unsigned c=0;c<7;++c){
            AsterJpegMetadata m={0};
            for(size_t offset=0;offset<length;){size_t n=length-offset;if(n>chunks[c])n=chunks[c];aster_jpeg_metadata_feed(&m,data+offset,n);offset+=n;}
            CHECK(m.done && !m.error && m.orientation==(f==0?7:f==1?6:0));
        }
        aster_free(a,data);
    }
}
static void allocation_failures(Aster *a,TestMemory *m,const char *name)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    for(size_t offset=1;offset<200;++offset){
        m->fail_at=m->calls+offset;AsterBitmap *b=NULL;AsterStatus status=aster_bitmap_load(a,name,&b);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!b);
        aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);
        if(!injected){printf("JPEG OOM %s: %zu positions\n",name,offset-1);return;}
    }
    CHECK(false);
}
static void reference(Aster *a,const char *name)
{
    char path[64];CHECK(snprintf(path,sizeof(path),"%s.jpg",name)<(int)sizeof(path));
    AsterBitmap *b=NULL;OK(aster_bitmap_load(a,path,&b));AsterImageSize size=aster_bitmap_size(b);
    CHECK(size.width==32 && size.height==24);
    CHECK(snprintf(path,sizeof(path),"%s.rgba",name)<(int)sizeof(path));
    unsigned char *pixels;size_t length;OK(aster_resource_read_all(a,path,4096,&pixels,&length));CHECK(length==32*24*4);
    unsigned maximum=0;size_t total=0;
    for(size_t i=0;i<length/4;++i){
        uint32_t value=aster_bitmap_pixels(b)[i];CHECK(value>>24==255);
        for(unsigned channel=0;channel<3;++channel){
            int delta=(int)((value>>(16-8*channel))&255)-(int)pixels[i*4+channel];
            unsigned difference=(unsigned)(delta<0?-delta:delta);if(difference>maximum)maximum=difference;total+=difference;
        }
    }
    printf("JPEG oracle %s: max=%u total=%zu samples=%zu\n",name,maximum,total,length/4*3);
    CHECK(maximum<=3 && total<=length/4*3);
    aster_free(a,pixels);aster_bitmap_release(b);
}
static void orientation(Aster *a)
{
    AsterBitmap *original;OK(aster_bitmap_load(a,"baseline.jpg",&original));
    for(unsigned o=1;o<=8;++o)for(unsigned endian=0;endian<2;++endian){
        char path[64];snprintf(path,sizeof(path),"orient-%u-%s.jpg",o,endian?"be":"le");
        AsterBitmap *b;OK(aster_bitmap_load(a,path,&b));AsterImageSize s=aster_bitmap_size(b);
        CHECK(s.width==(o>=5?24:32) && s.height==(o>=5?32:24));
        for(unsigned y=0;y<s.height;++y)for(unsigned x=0;x<s.width;++x){
            /* Output-to-input reference, independent of the in-place permutation. */
            unsigned sx=x,sy=y;
            switch(o){
            case 2:sx=31-x;break;
            case 3:sx=31-x;sy=23-y;break;
            case 4:sy=23-y;break;
            case 5:sx=y;sy=x;break;
            case 6:sx=y;sy=23-x;break;
            case 7:sx=31-y;sy=23-x;break;
            case 8:sx=31-y;sy=x;break;
            }
            CHECK(aster_bitmap_pixels(b)[y*s.width+x]==aster_bitmap_pixels(original)[sy*32+sx]);
        }
        aster_bitmap_release(b);
    }
    for(unsigned i=0;i<3;++i){
        const char *name=i==0?"exif-far.jpg":i==1?"exif-invalid.jpg":"exif-bad-offset.jpg";
        AsterBitmap *b;OK(aster_bitmap_load(a,name,&b));CHECK(aster_bitmap_size(b).width==(i==0?24:32));aster_bitmap_release(b);
    }
    aster_bitmap_release(original);
}
static void malformed_payloads(Aster *a)
{
    unsigned char *data;size_t length;OK(aster_resource_read_all(a,"progressive.jpg",4096,&data,&length));
    size_t baseline=aster_memory_stats(a).live_bytes;uint32_t seed=0x41535452;
    for(unsigned i=0;i<512;++i){
        seed=seed*1664525u+1013904223u;size_t at=2+seed%(length-4);
        unsigned char saved=data[at];data[at]^=(unsigned char)(1u<<(i%8));
        AsterBitmap *b=NULL;AsterStatus status=aster_bitmap_decode(a,data,length,&b);
        CHECK(status==ASTER_OK || status==ASTER_CORRUPT || status==ASTER_NOMEM || status==ASTER_LIMIT);
        if(status!=ASTER_OK)CHECK(!b);aster_bitmap_release(b);data[at]=saved;
        CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    aster_free(a,data);puts("PASS JPEG:512 deterministic entropy/header mutations release");
}
static void resources(const char *root)
{
    const char *names[]={"baseline.jpg","progressive.jpg","orient-6-le.jpg","exif-far.jpg","large-metadata.jpg",
        "raster-256-baseline.jpg","raster-256-progressive.jpg","raster-800-baseline.jpg","raster-800-progressive.jpg"};
    for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);++i){
        TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,root));size_t base=aster_memory_stats(a).live_bytes;
        AsterBitmap *b=NULL;OK(aster_bitmap_load(a,names[i],&b));AsterMemoryStats stats=aster_memory_stats(a);
        printf("JPEG memory file=%s baseline=%zu live=%zu peak=%zu delta_peak=%zu metadata_struct=%zu\n",
               names[i],base,stats.live_bytes,stats.peak_bytes,stats.peak_bytes-base,sizeof(AsterJpegMetadata));
        aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    }
}
static void memory_and_truncation(Aster *a,TestMemory *m)
{
    unsigned char *bytes;size_t length;OK(aster_resource_read_all(a,"orient-6-le.jpg",4096,&bytes,&length));
    size_t baseline=aster_memory_stats(a).live_bytes;
    for(size_t offset=1;offset<100;++offset){
        AsterBitmap *b=NULL;m->fail_at=m->calls+offset;AsterStatus status=aster_bitmap_decode(a,bytes,length,&b);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected)CHECK(!b);else CHECK(aster_bitmap_size(b).width==24);
        aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);if(!injected)break;CHECK(offset<99);
    }
    for(size_t n=0;n<length;++n){AsterBitmap *b=NULL;CHECK(aster_bitmap_decode(a,bytes,n,&b)==ASTER_CORRUPT && !b);}
    AsterBitmap *b=NULL;CHECK(aster_bitmap_decode_png(a,bytes,length,&b)==ASTER_UNSUPPORTED && !b);
    CHECK(aster_bitmap_decode(a,bytes,(size_t)INT_MAX+1,&b)==ASTER_LIMIT && !b);
    CHECK(aster_memory_stats(a).live_bytes==baseline);aster_free(a,bytes);
}
static AsterStatus (*underlying_read)(void *,void *,uint64_t,void *,size_t,size_t *);
static size_t short_count,io_calls,fail_io;
static AsterStatus read_limited(void *context,void *file,uint64_t offset,void *buffer,size_t size,size_t *read)
{
    ++io_calls;if(fail_io && io_calls==fail_io){*read=0;return ASTER_IO;}
    if(short_count && size>short_count)size=short_count;
    return underlying_read(context,file,offset,buffer,size,read);
}
static void io_failures(const char *root)
{
    TestMemory m={0};AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    config.platform.context=&m;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;
    underlying_read=config.platform.file_read_at;config.platform.file_read_at=read_limited;
    Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,root));size_t baseline=aster_memory_stats(a).live_bytes;
    for(size_t step=1;step<=17;++step){short_count=step;AsterBitmap *b;OK(aster_bitmap_load(a,"baseline.jpg",&b));aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);}
    short_count=0;
    for(size_t n=1;n<100;++n){
        fail_io=n;io_calls=0;AsterBitmap *b=NULL;AsterStatus status=aster_bitmap_load(a,"progressive.jpg",&b);
        bool injected=io_calls>=fail_io;fail_io=0;CHECK(status==(injected?ASTER_IO:ASTER_OK));
        if(injected)CHECK(!b);aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);if(!injected)break;CHECK(n<99);
    }
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,argv[1]));size_t baseline=aster_memory_stats(a).live_bytes;
    const char *names[]={"baseline","progressive","subsample422","subsample420","gray","cmyk"};
    for(unsigned i=0;i<6;++i){reference(a,names[i]);CHECK(aster_memory_stats(a).live_bytes==baseline);}
    chunked_metadata(a);orientation(a);memory_and_truncation(a,&m);malformed_payloads(a);CHECK(aster_memory_stats(a).live_bytes==baseline);
    const char *invalid[]={"no-eoi.jpg","empty-scan.jpg","truncated-app.jpg"};AsterBitmap *b=NULL;
    for(unsigned i=0;i<3;++i)CHECK(aster_bitmap_load(a,invalid[i],&b)==ASTER_CORRUPT && !b);
    OK(aster_bitmap_load(a,"future-jfif.jpg",&b));aster_bitmap_release(b);
    OK(aster_bitmap_load(a,"trailing.jpg",&b));aster_bitmap_release(b);
    OK(aster_bitmap_load_png(a,"trailing.png",&b));aster_bitmap_release(b);
    CHECK(aster_bitmap_load(a,"image.gif",&b)==ASTER_UNSUPPORTED && !b);
    CHECK(aster_bitmap_load_png(a,"misnamed.png",&b)==ASTER_UNSUPPORTED && !b);
    OK(aster_bitmap_load(a,"misnamed.png",&b));aster_bitmap_release(b);
    AsterStatus huge_status=aster_bitmap_load(a,"huge.jpg",&b);printf("huge status=%s\n",aster_status_string(huge_status));CHECK(huge_status==ASTER_LIMIT && !b);
    CHECK(aster_bitmap_load(a,"over-budget.jpg",&b)==ASTER_NOMEM && !b);
    for(unsigned i=0;i<4;++i)allocation_failures(a,&m,i==0?"baseline.jpg":i==1?"progressive.jpg":i==2?"orient-6-le.jpg":"large-metadata.jpg");
    for(unsigned i=0;i<100;++i){OK(aster_bitmap_load(a,i%2?"progressive.jpg":"orient-6-le.jpg",&b));aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==baseline);}
    OK(aster_bitmap_load(a,"baseline.jpg",&b));aster_close(a);CHECK(aster_bitmap_size(b).width==32);aster_bitmap_release(b);
    CHECK(aster_bitmap_load(a,"baseline.jpg",&b)==ASTER_CLOSED && !b);
    CHECK(aster_bitmap_decode(a,"x",1,&b)==ASTER_CLOSED && !b);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    a=test_instance(&m);OK(aster_mount(a,argv[2]));baseline=aster_memory_stats(a).live_bytes;
    CHECK(aster_bitmap_load(a,"baseline.jpg",&b)==ASTER_CORRUPT && !b);CHECK(aster_memory_stats(a).live_bytes==baseline);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);io_failures(argv[1]);resources(argv[1]);
    puts("PASS JPEG: independent pixels,16 EXIF cases,bounded metadata,truncation,CRC,OOM,short I/O,100 lifecycles");return 0;
}
