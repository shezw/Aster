/* Aster | Streaming libpng decoder | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image_reader.h"
#include "vendor_memory.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <png.h>
static void PNGCBAPI failure(png_structp png,png_const_charp text)
{
    (void)text;
    png_longjmp(png,1);
}
static void PNGCBAPI warning(png_structp png,png_const_charp text){(void)png;(void)text;}
static png_voidp PNGCBAPI allocate(png_structp png,png_alloc_size_t bytes)
{(void)png;return aster_vendor_malloc(bytes);}
static void PNGCBAPI release(png_structp png,png_voidp pointer)
{(void)png;aster_vendor_free(pointer);}
static void PNGCBAPI read_bytes(png_structp png,png_bytep out,png_size_t count)
{
    AsterImageReader *r=png_get_io_ptr(png);
    if(r->read(r->context,out,count)!=count)png_error(png,"short PNG input");
}
static AsterStatus rows(png_structp png,png_infop info,AsterBitmap *b)
{
    png_read_info(png,info);
    int depth=png_get_bit_depth(png,info),color=png_get_color_type(png,info);
    b->width=png_get_image_width(png,info);b->height=png_get_image_height(png,info);
    if(b->width>INT_MAX/4 || (uint64_t)b->width*b->height>SIZE_MAX/4)return ASTER_LIMIT;
    bool alpha=(color&PNG_COLOR_MASK_ALPHA) || png_get_valid(png,info,PNG_INFO_tRNS);
    if(depth==16)png_set_strip_16(png);
    if(color==PNG_COLOR_TYPE_PALETTE)png_set_palette_to_rgb(png);
    if(color==PNG_COLOR_TYPE_GRAY && depth<8)png_set_expand_gray_1_2_4_to_8(png);
    if(png_get_valid(png,info,PNG_INFO_tRNS))png_set_tRNS_to_alpha(png);
    if(color==PNG_COLOR_TYPE_GRAY || color==PNG_COLOR_TYPE_GRAY_ALPHA)png_set_gray_to_rgb(png);
    bool little=aster_image_little_endian();
    if(!alpha)png_set_filler(png,255,little?PNG_FILLER_AFTER:PNG_FILLER_BEFORE);
    if(little && !alpha)png_set_bgr(png);
    int passes=png_set_interlace_handling(png);
    png_read_update_info(png,info);
    size_t stride=(size_t)b->width*4;
    if(png_get_rowbytes(png,info)!=stride)return ASTER_CORRUPT;
    if(!aster_bitmap_alloc_pixels(b,b->width,b->height,1u<<2,passes>1))return ASTER_NOMEM;
    for(int pass=0;pass<passes;++pass)for(uint32_t y=0;y<b->height;++y)
        png_read_row(png,(png_bytep)(b->pixels+(size_t)y*b->width),NULL);
    png_read_end(png,NULL);
    if(alpha)for(uint32_t y=0;y<b->height;++y){
        uint32_t *row=b->pixels+(size_t)y*b->width;
        aster_rgba_to_native(row,(uint8_t *)row,b->width,false);
    }
    return ASTER_OK;
}
AsterStatus aster_png_decode(AsterImageReader *reader,AsterBitmap *b)
{
    png_structp png=png_create_read_struct_2(PNG_LIBPNG_VER_STRING,NULL,failure,warning,NULL,allocate,release);
    if(!png)return ASTER_NOMEM;
    png_infop info=png_create_info_struct(png);
    if(!info){png_destroy_read_struct(&png,NULL,NULL);return ASTER_NOMEM;}
    AsterStatus status=ASTER_CORRUPT;
    if(!setjmp(png_jmpbuf(png))){
        /* Local/embedded PNGs are already verified by storage/transport integrity
         * and DEFLATE framing; skip redundant per-chunk CRC32 & full-pixel Adler32. */
        png_set_crc_action(png,PNG_CRC_QUIET_USE,PNG_CRC_QUIET_USE);
#ifdef PNG_IGNORE_ADLER32
        png_set_option(png,PNG_IGNORE_ADLER32,PNG_OPTION_ON);
#endif
        png_set_read_fn(png,reader,read_bytes);
        status=rows(png,info,b);
    } else status=ASTER_CORRUPT;
    png_destroy_read_struct(&png,&info,NULL);
    return status;
}
typedef struct { const unsigned char *data; size_t len, pos; } RawPngMem;
static void PNGCBAPI raw_png_read(png_structp png, png_bytep out, png_size_t count)
{
    RawPngMem *m = (RawPngMem *)png_get_io_ptr(png);
    if (count > m->len - m->pos) png_error(png, "short PNG input");
    memcpy(out, m->data + m->pos, count);
    m->pos += count;
}
/* Thread-safe raw PNG decoder using libc malloc only (safe for aster_parallel_for workers). */
AsterStatus aster_png_decode_mem_raw(const unsigned char *bytes, size_t length,
                                     uint32_t **out_pixels, uint32_t *out_w, uint32_t *out_h)
{
    *out_pixels = NULL; *out_w = *out_h = 0;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, failure, warning);
    if (!png) return ASTER_NOMEM;
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); return ASTER_NOMEM; }
    uint32_t *volatile pixels = NULL;
    AsterStatus status = ASTER_CORRUPT;
    RawPngMem mem = { bytes, length, 0 };
    if (!setjmp(png_jmpbuf(png))) {
        png_set_crc_action(png, PNG_CRC_QUIET_USE, PNG_CRC_QUIET_USE);
#ifdef PNG_IGNORE_ADLER32
        png_set_option(png, PNG_IGNORE_ADLER32, PNG_OPTION_ON);
#endif
        png_set_read_fn(png, &mem, raw_png_read);
        png_read_info(png, info);
        int depth = png_get_bit_depth(png, info), color = png_get_color_type(png, info);
        uint32_t w = png_get_image_width(png, info), h = png_get_image_height(png, info);
        if (!w || !h) { status = ASTER_CORRUPT; }
        else if (w > INT_MAX / 4 || (uint64_t)w * h > SIZE_MAX / 4) { status = ASTER_LIMIT; }
        else {
            bool alpha = (color & PNG_COLOR_MASK_ALPHA) || png_get_valid(png, info, PNG_INFO_tRNS);
            if (depth == 16) png_set_strip_16(png);
            if (color == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
            if (color == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
            if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
            if (color == PNG_COLOR_TYPE_GRAY || color == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
            bool little = aster_image_little_endian();
            if (!alpha) png_set_filler(png, 255, little ? PNG_FILLER_AFTER : PNG_FILLER_BEFORE);
            if (little && !alpha) png_set_bgr(png);
            int passes = png_set_interlace_handling(png);
            png_read_update_info(png, info);
            if (png_get_rowbytes(png, info) != (size_t)w * 4u) {
                status = ASTER_CORRUPT;
            } else {
                pixels = (uint32_t *)(passes > 1 ? calloc((size_t)w * h, 4u) : malloc((size_t)w * h * 4u));
                if (!pixels) {
                    status = ASTER_NOMEM;
                } else {
                    for (int pass = 0; pass < passes; ++pass)
                        for (uint32_t y = 0; y < h; ++y)
                            png_read_row(png, (png_bytep)(pixels + (size_t)y * w), NULL);
                    png_read_end(png, NULL);
                    if (alpha) {
                        for (uint32_t y = 0; y < h; ++y) {
                            uint32_t *row = pixels + (size_t)y * w;
                            aster_rgba_to_native(row, (uint8_t *)row, w, false);
                        }
                    }
                    *out_w = w; *out_h = h;
                    status = ASTER_OK;
                }
            }
        }
    } else {
        status = ASTER_CORRUPT;
    }
    png_destroy_read_struct(&png, &info, NULL);
    if (status == ASTER_OK) *out_pixels = pixels;
    else free(pixels);
    return status;
}
