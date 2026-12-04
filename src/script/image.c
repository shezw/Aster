/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include <inttypes.h>
#include "script_internal.h"
#include "image.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/image_style.h"
#endif
#include <stdio.h>
#include <math.h>
/* The getter/setter algorithm is shared, but its WebIDL receiver is specific
 * to the interface that installed the property. */
enum { SRCSET=8,SIZES,MEDIA,MIME_TYPE,INPUT_PROPERTY=0x10,SOURCE_PROPERTY=0x20 };
static const char *const text_names[]={"src","alt",NULL,NULL,NULL,NULL,"width","height","srcset","sizes","media","type"};
static AsterNode *receiver(JSContext *ctx,JSValueConst self,int property)
{
    AsterNode *n=script_node(ctx,self);
    if(n && dom_is(n,property & INPUT_PROPERTY ? "input" : property & SOURCE_PROPERTY ? "source" : "img"))return n;
    if(n)JS_ThrowTypeError(ctx,"Illegal image property receiver");
    return NULL;
}
static uint32_t dimension(AsterNode *n,const char *name,bool *present)
{
    AsterStringView value=dom_control_attr(n,name,present);size_t i=0;uint64_t number=0;
    while(i<value.length && html_space((unsigned char)value.data[i]))++i;
    if(i<value.length && value.data[i]=='+')++i;
    while(i<value.length && value.data[i]>='0' && value.data[i]<='9'){
        number=number*10+(unsigned)(value.data[i++]-'0');if(number>UINT32_MAX)return 0;
    }
    return (uint32_t)number;
}
static JSValue get(JSContext *ctx,JSValueConst self,int property)
{
    AsterNode *n=receiver(ctx,self,property);if(!n)return JS_EXCEPTION;
    bool source=(property & SOURCE_PROPERTY)!=0;
    property &= ~(INPUT_PROPERTY|SOURCE_PROPERTY);
    if(source && (property==6 || property==7))return JS_NewUint32(ctx,dimension(n,text_names[property],NULL));
    if(property>=SRCSET){AsterStringView text=dom_control_attr(n,text_names[property],NULL);return JS_NewStringLen(ctx,text.data,text.length);}
    AsterImageSize size=aster_bitmap_natural_size(dom_image_bitmap(n));
#if SVG_ENABLE && XML_ENABLE
    if((property==3 || property==4 || property==6 || property==7) && dom_image_vector(n)){
        AsterStatus status=svg_image_natural_size(dom_image_vector(n),&size);
        if(status!=ASTER_OK)return script_status(ctx,status);
    }
#endif
    size.width=(uint32_t)dom_image_css_length(n,size.width);
    size.height=(uint32_t)dom_image_css_length(n,size.height);
    if(property==2)return JS_NewBool(ctx,dom_image_complete(n));
    if(property==3 || property==4)return JS_NewUint32(ctx,property==3?size.width:size.height);
    if(property==5){AsterStringView value=dom_image_source(n);return JS_NewStringLen(ctx,value.data,value.length);}
    if(property==6 || property==7){
        if(dom_is(n,"input") && !dom_image_input(n))return JS_NewUint32(ctx,0);
        if(n->document->view_content_size){double used[2];AsterStatus status=n->document->view_content_size(n->document->view,n,used);
            if(status==ASTER_OK)return JS_NewFloat64(ctx,floor(fmax(0,used[property-6])+.5));
            if(status!=ASTER_NOT_FOUND)return script_status(ctx,status);
        }
        bool present;uint32_t value=dimension(n,property==6?"width":"height",&present);
        return JS_NewUint32(ctx,present?value:property==6?size.width:size.height);
    }
    AsterStringView value=dom_control_attr(n,text_names[property],NULL);
    if(property!=0 || !value.length)return JS_NewStringLen(ctx,value.data,value.length);
    HtmlBuffer url={0};AsterDocument *d=n->document;
    AsterStatus status=dom_resource_name(d->owner,dom_resource_path(d),value.data,&url);
    JSValue result=status==ASTER_NOMEM?JS_ThrowOutOfMemory(ctx):status==ASTER_OK?JS_NewStringLen(ctx,url.data,url.length):JS_NewStringLen(ctx,value.data,value.length);
    html_buffer_free(d->owner,&url);return result;
}
static JSValue set(JSContext *ctx,JSValueConst self,JSValueConst value,int property)
{
    AsterNode *n=receiver(ctx,self,property);if(!n)return JS_EXCEPTION;
    property &= ~(INPUT_PROPERTY|SOURCE_PROPERTY);
    AsterStatus status;
    if(property==6 || property==7){
        uint32_t number;if(JS_ToUint32(ctx,&number,value)<0)return JS_EXCEPTION;
        char buffer[16];int count=snprintf(buffer,sizeof(buffer),"%" PRIu32,number);
        status=aster_node_set_attribute(n,property==6?"width":"height",buffer,(size_t)count);
    }else {
        size_t length;const char *text=JS_ToCStringLen(ctx,&length,value);if(!text)return JS_EXCEPTION;
        status=aster_node_set_attribute(n,text_names[property],text,length);JS_FreeCString(ctx,text);
    }
    if(status==ASTER_OK)status=script_sync(script_context(ctx));return script_status(ctx,status);
}
static JSValue construct(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);AsterNode *node=NULL;
    AsterStatus status=aster_node_create(s->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"img",NULL,0,&node);
    if(status!=ASTER_OK)return script_status(ctx,status);
    JSValue result=script_wrap(s,node);aster_node_release(node);if(JS_IsException(result))return result;
    JSValue prototype=JS_GetPropertyStr(ctx,target,"prototype");
    int ok=JS_IsException(prototype)?-1:JS_IsObject(prototype)?JS_SetPrototype(ctx,result,prototype):0;
    JS_FreeValue(ctx,prototype);
    for(int i=0;ok>=0 && i<argc && i<2;++i){JSValue value=set(ctx,result,argv[i],i+6);ok=JS_IsException(value)?-1:0;JS_FreeValue(ctx,value);}
    if(ok<0){JS_FreeValue(ctx,result);return JS_EXCEPTION;}return result;
}
int script_image_init(AsterScript *s)
{
    JSContext *ctx=s->context;JSValue prototype=s->prototypes[24];
    static const JSCFunctionListEntry properties[]={
        JS_CGETSET_MAGIC_DEF("src",get,set,0),JS_CGETSET_MAGIC_DEF("alt",get,set,1),
        JS_CGETSET_MAGIC_DEF("srcset",get,set,SRCSET),JS_CGETSET_MAGIC_DEF("sizes",get,set,SIZES),
        JS_CGETSET_MAGIC_DEF("complete",get,NULL,2),JS_CGETSET_MAGIC_DEF("naturalWidth",get,NULL,3),
        JS_CGETSET_MAGIC_DEF("naturalHeight",get,NULL,4),JS_CGETSET_MAGIC_DEF("currentSrc",get,NULL,5),
        JS_CGETSET_MAGIC_DEF("width",get,set,6),JS_CGETSET_MAGIC_DEF("height",get,set,7)
    };
    if(JS_SetPropertyFunctionList(ctx,prototype,properties,sizeof(properties)/sizeof(properties[0]))<0)return -1;
    static const JSCFunctionListEntry source_properties[]={
        JS_CGETSET_MAGIC_DEF("src",get,set,SOURCE_PROPERTY),
        JS_CGETSET_MAGIC_DEF("srcset",get,set,SOURCE_PROPERTY|SRCSET),
        JS_CGETSET_MAGIC_DEF("sizes",get,set,SOURCE_PROPERTY|SIZES),
        JS_CGETSET_MAGIC_DEF("media",get,set,SOURCE_PROPERTY|MEDIA),
        JS_CGETSET_MAGIC_DEF("type",get,set,SOURCE_PROPERTY|MIME_TYPE),
        JS_CGETSET_MAGIC_DEF("width",get,set,SOURCE_PROPERTY|6),
        JS_CGETSET_MAGIC_DEF("height",get,set,SOURCE_PROPERTY|7)
    };
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_SOURCE],source_properties,sizeof(source_properties)/sizeof(source_properties[0]))<0)return -1;
    static const JSCFunctionListEntry input_properties[]={
        JS_CGETSET_MAGIC_DEF("src",get,set,INPUT_PROPERTY|0),JS_CGETSET_MAGIC_DEF("alt",get,set,INPUT_PROPERTY|1),
        JS_CGETSET_MAGIC_DEF("width",get,set,INPUT_PROPERTY|6),JS_CGETSET_MAGIC_DEF("height",get,set,INPUT_PROPERTY|7)
    };
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[15],input_properties,sizeof(input_properties)/sizeof(input_properties[0]))<0)return -1;
    JSValue ctor=JS_NewCFunction2(ctx,construct,"Image",0,JS_CFUNC_constructor,0);if(JS_IsException(ctor))return -1;
    if(JS_DefinePropertyValueStr(ctx,ctor,"prototype",JS_DupValue(ctx,prototype),0)<0){JS_FreeValue(ctx,ctor);return -1;}
    JSValue global=JS_GetGlobalObject(ctx);int result=JS_SetPropertyStr(ctx,global,"Image",ctor);JS_FreeValue(ctx,global);return result;
}
