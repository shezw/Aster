/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "bitmap_internal.h"
#include "jpeg_metadata.h"
#include "vendor_memory.h"
#include "internal.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#if ASTER_WEBP_ENABLE
#include "src/webp/decode.h"
#endif
#include "image_reader.h"

typedef struct {
    AsterResource *resource;
    AsterStatus error;
    unsigned char prefix[30]; /* RIFF + chunk header + VP8 / VP8X dimensions. */
    unsigned prefix_size,prefix_used;
    unsigned char late_orientation;
    bool eof,jpeg;
    AsterJpegMetadata metadata;
} ImageStream;
static int read_data(ImageStream *p,char *buffer,int count)
{
    int total=0;
    while(total<count && !p->eof){
        size_t got=0;AsterStatus status=aster_resource_read(p->resource,buffer+total,(size_t)(count-total),&got);
        if(p->jpeg)aster_jpeg_metadata_feed(&p->metadata,(unsigned char *)buffer+total,got);
        total+=(int)got;
        if(status==ASTER_EOF)p->eof=true;
        else if(status!=ASTER_OK){p->error=status;p->eof=true;}
        else if(!got){p->error=ASTER_IO;p->eof=true;}
    }
    return total;
}
static int read_image(void *context,char *buffer,int count)
{
    ImageStream *p=context;int copied=0;
    while(copied<count && p->prefix_used<p->prefix_size)buffer[copied++]=(char)p->prefix[p->prefix_used++];
    return copied+read_data(p,buffer+copied,count-copied);
}
typedef struct { const unsigned char *bytes; size_t remaining; } MemoryInput;
static size_t memory_read(void *context,unsigned char *out,size_t count)
{
    MemoryInput *input=context;
    if(count>input->remaining)count=input->remaining;
    memcpy(out,input->bytes,count);input->bytes+=count;input->remaining-=count;
    return count;
}
static size_t resource_read(void *context,unsigned char *out,size_t count)
{
    if(count>INT_MAX)count=INT_MAX;
    return (size_t)read_image(context,(char *)out,(int)count);
}
#if ASTER_WEBP_ENABLE
static AsterStatus webp_status(VP8StatusCode code)
{
    if(code==VP8_STATUS_OK)return ASTER_OK;
    if(code==VP8_STATUS_OUT_OF_MEMORY)return ASTER_NOMEM;
    if(code==VP8_STATUS_UNSUPPORTED_FEATURE)return ASTER_UNSUPPORTED;
    return ASTER_CORRUPT;
}

static AsterStatus decode_webp(ImageStream *stream,const unsigned char *data,size_t length,
                               unsigned char **rgba,int *width,int *height)
{
    const unsigned char *header=stream?stream->prefix:data;
    size_t header_size=stream?stream->prefix_size:length;
    uint64_t available=stream?aster_resource_size(stream->resource):length;
    uint32_t payload=(uint32_t)header[4] | ((uint32_t)header[5]<<8) |
                     ((uint32_t)header[6]<<16) | ((uint32_t)header[7]<<24);
    uint64_t encoded=(uint64_t)payload+8;
    if(encoded>available || encoded<20)return ASTER_CORRUPT;
    if(header_size>encoded)header_size=(size_t)encoded;

    WebPDecoderConfig config;
    if(!WebPInitDecoderConfig(&config))return ASTER_UNSUPPORTED;
    VP8StatusCode code=WebPGetFeatures(header,header_size,&config.input);
    if(code!=VP8_STATUS_OK)return webp_status(code);
    if(config.input.has_animation)return ASTER_UNSUPPORTED;
    *width=config.input.width;
    *height=config.input.height;
    if(*width<=0 || *height<=0)return ASTER_CORRUPT;
    if(*width>INT_MAX/4 || (uint64_t)*width*(uint64_t)*height>SIZE_MAX/4)return ASTER_LIMIT;
    size_t size=(size_t)*width*4*(size_t)*height;
    *rgba=aster_vendor_malloc(size);
    if(!*rgba)return ASTER_NOMEM;
    config.output.colorspace=config.input.has_alpha?MODE_RGBA:aster_image_little_endian()?MODE_BGRA:MODE_ARGB;
    config.output.is_external_memory=1;
    config.output.u.RGBA.rgba=*rgba;
    config.output.u.RGBA.stride=*width*4;
    config.output.u.RGBA.size=size;
    if(!stream){
        code=WebPDecode(data,(size_t)encoded,&config);
        if(code==VP8_STATUS_OK && config.input.has_alpha)for(int y=0;y<*height;++y){
            uint8_t *row=*rgba+(size_t)y*(*width)*4;
            aster_rgba_to_native((uint32_t *)row,row,(unsigned)*width,false);
        }
        return webp_status(code);
    }

    WebPIDecoder *decoder=WebPINewDecoder(&config.output);
    if(!decoder)return ASTER_NOMEM;
    /* The prefix has already been read from the resource. Keep ZIP entries
     * sequential and leave archive CRC verification to the common drain. */
    stream->prefix_used=stream->prefix_size;
    code=WebPIAppend(decoder,header,header_size);
    uint64_t remaining=encoded-header_size;
    unsigned char chunk[1024];
    while(code==VP8_STATUS_SUSPENDED && remaining){
        int count=remaining<sizeof(chunk)?(int)remaining:(int)sizeof(chunk);
        int got=read_data(stream,(char *)chunk,count);
        if(!got || stream->error!=ASTER_OK)break;
        remaining-=(unsigned)got;
        code=WebPIAppend(decoder,chunk,(size_t)got);
    }
    WebPIDelete(decoder);
    if(code==VP8_STATUS_OK && config.input.has_alpha)for(int y=0;y<*height;++y){
            uint8_t *row=*rgba+(size_t)y*(*width)*4;
            aster_rgba_to_native((uint32_t *)row,row,(unsigned)*width,false);
        }
    return stream->error!=ASTER_OK?stream->error:webp_status(code);
}
#endif

typedef enum { IMAGE_UNKNOWN, IMAGE_PNG, IMAGE_JPEG, IMAGE_WEBP, IMAGE_GIF } ImageFormat;

static ImageFormat image_format(const unsigned char *p,size_t n)
{
    if(n>=8 && !memcmp(p,"\x89PNG\r\n\x1a\n",8))return IMAGE_PNG;
    if(n>=2 && p[0]==0xff && p[1]==0xd8)return IMAGE_JPEG;
    if(n>=12 && !memcmp(p,"RIFF",4) && !memcmp(p+8,"WEBP",4))return IMAGE_WEBP;
    if(n>=6 && (!memcmp(p,"GIF87a",6) || !memcmp(p,"GIF89a",6)))return IMAGE_GIF;
    return IMAGE_UNKNOWN;
}

static AsterStatus decode(Aster *owner,ImageStream *stream,const void *bytes,size_t length,bool png_only,unsigned char known,uint32_t max_dim,AsterBitmap **out)
{
    const unsigned char *header=bytes;
    size_t header_size=length;
    if(stream){
        stream->prefix_size=(unsigned)read_data(stream,(char *)stream->prefix,sizeof(stream->prefix));
        if(stream->error!=ASTER_OK)return stream->error;
        header=stream->prefix;
        header_size=stream->prefix_size;
    }
    ImageFormat format=image_format(header,header_size);
    if(format==IMAGE_UNKNOWN)return ASTER_CORRUPT;
    if(format==IMAGE_GIF || (png_only && format!=IMAGE_PNG))return ASTER_UNSUPPORTED;
#if !ASTER_WEBP_ENABLE
    if(format==IMAGE_WEBP)return ASTER_UNSUPPORTED;
#endif
    AsterJpegMetadata metadata={0};
    if(format==IMAGE_JPEG){
        if(stream)stream->jpeg=true;
        aster_jpeg_metadata_feed(stream?&stream->metadata:&metadata,header,header_size);
        if(!stream){
            if(metadata.error || !metadata.done)return ASTER_CORRUPT;
            if(metadata.size_limit)return ASTER_LIMIT;
        }
    }
    AsterStatus status=ASTER_OK;
    AsterBitmap *bitmap=aster_allocate(owner,sizeof(*bitmap));
    if(!bitmap)return ASTER_NOMEM;
    *bitmap=(AsterBitmap){.owner=owner,.references=1};
    AsterVendorScope scope={.owner=owner,.tag=bitmap};AsterVendorScope *previous=aster_vendor_enter(&scope);
    unsigned char *stream_buf=NULL;
    const void *hw_bytes=bytes;
    size_t hw_len=length;
    if(stream && owner->acc2d_decode_image && (format==IMAGE_JPEG || format==IMAGE_PNG)){
        uint64_t rsize=aster_resource_size(stream->resource);
        if(rsize>=stream->prefix_size && rsize<=8u*1024u*1024u){
            stream_buf=aster_allocate(owner,(size_t)rsize);
            if(stream_buf){
                memcpy(stream_buf,stream->prefix,stream->prefix_size);
                size_t pos=stream->prefix_size;
                while(pos<(size_t)rsize && !stream->eof){
                    int got=read_data(stream,(char *)(stream_buf+pos),(int)((size_t)rsize-pos));
                    if(got<=0)break;
                    pos+=(size_t)got;
                }
                if(stream->error==ASTER_OK && pos==(size_t)rsize){
                    hw_bytes=stream_buf;
                    hw_len=pos;
                    stream->prefix_used=stream->prefix_size;
                }else{
                    aster_free(owner,stream_buf);
                    stream_buf=NULL;
                }
            }
        }
    }
    bool hw_decoded=false;
    unsigned char applied=0;
    if(owner->acc2d_decode_image && hw_bytes && hw_len && (format==IMAGE_JPEG || format==IMAGE_PNG)){
        unsigned hw_fmt=(format==IMAGE_JPEG)?0u:1u;
        uint8_t orient=0;
        if(format==IMAGE_JPEG)
            orient=known?known:(stream?stream->metadata.orientation:metadata.orientation);
        uint32_t *pixels=NULL,w=0,h=0,nat_w=0,nat_h=0;
        bool ds=false;
        void *surf=NULL,*free_ctx=NULL;
        void (*free_fn)(void *,void *)=NULL;
        void (*dirty_fn)(void *)=NULL;
        if(owner->acc2d_decode_image(owner->acc2d_state,hw_fmt,hw_bytes,hw_len,max_dim,orient,
                                     &pixels,&w,&h,&nat_w,&nat_h,&ds,
                                     &surf,&free_fn,&free_ctx,&dirty_fn)){
            bitmap->pixels=pixels;
            bitmap->width=w;
            bitmap->height=h;
            bitmap->natural_width=nat_w;
            bitmap->natural_height=nat_h;
            bitmap->downsampled=ds;
            bitmap->hw_surface=surf;
            bitmap->hw_free=free_fn;
            bitmap->hw_ctx=free_ctx;
            bitmap->hw_mark_dirty=dirty_fn;
            applied=orient;
            hw_decoded=true;
        }
    }
    if(!hw_decoded){
        MemoryInput memory={stream_buf?stream_buf:bytes,stream_buf?hw_len:length};
        AsterImageReader reader=(stream && !stream_buf)
            ?(AsterImageReader){stream,resource_read}
            :(AsterImageReader){&memory,memory_read};
        if(format==IMAGE_PNG)status=aster_png_decode(&reader,bitmap);
        else if(format==IMAGE_JPEG)status=aster_jpeg_decode_scaled(&reader,bitmap,known?&known:stream?&stream->metadata.orientation:&metadata.orientation,&applied,max_dim);
#if ASTER_WEBP_ENABLE
        else {
            int width=0,height=0;unsigned char *pixels=NULL;
            status=decode_webp(stream,bytes,length,&pixels,&width,&height);
            bitmap->width=(uint32_t)width;bitmap->height=(uint32_t)height;
            if(status==ASTER_OK && pixels && owner->acc2d_alloc_bitmap &&
               aster_bitmap_alloc_pixels(bitmap,(uint32_t)width,(uint32_t)height,1u<<2,false)){
                memcpy(bitmap->pixels,pixels,(size_t)width*(size_t)height*4);
                aster_free(owner,pixels);
            } else {
                bitmap->pixels=(uint32_t *)pixels;
            }
        }
#endif
    }
    if(stream_buf)aster_free(owner,stream_buf);
    if(stream && stream->metadata.size_limit)status=ASTER_LIMIT;
    else if(scope.failed)status=ASTER_NOMEM;
    else if(stream && stream->error!=ASTER_OK)status=stream->error;

    /* A decoder can finish before archive CRC validation. Drain the entry and
     * observe skipped APP segments without buffering the encoded file. */
    if(status==ASTER_OK && stream){
        char tail[256];while(read_image(stream,tail,sizeof(tail))>0){}
        if(stream->error!=ASTER_OK)status=stream->error;
        metadata=stream->metadata;
    }
    if(status==ASTER_OK && format==IMAGE_JPEG && (metadata.error || !metadata.done))status=ASTER_CORRUPT;
    if(status==ASTER_OK && format==IMAGE_JPEG && applied!=metadata.orientation){
        if(stream && !known)stream->late_orientation=metadata.orientation;
        status=ASTER_CORRUPT;
    }
    if(status==ASTER_OK){
        if(!bitmap->natural_width)bitmap->natural_width=bitmap->width;
        if(!bitmap->natural_height)bitmap->natural_height=bitmap->height;
        *out=bitmap;
    }else aster_bitmap_release(bitmap);
    aster_vendor_leave(previous);return status;
}
static AsterStatus load_file(Aster *owner,const char *resource,bool png_only,uint32_t max_dim,AsterBitmap **out)
{
    if(out)*out=NULL;
    if(!owner || !resource || !out)return ASTER_INVALID;
    unsigned char known=0;
    for(;;){
        ImageStream stream={0};
        AsterStatus status=aster_resource_open(owner,resource,&stream.resource);
        if(status!=ASTER_OK)return status;
        status=decode(owner,&stream,NULL,0,png_only,known,max_dim,out);
        aster_resource_close(stream.resource);
        /* An APP1 marker between scans can be discovered after row placement
         * starts. Reopen once; the discarded bitmap was already freed. */
        if(!stream.late_orientation || known)return status;
        known=stream.late_orientation;
    }
}
static AsterStatus load_memory(Aster *owner,const void *bytes,size_t length,bool png_only,AsterBitmap **out)
{
    if(out)*out=NULL;
    if(!owner || !out || (!bytes && length))return ASTER_INVALID;
    if(owner->closed)return ASTER_CLOSED;
    if(length>INT_MAX)return ASTER_LIMIT;
    if(!length)return ASTER_CORRUPT;
    return decode(owner,NULL,bytes,length,png_only,0,0,out);
}
AsterStatus aster_image_decode_mem_raw(const unsigned char *bytes,size_t length,uint32_t max_dim,
                                       uint32_t **out_pixels,uint32_t *out_w,uint32_t *out_h,
                                       uint32_t *out_nat_w,uint32_t *out_nat_h,bool *out_downsampled)
{
    *out_pixels=NULL;*out_w=*out_h=*out_nat_w=*out_nat_h=0;*out_downsampled=false;
    if(!bytes || length<8)return ASTER_CORRUPT;
    ImageFormat fmt=image_format(bytes,length);
    if(fmt==IMAGE_JPEG){
        AsterJpegMetadata md={0};
        aster_jpeg_metadata_feed(&md,bytes,length);
        if(md.error || !md.done)return ASTER_CORRUPT;
        if(md.size_limit)return ASTER_LIMIT;
        return aster_jpeg_decode_mem_raw(bytes,length,md.orientation,max_dim,
                                         out_pixels,out_w,out_h,out_nat_w,out_nat_h,out_downsampled);
    }
    if(fmt==IMAGE_PNG){
        AsterStatus st=aster_png_decode_mem_raw(bytes,length,out_pixels,out_w,out_h);
        if(st==ASTER_OK){*out_nat_w=*out_w;*out_nat_h=*out_h;*out_downsampled=false;}
        return st;
    }
    return ASTER_UNSUPPORTED;
}
void aster_image_free_raw_pixels(uint32_t *pixels){free(pixels);}
AsterStatus aster_bitmap_load(Aster *a,const char *path,AsterBitmap **out){return load_file(a,path,false,0,out);}
AsterStatus aster_bitmap_load_scaled(Aster *a,const char *path,uint32_t max_dim,AsterBitmap **out){return load_file(a,path,false,max_dim,out);}
AsterStatus aster_bitmap_decode(Aster *a,const void *p,size_t n,AsterBitmap **out){return load_memory(a,p,n,false,out);}
AsterStatus aster_bitmap_load_png(Aster *a,const char *path,AsterBitmap **out){return load_file(a,path,true,0,out);}
AsterStatus aster_bitmap_decode_png(Aster *a,const void *p,size_t n,AsterBitmap **out){return load_memory(a,p,n,true,out);}
