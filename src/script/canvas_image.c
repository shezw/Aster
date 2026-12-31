/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/canvas.h"
#include "../dom/image.h"
#include "../canvas/image.h"
#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
#include "../3d/web3d_internal.h"
#endif
#if SVG_ENABLE && XML_ENABLE
#include "../svg/image_style.h"
#endif
#include <math.h>
JSValue script_canvas_draw_image(JSContext *ctx,AsterNode *canvas,int argc,JSValueConst *argv)
{
    if(!argc)return JS_ThrowTypeError(ctx,"Image source required");
    AsterNode *source=NULL;
    bool is_canvas=false,is_ib=false,release_bitmap=false;
    AsterBitmap *bitmap=NULL;
#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
    if(script_is_image_bitmap(ctx,argv[0],&bitmap)){
        is_ib=true;
    }else
#endif
    {
        source=script_node(ctx,argv[0]);if(!source)return JS_EXCEPTION;
        is_canvas=dom_is(source,"canvas");
        if((!is_canvas && !dom_is(source,"img")) || source->document->owner!=canvas->document->owner)
            return JS_ThrowTypeError(ctx,"Expected an HTMLImageElement or HTMLCanvasElement");
    }
    /* JS first calls this brand check, then converts all numeric arguments. */
    if(argc==1)return JS_UNDEFINED;
    if(argc!=3 && argc!=5 && argc!=9)return JS_ThrowTypeError(ctx,"Expected 3, 5 or 9 arguments");
    double v[8];bool finite=true;
    for(int i=1;i<argc;++i){if(JS_ToFloat64(ctx,&v[i-1],argv[i])<0)return JS_EXCEPTION;finite=finite&&isfinite(v[i-1]);}
    if(!finite)return JS_UNDEFINED;
    CanvasPaint *paint=canvas->canvas;CanvasPaintInfo info=canvas_paint_info(paint);
    if(info.lost)return JS_UNDEFINED;
    double width=0,height=0;AsterStatus status=ASTER_OK;
#if SVG_ENABLE && XML_ENABLE
    AsterDocument *vector=NULL;
#endif
    if(is_ib){
        if(!bitmap)return script_dom_error(ctx,"InvalidStateError","ImageBitmap is detached");
        AsterImageSize size=aster_bitmap_size(bitmap);width=size.width;height=size.height;
        if(!width || !height)return JS_UNDEFINED;
    }else if(is_canvas){
        width=dom_canvas_dimension(source,false);height=dom_canvas_dimension(source,true);
        if(!width || !height)return script_dom_error(ctx,"InvalidStateError","Source Canvas has a zero dimension");
    }else{
        if(dom_image_broken(source))return script_dom_error(ctx,"InvalidStateError","Image loading failed");
        if(!dom_image_has_content(source))return JS_UNDEFINED;
        bitmap=dom_image_ensure_resolution(source,UINT32_MAX,UINT32_MAX);AsterImageSize size=aster_bitmap_size(bitmap);width=size.width;height=size.height;
#if SVG_ENABLE && XML_ENABLE
        vector=dom_image_vector(source);
        if(vector)status=svg_image_concrete_size(vector,info.width,info.height,&width,&height);
#endif
        if(status!=ASTER_OK)return script_status(ctx,status);
        if(!width || !height)return JS_UNDEFINED;
    }
    CanvasImageRect rect={0,0,width,height,v[0],v[1],width,height};
    if(argc==3 && !is_canvas && !is_ib){
        rect.dw=dom_image_css_length(source,width);rect.dh=dom_image_css_length(source,height);
    }else if(argc==5){rect.dw=v[2];rect.dh=v[3];}
    else if(argc==9)rect=(CanvasImageRect){v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7]};
    if(!rect.sw || !rect.sh || !rect.dw || !rect.dh)return JS_UNDEFINED;
    if(is_canvas){
        if(dom_canvas_any_lost(source))return JS_UNDEFINED;
        if(source->canvas){
            status=canvas_paint_snapshot(source->canvas,&bitmap);
            release_bitmap=(bitmap!=NULL);
        }else if(dom_canvas_has_any_context(source)){
            status=dom_canvas_any_snapshot(source,false,&bitmap);
            release_bitmap=(bitmap!=NULL);
        }
        if(status!=ASTER_OK)return script_status(ctx,status);
    }
#if SVG_ENABLE && XML_ENABLE
    if(vector)status=canvas_paint_vector(paint,vector,width,height,&rect);
    else
#endif
    if(bitmap)status=canvas_paint_image_rect(paint,bitmap,&rect);
    else {CanvasImageMapping mapped;status=canvas_image_mapping(width,height,&rect,canvas_paint_state(paint).transform,&mapped);
        if(status==ASTER_OK&&mapped.visible)status=canvas_paint_empty_source(paint);}
    if(bitmap
#if SVG_ENABLE && XML_ENABLE
       || vector
#endif
       || canvas_paint_info(paint).revision!=info.revision)dom_canvas_changed(canvas);
    if(release_bitmap)aster_bitmap_release(bitmap);
    return script_status(ctx,status);
}
