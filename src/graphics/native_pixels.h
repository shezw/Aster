/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_NATIVE_PIXELS_H
#define ASTER_NATIVE_PIXELS_H
#include "vendor_memory.h"
#include "aster/graphics.h"
typedef struct {
    AsterVendorScope scope,*saved;
    void *temporary,*previous;
    bool switched;
} AsterPixelScope;
AsterStatus aster_pixel_scope_open(AsterPixelScope *,Aster *);
AsterStatus aster_pixel_scope_borrow(AsterPixelScope *,Aster *);
AsterStatus aster_pixel_scope_close(AsterPixelScope *,AsterStatus);
typedef struct {const uint8_t *data;unsigned width,height;int stride;} AsterInkMask;
typedef struct {uint32_t *pixels;uint8_t *alpha;unsigned width,height;} AsterInkTarget;
void aster_pixel_ink_mask(const AsterInkTarget *,const AsterInkMask *,int,int,int,int,int,int,AsterColor);
void aster_pixel_ink_row(const uint8_t *,int,uint32_t *,uint8_t *,AsterColor);
uint32_t aster_pixel_reduce_argb(uint32_t *,unsigned);
void aster_pixel_accumulate(const uint32_t *,unsigned,double,double [4]);
uint32_t aster_pixel_bilinear(const uint32_t [4],float,float);
void aster_pixel_extract_alpha(uint32_t *,uint8_t *,size_t);
AsterStatus aster_pixel_shadow_tile(uint32_t *,int,int,uint8_t *,int,int,int,int,double,double,AsterColor);
void aster_pixel_tint_row(uint32_t *,int,uint8_t *,int,double,double,bool,AsterColor);
#endif
