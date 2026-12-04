/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "bitmap_internal.h"
#include <png.h>
#include <string.h>
#include <limits.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif
#include <cairo_rows.inc>
typedef uint8_t UINT8;
typedef uint32_t UINT32;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
#define WORDS_BIGENDIAN
#endif
#include <ImagingUtils.h>
#include <cmyk.inc>

void aster_rgba_to_native(uint32_t *dst,const uint8_t *src,unsigned width,bool opaque)
{
#if (defined(__ARM_NEON) || defined(__ARM_NEON__)) && (!defined(__BYTE_ORDER__) || __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__)
    unsigned i=0;
    uint8_t *out=(uint8_t *)dst;
    if(opaque){
        uint8x8_t v255=vdup_n_u8(255);
        for(;i+8<=width;i+=8){
            uint8x8x4_t px=vld4_u8(src+(size_t)i*4);
            uint8x8x4_t res={{px.val[2],px.val[1],px.val[0],v255}};
            vst4_u8(out+(size_t)i*4,res);
        }
    }else{
        uint16x8_t v80=vdupq_n_u16(0x80);
        for(;i+8<=width;i+=8){
            uint8x8x4_t px=vld4_u8(src+(size_t)i*4);
            uint8x8_t a=px.val[3];
            uint16x8_t tr=vaddq_u16(vmull_u8(px.val[0],a),v80);
            uint16x8_t tg=vaddq_u16(vmull_u8(px.val[1],a),v80);
            uint16x8_t tb=vaddq_u16(vmull_u8(px.val[2],a),v80);
            uint8x8_t r=vshrn_n_u16(vaddq_u16(tr,vshrq_n_u16(tr,8)),8);
            uint8x8_t g=vshrn_n_u16(vaddq_u16(tg,vshrq_n_u16(tg,8)),8);
            uint8x8_t b=vshrn_n_u16(vaddq_u16(tb,vshrq_n_u16(tb,8)),8);
            uint8x8x4_t res={{b,g,r,a}};
            vst4_u8(out+(size_t)i*4,res);
        }
    }
    if(i<width){
        unsigned rem=width-i;
        png_row_info row={.rowbytes=(size_t)rem*4};
        if((const void *)(src+(size_t)i*4)!=dst+i)memcpy(dst+i,src+(size_t)i*4,row.rowbytes);
        if(opaque)convert_bytes_to_data(NULL,&row,(png_bytep)(dst+i));
        else premultiply_data(NULL,&row,(png_bytep)(dst+i));
    }
#else
    png_row_info row={.rowbytes=(size_t)width*4};
    if((const void *)src!=dst)memcpy(dst,src,row.rowbytes);
    if(opaque)convert_bytes_to_data(NULL,&row,(png_bytep)dst);
    else premultiply_data(NULL,&row,(png_bytep)dst);
#endif
}
void aster_native_to_rgba(uint8_t *dst,const uint32_t *src,unsigned width)
{
    png_row_info row={.rowbytes=(size_t)width*4};
    memcpy(dst,src,row.rowbytes);
    unpremultiply_data(NULL,&row,dst);
}
void aster_cmyk_to_native(uint8_t *row,unsigned width,bool inverted)
{
    if(inverted)unpackCMYKI(row,row,(int)width);
    cmyk2rgb(row,row,(int)width);
    aster_rgba_to_native((uint32_t *)row,row,width,true);
}
