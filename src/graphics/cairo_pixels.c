/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "cairo_pixels.h"
#include "../canvas/pattern.h"
#include "internal.h"
#include <cairo.h>
#include <math.h>

static AsterStatus status(cairo_status_t s)
{return s==CAIRO_STATUS_SUCCESS?ASTER_OK:s==CAIRO_STATUS_NO_MEMORY?ASTER_NOMEM:ASTER_INVALID;}
static cairo_surface_t *tile_surface(AsterDrawTarget tile)
{
    return cairo_image_surface_create_for_data((unsigned char *)tile.pixels,CAIRO_FORMAT_ARGB32,
        (int)tile.width,(int)tile.height,(int)tile.stride_pixels*4);
}
/* The incoming white tile holds the backend's path/stroke coverage. Use a
 * repeating surface even for a finite axis: Canvas clips the geometric
 * pattern extent, while filtering at its edge samples the wrapped texels. */
AsterStatus aster_cairo_pattern_shader(AsterGraphics *g,const CanvasPattern *pattern,CanvasMatrix m,
                                     uint8_t alpha,bool smooth,AsterDrawTarget tile,uint32_t x,uint32_t y)
{
    g->scope.failed=false;
    AsterVendorScope *previous=aster_vendor_enter(&g->scope);
    AsterImageSize size=aster_bitmap_size(pattern->bitmap);
    AsterDrawTarget image={(uint32_t *)aster_bitmap_pixels(pattern->bitmap),size.width,size.height,size.width};
    cairo_surface_t *source=tile_surface(image),*target=tile_surface(tile);
    cairo_t *cr=cairo_create(target);
    cairo_pattern_t *paint=cairo_pattern_create_for_surface(source);
    double sx=size.width/pattern->width,sy=size.height/pattern->height;
    cairo_matrix_t logical={m.a,m.b,m.c,m.d,m.e+x*m.a+y*m.c,m.f+x*m.b+y*m.d};
    cairo_matrix_t texels={logical.xx*sx,logical.yx*sy,logical.xy*sx,logical.yy*sy,
                           logical.x0*sx,logical.y0*sy};
    cairo_pattern_set_matrix(paint,&texels);
    cairo_pattern_set_extend(paint,CAIRO_EXTEND_REPEAT);
    cairo_pattern_set_filter(paint,smooth?CAIRO_FILTER_BILINEAR:CAIRO_FILTER_NEAREST);
    bool finite=pattern->repeat!=(CANVAS_REPEAT_X|CANVAS_REPEAT_Y);
    if(finite || alpha<255){
        cairo_push_group(cr);cairo_save(cr);
        if(finite){
            cairo_matrix_t forward=logical;
            if(cairo_matrix_invert(&forward)==CAIRO_STATUS_SUCCESS){
                cairo_set_matrix(cr,&forward);
                double l,t,r,b;cairo_clip_extents(cr,&l,&t,&r,&b);
                if(!(pattern->repeat&CANVAS_REPEAT_X)){l=fmax(l,0);r=fmin(r,pattern->width);}
                if(!(pattern->repeat&CANVAS_REPEAT_Y)){t=fmax(t,0);b=fmin(b,pattern->height);}
                cairo_rectangle(cr,l,t,fmax(0,r-l),fmax(0,b-t));cairo_clip(cr);cairo_identity_matrix(cr);
            }else{cairo_new_path(cr);cairo_clip(cr);}
        }
        cairo_set_source(cr,paint);cairo_paint_with_alpha(cr,alpha/255.);
        cairo_restore(cr);cairo_pop_group_to_source(cr);
    }else cairo_set_source(cr,paint);
    cairo_set_operator(cr,CAIRO_OPERATOR_IN);cairo_paint(cr);cairo_surface_flush(target);
    AsterStatus result=status(cairo_status(cr));
    cairo_pattern_destroy(paint);cairo_destroy(cr);cairo_surface_destroy(target);cairo_surface_destroy(source);
    aster_vendor_leave(previous);return g->scope.failed?ASTER_NOMEM:result;
}
AsterStatus aster_cairo_composite_tile(AsterGraphics *g,const CanvasCompositeTile *tile)
{
    (void)g;
    static const cairo_operator_t operators[]={CAIRO_OPERATOR_OVER,CAIRO_OPERATOR_IN,CAIRO_OPERATOR_OUT,CAIRO_OPERATOR_ATOP,
        CAIRO_OPERATOR_DEST_OVER,CAIRO_OPERATOR_DEST_IN,CAIRO_OPERATOR_DEST_OUT,CAIRO_OPERATOR_DEST_ATOP,
        CAIRO_OPERATOR_ADD,CAIRO_OPERATOR_SOURCE,CAIRO_OPERATOR_XOR,CAIRO_OPERATOR_MULTIPLY,CAIRO_OPERATOR_SCREEN};
    cairo_surface_t *src=tile_surface(tile->src),*dst=tile_surface(tile->dst);
    cairo_t *cr=cairo_create(dst);
    AsterRect clip=tile->clip;
    bool masked=tile->mask || clip.x>0 || clip.y>0 || clip.x+clip.width<tile->dst.width || clip.y+clip.height<tile->dst.height;
    /* Clip coverage multiplies the completed Porter-Duff result, including
     * operators unbounded by source. Composite into a tile group first. */
    if(masked){
        cairo_push_group_with_content(cr,CAIRO_CONTENT_COLOR_ALPHA);
        cairo_set_source_surface(cr,dst,0,0);cairo_paint(cr);
    }
    cairo_set_source_surface(cr,src,0,0);cairo_set_operator(cr,operators[tile->op]);cairo_paint(cr);
    if(masked){
        cairo_pop_group_to_source(cr);cairo_set_operator(cr,CAIRO_OPERATOR_SOURCE);
        if(tile->mask){
            AsterDrawTarget coverage=tile->src;coverage.pixels=(uint32_t *)tile->mask;
            cairo_surface_t *mask=tile_surface(coverage);
            cairo_mask_surface(cr,mask,0,0);cairo_surface_destroy(mask);
        }else{
            cairo_rectangle(cr,clip.x,clip.y,clip.width,clip.height);cairo_fill(cr);
        }
    }
    if(tile->opaque){
        cairo_set_operator(cr,CAIRO_OPERATOR_DEST_OVER);
        cairo_set_source_rgb(cr,0,0,0);
        cairo_paint(cr);
    }
    cairo_surface_flush(dst);
    AsterStatus result=status(cairo_status(cr));
    cairo_destroy(cr);cairo_surface_destroy(src);cairo_surface_destroy(dst);
    return result;
}
