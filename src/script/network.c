/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "network_internal.h"
#include "qjs_modules.h"
static int own(JSContext *ctx,JSValue object,const char *key,JSValue value)
{return JS_DefinePropertyValueStr(ctx,object,key,value,JS_PROP_C_W_E);}
#include "fetch_bytecode.inc"
#include "network_base_bytecode.inc"
#include "form_data_bytecode.inc"
#include "network_body_bytecode.inc"
#if NET_ENABLE && HTTP_ENABLE
#include "xhr_bytecode.inc"
#endif
#if NET_ENABLE && WEBSOCKET_ENABLE
#include "websocket_bytecode.inc"
#endif
JSValue script_network_error(JSContext *ctx,AsterStatus status)
{
    JS_ThrowTypeError(ctx,"%s",aster_status_string(status));JSValue e=JS_GetException(ctx);
    if(!JS_IsObject(e))return JS_Throw(ctx,e);
    if(own(ctx,e,"asterStatus",JS_NewInt32(ctx,status))<0){JS_FreeValue(ctx,e);return JS_EXCEPTION;}
    return e;
}
JSValue script_network_latin1(JSContext *ctx,const char *text,size_t length)
{
    uint8_t *bytes;
    JSValue value=aster_qjs_new_latin1(ctx,length,&bytes);
    if(bytes)memcpy(bytes,text,length);
    return value;
}
static JSValue codec(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int decode)
{
    (void)self;if(!argc)return JS_ThrowTypeError(ctx,"Missing codec input");
    if(!decode){size_t n;const char *p=JS_ToCStringLen(ctx,&n,argv[0]);if(!p)return JS_EXCEPTION;
        JSValue v=JS_NewArrayBufferCopy(ctx,(const unsigned char *)p,n);JS_FreeCString(ctx,p);return v;}
    size_t length;const unsigned char *data=JS_GetArrayBuffer(ctx,&length,argv[0]);if(!data && JS_HasException(ctx))return JS_EXCEPTION;
    Aster *a=script_context(ctx)->owner;HtmlBuffer out={0};unsigned need=0,seen=0,lower=128,upper=191;uint32_t cp=0;
    bool first=true;JSValue value=JS_EXCEPTION;
    /* WHATWG UTF-8 replacement: invalid continuation is consumed again as a
     * new leading byte; overlongs/surrogates are rejected at the first bound. */
    for(size_t i=0;i<length;){unsigned b=data[i++];uint32_t emit=UINT32_MAX;
        if(!need){
            if(b<128)emit=b;
            else if(b>=194 && b<=223){need=1;cp=b&31;}
            else if(b>=224 && b<=239){need=2;cp=b&15;lower=b==224?160:128;upper=b==237?159:191;}
            else if(b>=240 && b<=244){need=3;cp=b&7;lower=b==240?144:128;upper=b==244?143:191;}
            else emit=0xfffd;
        }else if(b<lower || b>upper){need=seen=0;lower=128;upper=191;emit=0xfffd;--i;}
        else{lower=128;upper=191;cp=(cp<<6)|(b&63);if(++seen==need){need=seen=0;emit=cp;}}
        if(emit!=UINT32_MAX){if(!(first && emit==0xfeff) && !html_buffer_cp(a,&out,emit))goto done;first=false;}
    }
    if(need && !html_buffer_cp(a,&out,0xfffd))goto done;
    value=JS_NewStringLen(ctx,html_string(&out),out.length);
done:
    html_buffer_free(a,&out);if(JS_IsException(value) && !JS_HasException(ctx))return JS_ThrowOutOfMemory(ctx);return value;
}
static JSValue base_url(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{(void)self;(void)argc;(void)argv;AsterDocument *d=script_context(ctx)->document;return JS_NewString(ctx,dom_resource_path(d));}
static JSValue base64_bytes(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(!argc)return JS_ThrowTypeError(ctx,"Bytes required");
    size_t off=0,len=0,bpe=0,total=0;
    JSValue ab=JS_GetTypedArrayBuffer(ctx,argv[0],&off,&len,&bpe);
    if(JS_IsException(ab))return ab;
    uint8_t *ptr=JS_GetArrayBuffer(ctx,&total,ab);
    JSValue res=(ptr && off<=total && len<=total-off)?
        script_base64_encode_bytes(ctx,ptr+off,len):JS_ThrowTypeError(ctx,"Detached buffer");
    JS_FreeValue(ctx,ab);
    return res;
}
static int install(AsterScript *s,const unsigned char *bytecode,size_t size,JSValueConst native)
{
    JSContext *ctx=s->context;JSValue init=script_eval_builtin(ctx,bytecode,size);
    JSValue args[]={native,s->helpers};JSValue result=JS_IsException(init)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,2,args);
    int status=JS_IsException(result)?-1:0;JS_FreeValue(ctx,result);JS_FreeValue(ctx,init);return status;
}
int script_network_init(AsterScript *s)
{
    (void)s;
    return 0;
}
int script_network_materialize(AsterScript *s)
{
    if(script_ensure_lazy_builtin(s,SCRIPT_LAZY_ABORT)<0)return -1;
    ScriptNetwork *n=s->network_binding;
    if(!n){
        n=aster_allocate(s->owner,sizeof(*n));if(!n)return -1;
        *n=(ScriptNetwork){.script=s,.next_id=1};s->network_binding=n;
    }
    JSContext *ctx=s->context;
    JSValue native=JS_NewObject(ctx);if(JS_IsException(native)){script_network_destroy(s);return -1;}
    int st=-1;
    if(own(ctx,native,"fetch",JS_NewCFunction(ctx,script_fetch_access,"fetchNative",6))<0 ||
       own(ctx,native,"encode",JS_NewCFunctionMagic(ctx,codec,"encode",1,JS_CFUNC_generic_magic,0))<0 ||
       own(ctx,native,"decode",JS_NewCFunctionMagic(ctx,codec,"decode",1,JS_CFUNC_generic_magic,1))<0 ||
       own(ctx,native,"base64",JS_NewCFunction(ctx,base64_bytes,"base64",1))<0 ||
       own(ctx,native,"base",JS_NewCFunction(ctx,base_url,"base",0))<0 ||
       own(ctx,native,"blobCreate",JS_NewCFunction(ctx,script_blob_url_register,"blobCreate",4))<0 ||
       own(ctx,native,"blobRevoke",JS_NewCFunction(ctx,script_blob_url_revoke,"blobRevoke",1))<0 ||
       own(ctx,native,"blobRead",JS_NewCFunction(ctx,script_blob_url_read,"blobRead",1))<0)goto done;
    if(script_form_data_native(s,native)<0)goto done;
    st=install(s,network_base_bytecode,sizeof(network_base_bytecode),native);
    if(st==0)st=install(s,form_data_bytecode,sizeof(form_data_bytecode),native);
    if(st==0)st=install(s,network_body_bytecode,sizeof(network_body_bytecode),native);
    if(st==0)st=install(s,fetch_bytecode,sizeof(fetch_bytecode),native);
#if NET_ENABLE && HTTP_ENABLE
    if(st==0)st=script_fetch_timing_init(s);
    if(st==0)st=script_xhr_init(s,native);
    if(st==0)st=install(s,xhr_bytecode,sizeof(xhr_bytecode),native);
#endif
#if NET_ENABLE && WEBSOCKET_ENABLE
    if(st==0 && script_sockets_init(n)<0)st=-1;
    if(st==0 && own(ctx,native,"socket",JS_NewCFunction(ctx,script_socket_access,"socketNative",5))<0)st=-1;
    if(st==0)st=install(s,websocket_bytecode,sizeof(websocket_bytecode),native);
#endif
done:
    JS_FreeValue(ctx,native);
    if(st<0)script_network_destroy(s);
    return st;
}
void script_network_destroy(AsterScript *s)
{
    ScriptNetwork *n=s->network_binding;if(!n)return;
    script_fetch_destroy(n);
#if NET_ENABLE && WEBSOCKET_ENABLE
    script_sockets_destroy(n);
#endif
    s->network_binding=NULL;aster_free(s->owner,n);
}

void script_network_checkpoint(AsterScript *s)
{
#if NET_ENABLE && WEBSOCKET_ENABLE
    if(s->network_binding)script_sockets_checkpoint(s->network_binding);
#else
    (void)s;
#endif
}
