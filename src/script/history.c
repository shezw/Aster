/* Aster | Session history state and same-document URL rewriting | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../resource/web_url.h"

static bool same(const HtmlBuffer *a,const HtmlBuffer *b)
{return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length));}

static bool rewritable(const WebUrl *from,const WebUrl *to)
{
    if(!same(&from->scheme,&to->scheme) || !same(&from->user,&to->user) ||
       !same(&from->password,&to->password) || !same(&from->hostname,&to->hostname) ||
       from->authority!=to->authority || from->port!=to->port)return false;
    const char *scheme=html_string(&from->scheme);
    if(!strcmp(scheme,"http") || !strcmp(scheme,"https"))return true;
    if(!same(&from->path,&to->path))return false;
    return !strcmp(scheme,"file") || (from->has_query==to->has_query && same(&from->query,&to->query));
}
static AsterStatus resolve(AsterDocument *d,const char *value,size_t length,HtmlBuffer *url)
{
    Aster *a=d->owner;
    HtmlBuffer href={0},base={0};
    WebUrl current={0},base_url={0},destination={0};
    AsterStatus st=dom_location_read(d,LOC_HREF,&href);
    if(st==ASTER_OK)st=dom_address_base(d,&base);
    if(st==ASTER_OK)st=web_url_parse(a,html_string(&href),href.length,NULL,&current);
    if(st==ASTER_OK)st=web_url_parse(a,html_string(&base),base.length,NULL,&base_url);
    if(st==ASTER_OK)st=web_url_parse(a,value,length,&base_url,&destination);
    if(st==ASTER_OK && !rewritable(&current,&destination))st=ASTER_DENIED;
    if(st==ASTER_OK)st=web_url_read(a,&destination,WEB_HREF,url);
    web_url_free(a,&current);web_url_free(a,&base_url);web_url_free(a,&destination);
    html_buffer_free(a,&base);html_buffer_free(a,&href);
    return st;
}
JSValue script_history_state(AsterScript *s)
{
    size_t size;uint64_t revision;
    const uint8_t *bytes=dom_history_state(s->document,&size,&revision);
    if(revision!=s->history_revision){
        JSValue state=size?JS_ReadObject(s->context,bytes,size,JS_READ_OBJ_REFERENCE|ASTER_QJS_READ_STORAGE):JS_NULL;
        if(JS_IsException(state))return state;
        JS_FreeValue(s->context,s->history_state);s->history_state=state;s->history_revision=revision;
    }
    return JS_DupValue(s->context,s->history_state);
}
JSValue script_history_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);
    if(!argc)return script_history_state(s);
    if(argc==1)return JS_NewBool(ctx,dom_history_manual_scroll(s->document));
    if(argc==2)return script_status(ctx,dom_history_set_manual_scroll(s->document,JS_ToBool(ctx,argv[1])));
    if(argc!=3)return JS_ThrowTypeError(ctx,"Invalid history update");
    size_t size;
    int uncloneable=0;
    uint8_t *bytes=aster_qjs_write_storage(ctx,&size,argv[1],&uncloneable);
    if(!bytes){
        if(uncloneable)return script_dom_error(ctx,"DataCloneError","Value cannot be stored in history");
        return JS_HasException(ctx)?JS_EXCEPTION:JS_ThrowOutOfMemory(ctx);
    }
    HtmlBuffer url={0};AsterStatus st=ASTER_OK;
    if(!JS_IsNull(argv[2])){
        size_t length;const char *value=JS_ToCStringLen(ctx,&length,argv[2]);
        if(!value){js_free(ctx,bytes);return JS_EXCEPTION;}
        if(length)st=resolve(s->document,value,length,&url);
        JS_FreeCString(ctx,value);
    }
    JSValue state=JS_UNDEFINED;
    if(st==ASTER_OK){
        state=JS_ReadObject(ctx,bytes,size,JS_READ_OBJ_REFERENCE|ASTER_QJS_READ_STORAGE);
        if(!JS_IsException(state)){
            st=dom_history_update(s->document,JS_ToBool(ctx,argv[0]),url.data,bytes,size);
            if(st==ASTER_OK){
                dom_history_state(s->document,&size,&s->history_revision);
                JS_FreeValue(ctx,s->history_state);s->history_state=state;state=JS_UNDEFINED;
            }
        }
    }
    js_free(ctx,bytes);html_buffer_free(s->owner,&url);
    if(JS_IsException(state))return JS_EXCEPTION;
    JS_FreeValue(ctx,state);
    if(st==ASTER_INVALID || st==ASTER_DENIED)return script_dom_error(ctx,"SecurityError","Document URL cannot be rewritten");
    return script_status(ctx,st);
}
