/* Aster | Web IDL named and indexed access for Document and HTMLFormElement | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/named.h"

static bool index_key(AsterStringView key,uint32_t *index)
{
    if(!key.length || key.length>10 || (key.length>1 && key.data[0]=='0'))return false;
    uint64_t val=0;
    for(size_t i=0;i<key.length;++i){
        unsigned digit=(unsigned char)key.data[i]-'0';if(digit>9)return false;
        val=val*10+digit;
    }
    if(val>=UINT32_MAX)return false;
    *index=(uint32_t)val;return true;
}
static JSValue live_group(AsterScript *s,JSValueConst root,JSValueConst key,DomNameKind kind)
{
    JSContext *ctx=s->context;
    JSValue fn=JS_GetPropertyStr(ctx,s->helpers,"namedGroup");
    if(JS_IsException(fn))return fn;
    JSValue args[]={root,key,JS_NewInt32(ctx,kind==DOM_NAME_CONTROL?COLLECTION_GROUP:kind==DOM_NAME_IMAGE?COLLECTION_FORM_IMAGES:COLLECTION_DOCUMENT_NAMES)};
    JSValue group=JS_Call(ctx,fn,JS_UNDEFINED,3,args);JS_FreeValue(ctx,fn);return group;
}
static int property(AsterScript *s,AsterNode *n,JSValueConst obj,JSValueConst key,AsterStringView name,JSPropertyDescriptor *desc)
{
    DomNamedIndex *index;
    AsterStatus status=dom_named_index(n,&index);
    if(status!=ASTER_OK){script_status(s->context,status);return -1;}
    bool doc=n->type==ASTER_NODE_DOCUMENT,multiple=false,indexed=false;
    DomNameKind kind=doc?DOM_NAME_DOCUMENT:DOM_NAME_CONTROL;
    AsterNode *hit=NULL;uint32_t number;
    if(!doc && index_key(name,&number)){
        indexed=true;
        if(number>=index->listed)return 0;
        for(size_t i=0;i<index->count;++i)if(!dom_is(index->items[i],"img") && number--==0){hit=index->items[i];break;}
    }else{
        if(dom_named_possible(index,name)){
            for(unsigned pass=0;pass<(doc?1u:2u) && !hit;++pass){
                if(pass)kind=DOM_NAME_IMAGE;
                for(size_t i=0;i<index->count;++i)if(dom_named_matches(index->items[i],kind,name)){
                    if(hit){multiple=true;break;}hit=index->items[i];
                }
            }
        }
        if(!hit && !doc)hit=dom_named_past(n,name);
    }
    if(!hit || !desc)return hit!=NULL;
    if(!doc && !indexed && !multiple){
        status=dom_named_remember(n,name,hit);
        if(status!=ASTER_OK){script_status(s->context,status);return -1;}
    }
    JSValue value=multiple?live_group(s,obj,key,kind):script_wrap(s,hit);
    if(JS_IsException(value))return -1;
    *desc=(JSPropertyDescriptor){.flags=JS_PROP_CONFIGURABLE|((indexed||doc)?JS_PROP_ENUMERABLE:0),
        .value=value,.getter=JS_UNDEFINED,.setter=JS_UNDEFINED};return 1;
}
int script_named_get(JSContext *ctx,AsterNode *n,JSValueConst obj,JSAtom prop,JSPropertyDescriptor *desc)
{
    AsterScript *s=script_context(ctx);
    if(!n || (n->type!=ASTER_NODE_DOCUMENT && !(n->dom_flags & DOM_TAG_FORM)) || s->checking_ordinary==n)return 0;
    if(n->type==ASTER_NODE_DOCUMENT){
        AsterDocument *d=n->document;
        if(!d->named_elements)return 0;
        DomNamedIndex *index=NULL;
        AsterStatus st=dom_named_index(n,&index);
        if(st!=ASTER_OK){script_status(ctx,st);return -1;}
        if(!index->count)return 0;
    }
    JSValue key=JS_AtomToValue(ctx,prop);
    if(!JS_IsString(key)){bool error=JS_IsException(key);JS_FreeValue(ctx,key);return error?-1:0;}
    size_t len;const char *str=JS_ToCStringLen(ctx,&len,key);
    int found=str && len?property(s,n,obj,key,(AsterStringView){str,len},desc):str?0:-1;
    JS_FreeCString(ctx,str);JS_FreeValue(ctx,key);return found;
}
typedef struct {JSPropertyEnum *items;JSAtom *seen;uint32_t length,capacity;} Names;
static size_t name_slot(const JSAtom *seen,size_t size,JSAtom atom)
{
    size_t pos=((uint32_t)(atom*UINT32_C(2654435761)))&(size-1);
    while(seen[pos] && seen[pos]!=atom)pos=(pos+1)&(size-1);
    return pos;
}
static int append(JSContext *ctx,AsterNode *n,JSValueConst obj,Names *keys,JSAtom atom,bool enumerable)
{
    if(atom==JS_ATOM_NULL)return -1;
    if(keys->seen && keys->seen[name_slot(keys->seen,2*(size_t)keys->capacity,atom)]){JS_FreeAtom(ctx,atom);return 0;}
    /* QuickJS includes ordinary expandos in its own list. A previously defined
     * own property takes priority when a matching element appears later. */
    AsterScript *s=script_context(ctx);
    s->checking_ordinary=n;int own=JS_GetOwnProperty(ctx,NULL,obj,atom);s->checking_ordinary=NULL;
    if(own){JS_FreeAtom(ctx,atom);return own<0?-1:0;}
    if(keys->length==keys->capacity){
        size_t cap=keys->capacity?(size_t)keys->capacity*2:8;
        if(cap<=keys->capacity || cap>UINT32_MAX || cap>SIZE_MAX/sizeof(*keys->items) || cap>SIZE_MAX/(2*sizeof(JSAtom))){JS_FreeAtom(ctx,atom);JS_ThrowOutOfMemory(ctx);return -1;}
        JSPropertyEnum *p=js_realloc(ctx,keys->items,cap*sizeof(*p));
        if(!p){JS_FreeAtom(ctx,atom);return -1;}keys->items=p;
        JSAtom *seen=js_mallocz(ctx,2*cap*sizeof(*seen));
        if(!seen){JS_FreeAtom(ctx,atom);return -1;}
        for(size_t i=0;i<keys->length;++i){JSAtom a=p[i].atom;seen[name_slot(seen,2*cap,a)]=a;}
        js_free(ctx,keys->seen);keys->seen=seen;keys->capacity=(uint32_t)cap;
    }
    keys->seen[name_slot(keys->seen,2*(size_t)keys->capacity,atom)]=atom;
    keys->items[keys->length++]=(JSPropertyEnum){.atom=atom,.is_enumerable=enumerable};return 0;
}
int script_named_keys(JSContext *ctx,AsterNode *n,JSValueConst obj,JSPropertyEnum **out,uint32_t *length)
{
    if(!n || (n->type!=ASTER_NODE_DOCUMENT && !dom_is(n,"form")))return 0;
    DomNamedIndex *index;AsterStatus st=dom_named_index(n,&index);
    if(st!=ASTER_OK){script_status(ctx,st);return -1;}
    Names keys={0};bool doc=n->type==ASTER_NODE_DOCUMENT;int ret=0;
    for(uint32_t i=0;!doc && i<index->listed && !ret;++i)ret=append(ctx,n,obj,&keys,JS_NewAtomUInt32(ctx,i),true);
    for(size_t i=0;i<index->count && !ret;++i){
        AsterNode *el=index->items[i];
        for(unsigned j=0;j<2 && !ret;++j){
            AsterStringView key=dom_named_key(el,doc?DOM_NAME_DOCUMENT:DOM_NAME_CONTROL,j==0);uint32_t ignored;
            if(key.length && (doc || !index_key(key,&ignored)))
                ret=append(ctx,n,obj,&keys,JS_NewAtomLen(ctx,key.data,key.length),doc);
        }
        if(!doc)for(DomPastName *p=((DomForm *)n)->past;p && !ret;p=p->next){
            uint32_t ignored;if(p->element==el && !index_key((AsterStringView){p->name,p->length},&ignored))
                ret=append(ctx,n,obj,&keys,JS_NewAtomLen(ctx,p->name,p->length),false);
        }
    }
    js_free(ctx,keys.seen);
    if(ret){for(uint32_t i=0;i<keys.length;++i)JS_FreeAtom(ctx,keys.items[i].atom);js_free(ctx,keys.items);return -1;}
    *out=keys.items;*length=keys.length;return 0;
}
/* Held groups keep their original filter even if the form acquires a control
 * that takes precedence over its images for subsequent property reads. */
JSValue script_named_list(AsterScript *s,AsterNode *root,int kind,JSValueConst group,int64_t index,JSValueConst argument)
{
    JSContext *ctx=s->context;DomNamedIndex *c;
    AsterStatus st=dom_named_index(root,&c);if(st!=ASTER_OK)return script_status(ctx,st);
    size_t len,other_len=0;const char *name=JS_ToCStringLen(ctx,&len,group);if(!name)return JS_EXCEPTION;
    const char *other=index==-2?JS_ToCStringLen(ctx,&other_len,argument):NULL;
    if(index==-2 && !other){JS_FreeCString(ctx,name);return JS_EXCEPTION;}
    size_t count=0;AsterNode *match=NULL;
    for(size_t i=0;i<c->count;++i){
        AsterNode *el=c->items[i];
        if(!dom_named_matches(el,kind==COLLECTION_FORM_IMAGES?DOM_NAME_IMAGE:DOM_NAME_DOCUMENT,(AsterStringView){name,len}))continue;
        if(index==-2){
            AsterStringView id=dom_control_attr(el,"id",NULL),nm=dom_control_attr(el,"name",NULL);
            if(other_len && ((id.length==other_len && !memcmp(id.data,other,other_len)) ||
               (nm.length==other_len && !memcmp(nm.data,other,other_len)))){match=el;break;}
        }else if(count++==(uint64_t)index){match=el;break;}
    }
    JS_FreeCString(ctx,other);JS_FreeCString(ctx,name);
    if(index==-1)return JS_NewInt64(ctx,count);
    if(index==-3)return JS_NewString(ctx,"");
    return index==-4?JS_UNDEFINED:script_wrap(s,match);
}
