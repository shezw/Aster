/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/canvas.h"
#include "../canvas/text.h"
#include "../css/font_shorthand.h"
#include <math.h>
JSValue script_canvas_text_state(JSContext *ctx,AsterNode *node,int argc,JSValueConst *argv)
{
    int32_t key;if(!argc || JS_ToInt32(ctx,&key,argv[0])<0)return JS_EXCEPTION;
    CanvasPaintState state=canvas_paint_state(node->canvas);
    if(argc==1){
        if(key==0)return state.font?JS_NewStringLen(ctx,state.font->name,state.font->length):JS_NewString(ctx,"10px sans-serif");
        if(key==1)return JS_NewInt32(ctx,state.text_align);
        if(key==2)return JS_NewInt32(ctx,state.text_baseline);
        if(key==3)return JS_NewInt32(ctx,state.text_direction);
        return JS_ThrowTypeError(ctx,"Invalid text state key");
    }
    if(canvas_paint_info(node->canvas).lost)return JS_UNDEFINED;
    AsterStatus status=ASTER_OK;CanvasFont *font=NULL;
    if(!key){size_t length;const char *name=JS_ToCStringLen(ctx,&length,argv[1]);if(!name)return JS_EXCEPTION;
        /* The canonical string contains absolute px size and resolved weight.
         * Only exact canonical reassignment can bypass relative-unit parsing. */
        if(state.font && length==state.font->length && !memcmp(name,state.font->name,length)){JS_FreeCString(ctx,name);return JS_UNDEFINED;}
        status=css_canvas_font_node(node,(AsterStringView){name,length},&font);JS_FreeCString(ctx,name);
        if(status==ASTER_INVALID)return JS_UNDEFINED;if(status!=ASTER_OK)return script_status(ctx,status);state.font=font;
    }else{
        int32_t value;if(JS_ToInt32(ctx,&value,argv[1])<0)return JS_EXCEPTION;
        if(key==1)state.text_align=(CanvasTextAlign)value;
        else if(key==2)state.text_baseline=(CanvasTextBaseline)value;
        else if(key==3)state.text_direction=(CanvasTextDirection)value;
        else return JS_ThrowTypeError(ctx,"Invalid text state key");
    }
    status=canvas_paint_set_state(node->canvas,&state);canvas_font_release(font);return script_status(ctx,status);
}
JSValue script_canvas_text(JSContext *ctx,AsterNode *node,int op,int argc,JSValueConst *argv)
{
    bool measure=op==22;if(argc<(measure?1:3))return JS_ThrowTypeError(ctx,"Text and coordinates required");
    CanvasTextRequest request={.measure=measure,.stroke=op==24,.max_width=INFINITY};
    request.text=JS_ToCStringLen(ctx,&request.length,argv[0]);if(!request.text)return JS_EXCEPTION;
    if(!measure && (JS_ToFloat64(ctx,&request.x,argv[1])<0 || JS_ToFloat64(ctx,&request.y,argv[2])<0 ||
        (argc>3 && JS_ToFloat64(ctx,&request.max_width,argv[3])<0))){JS_FreeCString(ctx,request.text);return JS_EXCEPTION;}
    if(!measure && (!isfinite(request.x) || !isfinite(request.y) || (argc>3 && !isfinite(request.max_width)) || request.max_width<=0)){
        JS_FreeCString(ctx,request.text);return JS_UNDEFINED;}
    AsterDocument *doc=node->document;CanvasTextMetrics metrics={0};AsterStatus status=ASTER_OK;
    if(!canvas_paint_info(node->canvas).lost)status=doc->view_canvas_text?doc->view_canvas_text(doc->view,node,&request,&metrics):ASTER_UNSUPPORTED;
    JS_FreeCString(ctx,request.text);if(status!=ASTER_OK)return script_status(ctx,status);
    if(!measure){dom_canvas_changed(node);return JS_UNDEFINED;}
    JSValue result=JS_NewArray(ctx);if(JS_IsException(result))return result;
    for(unsigned i=0;i<CANVAS_TEXT_METRIC_COUNT;++i)if(JS_DefinePropertyValueUint32(ctx,result,i,JS_NewFloat64(ctx,metrics.values[i]),JS_PROP_C_W_E)<0){JS_FreeValue(ctx,result);return JS_EXCEPTION;}
    return result;
}
