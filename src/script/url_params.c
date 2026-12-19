/* Aster | Ordered URL form data and live URLSearchParams bindings | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "url_internal.h"
#include "url_params_bytecode.inc"

typedef struct {
    size_t refs,n,v;
    char bytes[];
} Pair;
typedef struct { Pair **pairs;size_t count,capacity; } List;
typedef struct {
    Aster *owner;
    JSValue url;
    List list;
    uint64_t version;
} Params;
static JSClassID params_class;

static void release(Aster *a,Pair *pair){if(!--pair->refs)aster_free(a,pair);}
static void clear(Aster *a,List *l)
{
    for(size_t i=0;i<l->count;++i)release(a,l->pairs[i]);
    aster_free(a,l->pairs);*l=(List){0};
}
static void finalize(JSRuntime *rt,JSValue value)
{
    Params *p=JS_GetOpaque(value,params_class);
    if(p){clear(p->owner,&p->list);JS_FreeValueRT(rt,p->url);js_free_rt(rt,p);}
}
static void mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *visit)
{
    Params *p=JS_GetOpaque(value,params_class);
    if(p)JS_MarkValue(rt,p->url,visit);
}
static bool reserve(Aster *a,List *l,size_t n)
{
    if(n<=l->capacity)return true;
    size_t cap=l->capacity<=SIZE_MAX/2?l->capacity*2:n;
    if(cap<n)cap=n;
    if(cap<4)cap=4;
    if(cap>SIZE_MAX/sizeof(*l->pairs))return false;
    Pair **slots=aster_reallocate(a,l->pairs,cap*sizeof(*slots));
    if(!slots)return false;
    l->pairs=slots;l->capacity=cap;return true;
}
static bool add(Aster *a,List *l,const HtmlBuffer *name,const HtmlBuffer *value)
{
    if(name->length>SIZE_MAX-sizeof(Pair) || value->length>SIZE_MAX-sizeof(Pair)-name->length)return false;
    if(!reserve(a,l,l->count+1))return false;
    Pair *pair=aster_allocate(a,sizeof(*pair)+name->length+value->length);
    if(!pair)return false;
    *pair=(Pair){1,name->length,value->length};
    memcpy(pair->bytes,html_string(name),pair->n);
    memcpy(pair->bytes+pair->n,html_string(value),pair->v);
    l->pairs[l->count++]=pair;return true;
}

static int hex(char c)
{
    if(c>='0' && c<='9')return c-'0';
    c=(char)html_lower((unsigned char)c);
    return c>='a' && c<='f'?10+c-'a':-1;
}
/* Consume the longest valid UTF-8 prefix of one scalar, including interrupted sequences. */
static size_t scalar(const char *s,size_t n,uint32_t *out,bool js)
{
    const unsigned char *p=(const unsigned char *)s;
    *out=0xfffd;
    if(p[0]<128){*out=p[0];return 1;}
    if(p[0]<0xc2 || p[0]>0xf4)return 1;
    unsigned k=p[0]<0xe0?2:p[0]<0xf0?3:4,v=p[0]&((1u<<(7-k))-1);
    for(unsigned i=1;i<k;++i){
        if(i==n || (p[i]&0xc0)!=0x80)return i;
        if(i==1 && ((p[0]==0xe0 && p[i]<0xa0) || (p[0]==0xf0 && p[i]<0x90) ||
            (p[0]==0xf4 && p[i]>0x8f) || (!js && p[0]==0xed && p[i]>=0xa0)))return 1;
        v=(v<<6)|(p[i]&63);
    }
    if(v<0xd800 || v>0xdfff)*out=v;
    return k;
}
static bool scalar_string(Aster *a,HtmlBuffer *out,const char *s,size_t n,bool js)
{
    for(size_t i=0;i<n;){
        uint32_t cp;i+=scalar(s+i,n-i,&cp,js);
        if(!html_buffer_cp(a,out,cp))return false;
    }
    return true;
}
static bool decode(Aster *a,HtmlBuffer *out,const char *s,size_t n)
{
    HtmlBuffer raw={0};bool ok=true;
    for(size_t i=0;i<n && ok;++i){
        char c=s[i]=='+'?' ':s[i];
        if(c=='%' && n-i>=3 && hex(s[i+1])>=0 && hex(s[i+2])>=0){
            c=(char)(hex(s[i+1])*16+hex(s[i+2]));i+=2;
        }
        ok=html_buffer_append(a,&raw,&c,1);
    }
    if(ok)ok=scalar_string(a,out,html_string(&raw),raw.length,false);
    html_buffer_free(a,&raw);return ok;
}
static bool parse(Aster *a,List *list,const char *s,size_t n)
{
    size_t i=0;
    while(i<n){
        size_t end=i;
        while(end<n && s[end]!='&')++end;
        if(end>i){
            size_t sep=i;while(sep<end && s[sep]!='=')++sep;
            size_t value=sep+(sep<end);
            HtmlBuffer k={0},v={0};
            bool ok=decode(a,&k,s+i,sep-i) && decode(a,&v,s+value,end-value) && add(a,list,&k,&v);
            html_buffer_free(a,&k);html_buffer_free(a,&v);if(!ok)return false;
        }
        i=end+(end<n);
    }
    return true;
}
static bool encode(Aster *a,HtmlBuffer *out,const char *s,size_t n)
{
    static const char hexes[]="0123456789ABCDEF";
    for(size_t i=0;i<n;++i){
        unsigned c=(unsigned char)s[i];char bytes[3];size_t count=1;
        if(c==' ')bytes[0]='+';
        else if(html_alpha(c) || html_digit(c) || c=='*' || c=='-' || c=='.' || c=='_')bytes[0]=(char)c;
        else {bytes[0]='%';bytes[1]=hexes[c>>4];bytes[2]=hexes[c&15];count=3;}
        if(!html_buffer_append(a,out,bytes,count))return false;
    }
    return true;
}
static bool serialize(Aster *a,HtmlBuffer *out,const List *l)
{
    for(size_t i=0;i<l->count;++i){
        const Pair *p=l->pairs[i];
        if((i && !html_buffer_append(a,out,"&",1)) || !encode(a,out,p->bytes,p->n) ||
           !html_buffer_append(a,out,"=",1) || !encode(a,out,p->bytes+p->n,p->v))return false;
    }
    return true;
}
static bool refresh(Params *p)
{
    UrlObject *u=script_url_object(p->url);
    if(!u || u->query_version==p->version)return true;
    List updated={0};
    if(!parse(p->owner,&updated,html_string(&u->value.query),u->value.query.length)){
        clear(p->owner,&updated);return false;
    }
    clear(p->owner,&p->list);p->list=updated;p->version=u->query_version;return true;
}
static JSValue object(JSContext *ctx,JSValueConst proto,JSValueConst url,const char *text,size_t n)
{
    JSValue v=JS_IsObject(proto)?JS_NewObjectProtoClass(ctx,proto,params_class):JS_NewObjectClass(ctx,params_class);
    if(JS_IsException(v))return v;
    Params *p=js_mallocz(ctx,sizeof(*p));
    if(!p){JS_FreeValue(ctx,v);return JS_EXCEPTION;}
    p->owner=script_context(ctx)->owner;p->url=JS_DupValue(ctx,url);JS_SetOpaque(v,p);
    if(!parse(p->owner,&p->list,text,n) || !refresh(p)){JS_FreeValue(ctx,v);return JS_ThrowOutOfMemory(ctx);}
    return v;
}
JSValue script_url_params_get(JSContext *ctx,JSValueConst self)
{
    UrlObject *u=script_url_object(self);if(!u)return JS_ThrowTypeError(ctx,"URL receiver required");
    if(JS_IsUndefined(u->params)){
        JSValue proto=JS_GetClassProto(ctx,params_class);
        JSValue p=object(ctx,proto,self,"",0);JS_FreeValue(ctx,proto);
        if(JS_IsException(p))return p;
        u->params=p;
    }
    return JS_DupValue(ctx,u->params);
}
static bool argument(JSContext *ctx,JSValueConst value,HtmlBuffer *out)
{
    size_t n;const char *s=JS_ToCStringLen(ctx,&n,value);
    if(!s)return false;
    bool ok=scalar_string(script_context(ctx)->owner,out,s,n,true);JS_FreeCString(ctx,s);
    if(!ok)JS_ThrowOutOfMemory(ctx);
    return ok;
}
static JSValue convert(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;HtmlBuffer b={0};
    JSValue v=argument(ctx,argv[0],&b)?JS_NewStringLen(ctx,html_string(&b),b.length):JS_EXCEPTION;
    html_buffer_free(script_context(ctx)->owner,&b);return v;
}
static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;HtmlBuffer b={0};
    JSValue v=JS_EXCEPTION;
    if(argument(ctx,argv[1],&b)){
        size_t start=b.length && b.data[0]=='?';
        v=object(ctx,argv[0],JS_UNDEFINED,html_string(&b)+start,b.length-start);
    }
    html_buffer_free(script_context(ctx)->owner,&b);return v;
}
static JSValue size(JSContext *ctx,JSValueConst self)
{
    Params *p=JS_GetOpaque2(ctx,self,params_class);
    if(!p)return JS_EXCEPTION;
    return refresh(p)?JS_NewInt64(ctx,(int64_t)p->list.count):JS_ThrowOutOfMemory(ctx);
}
static JSValue at(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;Params *p=JS_GetOpaque2(ctx,argv[0],params_class);
    if(!p)return JS_EXCEPTION;
    int64_t i;if(JS_ToInt64(ctx,&i,argv[1])<0)return JS_EXCEPTION;
    if(i<0)return JS_UNDEFINED;
    if(!refresh(p))return JS_ThrowOutOfMemory(ctx);
    if((uint64_t)i>=p->list.count)return JS_UNDEFINED;
    Pair *pair=p->list.pairs[i];JSValue arr=JS_NewArray(ctx);
    if(JS_IsException(arr))return arr;
    JSValue k=JS_NewStringLen(ctx,pair->bytes,pair->n);
    if(JS_IsException(k) || JS_SetPropertyUint32(ctx,arr,0,k)<0)goto fail;
    JSValue v=JS_NewStringLen(ctx,pair->bytes+pair->n,pair->v);
    if(JS_IsException(v) || JS_SetPropertyUint32(ctx,arr,1,v)<0)goto fail;
    return arr;
fail:
    JS_FreeValue(ctx,arr);return JS_EXCEPTION;
}
static int order(const Pair *a,const Pair *b)
{
    size_t i=0,j=0;
    while(i<a->n && j<b->n){
        uint32_t x,y;
        i+=scalar(a->bytes+i,a->n-i,&x,false);j+=scalar(b->bytes+j,b->n-j,&y,false);
        /* BMP scalars above the surrogate range follow every surrogate pair in UTF-16. */
        if(x>=0xe000 && x<=0xffff)x+=0x110000;
        if(y>=0xe000 && y<=0xffff)y+=0x110000;
        if(x!=y)return x<y?-1:1;
    }
    return i==a->n?(j==b->n?0:-1):1;
}
static bool sort(Aster *a,List *l)
{
    if(l->count<2)return true;
    Pair **temp=aster_allocate(a,l->count*sizeof(*temp));if(!temp)return false;
    for(size_t width=1;width<l->count;width*=2){
        for(size_t lo=0;lo<l->count;lo+=2*width){
            size_t mid=lo+width<l->count?lo+width:l->count;
            size_t hi=mid+width<l->count?mid+width:l->count;
            size_t i=lo,j=mid;
            for(size_t k=lo;k<hi;++k)temp[k]=j==hi || (i<mid && order(l->pairs[i],l->pairs[j])<=0)?
                l->pairs[i++]:l->pairs[j++];
        }
        memcpy(l->pairs,temp,l->count*sizeof(*temp));
    }
    aster_free(a,temp);return true;
}
enum { GET,ALL,HAS,APPEND,SET,DELETE,SORT,STRINGIFY };
static bool equal(const char *s,size_t n,const HtmlBuffer *b)
{return n==b->length && !memcmp(s,html_string(b),n);}
static bool change(Params *p,int op,const HtmlBuffer *k,const HtmlBuffer *v,bool with_value)
{
    UrlObject *u=script_url_object(p->url);
    if(!u && op==APPEND)return add(p->owner,&p->list,k,v);
    List next={0};bool replaced=false,ok=reserve(p->owner,&next,p->list.count+(op==APPEND || op==SET));
    for(size_t i=0;ok && i<p->list.count;++i){
        Pair *old=p->list.pairs[i];
        if((op==DELETE || op==SET) && equal(old->bytes,old->n,k)){
            if(op==SET){
                if(!replaced)ok=add(p->owner,&next,k,v);
                replaced=true;continue;
            }
            if(!with_value || equal(old->bytes+old->n,old->v,v))continue;
        }
        ++old->refs;next.pairs[next.count++]=old;
    }
    if(ok && (op==APPEND || (op==SET && !replaced)))ok=add(p->owner,&next,k,v);
    if(ok && op==SORT)ok=sort(p->owner,&next);
    HtmlBuffer encoded={0};
    if(ok && u)ok=serialize(p->owner,&encoded,&next);
    if(ok){
        clear(p->owner,&p->list);p->list=next;next=(List){0};
        if(u){
            html_buffer_free(p->owner,&u->value.query);u->value.query=encoded;encoded=(HtmlBuffer){0};
            u->value.has_query=u->value.query.length!=0;p->version=++u->query_version;
            if(!u->value.has_query && !u->value.has_fragment && u->value.opaque){
                HtmlBuffer *path=&u->value.path;
                while(path->length && path->data[path->length-1]==' ')path->data[--path->length]=0;
            }
        }
    }
    clear(p->owner,&next);html_buffer_free(p->owner,&encoded);return ok;
}
static JSValue operate(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    Params *p=JS_GetOpaque2(ctx,self,params_class);if(!p)return JS_EXCEPTION;
    bool required=op==APPEND || op==SET;
    int need=required?2:op>=SORT?0:1;
    if(argc<need)return JS_ThrowTypeError(ctx,"Missing URLSearchParams argument");
    bool with_value=required || ((op==HAS || op==DELETE) && argc>1 && !JS_IsUndefined(argv[1]));
    HtmlBuffer k={0},v={0};JSValue result=JS_EXCEPTION;
    if((need && !argument(ctx,argv[0],&k)) || (with_value && !argument(ctx,argv[1],&v)))goto done;
    if(!refresh(p)){JS_ThrowOutOfMemory(ctx);goto done;}
    if(op==STRINGIFY){
        HtmlBuffer text={0};
        result=serialize(p->owner,&text,&p->list)?JS_NewStringLen(ctx,html_string(&text),text.length):JS_ThrowOutOfMemory(ctx);
        html_buffer_free(p->owner,&text);
    }else if(op>=APPEND){
        result=change(p,op,&k,&v,with_value)?JS_UNDEFINED:JS_ThrowOutOfMemory(ctx);
    }else{
        result=op==ALL?JS_NewArray(ctx):op==HAS?JS_FALSE:JS_NULL;
        if(JS_IsException(result))goto done;
        uint32_t index=0;
        for(size_t i=0;i<p->list.count;++i){
            Pair *pair=p->list.pairs[i];
            if(!equal(pair->bytes,pair->n,&k) || (with_value && !equal(pair->bytes+pair->n,pair->v,&v)))continue;
            if(op==HAS){result=JS_TRUE;break;}
            JSValue text=JS_NewStringLen(ctx,pair->bytes+pair->n,pair->v);
            if(op==GET){result=text;break;}
            if(JS_IsException(text) || JS_SetPropertyUint32(ctx,result,index++,text)<0){
                JS_FreeValue(ctx,result);result=JS_EXCEPTION;break;
            }
        }
    }
done:
    html_buffer_free(p->owner,&k);html_buffer_free(p->owner,&v);return result;
}
static JSValue append_initial(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{(void)self;return operate(ctx,argv[0],argc-1,argv+1,APPEND);}

int script_url_params_init(AsterScript *s)
{
    JSContext *ctx=s->context;JS_NewClassID(&params_class);
    JSClassDef cls={.class_name="URLSearchParams",.finalizer=finalize,.gc_mark=mark};
    if(script_ensure_class(s->runtime,params_class,&cls)<0)return -1;
    JSValue init=script_eval_builtin(ctx,url_params_bytecode,sizeof(url_params_bytecode));
    JSValue args[]={JS_NewCFunction(ctx,create,"create",2),JS_NewCFunction(ctx,at,"at",2),
        JS_NewCFunction(ctx,append_initial,"append",3),JS_NewCFunction(ctx,convert,"scalar",1)};
    bool ok=!JS_IsException(init);
    for(size_t i=0;i<4;++i)if(JS_IsException(args[i]))ok=false;
    JSValue ctor=ok?JS_Call(ctx,init,JS_UNDEFINED,4,args):JS_EXCEPTION;
    for(size_t i=0;i<4;++i)JS_FreeValue(ctx,args[i]);
    JS_FreeValue(ctx,init);
    if(JS_IsException(ctor))return -1;
    JSValue proto=JS_GetPropertyStr(ctx,ctor,"prototype");
    static const JSCFunctionListEntry methods[]={
        URL_OPERATION("get",1,operate,GET),URL_OPERATION("getAll",1,operate,ALL),
        URL_OPERATION("has",1,operate,HAS),URL_OPERATION("append",2,operate,APPEND),
        URL_OPERATION("set",2,operate,SET),URL_OPERATION("delete",1,operate,DELETE),
        URL_OPERATION("sort",0,operate,SORT),URL_OPERATION("toString",0,operate,STRINGIFY),
        URL_GETTER("size",size),JS_PROP_STRING_DEF("[Symbol.toStringTag]","URLSearchParams",JS_PROP_CONFIGURABLE)};
    ok=!JS_IsException(proto) && JS_SetPropertyFunctionList(ctx,proto,methods,10)>=0;
    if(ok){
        JS_SetClassProto(ctx,params_class,JS_DupValue(ctx,proto));
        JSValue global=JS_GetGlobalObject(ctx);
        ok=JS_DefinePropertyValueStr(ctx,global,"URLSearchParams",JS_DupValue(ctx,ctor),JS_PROP_WRITABLE|JS_PROP_CONFIGURABLE)>=0;
        JS_FreeValue(ctx,global);
    }
    JS_FreeValue(ctx,proto);JS_FreeValue(ctx,ctor);return ok?0:-1;
}
