/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "svg_bytecode.inc"
#include "../svg/query.h"
#include <math.h>
unsigned script_svg_prototype(const AsterNode *node)
{
    if(!node || node->type!=ASTER_NODE_ELEMENT || node->ns!=ASTER_NS_SVG)return 0;
    const char *name=html_string(&node->name);
    if(!strcmp(name,"svg"))return SCRIPT_SVG_ROOT;
    static const char *const geometry[]={"path","rect","circle","ellipse","line","polyline","polygon"};
    for(size_t i=0;i<sizeof(geometry)/sizeof(*geometry);++i)if(!strcmp(name,geometry[i]))return SCRIPT_SVG_GEOMETRY;
    static const char *const graphics[]={"g","a","defs","symbol","text","tspan","textPath","image","foreignObject","use"};
    for(size_t i=0;i<sizeof(graphics)/sizeof(*graphics);++i)if(!strcmp(name,graphics[i]))return SCRIPT_SVG_GRAPHICS;
    return 5;
}
static int point_dictionary(JSContext *ctx,JSValueConst value,double out[2])
{
    out[0]=out[1]=0;
    if(JS_IsUndefined(value) || JS_IsNull(value))return 0;
    if(!JS_IsObject(value)){JS_ThrowTypeError(ctx,"DOMPointInit object required");return -1;}
    /* Web IDL dictionary members are read in lexicographic order. Even unused
     * z/w must be converted: getters, exceptions and side effects are observable. */
    const char *names[]={"w","x","y","z"};
    for(unsigned i=0;i<4;++i){JSValue member=JS_GetPropertyStr(ctx,value,names[i]);
        if(JS_IsException(member))return -1;
        double number=i==0?1:0;int error=JS_IsUndefined(member)?0:JS_ToFloat64(ctx,&number,member);JS_FreeValue(ctx,member);
        if(error<0)return -1;if(i==1 || i==2)out[i-1]=number;
    }
    return 0;
}
static JSValue query(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;if(argc<2)return JS_ThrowTypeError(ctx,"SVG receiver required");
    AsterNode *node=script_node(ctx,argv[0]);if(!node)return JS_EXCEPTION;
    int32_t mode;if(JS_ToInt32(ctx,&mode,argv[1])<0)return JS_EXCEPTION;
    unsigned kind=script_svg_prototype(node);
    if(kind<SCRIPT_SVG_GRAPHICS || (mode==1 && kind!=SCRIPT_SVG_ROOT) || (mode>=4 && kind!=SCRIPT_SVG_GEOMETRY))return JS_ThrowTypeError(ctx,"Illegal SVG receiver");
    if(mode==1)return JS_UNDEFINED; /* Root factory receiver check; no layout. */
    if(mode<0 || mode>5)return JS_ThrowTypeError(ctx,"Invalid SVG query");
    unsigned operation=mode?(unsigned)mode-1:0,count=mode?6:4;
    double values[6]={0};
    if(mode>=4){if(point_dictionary(ctx,argc>2?argv[2]:JS_UNDEFINED,values)<0)return JS_EXCEPTION;
        if(!isfinite(values[0]) || !isfinite(values[1]))return JS_FALSE;}
    AsterDocument *d=node->document;
    AsterStatus status=d->view_svg_query?d->view_svg_query(d->view,node,operation,values):svg_document_query(node,operation,values);
    if(mode>=4){
        if(status==ASTER_NOT_FOUND)return script_dom_error(ctx,"InvalidStateError","SVG geometry cannot be resolved");
        return status==ASTER_OK?JS_NewBool(ctx,values[0]!=0):script_status(ctx,status);
    }
    if(mode && status==ASTER_NOT_FOUND)return JS_NULL;
    if(status!=ASTER_OK && status!=ASTER_NOT_FOUND)return script_status(ctx,status);
    JSValue result=JS_NewArray(ctx);if(JS_IsException(result))return result;
    for(uint32_t i=0;i<count;++i)if(JS_DefinePropertyValueUint32(ctx,result,i,JS_NewFloat64(ctx,values[i]),JS_PROP_C_W_E)<0){
        JS_FreeValue(ctx,result);return JS_EXCEPTION;}
    return result;
}
int script_svg_init(AsterScript *s)
{
    JSContext *ctx=s->context;JSValue native=JS_NewCFunction(ctx,query,"svgQuery",2);
    JSValue init=JS_IsException(native)?JS_EXCEPTION:script_eval_builtin(ctx,svg_bytecode,sizeof(svg_bytecode));
    JSValue result=JS_IsException(init)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,1,&native);
    int error=JS_IsException(result)?-1:0;JS_FreeValue(ctx,result);JS_FreeValue(ctx,init);JS_FreeValue(ctx,native);return error;
}
