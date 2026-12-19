/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../canvas/path.h"
#include <math.h>
static JSClassID path_class;
static void finalized(JSRuntime *runtime,JSValue value)
{
    (void)runtime;CanvasPath *p=JS_GetOpaque(value,path_class);if(!p)return;
    Aster *owner=p->owner;canvas_path_dispose(p);aster_free(owner,p);
}
CanvasPath *script_canvas_path(JSContext *ctx,JSValueConst value)
{return JS_GetOpaque2(ctx,value,path_class);}
JSValue script_canvas_path_build(JSContext *ctx,CanvasPath *path,CanvasPaint *paint,int argc,JSValueConst *argv)
{
    int32_t action;static const unsigned arity[]={0,0,2,2,4,6,4,8,5,12};
    if(argc<1)return JS_ThrowTypeError(ctx,"Path operation required");
    if(JS_ToInt32(ctx,&action,argv[0])<0)return JS_EXCEPTION;
    if((unsigned)action>=sizeof(arity)/sizeof(*arity) || argc<(int)arity[action]+1)return JS_ThrowTypeError(ctx,"Invalid path operation");
    double values[12]={0};bool finite=true;
    for(unsigned i=0;i<arity[action];++i){if(JS_ToFloat64(ctx,&values[i],argv[i+1])<0)return JS_EXCEPTION;finite=finite&&isfinite(values[i]);}
    if(!finite)return JS_UNDEFINED;
    AsterStatus status=path?canvas_path_build(path,CANVAS_MATRIX_IDENTITY,(CanvasPathOperation)action,values):canvas_paint_build(paint,(CanvasPathOperation)action,values);
    if(status==ASTER_INVALID && (action==CANVAS_PATH_ELLIPSE || action==CANVAS_PATH_ARC_TO))return script_dom_error(ctx,"IndexSizeError","Negative radius");
    if(status==ASTER_INVALID && action==CANVAS_PATH_ROUND_RECT)return JS_ThrowRangeError(ctx,"Negative radius");
    return script_status(ctx,status);
}
static JSValue access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;int32_t op;if(!argc)return JS_ThrowTypeError(ctx,"Path operation required");
    if(JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    Aster *owner=script_context(ctx)->owner;
    if(op==0){
        CanvasPath *p=aster_allocate(owner,sizeof(*p));if(!p)return JS_ThrowOutOfMemory(ctx);*p=(CanvasPath){.owner=owner};
        AsterStatus status=ASTER_OK;
        if(argc>1 && !JS_IsUndefined(argv[1])){
            CanvasPath *source=JS_GetOpaque(argv[1],path_class);
            if(source)status=canvas_path_add(p,source,CANVAS_MATRIX_IDENTITY,false);
            else{size_t length;const char *text=JS_ToCStringLen(ctx,&length,argv[1]);
                if(!text){aster_free(owner,p);return JS_EXCEPTION;}
                status=canvas_path_parse(p,text,length);JS_FreeCString(ctx,text);}
        }
        if(status!=ASTER_OK){canvas_path_dispose(p);aster_free(owner,p);return script_status(ctx,status);}
        JSValue object=JS_NewObjectClass(ctx,path_class);
        if(JS_IsException(object)){canvas_path_dispose(p);aster_free(owner,p);return object;}
        JS_SetOpaque(object,p);return object;
    }
    if(argc<2)return JS_ThrowTypeError(ctx,"Path receiver required");
    CanvasPath *p=script_canvas_path(ctx,argv[1]);if(!p)return JS_EXCEPTION;
    if(op==1)return script_canvas_path_build(ctx,p,NULL,argc-2,argv+2);
    if(op==3)return JS_NewBool(ctx,!p->count);
    if(op==2){
        if(argc<9)return JS_ThrowTypeError(ctx,"Path and matrix required");
        CanvasPath *source=script_canvas_path(ctx,argv[2]);if(!source)return JS_EXCEPTION;
        double v[6];bool finite=true;for(unsigned i=0;i<6;++i){if(JS_ToFloat64(ctx,&v[i],argv[i+3])<0)return JS_EXCEPTION;finite=finite&&isfinite(v[i]);}
        if(!finite)return JS_UNDEFINED;
        return script_status(ctx,canvas_path_add(p,source,(CanvasMatrix){v[0],v[1],v[2],v[3],v[4],v[5]},true));
    }
    return JS_ThrowTypeError(ctx,"Unknown path operation");
}
JSValue script_canvas_paths_init(AsterScript *s)
{
    JS_NewClassID(&path_class);JSClassDef cls={.class_name="AsterCanvasPath",.finalizer=finalized};
    if(script_ensure_class(s->runtime,path_class,&cls)<0)return JS_EXCEPTION;
    return JS_NewCFunction(s->context,access,"pathAccess",1);
}
