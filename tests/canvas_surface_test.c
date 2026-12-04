/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "surface.h"
#include "test_memory.h"
#include <limits.h>

static void read_all(CanvasSurface *s,uint8_t *out)
{OK(canvas_surface_read_rgba(s,0,0,s->width,s->height,out,(size_t)s->width*4,(size_t)s->width*s->height*4));}
static void storage(Aster *a,TestMemory *m)
{
    CanvasSurface s;size_t base=aster_memory_stats(a).live_bytes,calls=m->calls;
    memset(&s,0xff,sizeof(s));CHECK(canvas_surface_init(&s,NULL,2,2)==ASTER_INVALID);
    CHECK(!s.owner && !s.bitmap);canvas_surface_dispose(&s);
    CHECK(canvas_surface_init(&s,a,UINT32_MAX,1)==ASTER_LIMIT && !s.owner);canvas_surface_dispose(&s);
    OK(canvas_surface_init(&s,a,800,480));CHECK(m->calls==calls);
    uint8_t zero[16];memset(zero,255,sizeof(zero));OK(canvas_surface_read_rgba(&s,399,239,2,2,zero,8,sizeof(zero)));
    CHECK(!memcmp(zero,(uint8_t[16]){0},16) && m->calls==calls);
    AsterBitmap *old=(void *)1;OK(canvas_surface_snapshot(&s,&old));CHECK(!old && m->calls==calls);
    OK(canvas_surface_reset(&s,2,2));
    const uint8_t input[]={255,0,0,255, 0,255,0,128, 8,100,250,0, 64,128,192,255};
    const uint32_t expected[]={0xffff0000,0x80008000,0,0xff4080c0};
    OK(canvas_surface_put_rgba(&s,0,0,2,2,input,8,sizeof(input)));OK(canvas_surface_snapshot(&s,&old));
    CHECK(!memcmp(aster_bitmap_pixels(old),expected,sizeof(expected)));
    size_t shared=aster_memory_stats(a).live_bytes;calls=m->calls;
    for(unsigned i=0;i<100;++i){AsterBitmap *b;OK(canvas_surface_snapshot(&s,&b));CHECK(b==old);aster_bitmap_release(b);}
    CHECK(m->calls==calls && aster_memory_stats(a).live_bytes==shared);
    uint8_t output[16];read_all(&s,output);
    const uint8_t roundtrip[]={255,0,0,255,0,255,0,128,0,0,0,0,64,128,192,255};CHECK(!memcmp(output,roundtrip,16));
    uint64_t revision=s.revision;
    OK(canvas_surface_clear(&s,0,0,1,1));CHECK(s.revision==revision+1 && s.bitmap!=old);
    CHECK(!memcmp(aster_bitmap_pixels(old),expected,sizeof(expected)));
    read_all(&s,output);CHECK(!memcmp(output,(uint8_t[4]){0},4));
    calls=m->calls;OK(canvas_surface_reset(&s,2,2));CHECK(m->calls==calls && !s.bitmap);
    CHECK(!memcmp(aster_bitmap_pixels(old),expected,sizeof(expected)));
    aster_bitmap_release(old);CHECK(aster_memory_stats(a).live_bytes==base);
    OK(canvas_surface_reset(&s,0,2));OK(canvas_surface_put_rgba(&s,0,0,2,2,input,8,sizeof(input)));CHECK(!s.bitmap);
    OK(canvas_surface_reset(&s,2,0));OK(canvas_surface_clear(&s,0,0,2,2));CHECK(!s.bitmap);
    OK(canvas_surface_reset(&s,2,2));OK(canvas_surface_put_rgba(&s,0,0,2,2,input,8,sizeof(input)));
    OK(canvas_surface_snapshot(&s,&old));calls=m->calls;
    OK(canvas_surface_clear(&s,-1,-1,10,10));CHECK(!s.bitmap && m->calls==calls);
    CHECK(!memcmp(aster_bitmap_pixels(old),expected,sizeof(expected)));
    aster_bitmap_release(old);canvas_surface_dispose(&s);CHECK(aster_memory_stats(a).live_bytes==base);
    puts("PASS lazy transparent storage, snapshot sharing, COW, unchanged-size reset, zero size and clear");
}
static void conversion(Aster *a)
{
    /* Exhaust every color/alpha pair. Floating-point arithmetic provides an
     * independent oracle for the integer storage conversion. */
    CanvasSurface s;OK(canvas_surface_init(&s,a,256,256));
    uint8_t *data=malloc(256*256*4);CHECK(data);
    for(unsigned alpha=0;alpha<256;++alpha)for(unsigned color=0;color<256;++color){
        uint8_t *p=data+4*(alpha*256+color);p[0]=p[1]=p[2]=(uint8_t)color;p[3]=(uint8_t)alpha;
    }
    OK(canvas_surface_put_rgba(&s,0,0,256,256,data,1024,256*256*4));
    AsterBitmap *snapshot;OK(canvas_surface_snapshot(&s,&snapshot));const uint32_t *pixels=aster_bitmap_pixels(snapshot);
    read_all(&s,data);
    for(unsigned alpha=0;alpha<256;++alpha)for(unsigned color=0;color<256;++color){
        unsigned stored=(unsigned)((double)color*alpha/255.0+.5);
        uint32_t expected=((uint32_t)alpha<<24)|stored*0x010101;
        CHECK(pixels[alpha*256+color]==expected);
        unsigned restored=alpha?(unsigned)((double)stored/alpha*255.0+.5):0;
        const uint8_t *p=data+4*(alpha*256+color);
        CHECK(p[0]==restored && p[1]==restored && p[2]==restored && p[3]==alpha);
    }
    aster_bitmap_release(snapshot);canvas_surface_dispose(&s);free(data);
    puts("PASS 65536 color/alpha pairs, premultiplied storage and straight RGBA readback");
}
static void regions(Aster *a,TestMemory *m)
{
    CanvasSurface s;OK(canvas_surface_init(&s,a,3,2));uint8_t model[24]={0},out[24];
    uint8_t input[60];memset(input,0x5a,sizeof(input));
    for(unsigned y=0;y<3;++y)for(unsigned x=0;x<4;++x){uint8_t *p=input+20*y+4*x;p[0]=(uint8_t)(20*y+x);p[1]=39;p[2]=204;p[3]=255;}
    for(unsigned step=0;step<1000;++step){
        int dx=(int)((step*11)%13)-6,dy=(int)((step*7)%11)-5;
        bool clear=step%3==0;
        if(clear)OK(canvas_surface_clear(&s,dx,dy,4,3));
        else OK(canvas_surface_put_rgba(&s,dx,dy,4,3,input,20,sizeof(input)));
        /* Enumerate destination pixels, not the production clipping algorithm. */
        for(int y=0;y<2;++y)for(int x=0;x<3;++x)if(x>=dx && x<dx+4 && y>=dy && y<dy+3){
            if(clear)memset(model+4*(y*3+x),0,4);
            else memcpy(model+4*(y*3+x),input+20*(y-dy)+4*(x-dx),4);
        }
        read_all(&s,out);CHECK(!memcmp(model,out,sizeof(out)));
    }
    uint8_t padded[4*24];memset(padded,0xa5,sizeof(padded));
    OK(canvas_surface_read_rgba(&s,-1,-1,5,4,padded,24,sizeof(padded)));
    for(int y=0;y<4;++y){for(int x=0;x<5;++x){
        const uint8_t *expected=x>=1&&x<4&&y>=1&&y<3?model+4*((y-1)*3+x-1):(const uint8_t[4]){0};
        CHECK(!memcmp(padded+24*y+4*x,expected,4));
    }for(int x=20;x<24;++x)CHECK(padded[24*y+x]==0xa5);}
    size_t calls=m->calls;uint64_t revision=s.revision;
    const int64_t far[]={INT64_MIN,INT64_MAX,-100,100};
    for(unsigned i=0;i<4;++i){
        OK(canvas_surface_put_rgba(&s,far[i],0,4,3,input,20,sizeof(input)));
        OK(canvas_surface_put_rgba(&s,0,far[i],4,3,input,20,sizeof(input)));
        OK(canvas_surface_clear(&s,far[i],far[i],UINT32_MAX,UINT32_MAX));
        memset(out,0xaa,sizeof(out));OK(canvas_surface_read_rgba(&s,far[i],far[i],3,2,out,12,sizeof(out)));
        CHECK(!memcmp(out,(uint8_t[24]){0},24));
    }
    /* -100 with UINT32_MAX is a covering clear, so use far writes separately
     * for the no-allocation assertion; clear may release the existing bitmap. */
    CHECK(m->calls==calls && s.revision>=revision);
    CHECK(canvas_surface_put_rgba(&s,0,0,4,3,input,15,sizeof(input))==ASTER_INVALID);
    CHECK(canvas_surface_put_rgba(&s,0,0,4,3,input,20,55)==ASTER_INVALID);
    CHECK(canvas_surface_read_rgba(&s,0,0,3,3,out,SIZE_MAX,SIZE_MAX)==ASTER_LIMIT);
    CHECK(canvas_surface_put_rgba(&s,0,0,1,3,input,SIZE_MAX,SIZE_MAX)==ASTER_LIMIT);
    OK(canvas_surface_put_rgba(&s,0,0,0,100,NULL,0,0));
    uint32_t w=s.width,h=s.height;revision=s.revision;
    CHECK(canvas_surface_reset(&s,UINT32_MAX,1)==ASTER_LIMIT);
    CHECK(s.width==w && s.height==h && s.revision==revision);
    canvas_surface_dispose(&s);puts("PASS 1000 region operations, transparent margins, padded strides and extreme origins");
}
static void failures(Aster *a,TestMemory *m,unsigned operation)
{
    const uint8_t color[]={30,60,90,255};size_t base=aster_memory_stats(a).live_bytes;
    unsigned tested=0;
    for(unsigned fail=1;fail<=3;++fail){
        CanvasSurface s;OK(canvas_surface_init(&s,a,2,2));AsterBitmap *before=NULL;
        if(operation){OK(canvas_surface_put_rgba(&s,0,0,1,1,color,4,4));OK(canvas_surface_snapshot(&s,&before));}
        size_t live=aster_memory_stats(a).live_bytes;uint64_t revision=s.revision;
        m->fail_at=m->calls+fail;
        AsterStatus status=operation==2?canvas_surface_clear(&s,0,0,1,1):canvas_surface_put_rgba(&s,1,1,1,1,color,4,4);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected){
            ++tested;CHECK(s.bitmap==before && s.revision==revision && aster_memory_stats(a).live_bytes==live);
            if(operation==2)OK(canvas_surface_clear(&s,0,0,1,1));
            else OK(canvas_surface_put_rgba(&s,1,1,1,1,color,4,4));
        }
        if(before)CHECK(aster_bitmap_pixels(before)[0]==0xff1e3c5a);
        aster_bitmap_release(before);canvas_surface_dispose(&s);CHECK(aster_memory_stats(a).live_bytes==base);
    }
    CHECK(tested==2);printf("PASS operation=%u both allocation failure positions and retry\n",operation);
}
static void pressure_and_close(Aster *a,TestMemory *m)
{
    size_t base=aster_memory_stats(a).live_bytes;CanvasSurface s;OK(canvas_surface_init(&s,a,100000,100000));
    const uint8_t p[]={255,0,0,255};CHECK(canvas_surface_put_rgba(&s,0,0,1,1,p,4,4)==ASTER_NOMEM);
    CHECK(!s.bitmap && aster_memory_stats(a).live_bytes==base);
    OK(canvas_surface_reset(&s,800,480));OK(canvas_surface_put_rgba(&s,0,0,1,1,p,4,4));
    size_t one=aster_memory_stats(a).live_bytes-base;AsterBitmap *snapshot;OK(canvas_surface_snapshot(&s,&snapshot));
    CHECK(aster_memory_stats(a).live_bytes-base==one && one>=800*480*4 && one<800*480*4+256);
    OK(canvas_surface_put_rgba(&s,799,479,1,1,p,4,4));size_t two=aster_memory_stats(a).live_bytes-base;CHECK(two==one*2);
    aster_bitmap_release(snapshot);CHECK(aster_memory_stats(a).live_bytes-base==one);
    printf("MEMORY empty=0 one=%zu snapshot_extra=0 COW_peak=%zu recovered=%zu\n",one,two,one);
    OK(canvas_surface_reset(&s,2,2));size_t calls=m->calls;
    for(unsigned i=0;i<100;++i){OK(canvas_surface_put_rgba(&s,0,0,1,1,p,4,4));OK(canvas_surface_reset(&s,2,2));CHECK(aster_memory_stats(a).live_bytes==base);}
    CHECK(m->calls-calls==200);
    OK(canvas_surface_put_rgba(&s,0,0,1,1,p,4,4));OK(canvas_surface_snapshot(&s,&snapshot));aster_close(a);
    CHECK(canvas_surface_put_rgba(&s,0,0,1,1,p,4,4)==ASTER_CLOSED);
    CHECK(canvas_surface_clear(&s,0,0,1,1)==ASTER_CLOSED);
    CHECK(canvas_surface_reset(&s,2,2)==ASTER_CLOSED);
    uint8_t out[4];CHECK(canvas_surface_read_rgba(&s,0,0,1,1,out,4,4)==ASTER_CLOSED);
    AsterBitmap *closed=(void *)1;CHECK(canvas_surface_snapshot(&s,&closed)==ASTER_CLOSED && !closed);
    canvas_surface_dispose(&s);CHECK(aster_bitmap_pixels(snapshot)[0]==0xffff0000);aster_bitmap_release(snapshot);
    CHECK(aster_memory_stats(a).live_bytes==base);
}
static void opaque(Aster *a,TestMemory *m)
{
    size_t base=aster_memory_stats(a).live_bytes,calls=m->calls;
    CanvasSurface s;OK(canvas_surface_init(&s,a,100000,100000));s.opaque=true;
    uint8_t pixel[4];OK(canvas_surface_read_rgba(&s,99999,99999,1,1,pixel,4,4));
    CHECK(!memcmp(pixel,(uint8_t[]){0,0,0,255},4) && m->calls==calls && !s.bitmap);
    OK(canvas_surface_read_rgba(&s,100000,100000,1,1,pixel,4,4));CHECK(!memcmp(pixel,(uint8_t[4]){0},4));
    AsterBitmap *snapshot;CHECK(canvas_surface_snapshot(&s,&snapshot)==ASTER_NOMEM && !snapshot && !s.bitmap);
    CHECK(aster_memory_stats(a).live_bytes==base);
    OK(canvas_surface_reset(&s,4,4));CHECK(s.opaque);
    for(unsigned fail=1;fail<=3;++fail){
        m->fail_at=m->calls+fail;AsterStatus status=canvas_surface_snapshot(&s,&snapshot);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected)CHECK(!snapshot && !s.bitmap && aster_memory_stats(a).live_bytes==base);
        else{CHECK(aster_bitmap_pixels(snapshot)[15]==UINT32_C(0xff000000));aster_bitmap_release(snapshot);}
    }
    OK(canvas_surface_snapshot(&s,&snapshot));
    uint8_t color[]={61,127,251,0};OK(canvas_surface_put_rgba(&s,1,1,1,1,color,4,4));
    CHECK(aster_bitmap_pixels(snapshot)[5]==UINT32_C(0xff000000));aster_bitmap_release(snapshot);
    OK(canvas_surface_read_rgba(&s,1,1,1,1,pixel,4,4));CHECK(!memcmp(pixel,(uint8_t[]){61,127,251,255},4));
    OK(canvas_surface_clear(&s,1,1,1,1));OK(canvas_surface_read_rgba(&s,1,1,1,1,pixel,4,4));
    CHECK(!memcmp(pixel,(uint8_t[]){0,0,0,255},4));OK(canvas_surface_clear(&s,0,0,4,4));CHECK(!s.bitmap && s.opaque);
    CHECK(aster_memory_stats(a).live_bytes==base);canvas_surface_dispose(&s);
    puts("PASS lazy opaque read, out-of-bounds, bounded snapshot allocation/failures, reset, put alpha and immutable COW");
}
int main(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t baseline=aster_memory_stats(a).live_bytes;
    storage(a,&m);conversion(a);regions(a,&m);opaque(a,&m);
    for(unsigned i=0;i<3;++i)failures(a,&m,i);
    CHECK(aster_memory_stats(a).live_bytes==baseline);pressure_and_close(a,&m);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS Canvas storage foundation (no DOM or getContext API)");return 0;
}
