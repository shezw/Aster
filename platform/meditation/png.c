/* Aster | Streaming PNG capture | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "meditation.h"
#include "miniz.h"
#include <stdlib.h>
#include <string.h>

typedef struct { AsterMeditationWrite write; void *context; } Sink;
static void be32(unsigned char *p,uint32_t n)
{p[0]=(unsigned char)(n>>24);p[1]=(unsigned char)(n>>16);p[2]=(unsigned char)(n>>8);p[3]=(unsigned char)n;}
static bool chunk(Sink *sink,const char type[4],const void *data,size_t size)
{
    unsigned char header[8],tail[4];be32(header,(uint32_t)size);memcpy(header+4,type,4);
    mz_ulong crc=mz_crc32(0,header+4,4);
    if(size)crc=mz_crc32(crc,data,size);
    be32(tail,(uint32_t)crc);
    return sink->write(sink->context,header,8) && (!size || sink->write(sink->context,data,size)) &&
           sink->write(sink->context,tail,4);
}
static mz_bool compressed(const void *data,int size,void *context)
{ return chunk(context,"IDAT",data,(size_t)size); }
static unsigned char straight(unsigned channel,unsigned alpha)
{ return alpha ? (unsigned char)((channel*255u+alpha/2)/alpha) : 0; }
AsterStatus aster_meditation_png(AsterDrawTarget t,AsterMeditationWrite write,void *context)
{
    if(!write || !t.pixels || !t.width || !t.height || t.width>t.stride_pixels)return ASTER_INVALID;
    if(t.width>INT32_MAX || t.height>INT32_MAX || (uint64_t)t.width*4+1>SIZE_MAX ||
       t.stride_pixels>SIZE_MAX/sizeof(uint32_t)/t.height)return ASTER_LIMIT;
    size_t bytes=1+(size_t)t.width*4;
    unsigned char *row=malloc(bytes);
    tdefl_compressor *deflater=malloc(sizeof(*deflater));
    AsterStatus status=ASTER_NOMEM;
    if(row && deflater){
        Sink sink={write,context};unsigned char ihdr[13]={0};
        be32(ihdr,t.width);be32(ihdr+4,t.height);ihdr[8]=8;ihdr[9]=6;
        row[0]=0;
        bool ok=tdefl_init(deflater,compressed,&sink,32|TDEFL_WRITE_ZLIB_HEADER)==TDEFL_STATUS_OKAY &&
                write(context,"\x89PNG\r\n\x1a\n",8) && chunk(&sink,"IHDR",ihdr,13);
        for(uint32_t y=0;ok && y<t.height;++y){
            const uint32_t *pixels=t.pixels+(size_t)y*t.stride_pixels;
            unsigned char *dst=row+1;
            for(uint32_t x=0;x<t.width;++x,dst+=4){
                uint32_t p=pixels[x];unsigned a=p>>24;
                dst[0]=straight((p>>16)&255,a);dst[1]=straight((p>>8)&255,a);
                dst[2]=straight(p&255,a);dst[3]=(unsigned char)a;
            }
            ok=tdefl_compress_buffer(deflater,row,bytes,TDEFL_NO_FLUSH)==TDEFL_STATUS_OKAY;
        }
        if(ok)ok=tdefl_compress_buffer(deflater,NULL,0,TDEFL_FINISH)==TDEFL_STATUS_DONE && chunk(&sink,"IEND",NULL,0);
        status=ok?ASTER_OK:ASTER_IO;
    }
    free(deflater);free(row);return status;
}
