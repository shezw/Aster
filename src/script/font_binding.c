/* Aster | Script bindings for native font faces | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "font_registry.h"

typedef struct ScriptFontFace {
    AsterScript *script;
    CssFontObject *object;
    struct ScriptFontFace *next,*prev;
    JSValue self,notify,hold;
    bool queued;
} ScriptFontFace;
static JSClassID face_class;
static void finalize(JSRuntime *rt,JSValue value)
{
    ScriptFontFace *b=JS_GetOpaque(value,face_class);if(!b)return;
    if(b->prev)b->prev->next=b->next;else b->script->font_faces=b->next;
    if(b->next)b->next->prev=b->prev;
    b->object->binding=NULL;b->object->state_changed=NULL;
    JS_FreeValueRT(rt,b->notify);css_font_release(b->object);aster_free(b->script->owner,b);
}
static void mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *fn)
{
    ScriptFontFace *b=JS_GetOpaque(value,face_class);if(b)JS_MarkValue(rt,b->notify,fn);
}
static JSValue settle(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;ScriptFontFace *b=JS_GetOpaque(argv[0],face_class);
    b->queued=false;if(JS_IsUndefined(b->notify))return JS_UNDEFINED;
    JSValue callback=b->notify;b->notify=JS_UNDEFINED;
    JSValue args[]={JS_NewBool(ctx,b->object->state==FONT_LOADED),JS_NewBool(ctx,b->object->syntax_error || b->object->binary_source)};
    JSValue result=JS_Call(ctx,callback,JS_UNDEFINED,2,args);
    JS_FreeValue(ctx,callback);return result;
}
static void notify(CssFontObject *object)
{
    ScriptFontFace *b=object->binding;
    if(!b || JS_IsUndefined(b->notify))return;
    JSContext *ctx=b->script->context;
    if(object->state==FONT_LOADING && JS_IsUndefined(b->hold))b->hold=JS_DupValue(ctx,b->self);
    if(object->state<FONT_LOADED || b->queued)return;
    if(JS_EnqueueJob(ctx,settle,1,&b->self)<0){b->script->owner->task_error=ASTER_NOMEM;return;}
    b->queued=true;JSValue hold=b->hold;b->hold=JS_UNDEFINED;JS_FreeValue(ctx,hold);
}
static JSValue wrap(AsterScript *s,CssFontObject *object,JSValueConst prototype)
{
    if(object->binding)return JS_DupValue(s->context,((ScriptFontFace *)object->binding)->self);
    JSValue result=JS_NewObjectProtoClass(s->context,prototype,face_class);
    if(JS_IsException(result))return result;
    ScriptFontFace *b=aster_allocate(s->owner,sizeof(*b));
    if(!b){JS_FreeValue(s->context,result);return JS_ThrowOutOfMemory(s->context);}
    *b=(ScriptFontFace){.script=s,.object=object,.self=result,.notify=JS_UNDEFINED,.hold=JS_UNDEFINED,.next=s->font_faces};
    if(b->next)b->next->prev=b;s->font_faces=b;
    css_font_retain(object);object->binding=b;object->state_changed=notify;JS_SetOpaque(result,b);return result;
}
static AsterStatus read_descriptor(JSContext *ctx,CssFontObject *object,CssFaceDescriptor key,JSValueConst value)
{
    size_t length;const char *text=JS_ToCStringLen(ctx,&length,value);if(!text)return ASTER_NOMEM;
    AsterStatus status=css_font_set_value(object,key,(AsterStringView){text,length});JS_FreeCString(ctx,text);return status;
}
static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;if(argc!=5)return JS_ThrowTypeError(ctx,"FontFace arguments required");
    AsterScript *s=script_context(ctx);CssFontObject *object=css_font_new(s->owner);
    if(!object)return JS_ThrowOutOfMemory(ctx);
    object->from_script=true;object->binary_source=!JS_IsString(argv[2]);
    AsterStatus status=dom_address_base(s->document,&object->base);
    for(unsigned key=0;status==ASTER_OK && key<CSS_FACE_DESCRIPTOR_COUNT;++key){
        if(key==CSS_FACE_SRC)continue;
        JSValue value=JS_GetPropertyUint32(ctx,argv[1],key);
        if(JS_IsException(value))status=ASTER_NOMEM;
        else if(!JS_IsUndefined(value))status=read_descriptor(ctx,object,(CssFaceDescriptor)key,value);
        JS_FreeValue(ctx,value);
    }
    if(status==ASTER_OK && object->binary_source){
        uint64_t offset=0,count=0;size_t length=0;
        uint8_t *bytes=JS_GetArrayBuffer(ctx,&length,argv[2]);
        if(!bytes || JS_ToIndex(ctx,&offset,argv[3])<0 || JS_ToIndex(ctx,&count,argv[4])<0){
            css_font_release(object);return JS_EXCEPTION;
        }
        if(offset>length || count>length-offset)status=ASTER_INVALID;
        else if(!html_buffer_append(s->owner,&object->binary,(const char *)bytes+(size_t)offset,(size_t)count))status=ASTER_NOMEM;
    }else if(status==ASTER_OK)status=read_descriptor(ctx,object,CSS_FACE_SRC,argv[2]);
    if(status==ASTER_INVALID){object->syntax_error=true;object->state=FONT_ERROR;status=ASTER_OK;}
    object->face.valid=!object->syntax_error;
    JSValue result=status==ASTER_OK?wrap(s,object,argv[0]):script_status(ctx,status);
    css_font_release(object);return result;
}
static JSValue face_get(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;ScriptFontFace *b=argc?JS_GetOpaque2(ctx,argv[0],face_class):NULL;if(!b)return JS_EXCEPTION;
    int32_t key;if(argc<2 || JS_ToInt32(ctx,&key,argv[1])<0)return JS_EXCEPTION;
    CssFontObject *f=b->object;
    if(key==CSS_FACE_DESCRIPTOR_COUNT){
        static const char *const states[]={"unloaded","loading","loaded","error"};return JS_NewString(ctx,states[f->state]);
    }
    if(key<0 || key>=CSS_FACE_DESCRIPTOR_COUNT)return JS_UNDEFINED;
    if(f->specified[key].length)return JS_NewStringLen(ctx,f->specified[key].data,f->specified[key].length);
    if(key==CSS_FACE_FAMILY)return JS_NewStringLen(ctx,html_string(&f->face.family),f->face.family.length);
    static const char *const defaults[]={"","","normal","normal","normal","U+0-10FFFF","auto"};
    if(f->sheet){
        const char *const names[]={"font-family","src","font-weight","font-style","font-stretch","unicode-range","font-display"};
        const CssRule *rule=&f->sheet->rules[f->rule];const CssSyntax *syntax=&f->sheet->syntax;
        for(size_t i=rule->declaration_count;i;--i){
            const CssDeclaration *decl=&f->sheet->declarations[rule->first_declaration+i-1];
            if(!decl->important && css_equal(syntax,decl->name,names[key],true)){
                uint32_t start=syntax->tokens[decl->value.begin].start,end=syntax->tokens[decl->value.end].start;
                return JS_NewStringLen(ctx,syntax->input.data+start,end-start);
            }
        }
    }
    return JS_NewString(ctx,defaults[key]);
}
static JSValue watch(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;ScriptFontFace *b=argc?JS_GetOpaque2(ctx,argv[0],face_class):NULL;if(!b)return JS_EXCEPTION;
    if(argc<2 || !JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Callback required");
    JS_FreeValue(ctx,b->notify);b->notify=JS_DupValue(ctx,argv[1]);notify(b->object);return JS_UNDEFINED;
}
static JSValue request(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;ScriptFontFace *b=argc?JS_GetOpaque2(ctx,argv[0],face_class):NULL;if(!b)return JS_EXCEPTION;
    CssFontObject *f=b->object;if(f->state!=FONT_UNLOADED)return JS_UNDEFINED;
    AsterDocument *d=b->script->document;
    if(!d->view_font_request){css_font_state(f,FONT_ERROR);return JS_UNDEFINED;}
    AsterStatus status=d->view_font_request(d->view,f);
    if(status!=ASTER_OK){css_font_state(f,FONT_ERROR);return script_status(ctx,status);}
    return JS_UNDEFINED;
}
typedef struct {AsterScript *s;JSValue array;uint32_t count;CssDocumentStyle *registry;} Entries;
static AsterStatus append(CssFontObject *object,void *opaque)
{
    Entries *result=opaque;JSContext *ctx=result->s->context;
    JSValue face=wrap(result->s,object,result->s->font_prototype);if(JS_IsException(face))return ASTER_NOMEM;
    if(result->registry){
        JSValue serial=JS_NewInt64(ctx,(int64_t)css_font_membership(object,result->registry));
        if(JS_SetPropertyUint32(ctx,result->array,result->count++,serial)<0){JS_FreeValue(ctx,face);return ASTER_NOMEM;}
    }
    return JS_SetPropertyUint32(ctx,result->array,result->count++,face)<0?ASTER_NOMEM:ASTER_OK;
}
typedef struct {CssFontObject *object;bool found;uint32_t count;} Membership;
static AsterStatus member(CssFontObject *object,void *opaque)
{Membership *m=opaque;++m->count;if(m->object==object)m->found=true;return ASTER_OK;}
enum {SET_LIST,SET_ADD,SET_DELETE,SET_CLEAR,SET_MATCH,SET_HAS,SET_SIZE};
static JSValue collection(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)self;AsterScript *s=script_context(ctx);AsterNode *node=argc?script_node(ctx,argv[0]):NULL;
    if(!node || node->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document required");
    AsterDocument *doc=node->document;CssDocumentStyle *style;
    AsterStatus status=css_document_style_acquire(doc,&style);if(status!=ASTER_OK)return script_status(ctx,status);
    if(op==SET_SIZE || op==SET_HAS){
        ScriptFontFace *b=NULL;
        if(op==SET_HAS){b=argc>1?JS_GetOpaque2(ctx,argv[1],face_class):NULL;if(!b)return JS_EXCEPTION;}
        if(b && b->object->from_script)return JS_NewBool(ctx,css_font_membership(b->object,style)!=0);
        Membership m={.object=b?b->object:NULL};status=css_fonts_visit(style,member,&m);
        if(status!=ASTER_OK)return script_status(ctx,status);
        return op==SET_SIZE?JS_NewUint32(ctx,m.count):JS_NewBool(ctx,m.found);
    }
    if(op==SET_CLEAR){css_fonts_clear(style);return JS_UNDEFINED;}
    if(op==SET_ADD || op==SET_DELETE){
        ScriptFontFace *b=argc>1?JS_GetOpaque2(ctx,argv[1],face_class):NULL;if(!b)return JS_EXCEPTION;
        if(op==SET_DELETE)return JS_NewBool(ctx,css_fonts_remove(style,b->object));
        if(!b->object->from_script && (status=css_fonts_refresh(style,NULL))!=ASTER_OK)return script_status(ctx,status);
        status=css_fonts_add(style,b->object);
        if(status==ASTER_INVALID)return script_dom_error(ctx,"InvalidModificationError","CSS-connected face");
        return status==ASTER_OK?JS_NewBool(ctx,!b->object->connected):script_status(ctx,status);
    }
    uint64_t version=0;
    if(op==SET_LIST){
        int64_t known=-1;
        if(argc>1 && JS_ToInt64(ctx,&known,argv[1])<0)return JS_EXCEPTION;
        status=css_fonts_refresh(style,&version);if(status!=ASTER_OK)return script_status(ctx,status);
        if(known>=0 && version==(uint64_t)known)return JS_UNDEFINED;
    }
    Entries result={.s=s,.array=JS_NewArray(ctx),.registry=op==SET_LIST?style:NULL};
    if(JS_IsException(result.array))return JS_EXCEPTION;
    if(op==SET_LIST){
        if(JS_SetPropertyUint32(ctx,result.array,result.count++,JS_NewInt64(ctx,(int64_t)version))<0)status=ASTER_NOMEM;
        else status=css_fonts_visit(style,append,&result);
    }
    else if(argc==3){
        size_t n=0,m=0;const char *font=JS_ToCStringLen(ctx,&n,argv[1]),*text=JS_ToCStringLen(ctx,&m,argv[2]);
        if(!font || !text)status=ASTER_NOMEM;
        else if(doc->view_font_match)status=doc->view_font_match(doc->view,(AsterStringView){font,n},(AsterStringView){text,m},append,&result);
        else status=ASTER_UNSUPPORTED;
        JS_FreeCString(ctx,font);JS_FreeCString(ctx,text);
    }else status=ASTER_INVALID;
    if(status==ASTER_OK)return result.array;
    JS_FreeValue(ctx,result.array);
    return status==ASTER_INVALID?script_dom_error(ctx,"SyntaxError","Invalid font shorthand"):script_status(ctx,status);
}
int script_face_api(AsterScript *s,JSValue api)
{
    JS_NewClassID(&face_class);
    JSClassDef cls={.class_name="FontFace",.finalizer=finalize,.gc_mark=mark};
    static const JSCFunctionListEntry methods[]={
        JS_CFUNC_DEF("create",5,create),JS_CFUNC_DEF("get",2,face_get),JS_CFUNC_DEF("watch",2,watch),JS_CFUNC_DEF("request",1,request),
        JS_CFUNC_MAGIC_DEF("list",1,collection,SET_LIST),JS_CFUNC_MAGIC_DEF("add",2,collection,SET_ADD),
        JS_CFUNC_MAGIC_DEF("remove",2,collection,SET_DELETE),JS_CFUNC_MAGIC_DEF("clear",1,collection,SET_CLEAR),
        JS_CFUNC_MAGIC_DEF("has",2,collection,SET_HAS),JS_CFUNC_MAGIC_DEF("size",1,collection,SET_SIZE),
        JS_CFUNC_MAGIC_DEF("match",3,collection,SET_MATCH)
    };
    if(script_ensure_class(s->runtime,face_class,&cls)<0)return -1;
    return JS_SetPropertyFunctionList(s->context,api,methods,sizeof(methods)/sizeof(*methods));
}
void script_faces_close(AsterScript *s)
{
    /* Releasing a pending promise may finalize other faces through its
     * captured variables. Pin the weak list until its callbacks are inert. */
    for(ScriptFontFace *b=s->font_faces;b;b=b->next){
        JS_DupValue(s->context,b->self);
        b->object->state_changed=NULL;
    }
    for(ScriptFontFace *b=s->font_faces;b;){
        ScriptFontFace *next=b->next;
        JSValue hold=b->hold;
        b->hold=JS_UNDEFINED;
        JS_FreeValue(s->context,hold);
        JS_FreeValue(s->context,b->self);
        b=next;
    }
    JS_FreeValue(s->context,s->font_prototype);s->font_prototype=JS_UNDEFINED;
}
