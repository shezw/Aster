/* Aster | Streaming libjpeg-turbo decoder | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image_reader.h"
#include "vendor_memory.h"
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jpeglib.h>
#include <jerror.h>
#ifndef LIBJPEG_TURBO_VERSION_NUMBER
#error Aster requires libjpeg-turbo
#endif
typedef struct {
    struct jpeg_decompress_struct jpeg;
    struct jpeg_error_mgr errors;
    struct jpeg_source_mgr source;
    jmp_buf jump;
    AsterImageReader *reader;
    const unsigned char *orientation;
    unsigned char *applied;
    uint32_t *scanline;
    uint32_t max_dim;
    AsterStatus status;
    JOCTET buffer[4096];
} Decoder;
static void error_exit(j_common_ptr info)
{
    Decoder *d=(Decoder *)info;
    switch(info->err->msg_code){
    case JERR_OUT_OF_MEMORY: d->status=ASTER_NOMEM;break;
    case JERR_IMAGE_TOO_BIG: d->status=ASTER_LIMIT;break;
    default: d->status=ASTER_CORRUPT;break;
    }
    longjmp(d->jump,1);
}
static void message(j_common_ptr info,int level)
{
    if(level>=0)return;
    /* Unknown application metadata is advisory. Entropy or scan warnings
     * mean the decoder would conceal damage and return invented pixels. */
    if(info->err->msg_code==JWRN_JFIF_MAJOR || info->err->msg_code==JWRN_ADOBE_XFORM)return;
    error_exit(info);
}
static void no_op(j_decompress_ptr info){(void)info;}
static boolean fill(j_decompress_ptr info)
{
    Decoder *d=(Decoder *)info;
    size_t n=d->reader->read(d->reader->context,d->buffer,sizeof(d->buffer));
    if(!n)ERREXIT(info,JERR_INPUT_EOF);
    d->source.next_input_byte=d->buffer;
    d->source.bytes_in_buffer=n;
    return TRUE;
}
static void skip(j_decompress_ptr info,long count)
{
    if(count<=0)return;
    while((size_t)count>info->src->bytes_in_buffer){
        count-=(long)info->src->bytes_in_buffer;
        fill(info);
    }
    info->src->next_input_byte+=(size_t)count;
    info->src->bytes_in_buffer-=(size_t)count;
}
void aster_store_oriented_row(uint32_t *,const uint32_t *,unsigned,unsigned,unsigned,unsigned);
static void pick_dct_scale(struct jpeg_decompress_struct *j, uint32_t max_dim)
{
    if (!max_dim) return;
    unsigned longer = j->image_width > j->image_height ? j->image_width : j->image_height;
    if (longer <= max_dim) return;
    j->scale_denom = 8;
    j->scale_num = 8;
    for (unsigned num = 1; num <= 8; ++num) {
        j->scale_num = num;
        jpeg_calc_output_dimensions(j);
        unsigned out_longer = j->output_width > j->output_height ? j->output_width : j->output_height;
        if (out_longer >= max_dim) break;
    }
}
static AsterStatus rows(Decoder *d,AsterBitmap *b)
{
    struct jpeg_decompress_struct *j=&d->jpeg;
    jpeg_read_header(j,TRUE);
    if(j->data_precision!=8)return ASTER_CORRUPT;
    if(!j->image_width || !j->image_height)return ASTER_CORRUPT;
    if(j->image_width>INT_MAX/4 || (uint64_t)j->image_width*j->image_height>SIZE_MAX/4)return ASTER_LIMIT;
    bool cmyk=j->jpeg_color_space==JCS_CMYK || j->jpeg_color_space==JCS_YCCK;
    j->out_color_space=cmyk?JCS_CMYK:aster_image_little_endian()?JCS_EXT_BGRA:JCS_EXT_ARGB;
    unsigned nat_raw_w=j->image_width,nat_raw_h=j->image_height;
    pick_dct_scale(j,d->max_dim);
    jpeg_calc_output_dimensions(j);
    unsigned width=j->output_width,height=j->output_height;
    if(!width || !height)return ASTER_CORRUPT;
    unsigned o=*d->orientation;
    *d->applied=(unsigned char)o;
    b->width=o>=5?height:width;b->height=o>=5?width:height;
    b->natural_width=o>=5?nat_raw_h:nat_raw_w;
    b->natural_height=o>=5?nat_raw_w:nat_raw_h;
    b->downsampled=(b->width<b->natural_width || b->height<b->natural_height);
    if(!aster_bitmap_alloc_pixels(b,b->width,b->height,1u<<2,false))return ASTER_NOMEM;
    if(o>=5 && !(d->scanline=aster_vendor_malloc((size_t)width*4)))return ASTER_NOMEM;
    jpeg_start_decompress(j);
    while(j->output_scanline<height){
        unsigned y=j->output_scanline;
        uint32_t *target=o>=5?b->pixels:b->pixels+(size_t)(o==3 || o==4?height-1-y:y)*width;
        JSAMPROW row=(unsigned char *)(d->scanline?d->scanline:target);
        jpeg_read_scanlines(j,&row,1);
        if(cmyk)aster_cmyk_to_native(row,width,j->saw_Adobe_marker!=0);
        if(o==2 || o==3 || o>=5)aster_store_oriented_row(target,(const uint32_t *)row,width,height,y,o);
    }
    jpeg_finish_decompress(j);
    return ASTER_OK;
}
AsterStatus aster_jpeg_decode_scaled(AsterImageReader *reader,AsterBitmap *b,const unsigned char *orientation,unsigned char *applied,uint32_t max_dim)
{
    Decoder *d=aster_vendor_calloc(1,sizeof(*d));
    if(!d)return ASTER_NOMEM;
    d->orientation=orientation;d->applied=applied;d->max_dim=max_dim;
    d->reader=reader;d->jpeg.err=jpeg_std_error(&d->errors);
    d->errors.error_exit=error_exit;d->errors.emit_message=message;
    if(!setjmp(d->jump)){
        jpeg_create_decompress(&d->jpeg);
        d->source=(struct jpeg_source_mgr){.init_source=no_op,.fill_input_buffer=fill,
            .skip_input_data=skip,.resync_to_restart=jpeg_resync_to_restart,.term_source=no_op};
        d->jpeg.src=&d->source;
        d->status=rows(d,b);
    }
    jpeg_destroy_decompress(&d->jpeg);
    aster_vendor_free(d->scanline);
    AsterStatus status=d->status;aster_vendor_free(d);return status;
}
AsterStatus aster_jpeg_decode(AsterImageReader *reader,AsterBitmap *b,const unsigned char *orientation,unsigned char *applied)
{
    return aster_jpeg_decode_scaled(reader,b,orientation,applied,0);
}
/* Thread-safe raw JPEG decoder using libc malloc only (safe for aster_parallel_for workers). */
typedef struct {
    struct jpeg_decompress_struct jpeg;
    struct jpeg_error_mgr errors;
    jmp_buf jump;
    uint32_t *pixels;
    uint32_t *scanline;
    AsterStatus status;
} RawJpegDecoder;
static void raw_error_exit(j_common_ptr info)
{
    RawJpegDecoder *d=(RawJpegDecoder *)info;
    switch(info->err->msg_code){
    case JERR_OUT_OF_MEMORY: d->status=ASTER_NOMEM;break;
    case JERR_IMAGE_TOO_BIG: d->status=ASTER_LIMIT;break;
    default: d->status=ASTER_CORRUPT;break;
    }
    longjmp(d->jump,1);
}
static void raw_message(j_common_ptr info,int level)
{
    if(level>=0)return;
    if(info->err->msg_code==JWRN_JFIF_MAJOR || info->err->msg_code==JWRN_ADOBE_XFORM)return;
    raw_error_exit(info);
}
AsterStatus aster_jpeg_decode_mem_raw(const unsigned char *bytes,size_t length,unsigned char o,uint32_t max_dim,
                                      uint32_t **out_pixels,uint32_t *out_w,uint32_t *out_h,
                                      uint32_t *out_nat_w,uint32_t *out_nat_h,bool *out_downsampled)
{
    *out_pixels=NULL;*out_w=*out_h=*out_nat_w=*out_nat_h=0;*out_downsampled=false;
    RawJpegDecoder *d=(RawJpegDecoder *)calloc(1,sizeof(*d));
    if(!d)return ASTER_NOMEM;
    d->jpeg.err=jpeg_std_error(&d->errors);
    d->errors.error_exit=raw_error_exit;
    d->errors.emit_message=raw_message;
    d->status=ASTER_OK;
    if(!setjmp(d->jump)){
        jpeg_create_decompress(&d->jpeg);
        jpeg_mem_src(&d->jpeg,bytes,(unsigned long)length);
        jpeg_read_header(&d->jpeg,TRUE);
        if(d->jpeg.data_precision!=8 || !d->jpeg.image_width || !d->jpeg.image_height){
            d->status=ASTER_CORRUPT;
        }else if(d->jpeg.image_width>INT_MAX/4 || (uint64_t)d->jpeg.image_width*d->jpeg.image_height>SIZE_MAX/4){
            d->status=ASTER_LIMIT;
        }else{
            bool cmyk=d->jpeg.jpeg_color_space==JCS_CMYK || d->jpeg.jpeg_color_space==JCS_YCCK;
            d->jpeg.out_color_space=cmyk?JCS_CMYK:aster_image_little_endian()?JCS_EXT_BGRA:JCS_EXT_ARGB;
            unsigned nat_raw_w=d->jpeg.image_width,nat_raw_h=d->jpeg.image_height;
            pick_dct_scale(&d->jpeg,max_dim);
            jpeg_calc_output_dimensions(&d->jpeg);
            unsigned width=d->jpeg.output_width,height=d->jpeg.output_height;
            uint32_t bw=o>=5?height:width,bh=o>=5?width:height;
            uint32_t nw=o>=5?nat_raw_h:nat_raw_w,nh=o>=5?nat_raw_w:nat_raw_h;
            d->pixels=(uint32_t *)malloc((size_t)bw*(size_t)bh*4u);
            if(!d->pixels || (o>=5 && !(d->scanline=(uint32_t *)malloc((size_t)width*4u)))){
                d->status=ASTER_NOMEM;
            }else{
                jpeg_start_decompress(&d->jpeg);
                while(d->jpeg.output_scanline<height){
                    unsigned y=d->jpeg.output_scanline;
                    uint32_t *target=o>=5?d->pixels:d->pixels+(size_t)(o==3 || o==4?height-1-y:y)*width;
                    JSAMPROW row=(unsigned char *)(d->scanline?d->scanline:target);
                    jpeg_read_scanlines(&d->jpeg,&row,1);
                    if(cmyk)aster_cmyk_to_native(row,width,d->jpeg.saw_Adobe_marker!=0);
                    if(o==2 || o==3 || o>=5)aster_store_oriented_row(target,(const uint32_t *)row,width,height,y,o);
                }
                jpeg_finish_decompress(&d->jpeg);
                *out_w=bw;*out_h=bh;*out_nat_w=nw;*out_nat_h=nh;
                *out_downsampled=(bw<nw || bh<nh);
            }
        }
    }
    jpeg_destroy_decompress(&d->jpeg);
    free(d->scanline);
    AsterStatus st=d->status;
    if(st==ASTER_OK)*out_pixels=d->pixels;
    else free(d->pixels);
    free(d);
    return st;
}
