/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../canvas/pattern.h"
#include "../dom/canvas.h"
#include "../dom/image.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/image_style.h"
#endif
#include <math.h>
static JSClassID pattern_class;
static void finalized(JSRuntime *runtime,JSValue value)
{(void)runtime;canvas_pattern_release(JS_GetOpaque(value,pattern_class));}
CanvasPattern *script_canvas_pattern(JSValueConst value){return JS_GetOpaque(value,pattern_class);}
static JSValue create(JSContext *ctx,AsterNode *canvas,AsterNode *source,const char *repetition,size_t length)
{
    bool is_canvas=dom_is(source,"canvas");double width=0,height=0;AsterBitmap *bitmap=NULL;AsterStatus status=ASTER_OK;
#if SVG_ENABLE && XML_ENABLE
    AsterDocument *vector=NULL;
#endif
    if(is_canvas){
        width=dom_canvas_dimension(source,false);height=dom_canvas_dimension(source,true);
        if(!width || !height)return script_dom_error(ctx,"InvalidStateError","Source Canvas has a zero dimension");
    }else{
        if(dom_image_broken(source))return script_dom_error(ctx,"InvalidStateError","Image loading failed");
        if(!dom_image_has_content(source))return JS_NULL;
        bitmap=dom_image_ensure_resolution(source,UINT32_MAX,UINT32_MAX);AsterImageSize size=aster_bitmap_size(bitmap);width=size.width;height=size.height;
#if SVG_ENABLE && XML_ENABLE
        vector=dom_image_vector(source);
        if(vector){CanvasPaintInfo info=canvas_paint_info(canvas->canvas);status=svg_image_concrete_size(vector,info.width,info.height,&width,&height);}
#endif
        if(status!=ASTER_OK)return script_status(ctx,status);if(!width || !height)return JS_NULL;
    }
    unsigned repeat;
    if(!length || (length==6 && !memcmp(repetition,"repeat",6)))repeat=3;
    else if(length==8 && !memcmp(repetition,"repeat-x",8))repeat=1;else if(length==8 && !memcmp(repetition,"repeat-y",8))repeat=2;else if(length==9 && !memcmp(repetition,"no-repeat",9))repeat=0;
    else return script_dom_error(ctx,"SyntaxError","Invalid repetition mode");
    bool owned=false;
    if(is_canvas && source->canvas && !canvas_paint_info(source->canvas).lost){status=canvas_paint_snapshot(source->canvas,&bitmap);owned=true;}
#if SVG_ENABLE && XML_ENABLE
    if(vector){
        if(!isfinite(width)||!isfinite(height)||ceil(width)>INT32_MAX/4||ceil(height)>INT32_MAX)return script_status(ctx,ASTER_LIMIT);
        CanvasPaint *tile=NULL;status=canvas_paint_create(canvas->document->owner,(uint32_t)ceil(width),(uint32_t)ceil(height),&tile);
        if(status==ASTER_OK){CanvasPaintState state=canvas_paint_state(tile);state.transform=(CanvasMatrix){ceil(width)/width,0,0,ceil(height)/height,0,0};status=canvas_paint_set_state(tile,&state);}
        CanvasImageRect rect={0,0,width,height,0,0,width,height};
        if(status==ASTER_OK)status=canvas_paint_vector(tile,vector,width,height,&rect);
        if(status==ASTER_OK){status=canvas_paint_snapshot(tile,&bitmap);owned=true;}canvas_paint_destroy(tile);
    }
#endif
    CanvasPattern *p=NULL;if(status==ASTER_OK)status=canvas_pattern_create(canvas->document->owner,bitmap,width,height,repeat,&p);
    if(owned)aster_bitmap_release(bitmap);if(status!=ASTER_OK)return script_status(ctx,status);
    JSValue result=JS_NewObjectClass(ctx,pattern_class);if(JS_IsException(result)){canvas_pattern_release(p);return result;}JS_SetOpaque(result,p);return result;
}
static JSValue access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;int32_t op;if(!argc || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    if(op==0 && argc>=4){
        AsterNode *canvas=script_node(ctx,argv[1]);if(!canvas)return JS_EXCEPTION;
        AsterNode *source=script_node(ctx,argv[2]);if(!source)return JS_EXCEPTION;
        if(!dom_is(canvas,"canvas") || (!dom_is(source,"canvas") && !dom_is(source,"img")) || canvas->document->owner!=source->document->owner)return JS_ThrowTypeError(ctx,"Invalid pattern source");
        size_t length;const char *repetition=JS_ToCStringLen(ctx,&length,argv[3]);if(!repetition)return JS_EXCEPTION;
        JSValue result=create(ctx,canvas,source,repetition,length);JS_FreeCString(ctx,repetition);return result;
    }
    if(op==1 && argc>=8){
        CanvasPattern *p=JS_GetOpaque2(ctx,argv[1],pattern_class);if(!p)return JS_EXCEPTION;
        double v[6];bool finite=true;for(unsigned i=0;i<6;++i){if(JS_ToFloat64(ctx,&v[i],argv[i+2])<0)return JS_EXCEPTION;finite=finite&&isfinite(v[i]);}
        return finite?script_status(ctx,canvas_pattern_transform(p,(CanvasMatrix){v[0],v[1],v[2],v[3],v[4],v[5]})):JS_UNDEFINED;
    }
    return JS_ThrowTypeError(ctx,"Invalid pattern operation");
}
JSValue script_canvas_patterns_init(AsterScript *s)
{
    JS_NewClassID(&pattern_class);JSClassDef cls={.class_name="AsterCanvasPattern",.finalizer=finalized};
    if(script_ensure_class(s->runtime,pattern_class,&cls)<0)return JS_EXCEPTION;
    return JS_NewCFunction(s->context,access,"patternAccess",1);
}
