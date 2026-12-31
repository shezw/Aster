/* Aster | Typed UI events for platform input and Web IDL constructors | 2026-11-23
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/editor_commands.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

enum { UI=1, MOUSE=2, POINTER=4, KEYBOARD=8, FOCUS=16, WHEEL=32, COMPOSITION=64,
       INPUT=128, TRANSITION=256, ANIMATION=512, BASE=1024, SUBMIT=2048, HASH_CHANGE=4096, POP_STATE=8192, TOGGLE=16384, CLIPBOARD=32768, REJECTION=65536, RUNTIME_ERROR=131072 };
static const struct { int own, inherited; } interfaces[]={
    [DOM_UI_MOUSE]={MOUSE,UI}, [DOM_UI_POINTER]={POINTER,MOUSE|UI}, [DOM_UI_KEYBOARD]={KEYBOARD,UI},
    [DOM_UI_FOCUS]={FOCUS,UI}, [DOM_UI_WHEEL]={WHEEL,MOUSE|UI}, [DOM_UI_COMPOSITION]={COMPOSITION,UI},
    [DOM_UI_INPUT]={INPUT,UI}, [DOM_UI_EVENT]={BASE,0}, [DOM_UI_TRANSITION]={TRANSITION,0},
    [DOM_UI_ANIMATION]={ANIMATION,0}, [DOM_UI_BASE]={UI,0}, [DOM_UI_SUBMIT]={SUBMIT,0},
    [DOM_UI_HASH_CHANGE]={HASH_CHANGE,0}, [DOM_UI_POP_STATE]={POP_STATE,0}, [DOM_UI_TOGGLE]={TOGGLE,0}, [DOM_UI_CLIPBOARD]={CLIPBOARD,0},
    [DOM_PROMISE_REJECTION]={REJECTION,0}, [DOM_RUNTIME_ERROR]={RUNTIME_ERROR,0}
};
enum { KEY,CODE,POINTER_NAME,DATA,INPUT_NAME,ANIM_NAME,PSEUDO,STRING_COUNT };
typedef struct {
    double screen_x,screen_y,altitude,azimuth,width,height;
    float tangential;
    int32_t movement_x,movement_y,tilt_x,tilt_y;
    uint32_t twist,char_code,delta_mode;
    double delta_z;
} ExtendedFields;

struct ScriptUIData {
    JSValue related, values[STRING_COUNT];
    DomEventOffset resolve_offset;
    bool offset_ready;
    ExtendedFields *extended; /* Author-supplied non-default geometry and legacy fields. */
    double x,y,page_x,page_y,offset_x,offset_y,dx,dy,elapsed;
    float pressure;
    uint32_t modifiers,buttons;
    union { uint32_t location,error_line; };
    union { uint32_t key_code,error_column; };
    int32_t button,id,detail;
    unsigned platform_pointer;
    bool primary,repeat,composing,view;
};
typedef struct ScriptUIData UIData;

/* KeyboardEvent.keyCode/which for trusted keydown and keyup. Prefer the
 * logical key for letters (keyboard layout), and unshifted physical keys for
 * punctuation and numpad values. Text input events carry characters instead. */
static unsigned platform_key_code(const AsterInput *input)
{
    const char *key=input->key,*code=input->code;
    static const struct { const char *name; unsigned value; } named[]={
        {"Backspace",8},{"Tab",9},{"Enter",13},{"Shift",16},{"Control",17},{"Alt",18},
        {"Pause",19},{"CapsLock",20},{"Escape",27},{" ",32},{"PageUp",33},{"PageDown",34},
        {"End",35},{"Home",36},{"ArrowLeft",37},{"ArrowUp",38},{"ArrowRight",39},{"ArrowDown",40},
        {"PrintScreen",44},{"Insert",45},{"Delete",46},{"Meta",91},{"ContextMenu",93},
        {"NumLock",144},{"ScrollLock",145}
    };
    static const struct { const char *code; unsigned value; } symbols[]={
        {"NumpadMultiply",106},{"NumpadAdd",107},{"NumpadComma",108},{"NumpadSubtract",109},
        {"NumpadDecimal",110},{"NumpadDivide",111},{"Semicolon",186},{"Equal",187},{"Comma",188},
        {"Minus",189},{"Period",190},{"Slash",191},{"Backquote",192},{"BracketLeft",219},
        {"Backslash",220},{"BracketRight",221},{"Quote",222},{"IntlBackslash",226}
    };
    if(!strncmp(code,"Numpad",6) && code[6]>='0' && code[6]<='9' && !code[7] &&
       key[0]>='0' && key[0]<='9' && !key[1])return 96+code[6]-'0';
    if(key[0] && !key[1]){
        unsigned c=(unsigned char)key[0];
        if(c>='a' && c<='z')return c-'a'+'A';
        if((c>='A' && c<='Z') || (c>='0' && c<='9'))return c;
    }
    if(!strncmp(code,"Digit",5) && code[5]>='0' && code[5]<='9' && !code[6])return code[5];
    if(key[0]=='F' && key[1]>='1' && key[1]<='9'){
        unsigned f=key[1]-'0';size_t i=2;
        if(key[i]>='0' && key[i]<='9')f=f*10+key[i++]-'0';
        if(!key[i] && f<=24)return 111+f;
    }
    for(size_t i=0;i<sizeof named/sizeof *named;++i)if(!strcmp(key,named[i].name))return named[i].value;
    for(size_t i=0;i<sizeof symbols/sizeof *symbols;++i)if(!strcmp(code,symbols[i].code))return symbols[i].value;
    return 0;
}

JSValue *script_ui_related(UIData *d,int mask)
{ return d && (mask&(MOUSE|FOCUS))?&d->related:NULL; }

bool script_mouse_point(JSContext *ctx,JSValueConst event,double *x,double *y)
{
    UIData *d=script_event_ui(ctx,event,MOUSE);
    if(!d)return false;
    *x=d->x;*y=d->y;return true;
}
void script_ui_reset_offset(UIData *d)
{if(d)d->offset_ready=false;}

void script_ui_data_mark(JSRuntime *rt,UIData *d,JS_MarkFunc *mark)
{
    if (!d) return;
    JS_MarkValue(rt,d->related,mark);
    for (size_t i=0;i<STRING_COUNT;++i) JS_MarkValue(rt,d->values[i],mark);
}
void script_ui_data_free(JSRuntime *rt,UIData *d)
{
    if (!d) return;
    JS_FreeValueRT(rt,d->related);
    for (size_t i=0;i<STRING_COUNT;++i) JS_FreeValueRT(rt,d->values[i]);
    js_free_rt(rt,d->extended);
    js_free_rt(rt,d);
}
static UIData *allocate_data(JSContext *ctx,int kind)
{
    UIData *d=js_mallocz(ctx,sizeof(*d));
    if (d) {
        d->related=JS_NULL;
        for (size_t i=0;i<STRING_COUNT;++i) d->values[i]=JS_UNDEFINED;
        if (kind==DOM_UI_INPUT) d->values[DATA]=JS_NULL;
    }
    return d;
}

enum Conversion { BOOL,DOUBLE,FLOAT,LONG,ULONG,SHORT,USHORT,STRING,NULLABLE_STRING,
                  OBJECT_REQUIRED,ANY_VALUE,MODIFIER,WINDOW_VALUE,RELATED_VALUE,SUBMITTER_VALUE,STATE_VALUE,TRANSFER,RANGES,WHICH_MOUSE,WHICH_KEY };
typedef struct {
    const char *name;
    unsigned interfaces,offset;
    enum Conversion conversion;
    unsigned flags;
    double fallback;
} Member;
enum { EXTENDED=1, HIDDEN=2, GETTER_ONLY=4 };
#define MEMBER(name,mask,conv,slot) {name,mask,offsetof(UIData,slot),conv,0,0}
#define EXTRA(name,mask,conv,slot,def) {name,mask,offsetof(ExtendedFields,slot),conv,EXTENDED,def}
#define TEXT(name,mask,slot) {name,mask,slot,STRING,0,0}
#define MOD(name,bit,flags) {name,MOUSE|KEYBOARD,bit,MODIFIER,flags,0}
#define ALIAS(name,mask,slot) {name,mask,offsetof(UIData,slot),DOUBLE,GETTER_ONLY,0}
/* Dictionary traversal follows inheritance order, then lexical member order
 * within each dictionary. The same descriptors install brand-checked getters. */
static const Member members[]={
    MEMBER("detail",UI,LONG,detail), MEMBER("view",UI,WINDOW_VALUE,view),
    MOD("altKey",ASTER_MOD_ALT,0), MOD("ctrlKey",ASTER_MOD_CONTROL,0), MOD("metaKey",ASTER_MOD_META,0),
    MOD("modifierAltGraph",1u<<6,HIDDEN), MOD("modifierCapsLock",ASTER_MOD_CAPS_LOCK,HIDDEN),
    MOD("modifierFn",1u<<7,HIDDEN), MOD("modifierFnLock",1u<<8,HIDDEN), MOD("modifierHyper",1u<<9,HIDDEN),
    MOD("modifierNumLock",ASTER_MOD_NUM_LOCK,HIDDEN), MOD("modifierScrollLock",1u<<10,HIDDEN),
    MOD("modifierSuper",1u<<11,HIDDEN), MOD("modifierSymbol",1u<<12,HIDDEN), MOD("modifierSymbolLock",1u<<13,HIDDEN),
    MOD("shiftKey",ASTER_MOD_SHIFT,0),
    MEMBER("button",MOUSE,SHORT,button), MEMBER("buttons",MOUSE,USHORT,buttons),
    MEMBER("clientX",MOUSE,DOUBLE,x), MEMBER("clientY",MOUSE,DOUBLE,y),
    EXTRA("movementX",MOUSE,LONG,movement_x,0), EXTRA("movementY",MOUSE,LONG,movement_y,0),
    {"relatedTarget",MOUSE|FOCUS,0,RELATED_VALUE,0,0},
    {"submitter",SUBMIT,0,SUBMITTER_VALUE,0,0},
    TEXT("newURL",HASH_CHANGE,CODE), TEXT("oldURL",HASH_CHANGE,KEY),
    TEXT("oldState",TOGGLE,KEY), TEXT("newState",TOGGLE,CODE),
    {"source",TOGGLE,0,SUBMITTER_VALUE,0,0},
    {"clipboardData",CLIPBOARD,0,TRANSFER,0,0},
    {"state",POP_STATE,0,STATE_VALUE,0,0},
    {"promise",REJECTION,0,OBJECT_REQUIRED,0,0}, {"reason",REJECTION,1,ANY_VALUE,0,0},
    MEMBER("colno",RUNTIME_ERROR,ULONG,error_column), {"error",RUNTIME_ERROR,0,STATE_VALUE,0,0},
    TEXT("filename",RUNTIME_ERROR,CODE), MEMBER("lineno",RUNTIME_ERROR,ULONG,error_line), TEXT("message",RUNTIME_ERROR,KEY),
    EXTRA("screenX",MOUSE,DOUBLE,screen_x,0), EXTRA("screenY",MOUSE,DOUBLE,screen_y,0),
    EXTRA("altitudeAngle",POINTER,DOUBLE,altitude,1.5707963267948966), EXTRA("azimuthAngle",POINTER,DOUBLE,azimuth,0),
    EXTRA("height",POINTER,DOUBLE,height,1), MEMBER("isPrimary",POINTER,BOOL,primary),
    MEMBER("pointerId",POINTER,LONG,id), TEXT("pointerType",POINTER,POINTER_NAME),
    MEMBER("pressure",POINTER,FLOAT,pressure), EXTRA("tangentialPressure",POINTER,FLOAT,tangential,0),
    EXTRA("tiltX",POINTER,LONG,tilt_x,0), EXTRA("tiltY",POINTER,LONG,tilt_y,0),
    EXTRA("twist",POINTER,ULONG,twist,0), EXTRA("width",POINTER,DOUBLE,width,1),
    EXTRA("charCode",KEYBOARD,ULONG,char_code,0), TEXT("code",KEYBOARD,CODE),
    {"data",INPUT|COMPOSITION,DATA,NULLABLE_STRING,0,0}, {"dataTransfer",INPUT,0,TRANSFER,0,0},
    TEXT("inputType",INPUT,INPUT_NAME), MEMBER("isComposing",INPUT|KEYBOARD,BOOL,composing),
    TEXT("key",KEYBOARD,KEY), MEMBER("keyCode",KEYBOARD,ULONG,key_code),
    MEMBER("location",KEYBOARD,ULONG,location), MEMBER("repeat",KEYBOARD,BOOL,repeat),
    {"targetRanges",INPUT,0,RANGES,HIDDEN,0},
    EXTRA("deltaMode",WHEEL,ULONG,delta_mode,0), MEMBER("deltaX",WHEEL,DOUBLE,dx), MEMBER("deltaY",WHEEL,DOUBLE,dy),
    EXTRA("deltaZ",WHEEL,DOUBLE,delta_z,0),
    TEXT("animationName",ANIMATION,ANIM_NAME), MEMBER("elapsedTime",TRANSITION|ANIMATION,DOUBLE,elapsed),
    TEXT("propertyName",TRANSITION,ANIM_NAME), TEXT("pseudoElement",TRANSITION|ANIMATION,PSEUDO),
    ALIAS("pageX",MOUSE,page_x), ALIAS("pageY",MOUSE,page_y),
    ALIAS("offsetX",MOUSE,offset_x), ALIAS("offsetY",MOUSE,offset_y),
    ALIAS("x",MOUSE,x), ALIAS("y",MOUSE,y),
    {"which",MOUSE,0,WHICH_MOUSE,GETTER_ONLY,0}, {"which",KEYBOARD,0,WHICH_KEY,GETTER_ONLY,0}
};
enum { MEMBER_COUNT=sizeof(members)/sizeof(*members) };
static JSValue read_member(JSContext *ctx,JSValueConst self,int magic)
{
    int kind=magic/MEMBER_COUNT;
    const Member *m=&members[magic%MEMBER_COUNT];
    UIData *d=script_event_ui(ctx,self,interfaces[kind].own);
    if (!d) return JS_EXCEPTION;
    if(d->resolve_offset && (m->flags&GETTER_ONLY) &&
       (m->offset==offsetof(UIData,offset_x) || m->offset==offsetof(UIData,offset_y))){
        AsterNode *target=script_event_dispatch_target(ctx,self);
        if(!target)return JS_NewFloat64(ctx,m->offset==offsetof(UIData,offset_x)?d->page_x:d->page_y);
        if(!d->offset_ready){
            AsterStatus status=d->resolve_offset(target->document->view,target,d->x,d->y,&d->offset_x,&d->offset_y);
            if(status!=ASTER_OK)return script_status(ctx,status);
            d->offset_ready=true;
        }
    }
    const void *base=d;
    if (m->flags&EXTENDED) {
        if (!d->extended) return JS_NewFloat64(ctx,m->fallback);
        base=d->extended;
    }
    /* Offsets for text and modifier members are indices/bit masks. */
    switch (m->conversion) {
    case OBJECT_REQUIRED: case ANY_VALUE: return JS_DupValue(ctx,d->values[m->offset]);
    case MODIFIER: return JS_NewBool(ctx,d->modifiers&m->offset);
    case STATE_VALUE: case SUBMITTER_VALUE: case RELATED_VALUE: return JS_DupValue(ctx,d->related);
    case WINDOW_VALUE: return d->view?JS_GetGlobalObject(ctx):JS_NULL;
    case TRANSFER: return JS_DupValue(ctx,d->related);
    case STRING: case NULLABLE_STRING: {
        JSValue value=d->values[m->offset];
        if (!JS_IsUndefined(value)) return JS_DupValue(ctx,value);
        if (m->offset==POINTER_NAME && d->platform_pointer)
            return JS_NewString(ctx,d->platform_pointer==1?"mouse":"touch");
        return JS_NewString(ctx,"");
    }
    case WHICH_MOUSE: return JS_NewInt32(ctx,d->button+1);
    case WHICH_KEY: return JS_NewUint32(ctx,d->key_code?d->key_code:d->extended?d->extended->char_code:0);
    default: break;
    }
    const void *slot=(const char *)base+m->offset;
    switch (m->conversion) {
    case BOOL: return JS_NewBool(ctx,*(const bool *)slot);
    case DOUBLE: return JS_NewFloat64(ctx,*(const double *)slot);
    case FLOAT: return JS_NewFloat64(ctx,*(const float *)slot);
    case ULONG: case USHORT: return JS_NewUint32(ctx,*(const uint32_t *)slot);
    default: return JS_NewInt32(ctx,*(const int32_t *)slot);
    }
}
static int convert_member(JSContext *ctx,UIData *d,int kind,const Member *m,JSValueConst value)
{
    AsterScript *s=script_context(ctx);
    switch(m->conversion) {
    case OBJECT_REQUIRED:
        if (!JS_IsObject(value) && !JS_IsFunction(ctx, value)) { JS_ThrowTypeError(ctx,"promise must be an object"); return -1; }
        /* fall through */
    case ANY_VALUE: d->values[m->offset]=JS_DupValue(ctx,value);return 0;
    case STATE_VALUE: d->related=JS_DupValue(ctx,value);return 0;
    case SUBMITTER_VALUE: {
        if(JS_IsNull(value))return 0;
        AsterNode *node=script_node(ctx,value);
        if(!node)return -1;
        if(node->type!=ASTER_NODE_ELEMENT || (kind!=DOM_UI_TOGGLE && node->ns!=ASTER_NS_HTML)){
            JS_ThrowTypeError(ctx,kind==DOM_UI_TOGGLE?"source must be an Element":"submitter must be an HTMLElement");return -1;
        }
        d->related=JS_DupValue(ctx,value);return 0;
    }
    case MODIFIER:
        if (JS_ToBool(ctx,value)) d->modifiers|=m->offset;
        return 0;
    case STRING: case NULLABLE_STRING:
        d->values[m->offset]=m->conversion==NULLABLE_STRING && kind==DOM_UI_INPUT && JS_IsNull(value)?
            JS_NULL:JS_ToString(ctx,value);
        return JS_IsException(d->values[m->offset])?-1:0;
    case WINDOW_VALUE: case RELATED_VALUE: {
        if (JS_IsNull(value)) return 0;
        JSValue global=JS_GetGlobalObject(ctx);
        int valid=JS_StrictEq(ctx,value,global);
        JS_FreeValue(ctx,global);
        if (!valid && m->conversion==RELATED_VALUE) {
            JSValue ctor=JS_GetPropertyStr(ctx,s->helpers,"eventTargetClass");
            valid=JS_IsException(ctor)?-1:JS_IsInstanceOf(ctx,value,ctor);
            JS_FreeValue(ctx,ctor);
            if (valid<0) return -1;
        }
        if (!valid) { JS_ThrowTypeError(ctx,"%s requires a compatible target",m->name); return -1; }
        if (m->conversion==WINDOW_VALUE) d->view=true;
        else d->related=JS_DupValue(ctx,value);
        return 0;
    }
    case TRANSFER:
        if(!JS_IsNull(value) && !script_is_transfer(value)){JS_ThrowTypeError(ctx,"Expected a DataTransfer");return -1;}
        d->related=JS_DupValue(ctx,value);
        return 0;
    case RANGES: {
        JSValue fn=JS_GetPropertyStr(ctx,s->helpers,"validateRanges");
        JSValue result=JS_IsException(fn)?JS_EXCEPTION:JS_Call(ctx,fn,JS_UNDEFINED,1,&value);
        int status=JS_IsException(result)?-1:0;
        JS_FreeValue(ctx,fn); JS_FreeValue(ctx,result);
        return status;
    }
    default: break;
    }
    void *base=d;
    if (m->flags&EXTENDED) {
        if (!d->extended) {
            d->extended=js_mallocz(ctx,sizeof(*d->extended));
            if (!d->extended) return -1;
            d->extended->width=d->extended->height=1;
            d->extended->altitude=1.5707963267948966;
        }
        base=d->extended;
    }
    void *slot=(char *)base+m->offset;
    int32_t n; double v;
    switch(m->conversion) {
    case BOOL: *(bool *)slot=JS_ToBool(ctx,value)!=0; break;
    case DOUBLE: case FLOAT:
        if (JS_ToFloat64(ctx,&v,value)<0) return -1;
        if (!isfinite(v)) { JS_ThrowTypeError(ctx,"Finite number required"); return -1; }
        if (m->conversion==FLOAT) *(float *)slot=(float)v;
        else *(double *)slot=v;
        break;
    default:
        if (JS_ToInt32(ctx,&n,value)<0) return -1;
        switch (m->conversion) {
        case ULONG: *(uint32_t *)slot=(uint32_t)n; break;
        case USHORT: *(uint32_t *)slot=(uint16_t)n; break;
        case SHORT: *(int32_t *)slot=(int16_t)n; break;
        default: *(int32_t *)slot=n; break;
        }
    }
    return 0;
}

static JSValue from_init(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc;
    AsterScript *s=script_context(ctx);
    int kind=JS_VALUE_GET_INT(argv[1]);
    int mask=interfaces[kind].own|interfaces[kind].inherited;
    JSValue type=JS_ToString(ctx,argv[2]);
    if (JS_IsException(type)) return JS_EXCEPTION;
    JSAtom atom=JS_ValueToAtom(ctx,type);
    JS_FreeValue(ctx,type);
    if (!atom) return JS_EXCEPTION;
    JSValueConst options=argv[3];
    bool empty=JS_IsNull(options)||JS_IsUndefined(options);
    UIData *d=NULL;
    static const char *const flag_names[]={"bubbles","cancelable","composed"};
    bool flags[3]={false,false,false};
    JSValue result=JS_EXCEPTION;
    if (empty && kind==DOM_PROMISE_REJECTION) { JS_ThrowTypeError(ctx,"PromiseRejectionEventInit required"); goto done; }
    if (!empty && !JS_IsObject(options) && !JS_IsFunction(ctx, options)) { JS_ThrowTypeError(ctx,"Event dictionary required"); goto done; }
    for (size_t i=0;!empty && i<3;++i) {
        JSValue flag=JS_GetPropertyStr(ctx,options,flag_names[i]);
        if (JS_IsException(flag)) goto done;
        flags[i]=JS_ToBool(ctx,flag)!=0;
        JS_FreeValue(ctx,flag);
    }
    if (kind!=DOM_UI_EVENT) {
        d=allocate_data(ctx,kind);
        if (!d) goto done;
    }
    for (size_t i=0;d && !empty && i<MEMBER_COUNT;++i) {
        const Member *m=&members[i];
        if (!(m->interfaces&mask) || (m->flags&GETTER_ONLY)) continue;
        JSValue value=JS_GetPropertyStr(ctx,options,m->name);
        int status=0;
        if (JS_IsException(value)) status=-1;
        else if (!JS_IsUndefined(value) || m->conversion==OBJECT_REQUIRED) status=convert_member(ctx,d,kind,m,value);
        JS_FreeValue(ctx,value);
        if (status<0) goto done;
    }
    if (d) {
        d->offset_x=d->page_x=d->x;
        d->offset_y=d->page_y=d->y;
    }
    JSValue proto=JS_DupValue(ctx,argv[0]);
    if (!JS_IsObject(proto)) {
        JS_FreeValue(ctx,proto);
        JSValue prototypes=JS_GetPropertyStr(ctx,s->helpers,"eventPrototypes");
        proto=JS_IsException(prototypes)?JS_EXCEPTION:JS_GetPropertyUint32(ctx,prototypes,kind);
        JS_FreeValue(ctx,prototypes);
        if (JS_IsException(proto)) goto done;
    }
    uint64_t now=s->owner->config.platform.now_ns(s->owner->config.platform.context);
    double ms=now>=s->time_origin?(double)(now-s->time_origin)/1000000:0;
    result=script_create_event(ctx,proto,atom,ms,flags[0],flags[1],flags[2],d,mask);
    d=NULL; /* Ownership transfers even if allocating the wrapper fails. */
    JS_FreeValue(ctx,proto);
done:
    script_ui_data_free(s->runtime,d);
    JS_FreeAtom(ctx,atom);
    return result;
}
static JSValue install_ui(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc;
    int kind=JS_VALUE_GET_INT(argv[1]);
    JSCFunctionType fn={.getter_magic=read_member};
    for (int i=0;i<MEMBER_COUNT;++i) {
        const Member *m=&members[i];
        if (!(m->interfaces&interfaces[kind].own) || (m->flags&HIDDEN)) continue;
        JSAtom atom=JS_NewAtom(ctx,m->name);
        if (!atom) return JS_EXCEPTION;
        JSValue getter=JS_NewCFunction2(ctx,fn.generic,m->name,0,JS_CFUNC_getter_magic,kind*MEMBER_COUNT+i);
        int ret=JS_IsException(getter)?-1:JS_DefinePropertyGetSet(ctx,argv[0],atom,getter,JS_UNDEFINED,
                                                                  JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx,atom);
        if (ret<0) return JS_EXCEPTION;
    }
    return JS_UNDEFINED;
}
static JSValue check_ui(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc;
    return script_event_ui(ctx,argv[0],interfaces[JS_VALUE_GET_INT(argv[1])].own)?JS_UNDEFINED:JS_EXCEPTION;
}
static JSValue modifier(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc;
    UIData *d=script_event_ui(ctx,argv[0],interfaces[JS_VALUE_GET_INT(argv[1])].own);
    if (!d) return JS_EXCEPTION;
    size_t length;
    const char *key=JS_ToCStringLen(ctx,&length,argv[2]);
    if (!key) return JS_EXCEPTION;
    static const struct {const char *name; uint32_t bit;} keys[]={
        {"Alt",ASTER_MOD_ALT},{"Control",ASTER_MOD_CONTROL},{"Meta",ASTER_MOD_META},{"Shift",ASTER_MOD_SHIFT},
        {"CapsLock",ASTER_MOD_CAPS_LOCK},{"NumLock",ASTER_MOD_NUM_LOCK},{"AltGraph",1u<<6},{"Fn",1u<<7},
        {"FnLock",1u<<8},{"Hyper",1u<<9},{"ScrollLock",1u<<10},{"Super",1u<<11},{"Symbol",1u<<12},{"SymbolLock",1u<<13}
    };
    uint32_t bit=0;
    for (size_t i=0;i<sizeof(keys)/sizeof(*keys);++i)
        if (length==strlen(keys[i].name) && !memcmp(key,keys[i].name,length)) { bit=keys[i].bit; break; }
    JS_FreeCString(ctx,key);
    return JS_NewBool(ctx,d->modifiers&bit);
}
int script_ui_bindings(JSContext *ctx,JSValueConst api)
{
    static const JSCFunctionListEntry ops[]={
        JS_CFUNC_DEF("fromInit",4,from_init), JS_CFUNC_DEF("installUI",2,install_ui),
        JS_CFUNC_DEF("modifier",3,modifier), JS_CFUNC_DEF("checkUI",2,check_ui)
    };
    return JS_SetPropertyFunctionList(ctx,api,ops,sizeof(ops)/sizeof(*ops));
}

JSValue script_ui_from_init(JSContext *ctx,JSValueConst new_target,int kind,int argc,JSValueConst *argv)
{
    if (kind == DOM_PROMISE_REJECTION) {
        if (argc < 2) return JS_ThrowTypeError(ctx, "PromiseRejectionEvent requires type and init");
    } else if (argc < 1) {
        return JS_ThrowTypeError(ctx, "Event type required");
    }
    JSValue proto = JS_IsUndefined(new_target) ? JS_UNDEFINED : JS_GetPropertyStr(ctx, new_target, "prototype");
    if (JS_IsException(proto)) return JS_EXCEPTION;
    JSValueConst args[4] = { proto, JS_NewInt32(ctx, kind), argv[0], argc > 1 ? argv[1] : JS_UNDEFINED };
    JSValue res = from_init(ctx, JS_UNDEFINED, 4, args);
    JS_FreeValue(ctx, proto);
    return res;
}

int script_ui_install_proto(JSContext *ctx,JSValueConst proto,int kind)
{
    JSValueConst args[2] = { proto, JS_NewInt32(ctx, kind) };
    JSValue res = install_ui(ctx, JS_UNDEFINED, 2, args);
    if (JS_IsException(res)) return -1;
    JS_FreeValue(ctx, res);
    return 0;
}

bool script_ui_check_kind(JSContext *ctx,JSValueConst self,int kind)
{
    return script_event_ui(ctx, self, interfaces[kind].own) != NULL;
}

JSValue script_ui_modifier_state(JSContext *ctx,JSValueConst self,int kind,JSValueConst key)
{
    JSValueConst args[3] = { self, JS_NewInt32(ctx, kind), key };
    return modifier(ctx, JS_UNDEFINED, 3, args);
}

bool script_is_mouse_event(JSContext *ctx,JSValueConst event)
{
    AsterScript *s = script_context(ctx);
    JSValue protos = JS_GetProperty(ctx, s->helpers, s->atom_event_prototypes);
    JSValue mouse_proto = JS_IsException(protos) ? JS_EXCEPTION : JS_GetPropertyUint32(ctx, protos, DOM_UI_MOUSE);
    JS_FreeValue(ctx, protos);
    if (JS_IsException(mouse_proto)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    bool match = false;
    JSValue cur = JS_IsObject(event) ? JS_GetPrototype(ctx, event) : JS_NULL;
    while (JS_IsObject(cur)) {
        if (JS_StrictEq(ctx, cur, mouse_proto)) { match = true; break; }
        JSValue next = JS_GetPrototype(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    if (JS_IsException(cur)) JS_FreeValue(ctx, JS_GetException(ctx));
    else JS_FreeValue(ctx, cur);
    JS_FreeValue(ctx, mouse_proto);
    return match;
}

JSValue script_new_error_event(AsterScript *s,JSValueConst error,JSValueConst message,
                               JSValueConst filename,uint32_t line,uint32_t column)
{
    UIData *data=allocate_data(s->context,DOM_RUNTIME_ERROR);
    if(!data)return JS_EXCEPTION;
    data->related=JS_DupValue(s->context,error);
    data->values[KEY]=JS_DupValue(s->context,message);
    data->values[CODE]=JS_DupValue(s->context,filename);
    data->error_line=line;
    data->error_column=column;
    DomUIEvent event={.kind=DOM_RUNTIME_ERROR,.cancelable=true};
    return script_event_new(s,"error",&event,data,RUNTIME_ERROR);
}

JSValue script_call_error_handler(JSContext *ctx,int mask,UIData *data,
                                  JSValueConst callback,JSValueConst target,JSValueConst event)
{
    if(mask!=RUNTIME_ERROR)return JS_Call(ctx,callback,target,1,&event);
    JSValue args[]={
        JS_IsUndefined(data->values[KEY])?JS_NewString(ctx,""):JS_DupValue(ctx,data->values[KEY]),
        JS_IsUndefined(data->values[CODE])?JS_NewString(ctx,""):JS_DupValue(ctx,data->values[CODE]),
        JS_NewUint32(ctx,data->error_line),JS_NewUint32(ctx,data->error_column),data->related
    };
    JSValue result=JS_IsException(args[0])||JS_IsException(args[1])?JS_EXCEPTION:JS_Call(ctx,callback,target,5,args);
    for(unsigned i=0;i<4;++i)JS_FreeValue(ctx,args[i]);
    if(JS_IsException(result))return result;
    bool handled=JS_IsBool(result) && JS_ToBool(ctx,result);
    JS_FreeValue(ctx,result);
    /* The common handler path cancels for false. Window.onerror cancels for true. */
    return JS_NewBool(ctx,!handled);
}

JSValue script_new_rejection_event(AsterScript *s,JSValueConst promise,bool handled)
{
    UIData *data=allocate_data(s->context,DOM_PROMISE_REJECTION);
    if(!data)return JS_EXCEPTION;
    data->values[0]=JS_DupValue(s->context,promise);
    data->values[1]=JS_PromiseResult(s->context,promise);
    DomUIEvent event={.kind=DOM_PROMISE_REJECTION,.cancelable=!handled};
    return script_event_new(s,handled?"rejectionhandled":"unhandledrejection",&event,data,REJECTION);
}

AsterStatus script_clipboard_event_finish(AsterScript *s,JSValueConst event,struct DomClipboardWrite *write,bool capture)
{
    UIData *d=script_event_ui(s->context,event,CLIPBOARD);
    return d?script_finish_transfer(s,d->related,write,capture):ASTER_INVALID;
}

JSValue script_new_ui_event(AsterScript *s,const char *type,const DomUIEvent *event)
{
    if (event->kind==DOM_UI_EVENT) return script_event_new(s,type,event,NULL,0);
    UIData *d=allocate_data(s->context,event->kind);
    if (!d) return JS_EXCEPTION;
    JSContext *ctx=s->context;
    d->related=event->kind==DOM_UI_CLIPBOARD?
        (event->clipboard && event->clipboard->read_only?
            script_new_transfer_text(ctx,html_string(&event->clipboard->plain),event->clipboard->plain.length,true):
            script_new_transfer(ctx)):
        event->kind==DOM_UI_POP_STATE?script_history_state(s):
        event->related?script_wrap(s,event->related):JS_NULL;
    if (JS_IsException(d->related)) goto fail;
    d->view=true; d->detail=event->detail; d->composing=event->is_composing;
    const AsterInput *i=event->input;
    if (i) {
        d->x=i->x; d->y=i->y; d->page_x=event->page_x; d->page_y=event->page_y;
        d->offset_x=i->x; d->offset_y=i->y; d->resolve_offset=event->resolve_offset;
        d->button=(int16_t)i->button; d->buttons=(uint16_t)i->buttons;
        d->modifiers=i->modifiers; d->pressure=i->pressure;
        d->primary=event->primary; d->id=event->pointer_id;
        if (d->id>=0) d->platform_pointer=i->pointer_type==ASTER_POINTER_TOUCH?2:1;
        d->dx=i->delta_x; d->dy=i->delta_y; d->location=i->key_location; d->repeat=i->repeat;
    }
    /* Posted input and parser/view strings may expire before an author releases the event. */
    switch (event->kind) {
    case DOM_UI_KEYBOARD:
        d->key_code=i?(event->is_composing?229:platform_key_code(i)):0;
        d->values[KEY]=JS_NewString(ctx,i?i->key:"");
        if (JS_IsException(d->values[KEY])) goto fail;
        d->values[CODE]=JS_NewString(ctx,i?i->code:"");
        if (JS_IsException(d->values[CODE])) goto fail;
        break;
    case DOM_UI_INPUT:
        d->values[INPUT_NAME]=JS_NewString(ctx,event->input_type?event->input_type:"");
        if (JS_IsException(d->values[INPUT_NAME])) goto fail;
        /* fall through */
    case DOM_UI_COMPOSITION:
        d->values[DATA]=event->kind==DOM_UI_INPUT && event->data_null?JS_NULL:
            JS_NewStringLen(ctx,event->data.data?event->data.data:"",event->data.length);
        if (JS_IsException(d->values[DATA])) goto fail;
        break;
    case DOM_UI_TOGGLE:
    case DOM_UI_HASH_CHANGE:
        d->values[KEY]=JS_NewStringLen(ctx,event->old_url.data,event->old_url.length);
        d->values[CODE]=JS_NewString(ctx,event->new_url);
        if(JS_IsException(d->values[KEY])||JS_IsException(d->values[CODE]))goto fail;
        break;
    case DOM_UI_TRANSITION: case DOM_UI_ANIMATION:
        d->values[ANIM_NAME]=JS_NewStringLen(ctx,event->data.data?event->data.data:"",event->data.length);
        if (JS_IsException(d->values[ANIM_NAME])) goto fail;
        d->values[PSEUDO]=JS_NewString(ctx,event->pseudo_element?event->pseudo_element:"");
        if (JS_IsException(d->values[PSEUDO])) goto fail;
        d->elapsed=event->elapsed_time;
        break;
    default: break;
    }
    return script_event_new(s,type,event,d,interfaces[event->kind].own|interfaces[event->kind].inherited);
fail:
    script_ui_data_free(s->runtime,d);
    return JS_EXCEPTION;
}
