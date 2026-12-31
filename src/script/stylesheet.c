/* Aster | CSSStyleSheet lifecycle and CSSOM realm bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "stylesheet_internal.h"
#include "media.h"
#include "stylesheets_bytecode.inc"

JSClassID script_sheet_class,script_rule_class;
static void finalize(JSRuntime *rt,JSValue obj)
{
    SheetBinding *b=JS_GetOpaque(obj,script_sheet_class);if(!b)return;
    /* During cycle collection the sheet's finalizer may precede its rules. */
    for(SheetRule *r=b->held;r;r=r->next){
        r->sheet=NULL;r->snapshot=b->sheet->parsed;css_sheet_retain(r->snapshot);
    }
    b->sheet->binding=NULL;
    if(b->sheet->associated)aster_node_release(b->sheet->document->root);
    css_constructed_release(b->sheet);
    JS_FreeValueRT(rt,b->state);js_free_rt(rt,b->top);js_free_rt(rt,b);
}
static void mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *visit)
{
    SheetBinding *b=JS_GetOpaque(obj,script_sheet_class);
    if(b)JS_MarkValue(rt,b->state,visit);
}
static JSValue create(JSContext *ctx,JSValueConst proto,JSValueConst *argv)
{
    AsterDocument *doc=script_context(ctx)->document;HtmlBuffer base={0},resolved={0};
    AsterStatus st=dom_address_base(doc,&base);
    if(st==ASTER_OK && !JS_IsUndefined(argv[0])){
        const char *url=JS_ToCString(ctx,argv[0]);
        if(!url){html_buffer_free(doc->owner,&base);return JS_EXCEPTION;}
        st=dom_address_resolve(doc,html_string(&base),url,true,&resolved);JS_FreeCString(ctx,url);
        if(st==ASTER_OK){html_buffer_free(doc->owner,&base);base=resolved;resolved=(HtmlBuffer){0};}
    }
    const char *media=NULL;size_t len=0;CssConstructed *sheet=NULL;
    if(st==ASTER_OK){
        media=JS_ToCStringLen(ctx,&len,argv[2]);
        if(media)st=css_constructed_create(doc,(AsterStringView){base.data,base.length},(AsterStringView){media,len},
                                           JS_ToBool(ctx,argv[1]),&sheet);
    }
    html_buffer_free(doc->owner,&base);html_buffer_free(doc->owner,&resolved);
    if(st!=ASTER_OK){
        JS_FreeCString(ctx,media);
        return st==ASTER_INVALID?script_dom_error(ctx,"NotAllowedError","Invalid stylesheet base URL"):script_status(ctx,st);
    }
    if(!media)return JS_EXCEPTION;
    JS_FreeCString(ctx,media);
    JSValue obj=JS_NewObjectProtoClass(ctx,proto,script_sheet_class);
    if(JS_IsException(obj)){css_constructed_release(sheet);return obj;}
    SheetBinding *b=js_mallocz(ctx,sizeof(*b));
    if(!b){css_constructed_release(sheet);JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    b->sheet=sheet;b->indexed=true;b->state=JS_UNDEFINED;JS_SetOpaque(obj,b);return obj;
}

static JSValue associated(JSContext *ctx,AsterNode *node,JSValueConst proto)
{
    CssConstructed *s=NULL;
    AsterStatus st=css_sheet_associate(node,&s);
    if(st!=ASTER_OK)return script_status(ctx,st);
    SheetBinding *b=s->binding;
    if(b)return JS_DupValue(ctx,b->self);
    JSValue obj=JS_NewObjectProtoClass(ctx,proto,script_sheet_class);
    if(JS_IsException(obj))return obj;
    b=js_mallocz(ctx,sizeof(*b));
    if(!b){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    st=aster_node_retain(s->document->root);
    if(st!=ASTER_OK){js_free(ctx,b);JS_FreeValue(ctx,obj);return script_status(ctx,st);}
    ++s->references;b->sheet=s;b->state=JS_UNDEFINED;b->self=obj;s->binding=b;
    JS_SetOpaque(obj,b);return obj;
}
static JSValue catalog(JSContext *ctx,int op,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *n=script_node(ctx,self);if(!n)return JS_EXCEPTION;
    AsterNode *root=n;
    bool element=op==SHEET_FOR_STYLE || op==SHEET_FOR_LINK;
    if(element){
        if(!dom_is(n,op==SHEET_FOR_STYLE?"style":"link"))return JS_ThrowTypeError(ctx,"Illegal stylesheet owner");
        while(root->parent)root=root->parent;
        if(root->type!=ASTER_NODE_DOCUMENT && !dom_shadow_host(root))return JS_NULL;
    }else if(n->type!=ASTER_NODE_DOCUMENT && !dom_shadow_host(n))return JS_ThrowTypeError(ctx,"Document or ShadowRoot required");
    AsterNode **items;size_t count;
    AsterStatus st=css_sheet_catalog(root,&items,&count);
    if(st!=ASTER_OK)return script_status(ctx,st);
    if(op==SHEET_LIST_LENGTH)return JS_NewInt64(ctx,(int64_t)count);
    if(element){
        for(size_t i=0;i<count;++i)if(items[i]==n)return associated(ctx,n,argv[0]);
        return JS_NULL;
    }
    uint32_t index;if(argc!=2 || JS_ToUint32(ctx,&index,argv[0])<0)return JS_EXCEPTION;
    return index<count?associated(ctx,items[index],argv[1]):JS_NULL;
}
static JSValue media_access(JSContext *ctx,CssConstructed *s,int op,JSValueConst arg)
{
    if(op==SHEET_SET_MEDIA){
        size_t length;const char *text=JS_ToCStringLen(ctx,&length,arg);if(!text)return JS_EXCEPTION;
        CssSyntax next={0};AsterStatus st=length?css_tokenize(s->document->owner,text,length,false,&next):ASTER_OK;
        JS_FreeCString(ctx,text);
        if(st!=ASTER_OK)return script_status(ctx,st);
        css_syntax_destroy(&s->media);s->media=next;css_constructed_changed(s);return JS_UNDEFINED;
    }
    if(!JS_IsUndefined(arg)){
        int64_t index;if(JS_ToInt64(ctx,&index,arg)<0)return JS_EXCEPTION;
        uint32_t limit=s->media.count?(uint32_t)s->media.count-1:0,count=0;
        for(uint32_t begin=0;begin<limit;){
            uint32_t end=begin;
            while(end<limit && s->media.tokens[end].kind!=CSS_COMMA)end=css_skip(&s->media,end);
            if(index==(int64_t)count){
                HtmlBuffer item={0};
                AsterStatus st=css_media_text(s->document->owner,&s->media,(CssRange){begin,end},&item);
                JSValue result=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&item),item.length):script_status(ctx,st);
                html_buffer_free(s->document->owner,&item);return result;
            }
            ++count;begin=end+1;
        }
        return index<0?JS_NewUint32(ctx,count):JS_NULL;
    }
    if(!s->media.count)return JS_NewString(ctx,"");
    HtmlBuffer out={0};
    AsterStatus st=css_media_text(s->document->owner,&s->media,(CssRange){0,(uint32_t)s->media.count-1},&out);
    JSValue value=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&out),out.length):script_status(ctx,st);
    html_buffer_free(s->document->owner,&out);return value;
}

static JSValue edit_media(JSContext *ctx,CssConstructed *s,int op,JSValueConst arg)
{
    Aster *a=s->document->owner;
    size_t len;const char *v=JS_ToCStringLen(ctx,&len,arg);
    if(!v)return JS_EXCEPTION;
    CssSyntax one={0};HtmlBuffer needle={0},list={0};
    AsterStatus st=css_tokenize(a,v,len,false,&one);JS_FreeCString(ctx,v);
    bool matched=false,valid=st==ASTER_OK;
    uint32_t end=valid?(uint32_t)one.count-1:0;
    for(uint32_t i=0;valid && i<end;i=css_skip(&one,i))if(one.tokens[i].kind==CSS_COMMA)valid=false;
    if(valid)st=css_media_text(a,&one,(CssRange){0,end},&needle);
    css_syntax_destroy(&one);
    if(st==ASTER_OK && (!valid || !needle.length)){html_buffer_free(a,&needle);return JS_UNDEFINED;}
    uint32_t limit=s->media.count?(uint32_t)s->media.count-1:0;
    for(uint32_t begin=0;st==ASTER_OK && begin<limit;){
        uint32_t stop=begin;
        while(stop<limit && s->media.tokens[stop].kind!=CSS_COMMA)stop=css_skip(&s->media,stop);
        HtmlBuffer item={0};st=css_media_text(a,&s->media,(CssRange){begin,stop},&item);
        bool equal=st==ASTER_OK && item.length==needle.length && !memcmp(html_string(&item),html_string(&needle),needle.length);
        matched|=equal;
        if(st==ASTER_OK && !(equal && op==SHEET_DELETE_MEDIUM)){
            if((list.length && !html_buffer_append(a,&list,", ",2)) ||
               !html_buffer_append(a,&list,html_string(&item),item.length))st=ASTER_NOMEM;
        }
        html_buffer_free(a,&item);begin=stop+1;
    }
    bool add=op==SHEET_APPEND_MEDIUM && !matched;
    if(st==ASTER_OK && add && ((list.length && !html_buffer_append(a,&list,", ",2)) ||
       !html_buffer_append(a,&list,needle.data,needle.length)))st=ASTER_NOMEM;
    JSValue result=JS_UNDEFINED;
    if(st==ASTER_OK && op==SHEET_DELETE_MEDIUM && !matched)
        result=script_dom_error(ctx,"NotFoundError","Media query is absent");
    else if(st==ASTER_OK && (add || op==SHEET_DELETE_MEDIUM)){
        CssSyntax next={0};
        if(list.length)st=css_tokenize(a,list.data,list.length,false,&next);
        if(st==ASTER_OK){css_syntax_destroy(&s->media);s->media=next;css_constructed_changed(s);}
    }
    html_buffer_free(a,&list);html_buffer_free(a,&needle);return st==ASTER_OK?result:script_status(ctx,st);
}
static JSValue access(JSContext *ctx,JSValueConst unused,int argc,JSValueConst *argv)
{
    (void)unused;
    int32_t op;if(argc<2)return JS_ThrowTypeError(ctx,"CSSOM receiver required");
    if(JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    JSValueConst self=argv[1];argv+=2;argc-=2;
    if(op>=SHEET_LIST_LENGTH && op<=SHEET_FOR_LINK)return catalog(ctx,op,self,argc,argv);
    if(op==SHEET_NEW && argc==3)return create(ctx,self,argv);
    if(op==SHEET_ADOPT || op==SHEET_TRUNCATE || op==SHEET_VALIDATE_ADOPTION || op==SHEET_BRAND_DOC){
        AsterNode *root=script_node(ctx,self);if(!root)return JS_EXCEPTION;
        if(root->type!=ASTER_NODE_DOCUMENT && !dom_shadow_host(root))return JS_ThrowTypeError(ctx,"Document or ShadowRoot required");
        if(op==SHEET_BRAND_DOC)return JS_UNDEFINED;
        uint32_t index=0;if(argc<1 || JS_ToUint32(ctx,&index,argv[0])<0)return JS_EXCEPTION;
        if(op==SHEET_TRUNCATE)return script_status(ctx,css_adopt_truncate(root,index));
        if(argc<2)return JS_ThrowTypeError(ctx,"Sheet required");
        SheetBinding *b=JS_GetOpaque2(ctx,argv[1],script_sheet_class);if(!b)return JS_EXCEPTION;
        if(b->sheet->associated || b->sheet->document!=root->document)return script_dom_error(ctx,"NotAllowedError","Different constructor document");
        return op==SHEET_VALIDATE_ADOPTION?JS_UNDEFINED:script_status(ctx,css_adopt_set(root,index,b->sheet));
    }
    if(op==SHEET_STATE){
        JSValue *state;
        if(argc){
            SheetRule *r=JS_GetOpaque2(ctx,self,script_rule_class);if(!r)return JS_EXCEPTION;
            CssSheet *sheet=r->sheet?r->sheet->sheet->parsed:r->snapshot;
            int32_t want=1;
            if(JS_ToInt32(ctx,&want,argv[0])<0)return JS_EXCEPTION;
            CssRuleKind k=(CssRuleKind)sheet->rules[r->index].kind;
            if(want==1 && k!=CSS_STYLE_RULE && k!=CSS_FONT_FACE_RULE && k!=CSS_KEYFRAME_RULE)
                return JS_ThrowTypeError(ctx,"Rule does not have a style declaration");
            state=&r->state;
        }else{
            SheetBinding *b=JS_GetOpaque2(ctx,self,script_sheet_class);if(!b)return JS_EXCEPTION;
            state=&b->state;
        }
        if(JS_IsUndefined(*state)){
            JSValue val=JS_NewObjectProto(ctx,JS_NULL);if(JS_IsException(val))return val;
            *state=val;
        }
        return JS_DupValue(ctx,*state);
    }
    if((op>=RULE_PARENT && op<=RULE_TYPE) || (op>=RULE_PARENT_RULE && op<=RULE_KEYFRAME_FIND)){
        SheetRule *r=JS_GetOpaque2(ctx,self,script_rule_class);
        return r?script_rule_read(ctx,r,op,argc,argv):JS_EXCEPTION;
    }
    SheetBinding *b=JS_GetOpaque2(ctx,self,script_sheet_class);if(!b)return JS_EXCEPTION;
    JSValueConst arg=argc?argv[0]:JS_UNDEFINED;
    CssConstructed *s=b->sheet;
    if(op==SHEET_OWNER)return s->owner_node?script_wrap(script_context(ctx),s->owner_node):JS_NULL;
    if(op==SHEET_HREF || op==SHEET_TITLE){
        const HtmlBuffer *v=op==SHEET_HREF?&s->href:&s->title;
        return v->length?JS_NewStringLen(ctx,v->data,v->length):JS_NULL;
    }
    if(s->associated && (op==SHEET_LOCK || op==SHEET_REPLACE))
        return script_dom_error(ctx,"NotAllowedError","Only constructed stylesheets can be replaced");
    if(s->opaque && (op==SHEET_CHECK_RULES || op==SHEET_INSERT || op==SHEET_DELETE))
        return script_dom_error(ctx,"SecurityError","Cross-origin stylesheet rules");
    if(op==SHEET_CHECK_RULES)return JS_UNDEFINED;
    if(op==SHEET_APPEND_MEDIUM || op==SHEET_DELETE_MEDIUM)return edit_media(ctx,b->sheet,op,arg);
    if(op==SHEET_MEDIA || op==SHEET_SET_MEDIA)return media_access(ctx,b->sheet,op,arg);
    if(op==SHEET_DISABLED)return JS_NewBool(ctx,b->sheet->disabled);
    if(op==SHEET_SET_DISABLED){
        bool value=JS_ToBool(ctx,arg);
        if(value!=b->sheet->disabled){b->sheet->disabled=value;css_constructed_changed(b->sheet);}
        return JS_UNDEFINED;
    }
    if(!b->indexed && (op==SHEET_LENGTH || op==SHEET_ITEM || op==SHEET_INSERT || op==SHEET_DELETE)){
        if(script_sheet_index(ctx,s->parsed,&b->count,&b->top)<0)return JS_EXCEPTION;
        b->indexed=true;
    }
    if(op==SHEET_LENGTH)return JS_NewUint32(ctx,b->count);
    if(op==SHEET_LOCK || op==SHEET_UNLOCK){
        if(op==SHEET_LOCK && b->locked)return script_dom_error(ctx,"NotAllowedError","Stylesheet replacement pending");
        b->locked=op==SHEET_LOCK;return JS_UNDEFINED;
    }
    if(op==SHEET_REPLACE){
        if(b->locked)return script_dom_error(ctx,"NotAllowedError","Stylesheet replacement pending");
        size_t len;const char *text=JS_ToCStringLen(ctx,&len,arg);if(!text)return JS_EXCEPTION;
        CssSheet *next=NULL;AsterStatus st=css_constructed_parse(b->sheet,(AsterStringView){text,len},&next);
        JS_FreeCString(ctx,text);
        if(st!=ASTER_OK)return script_status(ctx,st);
        return script_sheet_commit(ctx,b,next,SHEET_REPLACE,0)<0?JS_EXCEPTION:JS_UNDEFINED;
    }
    uint32_t index;if(JS_ToUint32(ctx,&index,arg)<0)return JS_EXCEPTION;
    if(op==SHEET_ITEM && argc>1)return script_sheet_item(ctx,b,self,index,argv[1]);
    if(op==SHEET_DELETE)return script_sheet_edit(ctx,b,op,index,(AsterStringView){0});
    if(op==SHEET_INSERT && argc>1){
        size_t len;const char *text=JS_ToCStringLen(ctx,&len,argv[1]);if(!text)return JS_EXCEPTION;
        JSValue result=script_sheet_edit(ctx,b,op,index,(AsterStringView){text,len});JS_FreeCString(ctx,text);return result;
    }
    return JS_ThrowTypeError(ctx,"Invalid CSSOM operation");
}

int script_stylesheets_init(AsterScript *s,JSValueConst node_state,JSValueConst make_style)
{
    JSContext *ctx=s->context;JS_NewClassID(&script_sheet_class);JS_NewClassID(&script_rule_class);
    JSClassDef sheets={.class_name="CSSStyleSheet",.finalizer=finalize,.gc_mark=mark};
    JSClassDef rules={.class_name="CSSRule",.finalizer=script_rule_final,.gc_mark=script_rule_mark};
    if(script_ensure_class(s->runtime,script_sheet_class,&sheets)<0 || script_ensure_class(s->runtime,script_rule_class,&rules)<0)return -1;
    JSValue init=script_eval_builtin(ctx,stylesheets_bytecode,sizeof(stylesheets_bytecode));
    JSValue args[]={JS_NewCFunction(ctx,access,"sheetAccess",2),JS_DupValue(ctx,node_state),JS_DupValue(ctx,make_style),
                    JS_NewCFunction(ctx,script_rule_declaration,"ruleStyle",2)};
    bool ok=!JS_IsException(init);
    for(size_t i=0;i<4;++i)ok=ok && !JS_IsException(args[i]);
    JSValue result=ok?JS_Call(ctx,init,JS_UNDEFINED,4,args):JS_EXCEPTION;
    for(size_t i=0;i<4;++i)JS_FreeValue(ctx,args[i]);
    JS_FreeValue(ctx,init);ok=!JS_IsException(result);JS_FreeValue(ctx,result);return ok?0:-1;
}

int script_stylesheets_materialize(AsterScript *s)
{
    JSContext *ctx=s->context;
    JSValue ns=script_node_state_fn(ctx);
    JSValue ms=script_cssom_rule_style_fn(ctx);
    int rc=(JS_IsException(ns) || JS_IsException(ms)) ? -1 : script_stylesheets_init(s,ns,ms);
    JS_FreeValue(ctx,ms);
    JS_FreeValue(ctx,ns);
    return rc;
}
