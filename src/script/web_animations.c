/* Aster | Web Animations CSS playback bindings | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "web_playback.h"
#include "web_animations_bytecode.inc"
#include <math.h>

static JSClassID playback_class;
static void release_token(JSRuntime *rt, JSValue object)
{
    (void)rt;
    css_playback_token_release(JS_GetOpaque(object, playback_class));
}

typedef struct {
    AsterScript *script;
    JSValue result;
    uint32_t count;
} PlaybackList;

static AsterStatus add_playback(const CssPlaybackView *view, void *opaque)
{
    PlaybackList *list = opaque;
    JSContext *ctx = list->script->context;
    CssPlaybackToken *token = NULL;
    AsterStatus status = css_playback_token_keep(view, &token);
    if (status != ASTER_OK)
        return status;
    JSValue handle = JS_NewObjectClass(ctx, playback_class);
    if (JS_IsException(handle)) {
        css_playback_token_release(token);
        return ASTER_NOMEM;
    }
    JS_SetOpaque(handle, token);
    JSValue row = JS_NewArray(ctx);
    if (JS_IsException(row)) {
        JS_FreeValue(ctx, handle);
        return ASTER_NOMEM;
    }
    JSValue fields[] = {handle,
                        JS_NewBigUint64(ctx, view->key.generation),
                        JS_NewInt32(ctx, view->key.property),
                        JS_NewInt32(ctx, view->key.pseudo),
                        JS_NewStringLen(ctx, view->name.data, view->name.length),
                        script_wrap(list->script, view->key.target),
                        JS_NewBool(ctx, view->key.property == CSS_UNKNOWN_PROPERTY)};
    size_t count = sizeof(fields) / sizeof(*fields);
    for (size_t i = 0; i < count; ++i) {
        if (JS_IsException(fields[i]) ||
            JS_DefinePropertyValueUint32(ctx, row, (uint32_t)i, fields[i], JS_PROP_C_W_E) < 0) {
            for (size_t j = i + 1; j < count; ++j)
                JS_FreeValue(ctx, fields[j]);
            JS_FreeValue(ctx, row);
            return ASTER_NOMEM;
        }
    }
    return JS_DefinePropertyValueUint32(ctx, list->result, list->count++, row, JS_PROP_C_W_E) < 0
               ? ASTER_NOMEM
               : ASTER_OK;
}

static JSValue collect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc;
    AsterScript *s = script_context(ctx);
    AsterNode *node = script_node(ctx, argv[0]);
    if (!node)
        return JS_EXCEPTION;
    int32_t type, pseudo;
    if (JS_ToInt32(ctx, &type, argv[1]) < 0 || JS_ToInt32(ctx, &pseudo, argv[3]) < 0)
        return JS_EXCEPTION;
    if ((type == 0 && node->type != ASTER_NODE_ELEMENT) || (type == 1 && node->type != ASTER_NODE_DOCUMENT) ||
        (type == 2 && !dom_shadow_host(node)))
        return JS_ThrowTypeError(ctx, "Illegal getAnimations receiver");
    PlaybackList list = {.script = s, .result = JS_NewArray(ctx)};
    if (JS_IsException(list.result))
        return JS_EXCEPTION;
    if (node->document != s->document)
        return list.result;
    AsterStatus status = ASTER_OK;
    if (pseudo >= 0 && pseudo < CSS_PSEUDO_SELECTION)
        status = css_playback_visit(node, JS_ToBool(ctx, argv[2]) && !pseudo, (CssPseudo)pseudo, add_playback,
                                    &list);
    if (status == ASTER_OK)
        status = script_motion_objects(s, node, JS_ToBool(ctx, argv[2]), pseudo, list.result, list.count);
    if (status != ASTER_OK) {
        JS_FreeValue(ctx, list.result);
        return JS_HasException(ctx) ? JS_EXCEPTION : script_status(ctx, status);
    }
    return list.result;
}

static JSValue control(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc;
    CssPlaybackToken *token = JS_GetOpaque2(ctx, argv[0], playback_class);
    if (!token)
        return JS_EXCEPTION;
    int32_t op;
    if (JS_ToInt32(ctx, &op, argv[1]) < 0)
        return JS_EXCEPTION;
    if (op == 2) {
        AsterStatus status = css_playback_token_cancel(token);
        return status == ASTER_OK ? JS_UNDEFINED : script_status(ctx, status);
    }
    CssPlaybackView view;
    AsterStatus status = css_playback_token_read(token, &view);
    if (status != ASTER_OK)
        return script_status(ctx, status);
    if (op == 1)
        return isnan(view.current_ms) ? JS_NULL : JS_NewFloat64(ctx, view.current_ms);
    return JS_NewString(ctx, isnan(view.current_ms) ? "idle"
                             : view.paused          ? "paused"
                             : view.finished        ? "finished"
                                                    : "running");
}

int script_web_animations_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&playback_class);
    JSClassDef def = {.class_name = "CSS playback handle", .finalizer = release_token};
    if (!JS_IsRegisteredClass(s->runtime, playback_class) &&
        JS_NewClass(s->runtime, playback_class, &def) < 0)
        return -1;
    JSValue init = script_eval_builtin(ctx, web_animations_bytecode, sizeof(web_animations_bytecode));
    JSValue args[] = {JS_NewCFunction(ctx, collect, "animationList", 4),
                      JS_NewCFunction(ctx, control, "animationState", 2), JS_UNDEFINED, JS_UNDEFINED};
    int made = script_motion_functions(s, &args[2], &args[3]);
    JSValue result = made < 0 || JS_IsException(init) || JS_IsException(args[0]) || JS_IsException(args[1])
                         ? JS_EXCEPTION
                         : JS_Call(ctx, init, JS_UNDEFINED, 4, args);
    int rc = JS_IsException(result) ? -1 : 0;
    if (!rc)
        s->web_notify = result;
    for (int i = 0; i < 4; ++i)
        JS_FreeValue(ctx, args[i]);
    JS_FreeValue(ctx, init);
    return rc;
}

int script_web_animations_materialize(AsterScript *s)
{
    return script_web_animations_init(s);
}
