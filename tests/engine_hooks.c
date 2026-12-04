/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
/* Only the upstream regression executable links this file. These are test
 * harness hooks, not application capabilities or quickjs-libc integration. */
static JSValue collect(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    aster_script_collect(script_context(ctx)); return JS_UNDEFINED;
}
static JSValue realm_tools(JSContext *);

static JSValue child_realm(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    JSContext *child=JS_NewContext(JS_GetRuntime(ctx));
    if (!child) return JS_ThrowOutOfMemory(ctx);
    AsterScript *s=script_context(ctx);
    JS_SetContextOpaque(child,s);
    JSValue result=JS_EXCEPTION;
#if ASTER_SYSTEM_INTL
    if (s->owner->config.memory_limit==SIZE_MAX &&
        script_intl_context_init(child,s->owner->config.preferred_language)<0) goto done;
#endif
    result=realm_tools(child);
#if ASTER_SYSTEM_INTL
done:
#endif
    if (JS_IsException(result)) JS_Throw(ctx,JS_GetException(child));
    JS_FreeContext(child);
    return result;
}

static JSValue eval_script(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc;
    size_t length;
    const char *source=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!source) return JS_EXCEPTION;
    JSValue result=JS_Eval(ctx,source,length,"<test262 realm>",JS_EVAL_TYPE_GLOBAL);
    JS_FreeCString(ctx,source);
    return result;
}

static JSValue realm_tools(JSContext *ctx)
{
    JSValue host=JS_NewObject(ctx);
    if (JS_IsException(host)) return host;
    JSValue global=JS_GetGlobalObject(ctx);
    if (JS_SetPropertyStr(ctx,host,"global",JS_DupValue(ctx,global))<0 ||
        JS_SetPropertyStr(ctx,host,"createRealm",JS_NewCFunction(ctx,child_realm,"createRealm",0))<0 ||
        JS_SetPropertyStr(ctx,host,"evalScript",JS_NewCFunction(ctx,eval_script,"evalScript",1))<0 ||
        JS_SetPropertyStr(ctx,global,"$262",JS_DupValue(ctx,host))<0) {
        JS_FreeValue(ctx,host); host=JS_EXCEPTION;
    }
    JS_FreeValue(ctx,global);
    return host;
}

AsterStatus aster_test_engine_hooks(AsterScript *s)
{
    JSContext *ctx=s->context; JSValue global=JS_GetGlobalObject(ctx),std=JS_NewObject(ctx);
    int result=JS_IsException(std) ? -1 : JS_SetPropertyStr(ctx,std,"gc",JS_NewCFunction(ctx,collect,"gc",0));
    if (result>=0) result=JS_SetPropertyStr(ctx,global,"std",std); else JS_FreeValue(ctx,std);
    JS_FreeValue(ctx,global);
    if (result<0) return ASTER_NOMEM;
    JSValue tools=realm_tools(ctx);
    if (JS_IsException(tools)) return ASTER_NOMEM;
    JS_FreeValue(ctx,tools);
    const char *source="globalThis.os={setTimeout,platform:'posix'}";
    return aster_script_evaluate(s,source,strlen(source),"<engine-test-hooks>",false);
}
