# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Apply narrow, checked portability/OOM patches to the locked QuickJS source."""
import hashlib
import json
from pathlib import Path
import re
import sys

source, output = map(Path, sys.argv[1:])
original = (source / "quickjs.c").read_text()
text = original
def replace(before, after, count=1):
    global text
    if text.count(before) != count:
        raise RuntimeError("QuickJS patch precondition changed: " + before[:100])
    text = text.replace(before, after)

# HTML host metadata is private to live compiled code and native promises.
# No Promise or closure is rooted merely to remember a delivered notification.
replace("    JSValue current_exception;", "    JSValue current_exception;\n    AsterQJSErrorSite aster_error_site;")
anchor = "    JS_FreeValueRT(rt, rt->current_exception);"
replace(anchor, "    aster_qjs_free_jit_pools(rt);\n    JS_FreeAtomRT(rt, rt->aster_error_site.filename);\n" + anchor)
replace("void JS_FreeRuntime(JSRuntime *rt)", "static void aster_qjs_free_jit_pools(JSRuntime *rt);\nvoid JS_FreeRuntime(JSRuntime *rt)")
anchor = "    rt->current_exception = obj;"
replace(anchor, """    JS_FreeAtom(ctx, rt->aster_error_site.filename);
    rt->aster_error_site = (AsterQJSErrorSite){0};
""" + anchor)
# Feed the HTML tokenizer's origin into QuickJS's existing line table. Only
# parser scratch and the compiling context grow; live functions keep the same ABI.
replace("    const uint8_t *buf_start;\n#if CONFIG_LAZY_COMPILE",
        "    const uint8_t *buf_start;\n    uint32_t aster_line, aster_column;\n#if CONFIG_LAZY_COMPILE")
replace("""    s->get_line_col_cache.line_num = 0;
    s->get_line_col_cache.col_num = 0;""",
        """    s->get_line_col_cache.line_num = 0;
    s->get_line_col_cache.col_num = 0;
    s->get_line_col_cache.aster_line = 0;
    s->get_line_col_cache.aster_column = 0;""")
anchor = "    JSValue promise_ctor;"
replace(anchor, "    uint32_t aster_next_line, aster_next_column;\n    JSObject *aster_object_ctor;\n    JSAtom aster_atom_hasOwn;\n    uint8_t aster_has_own_valid;\n" + anchor)
anchor = "    js_parse_init(ctx, s, input, input_len, filename);"
replace(anchor, anchor + """
    s->get_line_col_cache.aster_line = ctx->aster_next_line;
    s->get_line_col_cache.aster_column = ctx->aster_next_column;
    ctx->aster_next_line = ctx->aster_next_column = 0;""")
anchor = "JSValue JS_Eval(JSContext *ctx, const char *input, size_t input_len,"
replace(anchor, """JSValue aster_qjs_eval_at(JSContext *ctx, const char *source, size_t len, const char *filename,
                          int flags, uint32_t line, uint32_t column)
{
    ctx->aster_next_line = line;
    ctx->aster_next_column = column;
    JSValue result = JS_Eval(ctx, source, len, filename, flags);
    ctx->aster_next_line = ctx->aster_next_column = 0;
    return result;
}

""" + anchor)
anchor = "    *pcol_num = s->col_num;\n    return s->line_num;"
replace(anchor, """    *pcol_num = min_int64((int64_t)s->col_num + (s->line_num ? 0 : s->aster_column), INT_MAX - 1);
    return min_int64((int64_t)s->line_num + s->aster_line, INT_MAX - 1);""")
replace(
    """    *pcol_num = (int)min_int64((int64_t)s->col_num + (s->line_num ? 0 : s->base_col), INT32_MAX - 1);
    return (int)min_int64((int64_t)s->line_num + s->base_line, INT32_MAX - 1);""",
    """    *pcol_num = (int)min_int64((int64_t)s->col_num + (s->line_num ? 0 : (int64_t)s->base_col + s->aster_column), INT32_MAX - 1);
    return (int)min_int64((int64_t)s->line_num + (int64_t)s->base_line + s->aster_line, INT32_MAX - 1);"""
)
replace(
    """        s->lazy_source = qjs_lazy_source_new(ctx, input, input_len, filename,
                                             s->get_line_col_cache.base_line,
                                             s->get_line_col_cache.base_col,""",
    """        s->lazy_source = qjs_lazy_source_new(ctx, input, input_len, filename,
                                             s->get_line_col_cache.base_line + s->get_line_col_cache.aster_line,
                                             s->get_line_col_cache.base_col + s->get_line_col_cache.aster_column,"""
)
anchor = "    line_num = get_line_col(&col_num, s->buf_start, ptr - s->buf_start);"
replace(anchor, anchor + """
    col_num = min_int64((int64_t)col_num + (line_num ? 0 : s->get_line_col_cache.aster_column), INT_MAX - 1);
    line_num = min_int64((int64_t)line_num + s->get_line_col_cache.aster_line, INT_MAX - 1);""")
# Record the first escaping bytecode frame, including primitive throws. Capture
# after checking for a local catch. No stack strings or author properties are read.
anchor = "    ret_val = JS_EXCEPTION;\n    /* the local variables are freed"
replace(anchor, """    if (!rt->aster_error_site.captured)
        rt->aster_error_site = aster_error_site(ctx, b, pc);
""" + anchor)
anchor = "/* return a string property without executing arbitrary JS code"
replace(anchor, """static AsterQJSErrorSite aster_error_site(JSContext *ctx, JSFunctionBytecode *b, const uint8_t *pc)
{
    AsterQJSErrorSite site = { .captured = TRUE, .muted = b->aster_muted };
    if (b->has_debug) {
        site.filename = JS_DupAtom(ctx, b->debug.filename);
        site.line = find_line_num(ctx, b, pc ? (uint32_t)(pc - b->byte_code_buf - 1) : UINT32_MAX, &site.column);
    }
    return site;
}
AsterQJSErrorSite aster_qjs_take_error_site(JSContext *ctx)
{
    AsterQJSErrorSite site = ctx->rt->aster_error_site;
    ctx->rt->aster_error_site = (AsterQJSErrorSite){0};
    return site;
}
AsterQJSErrorSite aster_qjs_current_site(JSContext *ctx)
{
    for (JSStackFrame *sf = ctx->rt->current_stack_frame; sf; sf = sf->prev_frame) {
        JSFunctionBytecode *b = JS_GetFunctionBytecode(sf->cur_func);
        if (b) return aster_error_site(ctx, b, sf->cur_pc);
    }
    return (AsterQJSErrorSite){0};
}
""" + anchor)
anchor = "    build_backtrace(ctx, ctx->rt->current_exception, s->filename,\n                    line_num + 1, col_num + 1, 0);"
replace(anchor, anchor + """
    if (s->cur_func) {
        ctx->rt->aster_error_site = (AsterQJSErrorSite){
            .filename = JS_DupAtom(ctx, s->cur_func->filename), .line = line_num + 1, .column = col_num + 1,
            .captured = TRUE, .muted = s->cur_func->aster_muted
        };
    }""")
# Content attributes compile with the same Function parser and realm as
# script-created functions, but have the owning document's source name.
anchor = "static JSValue JS_EvalObject(JSContext *ctx, JSValueConst this_obj,\n                             JSValueConst val, int flags, int scope_idx)\n{"
replace(anchor, anchor.replace("JS_EvalObject(", "aster_eval_object_at(").replace("int scope_idx)", "int scope_idx, const char *filename)"))
anchor = 'ret = JS_EvalInternal(ctx, this_obj, str, len, "<input>", flags, scope_idx);\n    JS_FreeCString(ctx, str);\n    return ret;\n}'
replace(anchor, anchor.replace('"<input>"', "filename") + """
static JSValue JS_EvalObject(JSContext *ctx, JSValueConst this_obj, JSValueConst val, int flags, int scope_idx)
{
    return aster_eval_object_at(ctx, this_obj, val, flags, scope_idx, "<input>");
}
""")
anchor = "static JSValue js_function_constructor(JSContext *ctx, JSValueConst new_target,\n                                       int argc, JSValueConst *argv, int magic)\n{"
replace(anchor, anchor.replace("js_function_constructor(", "aster_function_constructor_at(").replace("int magic)", "int magic, const char *filename)"))
replace("    obj = JS_EvalObject(ctx, ctx->global_obj, s, JS_EVAL_TYPE_INDIRECT, -1);",
        "    obj = aster_eval_object_at(ctx, ctx->global_obj, s, JS_EVAL_TYPE_INDIRECT, -1, filename);")
anchor = "static __exception int js_get_length32(JSContext *ctx, uint32_t *pres,\n                                       JSValueConst obj)\n{"
replace(anchor, """static JSValue js_function_constructor(JSContext *ctx, JSValueConst new_target,
                                       int argc, JSValueConst *argv, int magic)
{
    return aster_function_constructor_at(ctx, new_target, argc, argv, magic, "<input>");
}
JSValue aster_qjs_content_function(JSContext *ctx, int argc, JSValueConst *argv, const char *filename)
{
    return aster_function_constructor_at(ctx, JS_UNDEFINED, argc, argv, JS_FUNC_NORMAL, filename);
}
""" + anchor)
# Diagnostics inspect plain string data slots. A throwing getter, Proxy or
# formatter in a user's Error object cannot enter scripting during reporting.
anchor = "static JSValue js_symbol_valueOf("
replace(anchor, """static JSValue aster_error_field(JSContext *ctx, JSValueConst error, JSAtom atom)
{
    JSObject *p = JS_VALUE_GET_OBJ(error);
    JSProperty *prop;
    JSShapeProperty *field = find_own_property(&prop, p, atom);
    if (!field && p->shape->proto)
        field = find_own_property(&prop, p->shape->proto, atom);
    if (field && (field->flags & JS_PROP_TMASK) == JS_PROP_NORMAL && JS_IsString(prop->u.value))
        return JS_DupValue(ctx, prop->u.value);
    return JS_UNDEFINED;
}
JSValue aster_qjs_error_stack(JSContext *ctx, JSValueConst value)
{
    return JS_IsError(ctx, value) ? aster_error_field(ctx, value, JS_ATOM_stack) : JS_UNDEFINED;
}
JSValue aster_qjs_error_text(JSContext *ctx, JSValueConst value)
{
    if (JS_IsSymbol(value))
        return js_symbol_toString(ctx, value, 0, NULL);
    if (!JS_IsObject(value))
        return JS_ToString(ctx, value);
    if (!JS_IsError(ctx, value))
        return JS_NewString(ctx, "[object Object]");
    JSValue name = aster_error_field(ctx, value, JS_ATOM_name);
    if (JS_IsUndefined(name)) name = JS_AtomToString(ctx, JS_ATOM_Error);
    JSValue message = aster_error_field(ctx, value, JS_ATOM_message);
    JSValue empty = JS_AtomToString(ctx, JS_ATOM_empty_string);
    int empty_message = JS_IsUndefined(message) || JS_StrictEq(ctx, message, empty);
    int empty_name = JS_StrictEq(ctx, name, empty);
    JS_FreeValue(ctx, empty);
    if (empty_message) {
        JS_FreeValue(ctx, message);
        return name;
    }
    if (empty_name) { JS_FreeValue(ctx, name); return message; }
    JSValue prefix = JS_ConcatString3(ctx, "", name, ": ");
    if (JS_IsException(prefix)) { JS_FreeValue(ctx, message); return prefix; }
    return JS_ConcatString(ctx, prefix, message);
}
""" + anchor)
replace("    uint8_t read_only_bytecode : 1;", "    uint8_t read_only_bytecode : 1;\n    uint8_t aster_muted : 1;")
replace("    BOOL is_eval; /* TRUE if eval code */", "    BOOL aster_muted;\n    BOOL is_eval; /* TRUE if eval code */")
replace("        fd->js_mode = parent->js_mode;", "        fd->js_mode = parent->js_mode;\n        fd->aster_muted = parent->aster_muted;")
replace("    b->is_direct_or_indirect_eval = (fd->eval_type", "    b->aster_muted = fd->aster_muted;\n    b->is_direct_or_indirect_eval = (fd->eval_type")
replace("    fd->eval_type = eval_type;", """    fd->aster_muted = (flags & ASTER_QJS_EVAL_MUTED) != 0 ||
        (!(flags & ASTER_QJS_HOST_CLASSIC) && eval_type != JS_EVAL_TYPE_MODULE && aster_qjs_running_script_muted(ctx));
    if (fd->aster_muted)
        ctx->aster_has_muted_scripts = TRUE;
    fd->eval_type = eval_type;""")
# The async abstract operation settles its result while its own script is
# active. QuickJS has already popped/freed the async frame at that point.
replace("    JSValue promise_ctor;", "    BOOL aster_has_muted_scripts, aster_fallback_muted;\n    JSStackFrame *aster_script_boundary;\n    JSValue promise_ctor;")
anchor = "    func_ret = async_func_resume(ctx, s);"
replace(anchor, """    JSStackFrame *saved_boundary = ctx->aster_script_boundary;
    BOOL saved_muted = ctx->aster_fallback_muted;
    ctx->aster_script_boundary = ctx->rt->current_stack_frame;
    ctx->aster_fallback_muted = JS_GetFunctionBytecode(s->frame.cur_func)->aster_muted;
""" + anchor)
anchor = "\n}\n\nstatic JSValue js_async_function_resolve_call("
replace(anchor, "\n    ctx->aster_script_boundary = saved_boundary;\n    ctx->aster_fallback_muted = saved_muted;" + anchor)
anchor = "JSAtom JS_GetScriptOrModuleName(JSContext *ctx, int n_stack_levels)"
replace(anchor, """int aster_qjs_running_script_muted(JSContext *ctx)
{
    if (!ctx->aster_has_muted_scripts)
        return FALSE;
    for (JSStackFrame *frame = ctx->rt->current_stack_frame; frame && frame != ctx->aster_script_boundary; frame = frame->prev_frame) {
        JSFunctionBytecode *code = JS_GetFunctionBytecode(frame->cur_func);
        if (code)
            return code->aster_muted;
    }
    return ctx->aster_fallback_muted;
}

""" + anchor)
replace("    BOOL is_handled; /* Note: only useful to debug */", "    unsigned is_handled : 1;\n    unsigned aster_reported : 1;")
anchor = "JSPromiseStateEnum JS_PromiseState(JSContext *ctx, JSValue promise)"
replace(anchor, """int aster_qjs_promise_handled(JSValueConst promise)
{
    JSPromiseData *s = JS_GetOpaque(promise, JS_CLASS_PROMISE);
    return !s || s->is_handled;
}
int aster_qjs_exchange_reported(JSValueConst promise, int reported)
{
    JSPromiseData *s = JS_GetOpaque(promise, JS_CLASS_PROMISE);
    if (!s) return FALSE;
    int previous = s->aster_reported;
    s->aster_reported = reported != 0;
    return previous;
}

""" + anchor)

# Retain the realm's allocator and interrupt/stack guards for each engine entry.
replace('#include "libregexp.h"', '#include "libregexp.h"\n#include "regexp_env.h"')
regexp_env = '&(AsterRegExpEnv){ctx, lre_realloc, lre_check_stack_overflow, lre_check_timeout}'
for call in ('sizeof(error_msg), str, len, re_flags, ctx);',
             'buf, buf_len, re_flags, ctx);',
             'str_buf, last_index, str->len,\n                      shift, ctx);',
             'str_buf, last_index, str->len, shift, ctx);'):
    replace(call, call.replace('ctx);', regexp_env + ');'))

# Take the new prototype reference only after the shape can be made writable.
# With a shared shape, an OOM here previously kept the whole prototype graph.
replace("""        JS_DupValue(ctx, proto_val);
    }

    if (js_shape_prepare_update(ctx, p, NULL))
        return -1;
    sh = p->shape;""", """    }

    if (js_shape_prepare_update(ctx, p, NULL))
        return -1;
    if (proto)
        JS_DupValue(ctx, proto_val);
    sh = p->shape;""")
replace("#define CONFIG_ATOMICS", "/* Aster: no OS threads or blocking Atomics.wait. */")
replace('#include "quickjs.h"', '#include "quickjs.h"\n#include "qjs_modules.h"\n#include <limits.h>')
replace("    void *module_loader_opaque;", "    void *module_loader_opaque;\n    AsterQJSDynamicImport *aster_dynamic_import;\n    void *aster_dynamic_opaque;")
# The host fetches the graph before binding records. Dependency names are read
# from QuickJS's parser output, never from a second ad-hoc JavaScript lexer.
replace("        if (js_resolve_module(ctx, m) < 0)\n            goto fail1;",
        "        if (!(flags & ASTER_QJS_MODULE_UNRESOLVED) && js_resolve_module(ctx, m) < 0)\n            goto fail1;")
replace("void JS_SetModuleLoaderFunc(JSRuntime *rt,", """void aster_qjs_set_dynamic_import(JSRuntime *rt, AsterQJSDynamicImport *callback, void *opaque)
{
    rt->aster_dynamic_import = callback;
    rt->aster_dynamic_opaque = opaque;
}

int aster_qjs_module_request_count(JSValueConst value)
{
    if (JS_VALUE_GET_TAG(value) != JS_TAG_MODULE)
        return -1;
    JSModuleDef *m = JS_VALUE_GET_PTR(value);
    return m->req_module_entries_count;
}

JSValue aster_qjs_module_request(JSContext *ctx, JSValueConst value, unsigned index)
{
    int count = aster_qjs_module_request_count(value);
    if (count < 0 || index >= (unsigned)count)
        return JS_ThrowRangeError(ctx, "module request index");
    JSModuleDef *m = JS_VALUE_GET_PTR(value);
    return JS_AtomToValue(ctx, m->req_module_entries[index].module_name);
}

JSValue aster_qjs_module_request_attributes(JSContext *ctx, JSValueConst value, unsigned index)
{
    int count = aster_qjs_module_request_count(value);
    if (count < 0 || index >= (unsigned)count)
        return JS_ThrowRangeError(ctx, "module request index");
    JSModuleDef *m = JS_VALUE_GET_PTR(value);
    return JS_DupValue(ctx, m->req_module_entries[index].attributes);
}

static int aster_json_module_init(JSContext *ctx, JSModuleDef *m)
{
    JSValue val = JS_GetModulePrivateValue(ctx, m);
    if (JS_SetModuleExport(ctx, m, "default", val) < 0)
        return -1;
    JS_SetModulePrivateValue(ctx, m, JS_UNDEFINED);
    return 0;
}

JSValue aster_qjs_new_json_module(JSContext *ctx, const char *name, JSValue val)
{
    JSModuleDef *m = JS_NewCModule(ctx, name, aster_json_module_init);
    if (!m) {
        JS_FreeValue(ctx, val);
        return JS_EXCEPTION;
    }
    if (JS_AddModuleExport(ctx, m, "default") < 0) {
        JS_FreeValue(ctx, val);
        return JS_EXCEPTION;
    }
    JS_SetModulePrivateValue(ctx, m, val);
    m->resolved = TRUE;
    return JS_DupValue(ctx, JS_MKPTR(JS_TAG_MODULE, m));
}

int aster_qjs_module_bind(JSValueConst value, unsigned index, JSValueConst dependency)
{
    int count = aster_qjs_module_request_count(value);
    if (count < 0 || index >= (unsigned)count || JS_VALUE_GET_TAG(dependency) != JS_TAG_MODULE)
        return -1;
    JSModuleDef *m = JS_VALUE_GET_PTR(value);
    if (m->resolved)
        return m->req_module_entries[index].module == JS_VALUE_GET_PTR(dependency) ? 0 : -1;
    m->req_module_entries[index].module = JS_VALUE_GET_PTR(dependency);
    return 0;
}

int aster_qjs_module_ready(JSValueConst value)
{
    int count = aster_qjs_module_request_count(value);
    if (count < 0)
        return -1;
    JSModuleDef *m = JS_VALUE_GET_PTR(value);
    for (int i = 0; i < count; ++i)
        if (!m->req_module_entries[i].module)
            return -1;
    m->resolved = TRUE;
    return 0;
}

void JS_SetModuleLoaderFunc(JSRuntime *rt,""")
replace("    JS_LoadModuleInternal(ctx, basename, filename,\n                          resolving_funcs, attributes);",
        """    if (ctx->rt->aster_dynamic_import)
        ctx->rt->aster_dynamic_import(ctx, basename, filename, attributes,
                                      resolving_funcs, ctx->rt->aster_dynamic_opaque);
    else
        JS_LoadModuleInternal(ctx, basename, filename, resolving_funcs, attributes);""")
# JS_GetException transfers an owned value. The rejection callback borrows it.
replace("        js_load_module_rejected(ctx, JS_UNDEFINED, 1, (JSValueConst *)&err, 0, func_data);\n        return JS_UNDEFINED;",
        "        js_load_module_rejected(ctx, JS_UNDEFINED, 1, (JSValueConst *)&err, 0, func_data);\n        JS_FreeValue(ctx, err);\n        return JS_UNDEFINED;")
replace("static void JS_LoadModuleInternal(JSContext *ctx,", """JSValue aster_qjs_module_namespace_promise(JSContext *ctx, JSValueConst module, JSValueConst evaluation)
{
    JSValue resolving[2], handlers[2], result;
    JSValue promise = JS_NewPromiseCapability(ctx, resolving);
    JSValueConst data[3];
    if (JS_IsException(promise))
        return promise;
    data[0] = resolving[0]; data[1] = resolving[1]; data[2] = module;
    handlers[0] = JS_NewCFunctionData(ctx, js_load_module_fulfilled, 0, 0, 3, data);
    handlers[1] = JS_NewCFunctionData(ctx, js_load_module_rejected, 0, 0, 3, data);
    if (JS_IsException(handlers[0]) || JS_IsException(handlers[1]))
        result = JS_EXCEPTION;
    else
        result = js_promise_then(ctx, evaluation, 2, (JSValueConst *)handlers);
    JS_FreeValue(ctx, handlers[0]); JS_FreeValue(ctx, handlers[1]);
    JS_FreeValue(ctx, resolving[0]); JS_FreeValue(ctx, resolving[1]);
    if (JS_IsException(result)) {
        JS_FreeValue(ctx, promise);
        return result;
    }
    JS_FreeValue(ctx, result);
    return promise;
}

static void JS_LoadModuleInternal(JSContext *ctx,""")
# QuickJS runs a synchronous module through an internal async function. Its
# rejected promise is consumed by the module evaluator, not exposed to JS.
# Mark that promise handled; the module's actual evaluation promise retains
# normal rejection tracking. Otherwise caught import() errors report twice.
replace("            *pvalue = JS_PromiseResult(ctx, promise);\n            JS_FreeValue(ctx, promise);\n            return -1;",
        "            *pvalue = JS_PromiseResult(ctx, promise);\n            aster_qjs_consume_module_rejection(ctx, promise);\n            JS_FreeValue(ctx, promise);\n            return -1;")
replace("void JS_SetHostPromiseRejectionTracker(JSRuntime *rt,", """void aster_qjs_consume_module_rejection(JSContext *ctx, JSValueConst promise)
{
    JSPromiseData *s = JS_GetOpaque(promise, JS_CLASS_PROMISE);
    if (!s || s->is_handled)
        return;
    s->is_handled = TRUE;
    if (s->promise_state == JS_PROMISE_REJECTED && ctx->rt->host_promise_rejection_tracker)
        ctx->rt->host_promise_rejection_tracker(ctx, promise, s->promise_result, TRUE,
                                               ctx->rt->host_promise_rejection_tracker_opaque);
}

void JS_SetHostPromiseRejectionTracker(JSRuntime *rt,""")
replace("static inline void js_dbuf_init(JSContext *ctx, DynBuf *s)",
        "static void *aster_dbuf_realloc(void *opaque, void *ptr, size_t size)\n{\n    return js_realloc_rt(opaque, ptr, size);\n}\n\nstatic inline void js_dbuf_init(JSContext *ctx, DynBuf *s)")
replace("(DynBufReallocFunc *)js_realloc_rt", "aster_dbuf_realloc", 2)
start = text.index("/* default memory allocation functions with memory limitation */")
end = text.index("void JS_SetMemoryLimit", start)
text = text[:start] + "#ifdef ASTER_QJS_HOST_COMPILER\n" + text[start:end] + """#else
/* Aster requires JS_NewRuntime2 with explicit allocator ownership. */
JSRuntime *JS_NewRuntime(void) { return NULL; }
#endif

""" + text[end:]
# A partially constructed bound function is visible to the GC. Allocate its
# payload before creating the object so its mark/finalize callbacks can use it.
replace("""    func_obj = JS_NewObjectProtoClass(ctx, ctx->function_proto,
                                 JS_CLASS_BOUND_FUNCTION);
    if (JS_IsException(func_obj))
        return JS_EXCEPTION;
    p = JS_VALUE_GET_OBJ(func_obj);
    p->is_constructor = JS_IsConstructor(ctx, this_val);
    arg_count = max_int(0, argc - 1);
    bf = js_malloc(ctx, sizeof(*bf) + arg_count * sizeof(JSValue));
    if (!bf)
        goto exception;""", """    arg_count = max_int(0, argc - 1);
    bf = js_malloc(ctx, sizeof(*bf) + arg_count * sizeof(JSValue));
    if (!bf)
        return JS_EXCEPTION;
    func_obj = JS_NewObjectProtoClass(ctx, ctx->function_proto, JS_CLASS_BOUND_FUNCTION);
    if (JS_IsException(func_obj)) {
        js_free(ctx, bf);
        return JS_EXCEPTION;
    }
    p = JS_VALUE_GET_OBJ(func_obj);
    p->is_constructor = JS_IsConstructor(ctx, this_val);""")
# The bytecode reader acquires the function name before allocating the
# function. Release that reference on failure until ownership transfers.
replace("""    if (function_size > INT32_MAX)
        return JS_ThrowOutOfMemory(ctx);

    b = js_mallocz(ctx, function_size);
    if (!b)
        return JS_EXCEPTION;

    memcpy(b, &bc, offsetof(JSFunctionBytecode, debug));""", """    if (function_size > INT32_MAX) {
        JS_ThrowOutOfMemory(ctx);
        goto fail;
    }
    b = js_mallocz(ctx, function_size);
    if (!b)
        goto fail;

    memcpy(b, &bc, offsetof(JSFunctionBytecode, debug));
    bc.func_name = JS_ATOM_NULL;""")
replace("""    b->realm = JS_DupContext(ctx);
    return obj;
 fail:
    JS_FreeValue(ctx, obj);""", """    b->realm = JS_DupContext(ctx);
    return obj;
 fail:
    JS_FreeAtom(ctx, bc.func_name);
    JS_FreeValue(ctx, obj);""")
replace("if (!ctx->class_proto) {\n        js_free_rt(rt, ctx);",
        "if (!ctx->class_proto) {\n        list_del(&ctx->header.link); /* OOM: remove registered GC object before free. */\n        js_free_rt(rt, ctx);")
replace("        p->u.global_object.uninitialized_vars = obj;",
        "        p->u.global_object.uninitialized_vars = obj;\n        if (JS_IsException(obj))\n            return -1;")
# Lazy native methods must remain retryable after OOM. Clearing the autoinit
# record before checking its result permanently replaces the method with
# undefined. Reserve a global varref before committing for the same reason.
start = text.index("static int JS_AutoInitProperty(")
end = text.index("\nJSValue JS_GetPropertyInternal", start)
section = text[start:end]
section = section.replace("    JSAutoInitIDEnum id;", "    JSAutoInitIDEnum id;\n    JSVarRef *global_ref = NULL;")
before = """    val = func(realm, p, prop, pr->u.init.opaque);
    js_autoinit_free(ctx->rt, pr);
    prs->flags &= ~JS_PROP_TMASK;
    pr->u.value = JS_UNDEFINED;
    if (JS_IsException(val))
        return -1;"""
assert section.count(before) == 1
section = section.replace(before, """    val = func(realm, p, prop, pr->u.init.opaque);
    if (JS_IsException(val))
        return -1;
    if (p->class_id == JS_CLASS_GLOBAL_OBJECT) {
        global_ref = js_create_var_ref(ctx, FALSE);
        if (!global_ref) {
            JS_FreeValue(ctx, val);
            return -1;
        }
    }
    js_autoinit_free(ctx->rt, pr);
    prs->flags &= ~JS_PROP_TMASK;
    pr->u.value = JS_UNDEFINED;""")
before = """        var_ref = js_create_var_ref(ctx, FALSE);
        if (!var_ref)
            return -1;"""
assert section.count(before) == 1
section = section.replace(before, "        var_ref = global_ref;")
text = text[:start] + section + text[end:]
# An unresolvable global identifier must still throw when lookup reaches an
# exotic prototype (Aster's Window named-properties object). Ordinary property
# reads keep their existing get behavior; only binding lookup requests this flag.
replace("""                        /* XXX: should pass throw_ref_error */
                        /* Note: if 'p' is a prototype, it can be
                           freed in the called function */
                        obj1 = JS_DupValue(ctx, JS_MKPTR(JS_TAG_OBJECT, p));
                        retval = em->get_property(ctx, obj1, prop, this_obj);""",
        """                        /* Note: if 'p' is a prototype, it can be
                           freed in the called function. */
                        obj1 = JS_DupValue(ctx, JS_MKPTR(JS_TAG_OBJECT, p));
                        if (unlikely(throw_ref_error)) {
                            int present = JS_HasProperty(ctx, obj1, prop);
                            if (present <= 0) {
                                JS_FreeValue(ctx, obj1);
                                return present < 0 ? JS_EXCEPTION :
                                    JS_ThrowReferenceErrorNotDefined(ctx, prop);
                            }
                        }
                        retval = em->get_property(ctx, obj1, prop, this_obj);""")
replace("    /* recompute scope linkage */",
        "    /* Do not decode a truncated instruction after an emitting allocation failed. */\n    if (dbuf_error(&fd->byte_code)) {\n        JS_ThrowOutOfMemory(ctx);\n        goto fail;\n    }\n\n    /* recompute scope linkage */")
replace("    /* patch the constant pool index for the constructor */",
        "    if (dbuf_error(&fd->byte_code)) {\n        JS_ThrowOutOfMemory(ctx);\n        goto fail;\n    }\n    /* patch the constant pool index for the constructor */")
replace("            cf->fields_init_fd->byte_code.buf[cf->brand_push_pos] = OP_push_true;",
        "            if (dbuf_error(&cf->fields_init_fd->byte_code)) {\n                JS_ThrowOutOfMemory(ctx);\n                goto fail;\n            }\n            cf->fields_init_fd->byte_code.buf[cf->brand_push_pos] = OP_push_true;")
replace("            if (default_label_pos >= 0) {\n                /* Ugly patch",
        "            if (dbuf_error(&s->cur_func->byte_code)) {\n                JS_ThrowOutOfMemory(ctx);\n                goto fail;\n            }\n            if (default_label_pos >= 0) {\n                /* Ugly patch")
replace("                        &fd->cpool_size, fd->cpool_count + 1)) {\n        JS_FreeValue(s->ctx, val);",
        "                        &fd->cpool_size, fd->cpool_count + 1)) {\n        dbuf_set_error(&fd->byte_code);\n        JS_FreeValue(s->ctx, val);")
replace("                                         NULL, NULL, pos_next);\n            JS_FreeAtom(ctx, var_name);",
        "                                         NULL, NULL, pos_next);\n            if (pos_next < 0)\n                goto fail;\n            JS_FreeAtom(ctx, var_name);")
replace("                                             bc_buf, ls, pos_next);\n                JS_FreeAtom(ctx, var_name);",
        "                                             bc_buf, ls, pos_next);\n                if (pos_next < 0)\n                    goto fail;\n                JS_FreeAtom(ctx, var_name);")
# A failed closure allocation must never be serialized as index 65535.
# Check every capture in this resolver, including global/eval/with paths.
start = text.index("static int resolve_scope_var(")
end = text.index("/* search in all scopes */", start)
section = text[start:end]
section, count = re.subn(r"( +)idx = get_closure_var\(([^;]+)\);",
                         lambda m: m[0] + "\n" + m[1] + "if (idx < 0)\n" + m[1] + "    return -1;", section)
if count != 8:
    raise RuntimeError("Closure failure patch precondition changed: " + str(count))
text = text[:start] + section + text[end:]
# The label pass transfers atom ownership while rewriting instructions. Reserve
# a bounded instruction-sized output margin before each transaction, and clean
# the transformed prefix plus untouched source suffix on allocation failure.
start = text.index("static __exception int resolve_labels")
end = text.index("/* compute the maximum stack", start)
section = text[start:end]
before = "    /* initialize the 'home_object' variable if needed */"
assert section.count(before) == 1
section = section.replace(before, """    if (dbuf_claim(&bc_out, 64)) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
""" + before)
before = "        int val;\n        op = bc_buf[pos];"
assert section.count(before) == 1
section = section.replace(before, """        int val;
        if (dbuf_claim(&bc_out, 64)) {
            JS_ThrowOutOfMemory(ctx);
            pos_next = pos;
            goto fail;
        }
        op = bc_buf[pos];""")
before = "    /* XXX: not safe */\n    dbuf_free(&bc_out);\n    return -1;"
assert section.count(before) == 1
section = section.replace(before, """    free_bytecode_atoms(ctx->rt, bc_out.buf, bc_out.size, TRUE);
    free_bytecode_atoms(ctx->rt, bc_buf + pos_next, bc_len - pos_next, FALSE);
    s->byte_code.size = 0;
    for (i = 0; i < s->label_count; i++) {
        for (re = label_slots[i].first_reloc; re; re = re_next) {
            re_next = re->next;
            js_free(ctx, re);
        }
        label_slots[i].first_reloc = NULL;
    }
    dbuf_free(&bc_out);
    return -1;""")
before = "                    for (j = i + 1, jp1 = jp + 1; j < s->jump_count; j++, jp1++) {"
assert section.count(before) == 1
section = section.replace(before, """#if defined(__apple_build_version__) && defined(__aarch64__)
                    /* Apple Clang 21 widens strided member loads past the
                     * last JumpSlot at -O3. Preserve exact object bounds. */
#pragma clang loop vectorize(disable) interleave(disable)
#endif
""" + before)
text = text[:start] + section + text[end:]
replace("    struct timeval tv;\n    gettimeofday(&tv, NULL);\n    ctx->random_state = ((int64_t)tv.tv_sec * 1000000) + tv.tv_usec;",
        "    ctx->random_state = aster_qjs_seed(ctx->rt->malloc_ctx.malloc_state.opaque);")
start = text.index("static int getTimezoneOffset(int64_t time)")
end = text.index("\n#if 0", start)
text = text[:start] + """static int getTimezoneOffset(JSContext *ctx, int64_t time)
{
    return aster_qjs_timezone(ctx->rt->malloc_ctx.malloc_state.opaque, time);
}
""" + text[end:]
for before, after in [("getTimezoneOffset((int64_t)dd)", "getTimezoneOffset(ctx, (int64_t)dd)"),
                      ("getTimezoneOffset(d)", "getTimezoneOffset(ctx, d)"),
                      ("getTimezoneOffset(ti)", "getTimezoneOffset(ctx, ti)"),
                      ("getTimezoneOffset((int64_t)trunc(v))", "getTimezoneOffset(ctx, (int64_t)trunc(v))")]:
    replace(before, after)
for name in ("set_date_fields", "set_date_fields_checked"):
    replace("static double " + name + "(double fields", "static double " + name + "(JSContext *ctx, double fields")
    text = re.sub(r"\b" + name + r"\((fields1?),", name + r"(ctx, \1,", text)
replace("static int64_t date_now(void) {\n    struct timeval tv;\n    gettimeofday(&tv, NULL);\n    return (int64_t)tv.tv_sec * 1000 + (tv.tv_usec / 1000);\n}",
        "static int64_t date_now(JSContext *ctx) {\n    return aster_qjs_wall_time(ctx->rt->malloc_ctx.malloc_state.opaque);\n}")
replace("date_now()", "date_now(ctx)", 2)
hooks = """
/* Aster platform callbacks. No QuickJS type crosses the host contract. */
extern int64_t aster_qjs_wall_time(void *owner);
extern int aster_qjs_timezone(void *owner, int64_t milliseconds);
extern uint64_t aster_qjs_seed(void *owner);
"""
replace("/* xorshift* random number generator by Marsaglia */", hooks + "\n/* xorshift* random number generator by Marsaglia */")
output.mkdir(parents=True, exist_ok=True)
# Xtensa ILP32 uses long for int32_t. Pointers passed to the engine's
# int32_t out-parameters must match even when int has the same width.
replace("int new_line_num, line_num, pc, v, ret, new_col_num, col_num;",
        "int new_line_num, line_num, pc, ret, new_col_num, col_num; int32_t v;")
replace("int radix, flags;", "int32_t radix; int flags;")
replace("int remainingElementsCount;", "int32_t remainingElementsCount;")
replace("int is_zero, index;", "int is_zero; int32_t index;")
# Session history serializes data graphs. Keep executable bytecode and its
# format untouched. Only the private storage reader accepts the extra tag.
replace("    BC_TAG_OBJECT_REFERENCE,", "    BC_TAG_OBJECT_REFERENCE,\n    BC_TAG_ASTER_STORAGE,")
replace("    JSObjectList object_list;\n} BCWriterState;", "    JSObjectList object_list;\n    int *storage_error;\n    JSObjectList *transfers;\n} BCWriterState;")
replace("static int JS_WriteObjectRec(BCWriterState *s, JSValueConst obj)\n{",
        "static int aster_write_storage_object(BCWriterState *, JSValueConst);\n"
        "static int JS_WriteObjectRec(BCWriterState *s, JSValueConst obj)\n{")
replace("                    if (js_object_list_add(s->ctx, &s->object_list, p))\n                        goto fail;",
        "                    if (js_object_list_add(s->ctx, &s->object_list, p))\n                        goto fail;\n"
        "                    if (s->storage_error) JS_DupValue(s->ctx, obj);")
replace("            switch(p->class_id) {\n            case JS_CLASS_ARRAY:\n                ret = JS_WriteArray",
        "            if (s->storage_error) {\n                ret = aster_write_storage_object(s, obj);\n"
        "                if (ret <= 0) { if (ret < 0) goto fail; break; }\n            }\n"
        "            switch(p->class_id) {\n            case JS_CLASS_ARRAY:\n                ret = JS_WriteArray")
replace('        JS_ThrowInternalError(s->ctx, "unsupported tag (%d)", tag);',
        '        if (s->storage_error) *s->storage_error = 1;\n        else JS_ThrowInternalError(s->ctx, "unsupported tag (%d)", tag);')
writer = """uint8_t *JS_WriteObject2(JSContext *ctx, size_t *psize, JSValueConst obj,
                         int flags, uint8_t ***psab_tab, size_t *psab_tab_len)"""
replace(writer, writer.replace("uint8_t *JS_WriteObject2", "static uint8_t *aster_write_object").replace(
        "size_t *psab_tab_len)", "size_t *psab_tab_len, int *storage_error, JSObjectList *transfers)"))
replace("    s->allow_bytecode = ((flags & JS_WRITE_OBJ_BYTECODE)", "    s->storage_error = storage_error;\n    s->transfers = transfers;\n    s->allow_bytecode = ((flags & JS_WRITE_OBJ_BYTECODE)")
replace("    js_object_list_end(ctx, &s->object_list);",
        "    if (storage_error) {\n        for (uint32_t i=0;i<s->object_list.object_count;++i)\n"
        "            JS_FreeValue(ctx, JS_MKPTR(JS_TAG_OBJECT,s->object_list.object_tab[i].obj));\n"
        "        for (uint32_t i=0;i<s->idx_to_atom_count;++i) JS_FreeAtom(ctx,s->idx_to_atom[i]);\n    }\n"
        "    js_object_list_end(ctx, &s->object_list);", 2)
replace("    s->idx_to_atom[v] = atom + s->first_atom;",
        "    s->idx_to_atom[v] = atom + s->first_atom;\n"
        "    if (s->storage_error) JS_DupAtom(s->ctx,s->idx_to_atom[v]);")
replace("    if (JS_WriteObjectAtoms(s))", "    if (s->dbuf.error) { JS_ThrowOutOfMemory(ctx); goto fail; }\n    if (JS_WriteObjectAtoms(s))")
replace("    /* XXX: should check for OOM in above phase */", "    if (s->dbuf.error) { dbuf_free(&dbuf1); JS_ThrowOutOfMemory(s->ctx); return -1; }")
replace("uint8_t *JS_WriteObject(JSContext *ctx,", writer + """
{
    return aster_write_object(ctx, psize, obj, flags, psab_tab, psab_tab_len, NULL, NULL);
}
uint8_t *aster_qjs_write_storage(JSContext *ctx, size_t *size, JSValueConst obj, int *uncloneable)
{
    *uncloneable = 0;
    return aster_write_object(ctx, size, obj, JS_WRITE_OBJ_REFERENCE, NULL, NULL, uncloneable, NULL);
}
uint8_t *JS_WriteObject(JSContext *ctx,""")
replace("typedef struct BCReaderState {", "typedef struct BCReaderState {\n    BOOL aster_storage;\n    const JSValue *transfers;\n    uint32_t transfer_count;")
replace("    s->allow_reference = ((flags & JS_READ_OBJ_REFERENCE)", "    s->aster_storage = !!(flags & ASTER_QJS_READ_STORAGE);\n    s->allow_reference = ((flags & JS_READ_OBJ_REFERENCE)")
reader = """JSValue JS_ReadObject(JSContext *ctx, const uint8_t *buf, size_t buf_len,
                       int flags)"""
replace(reader, reader.replace("JSValue JS_ReadObject", "static JSValue aster_read_object").replace(
        "int flags)", "int flags, const JSValue *transfers, uint32_t transfer_count)"))
replace("    s->buf_start = buf;", "    s->transfers = transfers;\n    s->transfer_count = transfer_count;\n    s->buf_start = buf;")
replace("    bc_reader_free(s);\n    return obj;\n}", "    bc_reader_free(s);\n    return obj;\n}\n" + reader +
        "\n{\n    return aster_read_object(ctx, buf, buf_len, flags, NULL, 0);\n}")
replace("static JSValue JS_ReadObjectRec(BCReaderState *s)\n{","static JSValue aster_read_storage_object(BCReaderState *);\nstatic JSValue JS_ReadObjectRec(BCReaderState *s)\n{")
replace("    case BC_TAG_OBJECT:\n        obj = JS_ReadObjectTag(s);",
        "    case BC_TAG_ASTER_STORAGE:\n        if (!s->aster_storage) goto invalid_tag;\n        obj = aster_read_storage_object(s);\n        break;\n"
        "    case BC_TAG_OBJECT:\n        obj = JS_ReadObjectTag(s);")
text += r"""
AsterQJSStringView aster_qjs_string_view(JSValueConst flat)
{
    assert(JS_VALUE_GET_TAG(flat) == JS_TAG_STRING);
    JSString *s = JS_VALUE_GET_STRING(flat);
    AsterQJSStringView view = { .length = s->len };
    if (s->is_wide_char) view.wide = s->u.str16;
    else view.bytes = s->u.str8;
    return view;
}
void aster_qjs_set_index_only_exotic(JSRuntime *rt, JSClassID class_id)
{
    if (rt && class_id < 256u)
        rt->index_only_exotic[class_id >> 6] |= UINT64_C(1) << (class_id & 63);
}

static int aster_qjs_classify_op(int op)
{
    /* 0 = native direct, 1 = native + single-op AbiTable helper, 2 = function-level fallback op */
    switch (op) {
    case OP_eval:
    case OP_apply_eval:
    case OP_initial_yield:
    case OP_yield:
    case OP_yield_star:
    case OP_async_yield_star:
    case OP_await:
        return 2;
    /* Stack, constants, locals, args, closures */
    case OP_push_i32: case OP_push_const: case OP_push_const8:
    case OP_push_minus1: case OP_push_0: case OP_push_1: case OP_push_2:
    case OP_push_3: case OP_push_4: case OP_push_5: case OP_push_6: case OP_push_7:
    case OP_push_i8: case OP_push_i16: case OP_push_empty_string:
    case OP_undefined: case OP_null: case OP_push_true: case OP_push_false:
    case OP_push_this: case OP_drop: case OP_nip: case OP_nip1:
    case OP_dup: case OP_dup1: case OP_dup2: case OP_dup3:
    case OP_insert2: case OP_insert3: case OP_insert4:
    case OP_perm3: case OP_perm4: case OP_perm5: case OP_swap: case OP_swap2:
    case OP_rot3l: case OP_rot3r: case OP_rot4l: case OP_rot5l:
    case OP_get_loc: case OP_put_loc: case OP_set_loc:
    case OP_get_loc8: case OP_put_loc8: case OP_set_loc8:
    case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
    case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
    case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
    case OP_set_loc_uninitialized: case OP_get_loc_check: case OP_put_loc_check:
    case OP_put_loc_check_init: case OP_get_loc_checkthis:
    case OP_get_arg: case OP_put_arg: case OP_set_arg:
    case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
    case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3:
    case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3:
    case OP_get_var_ref: case OP_put_var_ref: case OP_set_var_ref:
    case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
    case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3:
    case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3:
    case OP_get_var_ref_check: case OP_put_var_ref_check: case OP_put_var_ref_check_init:
    case OP_close_loc:
    /* Control flow */
    case OP_goto: case OP_goto8: case OP_goto16:
    case OP_if_false: case OP_if_false8: case OP_if_true: case OP_if_true8:
    case OP_return: case OP_return_undef: case OP_nop:
    case OP_is_undefined_or_null: case OP_typeof_is_undefined: case OP_typeof_is_function:
    /* Arithmetic, bitwise, comparisons */
    case OP_add: case OP_sub: case OP_mul: case OP_div: case OP_mod:
    case OP_neg: case OP_plus: case OP_inc: case OP_dec: case OP_post_inc: case OP_post_dec:
    case OP_inc_loc: case OP_dec_loc: case OP_add_loc:
    case OP_shl: case OP_sar: case OP_shr: case OP_and: case OP_or: case OP_xor: case OP_not: case OP_lnot:
    case OP_lt: case OP_lte: case OP_gt: case OP_gte:
    case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq:
    /* IC property & fast array & calls */
    case OP_get_field: case OP_get_field2: case OP_put_field: case OP_define_field:
    case OP_get_length: case OP_get_array_el: case OP_get_array_el2: case OP_put_array_el:
    case OP_call: case OP_call0: case OP_call1: case OP_call2: case OP_call3:
    case OP_call_method: case OP_tail_call: case OP_tail_call_method:
        return 0;
    default:
        return 1;
    }
}

static void aster_qjs_inspect_fb(JSContext *ctx, JSFunctionBytecode *b, AsterQJSBcStats *stats,
                                 AsterQJSFuncVisitor visitor, void *opaque)
{
#if CONFIG_LAZY_COMPILE
    if (b && b->is_lazy)
        b = qjs_materialize_bytecode(ctx, b);
#endif
    (void)ctx;
    if (!b) return;
    uint32_t fid = stats->func_count++;
    stats->total_bc_bytes += b->byte_code_len;
    AsterQJSFuncInfo info;
    memset(&info, 0, sizeof(info));
    info.func_id = fid;
    info.bc_len = (uint32_t)b->byte_code_len;
    info.arg_count = b->arg_count;
    info.var_count = b->var_count;
    info.stack_size = b->stack_size;
    if (b->func_kind & JS_FUNC_GENERATOR) info.flags |= 2;
    if (b->func_kind & JS_FUNC_ASYNC) info.flags |= 4;

    const uint8_t *buf = b->byte_code_buf;
    int len = b->byte_code_len;
    int pos = 0;
    while (pos < len) {
        int op = buf[pos];
        int sz = short_opcode_info(op).size;
        if (sz <= 0) sz = 1;
        info.ops_total++;
        stats->ops_total++;
        stats->op_hist[op & 255]++;
        if (op == OP_catch) info.flags |= 8;
        int cls = aster_qjs_classify_op(op);
        if (cls == 0) { info.ops_native_direct++; stats->ops_native_direct++; }
        else if (cls == 1) { info.ops_native_helper++; stats->ops_native_helper++; }
        else { info.ops_fallback++; stats->ops_fallback++; info.flags |= 1; }
        pos += sz;
    }

    BOOL fallback = (info.ops_fallback > 0) || (b->func_kind != JS_FUNC_NORMAL);
    if (fallback) {
        stats->fallback_func_count++;
        if (info.flags & 1) stats->eval_func_count++;
        if (b->func_kind != JS_FUNC_NORMAL) stats->gen_async_func_count++;
    } else {
        stats->native_func_count++;
    }
    if (visitor) visitor(&info, opaque);

    for (int i = 0; i < b->cpool_count; ++i) {
        JSValue v = b->cpool[i];
        if (JS_VALUE_GET_TAG(v) == JS_TAG_FUNCTION_BYTECODE) {
            aster_qjs_inspect_fb(ctx, JS_VALUE_GET_PTR(v), stats, visitor, opaque);
        }
    }
}

int aster_qjs_inspect_bytecode(JSContext *ctx, JSValueConst obj,
                               AsterQJSBcStats *stats,
                               AsterQJSFuncVisitor visitor, void *opaque)
{
    (void)ctx;
    if (!stats) return -1;
    memset(stats, 0, sizeof(*stats));
    uint32_t tag = JS_VALUE_GET_TAG(obj);
    if (tag == JS_TAG_FUNCTION_BYTECODE) {
        aster_qjs_inspect_fb(ctx, JS_VALUE_GET_PTR(obj), stats, visitor, opaque);
        return 0;
    }
    if (tag == JS_TAG_MODULE) {
        JSModuleDef *m = JS_VALUE_GET_PTR(obj);
        if (m && JS_VALUE_GET_TAG(m->func_obj) == JS_TAG_OBJECT) {
            JSObject *p = JS_VALUE_GET_OBJ(m->func_obj);
            if (p->class_id == JS_CLASS_BYTECODE_FUNCTION && p->u.func.function_bytecode) {
                aster_qjs_inspect_fb(ctx, p->u.func.function_bytecode, stats, visitor, opaque);
                return 0;
            }
        }
    }
    if (tag == JS_TAG_OBJECT) {
        JSObject *p = JS_VALUE_GET_OBJ(obj);
        if (p->class_id == JS_CLASS_BYTECODE_FUNCTION && p->u.func.function_bytecode) {
            aster_qjs_inspect_fb(ctx, p->u.func.function_bytecode, stats, visitor, opaque);
            return 0;
        }
    }
    return -1;
}

/* Copy exact code units, including lone surrogates, into a flat engine string. */
JSValue aster_qjs_from_utf16(JSContext *ctx, const uint16_t *units, size_t length)
{
    if (!length) return JS_AtomToString(ctx, JS_ATOM_empty_string);
    if (length > JS_STRING_LEN_MAX) return JS_ThrowOutOfMemory(ctx);
    for (size_t i = 0; i < length; ++i)
        if (units[i] > 255) return js_new_string16_len(ctx, units, (int)length);
    uint8_t *bytes;
    JSValue value = aster_qjs_new_latin1(ctx, length, &bytes);
    if (bytes) for (size_t i = 0; i < length; ++i) bytes[i] = (uint8_t)units[i];
    return value;
}

/* Exotic indexed properties use the same strict-mode check as ordinary
 * readonly properties, including the caller's active bytecode frame. */
int aster_qjs_readonly_property(JSContext *ctx, int flags, JSAtom atom)
{
    return JS_ThrowTypeErrorReadOnly(ctx, flags, atom);
}

int aster_qjs_atom_array_index(JSContext *ctx, JSAtom atom, uint32_t *out)
{
    uint32_t idx;
    if (JS_AtomIsArrayIndex(ctx, &idx, atom)) {
        *out = idx;
        return 1;
    }
    return 0;
}

/* Reuse QuickJS's GetFunctionRealm (including bound functions and proxies)
 * when a native constructor needs its realm-specific default prototype. */
JSValue aster_qjs_object_from_constructor(JSContext *ctx, JSValueConst ctor, JSClassID id)
{
    return js_create_from_ctor(ctx, ctor, id);
}

JSValue aster_qjs_new_latin1(JSContext *ctx, size_t length, uint8_t **bytes)
{
    *bytes = NULL;
    if (!length) return JS_AtomToString(ctx, JS_ATOM_empty_string);
    if (length > JS_STRING_LEN_MAX) return JS_ThrowOutOfMemory(ctx);
    JSString *s = js_alloc_string(ctx, (int)length, 0);
    if (!s) return JS_EXCEPTION;
    s->u.str8[length] = 0;
    *bytes = s->u.str8;
    return JS_MKPTR(JS_TAG_STRING, s);
}
"""

text += '\n#include "qjs_storage.inc"\n#include "qjs_clone.inc"\n#include "qjs_encoding.inc"\n#include "qjs_natv_abi.inc"\n#ifdef ASTER_INDEXED_DB\n#include "qjs_idb.inc"\n#endif\n'
anchor = "JSValue JS_GetTypedArrayBuffer(JSContext *ctx, JSValueConst obj,"
replace(anchor, """AsterQJSViewKind aster_qjs_fixed_view(JSValueConst value, uint8_t **bytes, size_t *length)
{
    if (!JS_IsObject(value)) return ASTER_QJS_INVALID_VIEW;
    JSObject *obj = JS_VALUE_GET_OBJ(value);
    if (obj->class_id < JS_CLASS_UINT8C_ARRAY || obj->class_id > JS_CLASS_DATAVIEW)
        return ASTER_QJS_INVALID_VIEW;
    JSTypedArray *view = obj->u.typed_array;
    JSArrayBuffer *buffer = view->buffer->u.array_buffer;
    if (buffer->shared || buffer->max_byte_length >= 0) return ASTER_QJS_INVALID_VIEW;
    if (obj->class_id > JS_CLASS_BIG_UINT64_ARRAY) return ASTER_QJS_OTHER_VIEW;
    *length = buffer->detached ? 0 : view->length;
    *bytes = *length ? buffer->data + view->offset : NULL;
    return ASTER_QJS_INTEGER_VIEW;
}

""" + anchor)

# Compatibility capture state belongs to Window realms only. Keep the native
# exec and plain-string replace paths; no JS-level monkey-patching of RegExp.
replace("    JSValue regexp_ctor;", """    JSValue regexp_ctor;
    JSString *aster_capture[9];
    uint8_t aster_capture_count, aster_capture_enabled;""")
replace("    JS_FreeValue(ctx, ctx->regexp_ctor);", """    for (i = 0; i < ctx->aster_capture_count; ++i) {
        if (ctx->aster_capture[i]) JS_FreeValue(ctx, JS_MKPTR(JS_TAG_STRING, ctx->aster_capture[i]));
    }
    if (ctx->aster_atom_hasOwn)
        JS_FreeAtom(ctx, ctx->aster_atom_hasOwn);
    JS_FreeValue(ctx, ctx->regexp_ctor);""")
anchor = "static JSValue js_regexp_exec(JSContext *ctx, JSValueConst this_val,"
replace(anchor, '#include "qjs_regexp_captures.inc"\n\n' + anchor)
anchor = "    }\n    ret = obj;\n    obj = JS_UNDEFINED;\nfail:\n    JS_FreeAtom(ctx, group_name);"
replace(anchor, """        if (ctx->aster_capture_enabled)
            aster_set_captures(ctx, p_obj->u.array.u.values + 1, min_int(capture_count - 1, 9));
""" + anchor)
anchor = "    JSString *rp = JS_VALUE_GET_STRING(rep_val);"
replace(anchor, """    uint8_t *aster_last_pairs[18];
    int aster_last_count = -1;
""" + anchor)
anchor = "        next_src_pos = end;\n        if (!(re_flags & LRE_FLAG_GLOBAL))"
replace(anchor, """        if (ctx->aster_capture_enabled) {
            aster_last_count = min_int(capture_count - 1, 9);
            if (aster_last_count) memcpy(aster_last_pairs, capture + 2, 2 * aster_last_count * sizeof(*capture));
        }
""" + anchor)
anchor = "    if (string_buffer_concat(b, str, next_src_pos, str->len))\n        goto fail;"
replace(anchor, """    if (aster_last_count >= 0 && aster_replace_captures(ctx, str, aster_last_pairs, aster_last_count) < 0)
        goto fail;
""" + anchor)

# Shape Transition Cache (STC) + constructor initial property capacity hint
# + per-function Monomorphic Property Inline Cache (OP_get_field/get_field2/
# get_length/put_field in-place & add-transition + OP_define_field fast path).
# Zero bytecode format changes (.astbc ROM-data compatible), zero JSObject size
# growth, and O(1) shape_id / proto_epoch invalidation.
replace(
    "    uint8_t is_hashed;\n    uint32_t hash; /* current hash value */",
    "    uint8_t is_hashed;\n    uint32_t shape_id;\n    uint32_t hash; /* current hash value */"
)
replace(
    "    uint8_t is_HTMLDDA : 1; /* specific annex B IsHtmlDDA behavior */",
    "    uint8_t is_HTMLDDA : 1; /* specific annex B IsHtmlDDA behavior */\n    uint8_t is_proto : 1;"
)
replace(
    "    p->is_HTMLDDA = 0;\n    p->weakref_count = 0;",
    "    p->is_HTMLDDA = 0;\n    p->is_proto = 0;\n    p->weakref_count = 0;"
)
replace(
    "    uint16_t stack_size; /* maximum stack size */",
    """    uint16_t stack_size; /* maximum stack size */
    uint16_t aster_init_prop_size;
    uint16_t aster_ic_count;
    uint16_t aster_call_count;
    uint32_t aster_ic_epoch;
    struct JSPropIC *aster_ic;
    struct AsterSwitchGroup *aster_switches;
    void *aster_jit_entry;"""
)
replace(
    "    JSShape **shape_hash;\n    void *user_opaque;",
    """    JSShape **shape_hash;
    struct {
        uint32_t from_id;
        JSAtom atom;
        JSShape *to;
        uint8_t flags;
    } shape_trans[1024];
    uint32_t shape_trans_count;
    uint32_t next_shape_id;
    uint32_t proto_epoch;
    uint64_t index_only_exotic[4];
    struct AsterJitPool *aster_jit_pools;
    void *user_opaque;
    struct {
        uint32_t shape_id;
        uint32_t epoch;
        JSAtom atom;
        uint16_t idx;
        uint8_t flags;  /* 1=own-get, 2=proto-get, 3=own-get+put, 6=proto-cget, 7=proto-cset, 8=proto-cget+cset */
        uint8_t pad;
        JSObject *holder;
    } mega_ic[512];"""
)
replace(
    "static inline JSShape *js_new_shape_nohash(JSContext *ctx, JSObject *proto,",
    """typedef struct JSPropIC {
    uint32_t shape_id;
    uint16_t idx;
    uint8_t flags;  /* 0=empty, 1=own-get, 2=proto-get, 3=own-put, 4=add-trans, 5=megamorphic */
    uint8_t misses;
    union {
        JSObject *holder;  /* flags==2: non-owning proto in p's chain (guarded by proto_epoch) */
        JSShape *to_shape; /* flags==4: owning ref, freed on clear/GC/free_function_bytecode */
    } u;
} JSPropIC;

static void js_shape_trans_clear(JSRuntime *rt)
{
    int i;
    if (!rt->shape_trans_count)
        return;
    rt->shape_trans_count = 0;
    for (i = 0; i < 1024; i++) {
        JSShape *to = rt->shape_trans[i].to;
        if (to) {
            rt->shape_trans[i].from_id = 0;
            rt->shape_trans[i].to = NULL;
            js_free_shape(rt, to);
        }
    }
}

static inline void js_free_ic_to_shape(JSRuntime *rt, JSPropIC *ic)
{
    if (unlikely(ic->flags == 4 && ic->u.to_shape)) {
        JSShape *sh = ic->u.to_shape;
        ic->flags = 0;
        ic->u.to_shape = NULL;
        js_free_shape(rt, sh);
    }
}

static void js_clear_func_prop_ic(JSRuntime *rt, JSFunctionBytecode *b)
{
    uint32_t i, n;
    JSPropIC *ic = b->aster_ic;
    int pinned = 0;
    if (!ic)
        return;
    if (js_rc(b)->ref_count > 0) {
        js_rc(b)->ref_count++;
        pinned = 1;
    }
    n = b->aster_ic_count;
    for (i = 0; i < n; i++) {
        JSShape *sh = (ic[i].flags == 4) ? ic[i].u.to_shape : NULL;
        ic[i].shape_id = 0;
        ic[i].idx = 0;
        ic[i].flags = 0;
        ic[i].misses = 0;
        ic[i].u.to_shape = NULL;
        if (sh)
            js_free_shape(rt, sh);
    }
    if (pinned)
        JS_FreeValueRT(rt, JS_MKPTR(JS_TAG_FUNCTION_BYTECODE, b));
}

static void js_clear_all_prop_ic(JSRuntime *rt)
{
    struct list_head visited;
    init_list_head(&visited);
    memset(rt->mega_ic, 0, sizeof(rt->mega_ic));
    while (!list_empty(&rt->gc_obj_list)) {
        struct list_head *el = rt->gc_obj_list.next;
        JSGCObjectHeader *gp = list_entry(el, JSGCObjectHeader, link);
        list_del(el);
        list_add_tail(el, &visited);
        if (js_rc(gp)->gc_obj_type == JS_GC_OBJ_TYPE_FUNCTION_BYTECODE) {
            JSFunctionBytecode *fb = (JSFunctionBytecode *)gp;
            if (fb->aster_ic)
                js_clear_func_prop_ic(rt, fb);
        }
    }
    while (!list_empty(&visited)) {
        struct list_head *el = visited.next;
        list_del(el);
        list_add_tail(el, &rt->gc_obj_list);
    }
}

static inline uint32_t js_shape_next_id(JSRuntime *rt)
{
    uint32_t id = ++rt->next_shape_id;
    if (unlikely(id == 0)) {
        js_shape_trans_clear(rt);
        js_clear_all_prop_ic(rt);
        id = ++rt->next_shape_id;
    }
    return id;
}

static inline JSShape *js_new_shape_nohash(JSContext *ctx, JSObject *proto,"""
)
replace(
    "    if (proto)\n        JS_DupValue(ctx, JS_MKPTR(JS_TAG_OBJECT, proto));",
    "    if (proto) {\n        proto->is_proto = 1;\n        JS_DupValue(ctx, JS_MKPTR(JS_TAG_OBJECT, proto));\n    }"
)
replace(
    "    sh->deleted_prop_count = 0;\n    sh->is_hashed = FALSE;\n    return sh;",
    "    sh->deleted_prop_count = 0;\n    sh->is_hashed = FALSE;\n    sh->shape_id = js_shape_next_id(rt);\n    return sh;"
)
replace(
    "    sh->is_hashed = FALSE;\n    if (sh->proto) {",
    "    sh->is_hashed = FALSE;\n    sh->shape_id = js_shape_next_id(ctx->rt);\n    if (sh->proto) {"
)
replace(
    "    if (sh->is_hashed) {\n        js_shape_hash_unlink(rt, sh);",
    """    sh->shape_id = js_shape_next_id(rt);
    if (sh->is_hashed) {
        js_shape_hash_unlink(rt, sh);"""
)
replace(
    "    sh = p->shape;\n    if (sh->is_hashed) {\n        if (js_rc(sh)->ref_count != 1) {",
    """    if (unlikely(p->is_proto))
        ctx->rt->proto_epoch++;
    sh = p->shape;
    if (sh->is_hashed) {
        if (js_rc(sh)->ref_count != 1) {"""
)
replace(
    "            js_shape_hash_unlink(ctx->rt, sh);\n            sh->is_hashed = FALSE;",
    """            sh->shape_id = js_shape_next_id(ctx->rt);
            js_shape_hash_unlink(ctx->rt, sh);
            sh->is_hashed = FALSE;"""
)
replace(
    """    if (p) {
        JSProperty *new_prop;
        new_prop = js_realloc(ctx, p->prop, sizeof(new_prop[0]) * new_size);
        if (unlikely(!new_prop))
            return -1;
        p->prop = new_prop;
    }""",
    """    if (p && js_malloc_usable_size(ctx, p->prop) < sizeof(p->prop[0]) * new_size) {
        JSProperty *new_prop;
        new_prop = js_realloc(ctx, p->prop, sizeof(new_prop[0]) * new_size);
        if (unlikely(!new_prop))
            return -1;
        p->prop = new_prop;
    }"""
)
replace(
    "    p->shape = sh;\n    js_free(ctx, old_sh);",
    """    sh->shape_id = js_shape_next_id(ctx->rt);
    p->shape = sh;
    js_free(ctx, old_sh);"""
)
replace(
    "    if (proto)\n        JS_DupValue(ctx, proto_val);\n    sh = p->shape;\n    if (sh->proto)\n        JS_FreeValue(ctx, JS_MKPTR(JS_TAG_OBJECT, sh->proto));\n    sh->proto = proto;",
    """    if (proto) {
        proto->is_proto = 1;
        JS_DupValue(ctx, proto_val);
    }
    ctx->rt->proto_epoch++;
    sh = p->shape;
    if (sh->proto)
        JS_FreeValue(ctx, JS_MKPTR(JS_TAG_OBJECT, sh->proto));
    sh->proto = proto;"""
)
replace(
    "    p = JS_VALUE_GET_OBJ(this_obj);\n\n redo_prop_update:",
    """    p = JS_VALUE_GET_OBJ(this_obj);
    if (unlikely(p->is_proto))
        ctx->rt->proto_epoch++;

 redo_prop_update:"""
)
replace(
    "    sh = p->shape;\n    assert(!sh->is_hashed);",
    "    if (unlikely(p->is_proto))\n        ctx->rt->proto_epoch++;\n    sh = p->shape;\n    assert(!sh->is_hashed);"
)
replace(
    "    if (b->byte_code_buf)\n        free_bytecode_atoms(rt, b->byte_code_buf, b->byte_code_len, TRUE);",
    """    if (b->aster_switches) {
        aster_free_switches(rt, b);
    }
    if (b->aster_ic) {
        JSPropIC *ic = b->aster_ic;
        uint32_t i, n = b->aster_ic_count;
        b->aster_ic = NULL;
        b->aster_ic_count = 0;
        for (i = 0; i < n; i++) {
            if (ic[i].flags == 4 && ic[i].u.to_shape) {
                JSShape *sh = ic[i].u.to_shape;
                ic[i].flags = 0;
                ic[i].u.to_shape = NULL;
                js_free_shape(rt, sh);
            }
        }
        js_free_rt(rt, ic);
    }
    if (b->byte_code_buf)
        free_bytecode_atoms(rt, b->byte_code_buf, b->byte_code_len, TRUE);"""
)
replace(
    "static void JS_RunGCInternal(JSRuntime *rt, BOOL remove_weak_objects)\n{",
    "static void JS_RunGCInternal(JSRuntime *rt, BOOL remove_weak_objects)\n{\n    js_shape_trans_clear(rt);\n    js_clear_all_prop_ic(rt);"
)
replace(
    """    sh = p->shape;
    if (sh->is_hashed) {
        /* try to find an existing shape */
        new_sh = find_hashed_shape_prop(ctx->rt, sh, prop, prop_flags);
        if (new_sh) {
            /* matching shape found: use it */
            /*  the property array may need to be resized */
            if (new_sh->prop_size != sh->prop_size) {
                JSProperty *new_prop;
                new_prop = js_realloc(ctx, p->prop, sizeof(p->prop[0]) *
                                      new_sh->prop_size);
                if (!new_prop)
                    return NULL;
                p->prop = new_prop;
            }
            p->shape = js_dup_shape(new_sh);
            js_free_shape(ctx->rt, sh);
            return &p->prop[new_sh->prop_count - 1];
        } else if (js_rc(sh)->ref_count != 1) {
            /* if the shape is shared, clone it */
            new_sh = js_clone_shape(ctx, sh);
            if (!new_sh)
                return NULL;
            /* hash the cloned shape */
            new_sh->is_hashed = TRUE;
            js_shape_hash_link(ctx->rt, new_sh);
            js_free_shape(ctx->rt, p->shape);
            p->shape = new_sh;
        }
    }""",
    """    if (unlikely(p->is_proto))
        ctx->rt->proto_epoch++;
    sh = p->shape;
    if (sh->is_hashed) {
        uint32_t fid = sh->shape_id;
        uint32_t th = ((fid * UINT32_C(2654435761)) ^ ((uint32_t)prop * UINT32_C(2246822519)) ^ ((uint32_t)prop_flags << 5)) & 1023u;
        if (ctx->rt->shape_trans[th].from_id == fid &&
            ctx->rt->shape_trans[th].atom == prop &&
            ctx->rt->shape_trans[th].flags == (uint8_t)prop_flags) {
            new_sh = ctx->rt->shape_trans[th].to;
        } else {
            new_sh = find_hashed_shape_prop(ctx->rt, sh, prop, prop_flags);
            if (new_sh && new_sh->prop_count <= 48 && new_sh != sh) {
                JSShape *old_to = ctx->rt->shape_trans[th].to;
                ctx->rt->shape_trans[th].from_id = fid;
                ctx->rt->shape_trans[th].atom = prop;
                ctx->rt->shape_trans[th].flags = (uint8_t)prop_flags;
                ctx->rt->shape_trans[th].to = js_dup_shape(new_sh);
                if (old_to)
                    js_free_shape(ctx->rt, old_to);
                else
                    ctx->rt->shape_trans_count++;
            }
        }
        if (new_sh) {
            if (new_sh->prop_size > sh->prop_size &&
                js_malloc_usable_size(ctx, p->prop) < sizeof(p->prop[0]) * new_sh->prop_size) {
                JSProperty *new_prop;
                new_prop = js_realloc(ctx, p->prop, sizeof(p->prop[0]) *
                                      new_sh->prop_size);
                if (!new_prop)
                    return NULL;
                p->prop = new_prop;
            }
            p->shape = js_dup_shape(new_sh);
            js_free_shape(ctx->rt, sh);
            return &p->prop[new_sh->prop_count - 1];
        } else if (js_rc(sh)->ref_count != 1) {
            new_sh = js_clone_shape(ctx, sh);
            if (!new_sh)
                return NULL;
            new_sh->is_hashed = TRUE;
            js_shape_hash_link(ctx->rt, new_sh);
            if (add_shape_property(ctx, &new_sh, p, prop, prop_flags)) {
                js_free_shape(ctx->rt, new_sh);
                return NULL;
            }
            if (new_sh->prop_count <= 48 && new_sh != sh) {
                JSShape *old_to = ctx->rt->shape_trans[th].to;
                ctx->rt->shape_trans[th].from_id = fid;
                ctx->rt->shape_trans[th].atom = prop;
                ctx->rt->shape_trans[th].flags = (uint8_t)prop_flags;
                ctx->rt->shape_trans[th].to = js_dup_shape(new_sh);
                if (old_to)
                    js_free_shape(ctx->rt, old_to);
                else
                    ctx->rt->shape_trans_count++;
            }
            p->shape = new_sh;
            js_free_shape(ctx->rt, sh);
            return &p->prop[new_sh->prop_count - 1];
        }
    }"""
)
replace(
    "static JSValue JS_CallInternal(JSContext *caller_ctx, JSValueConst func_obj,",
    """static no_inline void js_maybe_init_prop_ic(JSRuntime *rt, JSFunctionBytecode *b);
static const AsterJsAbiTable aster_js_abi_table;

static inline BOOL js_is_index_only_exotic(JSRuntime *rt, JSObject *p)
{
    uint32_t cid = p->class_id;
    return cid < 256u && ((rt->index_only_exotic[cid >> 6] >> (cid & 63)) & 1u);
}

static inline void js_mega_ic_store(JSRuntime *rt, uint32_t sid, JSAtom atom,
                                    uint32_t idx, uint8_t flags, JSObject *holder)
{
    uint32_t h = ((sid * UINT32_C(2654435761)) ^ (uint32_t)atom) & 511u;
    rt->mega_ic[h].shape_id = sid;
    rt->mega_ic[h].epoch = rt->proto_epoch;
    rt->mega_ic[h].atom = atom;
    rt->mega_ic[h].idx = (uint16_t)idx;
    rt->mega_ic[h].flags = flags;
    rt->mega_ic[h].holder = holder;
}

static no_inline JSValue js_get_field_ic_miss(JSContext *ctx, JSFunctionBytecode *b,
                                              JSValueConst obj, uint32_t raw)
{
    JSAtom atom = (raw & JS_ATOM_TAG_INT) ? (JSAtom)raw : (JSAtom)(raw & 0xFFFFFu);
    uint32_t slot = (raw & JS_ATOM_TAG_INT) ? 0u : (raw >> 20);
    if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
        JSRuntime *rt = ctx->rt;
        JSObject *orig_p = JS_VALUE_GET_OBJ(obj);
        uint32_t sid = orig_p->shape->shape_id;
        if (likely(!(raw & JS_ATOM_TAG_INT))) {
            uint32_t mh = ((sid * UINT32_C(2654435761)) ^ (uint32_t)atom) & 511u;
            if (rt->mega_ic[mh].shape_id == sid &&
                rt->mega_ic[mh].atom == atom &&
                rt->mega_ic[mh].epoch == rt->proto_epoch) {
                uint8_t mf = rt->mega_ic[mh].flags;
                uint16_t midx = rt->mega_ic[mh].idx;
                JSObject *mholder = rt->mega_ic[mh].holder;
                if (mf == 1 || mf == 3) {
                    if (slot && b->aster_ic) {
                        JSPropIC *ic = &b->aster_ic[slot - 1];
                        if (ic->flags != 5) {
                            js_free_ic_to_shape(rt, ic);
                            if (ic->shape_id && ic->shape_id != sid && ++ic->misses >= 4) {
                                ic->shape_id = 0; ic->flags = 5; ic->u.holder = NULL;
                            } else {
                                ic->shape_id = sid; ic->idx = midx; ic->flags = 1; ic->u.holder = NULL;
                            }
                        }
                    }
                    return JS_DupValue(ctx, orig_p->prop[midx].u.value);
                }
                if (mf == 2) {
                    if (slot && b->aster_ic) {
                        JSPropIC *ic = &b->aster_ic[slot - 1];
                        if (ic->flags != 5) {
                            if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                js_clear_func_prop_ic(rt, b);
                                b->aster_ic_epoch = rt->proto_epoch;
                            }
                            js_free_ic_to_shape(rt, ic);
                            ic->shape_id = sid; ic->idx = midx; ic->flags = 2; ic->u.holder = mholder;
                        }
                    }
                    return JS_DupValue(ctx, mholder->prop[midx].u.value);
                }
                if (mf == 6 || mf == 8) {
                    JSObject *getter = mholder->prop[midx].u.getset.getter;
                    if (likely(getter->u.cfunc.realm == ctx)) {
                        if (slot && b->aster_ic) {
                            JSPropIC *ic = &b->aster_ic[slot - 1];
                            if (ic->flags != 5) {
                                if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                    js_clear_func_prop_ic(rt, b);
                                    b->aster_ic_epoch = rt->proto_epoch;
                                }
                                js_free_ic_to_shape(rt, ic);
                                ic->shape_id = sid; ic->idx = midx; ic->flags = 6; ic->u.holder = mholder;
                            }
                        }
                        if (getter->u.cfunc.cproto == JS_CFUNC_getter_magic)
                            return getter->u.cfunc.c_function.getter_magic(ctx, obj, getter->u.cfunc.magic);
                        return getter->u.cfunc.c_function.getter(ctx, obj);
                    }
                }
            }
        }
        JSObject *p = orig_p;
        int depth = 0;
        for (;;) {
            JSProperty *pr;
            JSShapeProperty *prs = find_own_property(&pr, p, atom);
            if (prs) {
                uint32_t tmask = prs->flags & JS_PROP_TMASK;
                if (tmask == JS_PROP_GETSET) {
                    if (depth > 0 && p->is_proto && pr->u.getset.getter) {
                        JSObject *getter = pr->u.getset.getter;
                        if (getter->class_id == JS_CLASS_C_FUNCTION &&
                            getter->u.cfunc.realm == ctx &&
                            (getter->u.cfunc.cproto == JS_CFUNC_getter ||
                             getter->u.cfunc.cproto == JS_CFUNC_getter_magic)) {
                            uint32_t idx = (uint32_t)(pr - p->prop);
                            if (idx < 0x10000u) {
                                uint8_t mflags = 6;
                                JSObject *setter = pr->u.getset.setter;
                                if (setter && setter->class_id == JS_CLASS_C_FUNCTION &&
                                    setter->u.cfunc.realm == ctx &&
                                    (setter->u.cfunc.cproto == JS_CFUNC_setter ||
                                     setter->u.cfunc.cproto == JS_CFUNC_setter_magic))
                                    mflags = 8;
                                if (!(raw & JS_ATOM_TAG_INT))
                                    js_mega_ic_store(rt, orig_p->shape->shape_id, atom, idx, mflags, p);
                                if (slot && b->aster_ic) {
                                    JSPropIC *ic = &b->aster_ic[slot - 1];
                                    if (ic->flags != 5) {
                                        if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                            js_clear_func_prop_ic(rt, b);
                                            b->aster_ic_epoch = rt->proto_epoch;
                                        }
                                        js_free_ic_to_shape(rt, ic);
                                        ic->shape_id = orig_p->shape->shape_id;
                                        ic->idx = (uint16_t)idx;
                                        ic->flags = 6;
                                        ic->u.holder = p;
                                    }
                                }
                            }
                            if (getter->u.cfunc.cproto == JS_CFUNC_getter_magic)
                                return getter->u.cfunc.c_function.getter_magic(ctx, obj, getter->u.cfunc.magic);
                            return getter->u.cfunc.c_function.getter(ctx, obj);
                        }
                    }
                    return JS_GetPropertyInternal(ctx, obj, atom, obj, 0);
                }
                if (unlikely(tmask))
                    return JS_GetPropertyInternal(ctx, obj, atom, obj, 0);
                {
                    uint32_t idx = (uint32_t)(pr - p->prop);
                    if (idx < 0x10000u && (depth == 0 || p->is_proto)) {
                        if (!(raw & JS_ATOM_TAG_INT)) {
                            uint8_t mflags = (depth == 0)
                                ? (((prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE | JS_PROP_LENGTH)) == JS_PROP_WRITABLE) ? 3 : 1)
                                : 2;
                            js_mega_ic_store(rt, orig_p->shape->shape_id, atom, idx, mflags, depth == 0 ? NULL : p);
                        }
                        if (slot && b->aster_ic) {
                            JSPropIC *ic = &b->aster_ic[slot - 1];
                            if (ic->flags != 5) {
                                if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                    js_clear_func_prop_ic(rt, b);
                                    b->aster_ic_epoch = rt->proto_epoch;
                                }
                                js_free_ic_to_shape(rt, ic);
                                if (depth == 0 && ic->shape_id && ic->shape_id != orig_p->shape->shape_id && ++ic->misses >= 4) {
                                    ic->shape_id = 0;
                                    ic->flags = 5;
                                    ic->u.holder = NULL;
                                } else {
                                    ic->shape_id = orig_p->shape->shape_id;
                                    ic->idx = (uint16_t)idx;
                                    if (depth == 0) {
                                        ic->flags = 1;
                                        ic->u.holder = NULL;
                                    } else {
                                        ic->flags = 2;
                                        ic->u.holder = p;
                                    }
                                }
                            }
                        }
                    }
                }
                return JS_DupValue(ctx, pr->u.value);
            }
            if (unlikely(p->is_exotic)) {
                uint32_t arr_idx;
                if (depth != 0 || !js_is_index_only_exotic(rt, p) ||
                    __JS_AtomIsTaggedInt(atom) || JS_AtomIsArrayIndex(ctx, &arr_idx, atom))
                    return JS_GetPropertyInternal(ctx, JS_MKPTR(JS_TAG_OBJECT, p), atom, obj, 0);
            }
            p = p->shape->proto;
            if (!p)
                return JS_UNDEFINED;
            depth++;
        }
    }
    return JS_GetPropertyInternal(ctx, obj, atom, obj, 0);
}

static no_inline int js_put_field_ic_miss(JSContext *ctx, JSFunctionBytecode *b,
                                          JSValueConst obj, JSValue val, uint32_t raw)
{
    JSAtom atom = (raw & JS_ATOM_TAG_INT) ? (JSAtom)raw : (JSAtom)(raw & 0xFFFFFu);
    uint32_t slot = (raw & JS_ATOM_TAG_INT) ? 0u : (raw >> 20);
    if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
        JSRuntime *rt = ctx->rt;
        JSObject *p = JS_VALUE_GET_OBJ(obj);
        if (likely(!(raw & JS_ATOM_TAG_INT))) {
            uint32_t sid = p->shape->shape_id;
            uint32_t mh = ((sid * UINT32_C(2654435761)) ^ (uint32_t)atom) & 511u;
            if (rt->mega_ic[mh].shape_id == sid &&
                rt->mega_ic[mh].atom == atom &&
                rt->mega_ic[mh].epoch == rt->proto_epoch) {
                uint8_t mf = rt->mega_ic[mh].flags;
                uint16_t midx = rt->mega_ic[mh].idx;
                JSObject *mholder = rt->mega_ic[mh].holder;
                if (mf == 3) {
                    set_value(ctx, &p->prop[midx].u.value, val);
                    if (slot && b->aster_ic) {
                        JSPropIC *ic = &b->aster_ic[slot - 1];
                        if (ic->flags != 5) {
                            js_free_ic_to_shape(rt, ic);
                            if (ic->shape_id && ic->shape_id != sid && ++ic->misses >= 4) {
                                ic->shape_id = 0; ic->flags = 5; ic->u.to_shape = NULL;
                            } else {
                                ic->shape_id = sid; ic->idx = midx; ic->flags = 3; ic->u.to_shape = NULL;
                            }
                        }
                    }
                    return 1;
                }
                if (mf == 7 || mf == 8) {
                    JSObject *setter = mholder->prop[midx].u.getset.setter;
                    if (likely(setter->u.cfunc.realm == ctx)) {
                        if (slot && b->aster_ic) {
                            JSPropIC *ic = &b->aster_ic[slot - 1];
                            if (ic->flags != 5) {
                                if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                    js_clear_func_prop_ic(rt, b);
                                    b->aster_ic_epoch = rt->proto_epoch;
                                }
                                js_free_ic_to_shape(rt, ic);
                                ic->shape_id = sid; ic->idx = midx; ic->flags = 7; ic->u.holder = mholder;
                            }
                        }
                        JSValue res;
                        if (setter->u.cfunc.cproto == JS_CFUNC_setter_magic)
                            res = setter->u.cfunc.c_function.setter_magic(ctx, obj, val, setter->u.cfunc.magic);
                        else
                            res = setter->u.cfunc.c_function.setter(ctx, obj, val);
                        JS_FreeValue(ctx, val);
                        if (unlikely(JS_IsException(res)))
                            return -1;
                        JS_FreeValue(ctx, res);
                        return 1;
                    }
                }
            }
        }
        JSProperty *pr;
        JSShapeProperty *prs = find_own_property(&pr, p, atom);
        if (prs) {
            if (likely((prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE |
                                      JS_PROP_LENGTH)) == JS_PROP_WRITABLE)) {
                if (unlikely(ctx->aster_has_own_valid &&
                             ((p == JS_VALUE_GET_OBJ(ctx->global_obj) && atom == JS_ATOM_Object) ||
                              (p == ctx->aster_object_ctor && atom == ctx->aster_atom_hasOwn))))
                    ctx->aster_has_own_valid = 0;
                set_value(ctx, &pr->u.value, val);
                if (p != ctx->aster_object_ctor && p != JS_VALUE_GET_OBJ(ctx->global_obj)) {
                    uint32_t idx = (uint32_t)(pr - p->prop);
                    if (idx < 0x10000u) {
                        if (!(raw & JS_ATOM_TAG_INT))
                            js_mega_ic_store(rt, p->shape->shape_id, atom, idx, 3, NULL);
                        if (slot && b->aster_ic) {
                            JSPropIC *ic = &b->aster_ic[slot - 1];
                            if (ic->flags != 5) {
                                js_free_ic_to_shape(rt, ic);
                                if (ic->shape_id && ic->shape_id != p->shape->shape_id && ++ic->misses >= 4) {
                                    ic->shape_id = 0;
                                    ic->flags = 5;
                                    ic->u.to_shape = NULL;
                                } else {
                                    ic->shape_id = p->shape->shape_id;
                                    ic->idx = (uint16_t)idx;
                                    ic->flags = 3;
                                    ic->u.to_shape = NULL;
                                }
                            }
                        }
                    }
                }
                return 1;
            }
        } else {
            uint32_t arr_idx;
            BOOL can_walk = !p->is_exotic ||
                (js_is_index_only_exotic(rt, p) && !__JS_AtomIsTaggedInt(atom) &&
                 !JS_AtomIsArrayIndex(ctx, &arr_idx, atom));
            if (can_walk) {
                JSObject *qp;
                for (qp = p->shape->proto; qp && !qp->is_exotic; qp = qp->shape->proto) {
                    JSProperty *ppr;
                    JSShapeProperty *pprs = find_own_property(&ppr, qp, atom);
                    if (pprs) {
                        if ((pprs->flags & JS_PROP_TMASK) == JS_PROP_GETSET &&
                            qp->is_proto && ppr->u.getset.setter) {
                            JSObject *setter = ppr->u.getset.setter;
                            if (setter->class_id == JS_CLASS_C_FUNCTION &&
                                setter->u.cfunc.realm == ctx &&
                                (setter->u.cfunc.cproto == JS_CFUNC_setter ||
                                 setter->u.cfunc.cproto == JS_CFUNC_setter_magic)) {
                                uint32_t idx = (uint32_t)(ppr - qp->prop);
                                if (idx < 0x10000u) {
                                    uint8_t mflags = 7;
                                    JSObject *getter = ppr->u.getset.getter;
                                    if (getter && getter->class_id == JS_CLASS_C_FUNCTION &&
                                        getter->u.cfunc.realm == ctx &&
                                        (getter->u.cfunc.cproto == JS_CFUNC_getter ||
                                         getter->u.cfunc.cproto == JS_CFUNC_getter_magic))
                                        mflags = 8;
                                    if (!(raw & JS_ATOM_TAG_INT))
                                        js_mega_ic_store(rt, p->shape->shape_id, atom, idx, mflags, qp);
                                    if (slot && b->aster_ic) {
                                        JSPropIC *ic = &b->aster_ic[slot - 1];
                                        if (ic->flags != 5) {
                                            if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                                js_clear_func_prop_ic(rt, b);
                                                b->aster_ic_epoch = rt->proto_epoch;
                                            }
                                            js_free_ic_to_shape(rt, ic);
                                            ic->shape_id = p->shape->shape_id;
                                            ic->idx = (uint16_t)idx;
                                            ic->flags = 7;
                                            ic->u.holder = qp;
                                        }
                                    }
                                }
                                JSValue res;
                                if (setter->u.cfunc.cproto == JS_CFUNC_setter_magic)
                                    res = setter->u.cfunc.c_function.setter_magic(ctx, obj, val, setter->u.cfunc.magic);
                                else
                                    res = setter->u.cfunc.c_function.setter(ctx, obj, val);
                                JS_FreeValue(ctx, val);
                                if (unlikely(JS_IsException(res)))
                                    return -1;
                                JS_FreeValue(ctx, res);
                                return 1;
                            }
                        }
                        goto put_ic_slow;
                    }
                }
            }
            if (slot && b->aster_ic && b->aster_ic[slot - 1].flags != 5 &&
                !p->is_exotic && p->extensible &&
                p->shape->is_hashed && !p->is_proto && !__JS_AtomIsTaggedInt(atom)) {
                uint32_t old_sid = p->shape->shape_id;
                int old_cnt = p->shape->prop_count;
                int ret = JS_SetPropertyInternal(ctx, obj, atom, val, obj, JS_PROP_THROW_STRICT);
                if (likely(ret >= 0) && p->shape->is_hashed &&
                    p->shape->prop_count == old_cnt + 1 && old_cnt < 0x10000 &&
                    p->shape->prop_count <= 48) {
                    JSShapeProperty *npr = &get_shape_prop(p->shape)[old_cnt];
                    if (npr->atom == atom && npr->flags == JS_PROP_C_W_E) {
                        int clean_proto = 1;
                        JSObject *qp;
                        for (qp = p->shape->proto; qp; qp = qp->shape->proto) {
                            if (qp->is_exotic) { clean_proto = 0; break; }
                        }
                        if (clean_proto) {
                            if (unlikely(b->aster_ic_epoch != rt->proto_epoch)) {
                                js_clear_func_prop_ic(rt, b);
                                b->aster_ic_epoch = rt->proto_epoch;
                            }
                            JSPropIC *ic = &b->aster_ic[slot - 1];
                            js_free_ic_to_shape(rt, ic);
                            if (ic->shape_id && ic->shape_id != old_sid && ++ic->misses >= 4) {
                                ic->shape_id = 0;
                                ic->flags = 5;
                                ic->u.to_shape = NULL;
                            } else {
                                ic->shape_id = old_sid;
                                ic->idx = (uint16_t)old_cnt;
                                ic->flags = 4;
                                ic->u.to_shape = js_dup_shape(p->shape);
                            }
                        }
                    }
                }
                return ret;
            }
        }
    }
 put_ic_slow:
    return JS_SetPropertyInternal(ctx, obj, atom, val, obj, JS_PROP_THROW_STRICT);
}

static no_inline int js_define_field_ic_miss(JSContext *ctx, JSFunctionBytecode *b,
                                             JSValueConst obj, JSValue val, uint32_t raw)
{
    JSAtom atom = (raw & JS_ATOM_TAG_INT) ? (JSAtom)raw : (JSAtom)(raw & 0xFFFFFu);
    uint32_t slot = (raw & JS_ATOM_TAG_INT) ? 0u : (raw >> 20);
    if (slot && b->aster_ic && JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT &&
        !__JS_AtomIsTaggedInt(atom)) {
        JSObject *p = JS_VALUE_GET_OBJ(obj);
        if (!p->is_exotic && p->extensible && p->shape->is_hashed && !p->is_proto) {
            uint32_t old_sid = p->shape->shape_id;
            int old_cnt = p->shape->prop_count;
            int ret = JS_DefinePropertyValue(ctx, obj, atom, val, JS_PROP_C_W_E | JS_PROP_THROW);
            if (likely(ret >= 0) && p->shape->is_hashed &&
                p->shape->prop_count == old_cnt + 1 && old_cnt < 0x10000 &&
                p->shape->prop_count <= 48) {
                JSShapeProperty *npr = &get_shape_prop(p->shape)[old_cnt];
                if (npr->atom == atom && npr->flags == JS_PROP_C_W_E) {
                    JSRuntime *rt = ctx->rt;
                    JSPropIC *ic = &b->aster_ic[slot - 1];
                    js_free_ic_to_shape(rt, ic);
                    ic->shape_id = old_sid;
                    ic->idx = (uint16_t)old_cnt;
                    ic->flags = 4;
                    ic->u.to_shape = js_dup_shape(p->shape);
                }
            }
            return ret;
        }
    }
    return JS_DefinePropertyValue(ctx, obj, atom, val, JS_PROP_C_W_E | JS_PROP_THROW);
}

static no_inline int aster_qjs_run_jit(JSContext *ctx, JSRuntime *rt, JSStackFrame *sf,
                                       JSValue **psp, JSFunctionBytecode *b,
                                       JSVarRef **var_refs, JSValue *argv, int argc,
                                       JSValueConst this_obj, JSValueConst new_target,
                                       JSValue *pret_val, const uint8_t **pbailout_pc)
{
    if (unlikely(!b->aster_ic && b->aster_call_count == 0)) {
        b->aster_call_count = 1;
        js_maybe_init_prop_ic(rt, b);
    }
    AsterJitState jst;
    jst.ctx = ctx;
    jst.sf = sf;
    jst.sp = *psp;
    jst.b = b;
    jst.abi = &aster_js_abi_table;
    jst.var_refs = var_refs;
    jst.orig_argv = argv;
    jst.bailout_pc = NULL;
    jst.orig_argc = argc;
    jst.status = 0;
    jst.ret_val = JS_UNDEFINED;
    jst.this_obj = this_obj;
    jst.new_target = new_target;
    ((AsterJitEntry)b->aster_jit_entry)(&jst);
    *psp = jst.sp;
    *pret_val = jst.ret_val;
    *pbailout_pc = jst.bailout_pc;
    return jst.status;
}

static no_inline JSValue aster_call_cfunc_fast(JSContext *ctx, JSStackFrame *prev_sf,
                                               JSValueConst func_val, JSValueConst this_val,
                                               int argc, JSValue *argv)
{
    JSRuntime *rt = ctx->rt;
    JSObject *fp = JS_VALUE_GET_OBJ(func_val);
    if (likely(fp->u.cfunc.realm == ctx &&
               argc >= fp->u.cfunc.length &&
               !rt->interrupt_handler &&
               !js_check_stack_overflow(rt, 0))) {
        JSCFunctionEnum cproto = fp->u.cfunc.cproto;
        if (likely(cproto == JS_CFUNC_generic || cproto == JS_CFUNC_generic_magic)) {
            JSStackFrame csf;
            JSValue ret;
            csf.prev_frame = prev_sf;
            csf.cur_func = (JSValue)func_val;
            csf.js_mode = 0;
            csf.arg_count = argc;
            csf.arg_buf = argv;
            rt->current_stack_frame = &csf;
            if (cproto == JS_CFUNC_generic_magic)
                ret = fp->u.cfunc.c_function.generic_magic(ctx, this_val, argc, (JSValueConst *)argv, fp->u.cfunc.magic);
            else
                ret = fp->u.cfunc.c_function.generic(ctx, this_val, argc, (JSValueConst *)argv);
            rt->current_stack_frame = prev_sf;
            return ret;
        }
    }
    if (js_poll_interrupts(ctx))
        return JS_EXCEPTION;
    return js_call_c_function(ctx, func_val, this_val, argc, (JSValueConst *)argv, 0);
}

static JSValue JS_CallInternal(JSContext *caller_ctx, JSValueConst func_obj,"""
)
replace(
    " restart:\n    for(;;) {",
    """ restart:
    if (unlikely(b->aster_jit_entry != NULL && b->func_kind == JS_FUNC_NORMAL && pc == b->byte_code_buf)) {
        JSValue *jit_sp = sp;
        JSValue jit_ret = JS_UNDEFINED;
        const uint8_t *bail_pc = NULL;
        int jst_status = aster_qjs_run_jit(ctx, rt, sf, &jit_sp, b, var_refs, argv, argc,
                                           this_obj, new_target, &jit_ret, &bail_pc);
        sp = jit_sp;
        if (likely(jst_status == 0)) {
            ret_val = jit_ret;
            goto done;
        }
        if (jst_status == 1) {
            pc = sf->cur_pc;
            goto exception;
        }
        pc = bail_pc;
    }
    if (unlikely(b->aster_call_count < 2))
        js_maybe_init_prop_ic(rt, b);
    for(;;) {"""
)
replace(
    """    p = JS_VALUE_GET_OBJ(func_obj);
    if (unlikely(p->class_id != JS_CLASS_BYTECODE_FUNCTION)) {
        JSClassCall *call_func;
        call_func = rt->class_array[p->class_id].call;
        if (!call_func) {
        not_a_function:""",
    """    p = JS_VALUE_GET_OBJ(func_obj);
    if (unlikely(p->class_id != JS_CLASS_BYTECODE_FUNCTION)) {
        if (likely(p->class_id == JS_CLASS_C_FUNCTION && !flags))
            return aster_call_cfunc_fast(caller_ctx, rt->current_stack_frame, func_obj, this_obj, argc, argv);
        JSClassCall *call_func;
        call_func = rt->class_array[p->class_id].call;
        if (!call_func) {
        not_a_function:"""
)
replace(
    """        CASE(OP_call_method):
        CASE(OP_tail_call_method):
            {
                call_argc = get_u16(pc);
                pc += 2;
                call_argv = sp - call_argc;
                sf->cur_pc = pc;
                ret_val = JS_CallInternal(ctx, call_argv[-1], call_argv[-2],
                                          JS_UNDEFINED, call_argc, call_argv, 0);
                if (unlikely(JS_IsException(ret_val)))""",
    """        CASE(OP_call_method):
        CASE(OP_tail_call_method):
            {
                call_argc = get_u16(pc);
                pc += 2;
                call_argv = sp - call_argc;
                sf->cur_pc = pc;
                if (likely(JS_VALUE_GET_TAG(call_argv[-1]) == JS_TAG_OBJECT) &&
                    JS_VALUE_GET_OBJ(call_argv[-1])->class_id == JS_CLASS_C_FUNCTION)
                    ret_val = aster_call_cfunc_fast(ctx, sf, call_argv[-1], call_argv[-2], call_argc, call_argv);
                else
                    ret_val = JS_CallInternal(ctx, call_argv[-1], call_argv[-2],
                                              JS_UNDEFINED, call_argc, call_argv, 0);
                if (unlikely(JS_IsException(ret_val)))"""
)
replace(
    """        CASE(OP_get_field):
            GET_FIELD_INLINE(get_field, 0, 0);
            BREAK;

        CASE(OP_get_field2):
            GET_FIELD_INLINE(get_field2, 1, 0);
            BREAK;""",
    """#define GET_FIELD_IC(name, keep)                                        \\
            {                                                           \\
                JSValue val, obj;                                       \\
                uint32_t raw = get_u32(pc);                             \\
                uint32_t slot = raw >> 20;                              \\
                pc += 4;                                                \\
                obj = sp[-1];                                           \\
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {   \\
                    JSObject *p = JS_VALUE_GET_OBJ(obj);                \\
                    if (likely((uint32_t)(slot - 1) < 1023u)) {         \\
                        JSPropIC *ic = &b->aster_ic[slot - 1];          \\
                        if (likely(ic->shape_id == p->shape->shape_id)) { \\
                            if (likely(ic->flags == 1)) {               \\
                                val = JS_DupValue(ctx, p->prop[ic->idx].u.value); \\
                                goto name ## _done;                     \\
                            }                                           \\
                            if (likely(ic->flags == 2 &&                \\
                                       b->aster_ic_epoch == rt->proto_epoch)) { \\
                                val = JS_DupValue(ctx, ic->u.holder->prop[ic->idx].u.value); \\
                                goto name ## _done;                     \\
                            }                                           \\
                            if (likely(ic->flags == 6 &&                \\
                                       b->aster_ic_epoch == rt->proto_epoch)) { \\
                                JSObject *getter = ic->u.holder->prop[ic->idx].u.getset.getter; \\
                                sf->cur_pc = pc;                        \\
                                if (getter->u.cfunc.cproto == JS_CFUNC_getter_magic) \\
                                    val = getter->u.cfunc.c_function.getter_magic(ctx, obj, getter->u.cfunc.magic); \\
                                else                                    \\
                                    val = getter->u.cfunc.c_function.getter(ctx, obj); \\
                                if (unlikely(JS_IsException(val)))      \\
                                    goto exception;                     \\
                                goto name ## _done;                     \\
                            }                                           \\
                        } else if (ic->flags == 5) {                    \\
                            JSProperty *pr;                             \\
                            JSShapeProperty *prs = find_own_property(&pr, p, (JSAtom)(raw & 0xFFFFFu)); \\
                            if (likely(prs && !(prs->flags & JS_PROP_TMASK))) { \\
                                val = JS_DupValue(ctx, pr->u.value);    \\
                                goto name ## _done;                     \\
                            }                                           \\
                        }                                               \\
                    } else if (likely(!(raw & JS_ATOM_TAG_INT))) {      \\
                        JSProperty *pr;                                 \\
                        JSShapeProperty *prs = find_own_property(&pr, p, (JSAtom)raw); \\
                        if (likely(prs && !(prs->flags & JS_PROP_TMASK))) { \\
                            val = JS_DupValue(ctx, pr->u.value);        \\
                            goto name ## _done;                         \\
                        }                                               \\
                    }                                                   \\
                }                                                       \\
                sf->cur_pc = pc;                                        \\
                val = js_get_field_ic_miss(ctx, b, obj, raw);           \\
                if (unlikely(JS_IsException(val)))                      \\
                    goto exception;                                     \\
            name ## _done:                                              \\
                if (keep) {                                             \\
                    *sp++ = val;                                        \\
                } else {                                                \\
                    JS_FreeValue(ctx, sp[-1]);                          \\
                    sp[-1] = val;                                       \\
                }                                                       \\
            }

        CASE(OP_get_field):
            GET_FIELD_IC(get_field, 0);
            BREAK;

        CASE(OP_get_field2):
            GET_FIELD_IC(get_field2, 1);
            BREAK;"""
)
replace(
    """        CASE(OP_put_field):
            {
                int ret;
                JSValue obj;
                JSAtom atom;
                JSObject *p;
                JSProperty *pr;
                JSShapeProperty *prs;

                atom = get_u32(pc);
                pc += 4;

                obj = sp[-2];
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    p = JS_VALUE_GET_OBJ(obj);
                    prs = find_own_property(&pr, p, atom);
                    if (!prs)
                        goto put_field_slow_path;
                    if (likely((prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE |
                                              JS_PROP_LENGTH)) == JS_PROP_WRITABLE)) {
                        /* fast path */
                        set_value(ctx, &pr->u.value, sp[-1]);
                    } else {
                        goto put_field_slow_path;
                    }
                    JS_FreeValue(ctx, obj);
                    sp -= 2;
                } else {
                put_field_slow_path:
                    sf->cur_pc = pc;
                    ret = JS_SetPropertyInternal(ctx, obj, atom, sp[-1], obj,
                                                 JS_PROP_THROW_STRICT);
                    JS_FreeValue(ctx, obj);
                    sp -= 2;
                    if (unlikely(ret < 0))
                        goto exception;
                }
                
            }
            BREAK;""",
    """        CASE(OP_put_field):
            {
                JSValue obj;
                uint32_t raw = get_u32(pc);
                uint32_t slot = raw >> 20;
                pc += 4;

                obj = sp[-2];
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    JSObject *p = JS_VALUE_GET_OBJ(obj);
                    if (likely((uint32_t)(slot - 1) < 1023u)) {
                        JSPropIC *ic = &b->aster_ic[slot - 1];
                        if (likely(ic->shape_id == p->shape->shape_id)) {
                            if (likely(ic->flags == 3)) {
                                set_value(ctx, &p->prop[ic->idx].u.value, sp[-1]);
                                JS_FreeValue(ctx, obj);
                                sp -= 2;
                                BREAK;
                            }
                            if (likely(ic->flags == 7 && b->aster_ic_epoch == rt->proto_epoch)) {
                                JSObject *setter = ic->u.holder->prop[ic->idx].u.getset.setter;
                                JSValue res;
                                sf->cur_pc = pc;
                                if (setter->u.cfunc.cproto == JS_CFUNC_setter_magic)
                                    res = setter->u.cfunc.c_function.setter_magic(ctx, obj, sp[-1], setter->u.cfunc.magic);
                                else
                                    res = setter->u.cfunc.c_function.setter(ctx, obj, sp[-1]);
                                JS_FreeValue(ctx, sp[-1]);
                                JS_FreeValue(ctx, obj);
                                sp -= 2;
                                if (unlikely(JS_IsException(res)))
                                    goto exception;
                                JS_FreeValue(ctx, res);
                                BREAK;
                            }
                            if (likely(ic->flags == 4 && b->aster_ic_epoch == rt->proto_epoch &&
                                       !p->is_exotic && p->extensible && !p->is_proto)) {
                                JSShape *sh = p->shape;
                                JSShape *new_sh = ic->u.to_shape;
                                if (likely(new_sh->prop_size <= sh->prop_size ||
                                           js_malloc_usable_size(ctx, p->prop) >= sizeof(p->prop[0]) * new_sh->prop_size)) {
                                    p->shape = js_dup_shape(new_sh);
                                    js_free_shape(rt, sh);
                                    p->prop[ic->idx].u.value = sp[-1];
                                    JS_FreeValue(ctx, obj);
                                    sp -= 2;
                                    BREAK;
                                }
                            }
                        } else if (ic->flags == 5) {
                            JSProperty *pr;
                            JSShapeProperty *prs = find_own_property(&pr, p, (JSAtom)(raw & 0xFFFFFu));
                            if (likely(prs && (prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE | JS_PROP_LENGTH)) == JS_PROP_WRITABLE &&
                                       p != ctx->aster_object_ctor && p != JS_VALUE_GET_OBJ(ctx->global_obj))) {
                                set_value(ctx, &pr->u.value, sp[-1]);
                                JS_FreeValue(ctx, obj);
                                sp -= 2;
                                BREAK;
                            }
                        }
                    } else if (likely(!(raw & JS_ATOM_TAG_INT))) {
                        JSProperty *pr;
                        JSShapeProperty *prs = find_own_property(&pr, p, (JSAtom)raw);
                        if (likely(prs && (prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE | JS_PROP_LENGTH)) == JS_PROP_WRITABLE &&
                                   p != ctx->aster_object_ctor && p != JS_VALUE_GET_OBJ(ctx->global_obj))) {
                            set_value(ctx, &pr->u.value, sp[-1]);
                            JS_FreeValue(ctx, obj);
                            sp -= 2;
                            BREAK;
                        }
                    }
                }
                sf->cur_pc = pc;
                {
                    int ret = js_put_field_ic_miss(ctx, b, obj, sp[-1], raw);
                    JS_FreeValue(ctx, obj);
                    sp -= 2;
                    if (unlikely(ret < 0))
                        goto exception;
                }
            }
            BREAK;"""
)
replace(
    """        CASE(OP_define_field):
            {
                int ret;
                JSAtom atom;
                atom = get_u32(pc);
                pc += 4;

                ret = JS_DefinePropertyValue(ctx, sp[-2], atom, sp[-1],
                                             JS_PROP_C_W_E | JS_PROP_THROW);
                sp--;
                if (unlikely(ret < 0))
                    goto exception;
            }
            BREAK;""",
    """        CASE(OP_define_field):
            {
                uint32_t raw = get_u32(pc);
                uint32_t slot = raw >> 20;
                pc += 4;

                if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_OBJECT &&
                           (uint32_t)(slot - 1) < 1023u)) {
                    JSObject *dp = JS_VALUE_GET_OBJ(sp[-2]);
                    JSPropIC *ic = &b->aster_ic[slot - 1];
                    if (likely(ic->shape_id == dp->shape->shape_id && ic->flags == 4 &&
                               !dp->is_exotic && dp->extensible && !dp->is_proto)) {
                        JSShape *sh = dp->shape;
                        JSShape *new_sh = ic->u.to_shape;
                        if (likely(new_sh->prop_size <= sh->prop_size ||
                                   js_malloc_usable_size(ctx, dp->prop) >= sizeof(dp->prop[0]) * new_sh->prop_size)) {
                            dp->shape = js_dup_shape(new_sh);
                            js_free_shape(rt, sh);
                            dp->prop[ic->idx].u.value = sp[-1];
                            sp--;
                            BREAK;
                        }
                    }
                }
                {
                    int ret = js_define_field_ic_miss(ctx, b, sp[-2], sp[-1], raw);
                    sp--;
                    if (unlikely(ret < 0))
                        goto exception;
                }
            }
            BREAK;"""
)
replace(
    "static void free_bytecode_atoms(JSRuntime *rt,",
    """typedef struct AsterSwitchAtomSlot {
    JSString *str;
    uint32_t target_off;
} AsterSwitchAtomSlot;

typedef struct AsterSwitchEntry {
    uint32_t entry_off;
    uint32_t default_off;
    uint8_t kind; /* 1=dense int32, 2=atom string hash */
    int32_t min_val;
    uint32_t span_or_mask;
    uint32_t *i32_targets;
    AsterSwitchAtomSlot *atom_slots;
} AsterSwitchEntry;

typedef struct AsterSwitchGroup {
    uint16_t count;
    AsterSwitchEntry entries[1];
} AsterSwitchGroup;

static void aster_free_switches(JSRuntime *rt, JSFunctionBytecode *b)
{
    AsterSwitchGroup *g = b->aster_switches;
    if (!g)
        return;
    for (uint32_t i = 0; i < g->count; i++) {
        if (g->entries[i].i32_targets)
            js_free_rt(rt, g->entries[i].i32_targets);
        if (g->entries[i].atom_slots)
            js_free_rt(rt, g->entries[i].atom_slots);
    }
    js_free_rt(rt, g);
    b->aster_switches = NULL;
}

static no_inline const uint8_t *aster_switch_dispatch(JSFunctionBytecode *b,
                                                      const uint8_t *dup_pc,
                                                      JSValueConst v)
{
    AsterSwitchGroup *g = b->aster_switches;
    uint32_t off = (uint32_t)(dup_pc - b->byte_code_buf);
    for (uint32_t i = 0; i < g->count; i++) {
        const AsterSwitchEntry *e = &g->entries[i];
        if (e->entry_off != off) {
            if (e->entry_off > off)
                return NULL;
            continue;
        }
        int64_t tag = JS_VALUE_GET_NORM_TAG(v);
        if (e->kind == 1) {
            if (likely(tag == JS_TAG_INT)) {
                uint32_t idx = (uint32_t)(JS_VALUE_GET_INT(v) - e->min_val);
                return b->byte_code_buf + (idx < e->span_or_mask ? e->i32_targets[idx] : e->default_off);
            }
            if (tag == JS_TAG_FLOAT64)
                return NULL;
            return b->byte_code_buf + e->default_off;
        } else {
            if (likely(tag == JS_TAG_STRING)) {
                JSString *s = JS_VALUE_GET_STRING(v);
                if (likely(s->atom_type == JS_ATOM_TYPE_STRING)) {
                    uint32_t mask = e->span_or_mask;
                    uint32_t h = (uint32_t)s->hash & mask;
                    for (;;) {
                        JSString *ks = e->atom_slots[h].str;
                        if (ks == s)
                            return b->byte_code_buf + e->atom_slots[h].target_off;
                        if (!ks)
                            return b->byte_code_buf + e->default_off;
                        h = (h + 1) & mask;
                    }
                }
                return NULL;
            }
            return b->byte_code_buf + e->default_off;
        }
    }
    return NULL;
}

static no_inline void aster_init_switches(JSRuntime *rt, JSFunctionBytecode *b)
{
    if (b->aster_switches || !b->byte_code_buf || b->byte_code_len < 16)
        return;
    const uint8_t *buf = b->byte_code_buf;
    int bc_len = b->byte_code_len;
    AsterSwitchEntry found[16];
    uint32_t found_count = 0;
    uint8_t seen_bits[1024];
    memset(seen_bits, 0, sizeof(seen_bits));
    int pos = 0;
    while (pos < bc_len && found_count < 16) {
        uint8_t op = buf[pos];
        int len = short_opcode_info(op).size;
        if (op == OP_dup && (pos >= 8192 || !(seen_bits[pos >> 3] & (1u << (pos & 7))))) {
            int cur = pos;
            int kind = 0;
            int32_t k_i32[128];
            JSString *k_str[128];
            uint32_t k_tgt[128];
            uint32_t k_pos[128];
            int n = 0;
            while (cur >= 0 && cur < bc_len && buf[cur] == OP_dup && n < 128) {
                int p1 = cur + 1;
                if (p1 >= bc_len) break;
                uint8_t kop = buf[p1];
                int klen = short_opcode_info(kop).size;
                int p2 = p1 + klen;
                if (p2 >= bc_len) break;
                int ckind = 0;
                int32_t iv = 0;
                JSString *sv = NULL;
                if (kop >= OP_push_minus1 && kop <= OP_push_7) {
                    ckind = 1; iv = (int)kop - OP_push_0;
                } else if (kop == OP_push_i8) {
                    ckind = 1; iv = (int8_t)buf[p1 + 1];
                } else if (kop == OP_push_i16) {
                    ckind = 1; iv = (int16_t)get_u16(buf + p1 + 1);
                } else if (kop == OP_push_i32) {
                    ckind = 1; iv = (int32_t)get_u32(buf + p1 + 1);
                } else if (kop == OP_push_atom_value) {
                    JSAtom a = get_u32(buf + p1 + 1);
                    if (!(a & JS_ATOM_TAG_INT) && a < (uint32_t)rt->atom_size &&
                        rt->atom_array[a] && rt->atom_array[a]->atom_type == JS_ATOM_TYPE_STRING) {
                        ckind = 2; sv = rt->atom_array[a];
                    }
                } else if (kop == OP_push_empty_string) {
                    if (rt->atom_array[JS_ATOM_empty_string] &&
                        rt->atom_array[JS_ATOM_empty_string]->atom_type == JS_ATOM_TYPE_STRING) {
                        ckind = 2; sv = rt->atom_array[JS_ATOM_empty_string];
                    }
                }
                if (!ckind || (kind && ckind != kind)) break;
                int next_cur = -1;
                int body_off = -1;
                uint8_t bop = buf[p2];
                if (bop == OP_strict_eq_if_false8 && p2 + 2 <= bc_len) {
                    next_cur = p2 + 1 + (int8_t)buf[p2 + 1];
                    body_off = p2 + 2;
                } else if (bop == OP_strict_eq_if_true8 && p2 + 2 <= bc_len) {
                    body_off = p2 + 1 + (int8_t)buf[p2 + 1];
                    next_cur = p2 + 2;
                } else if (bop == OP_strict_eq && p2 + 1 < bc_len) {
                    int p3 = p2 + 1;
                    uint8_t jop = buf[p3];
                    if (jop == OP_if_false8 && p3 + 2 <= bc_len) {
                        next_cur = p3 + 1 + (int8_t)buf[p3 + 1];
                        body_off = p3 + 2;
                    } else if (jop == OP_if_false && p3 + 5 <= bc_len) {
                        next_cur = p3 + 1 + (int32_t)get_u32(buf + p3 + 1);
                        body_off = p3 + 5;
                    } else if (jop == OP_if_true8 && p3 + 2 <= bc_len) {
                        body_off = p3 + 1 + (int8_t)buf[p3 + 1];
                        next_cur = p3 + 2;
                    } else if (jop == OP_if_true && p3 + 5 <= bc_len) {
                        body_off = p3 + 1 + (int32_t)get_u32(buf + p3 + 1);
                        next_cur = p3 + 5;
                    }
                }
                if (next_cur <= cur || next_cur >= bc_len || body_off < 0 || body_off >= bc_len)
                    break;
                kind = ckind;
                if (kind == 1) k_i32[n] = iv; else k_str[n] = sv;
                k_tgt[n] = (uint32_t)body_off;
                k_pos[n] = (uint32_t)cur;
                n++;
                cur = next_cur;
            }
            if (n >= 3 && cur >= 0 && cur < bc_len) {
                if (kind == 1) {
                    int32_t minv = k_i32[0], maxv = k_i32[0];
                    for (int i = 1; i < n; i++) {
                        if (k_i32[i] < minv) minv = k_i32[i];
                        if (k_i32[i] > maxv) maxv = k_i32[i];
                    }
                    int64_t span64 = (int64_t)maxv - (int64_t)minv + 1;
                    if (span64 >= 3 && span64 <= 64) {
                        uint32_t span = (uint32_t)span64;
                        uint32_t *tab = js_malloc_rt(rt, sizeof(uint32_t) * span);
                        if (tab) {
                            for (uint32_t i = 0; i < span; i++) tab[i] = (uint32_t)cur;
                            for (int i = n - 1; i >= 0; i--)
                                tab[(uint32_t)(k_i32[i] - minv)] = k_tgt[i];
                            found[found_count++] = (AsterSwitchEntry){
                                .entry_off = (uint32_t)pos, .default_off = (uint32_t)cur,
                                .kind = 1, .min_val = minv, .span_or_mask = span,
                                .i32_targets = tab, .atom_slots = NULL
                            };
                            for (int i = 0; i < n; i++)
                                if (k_pos[i] < 8192) seen_bits[k_pos[i] >> 3] |= (uint8_t)(1u << (k_pos[i] & 7));
                        }
                    }
                } else if (kind == 2) {
                    uint32_t cap = 8;
                    while (cap < (uint32_t)n * 2 && cap < 256) cap <<= 1;
                    if (cap >= (uint32_t)n + 1) {
                        AsterSwitchAtomSlot *slots = js_mallocz_rt(rt, sizeof(AsterSwitchAtomSlot) * cap);
                        if (slots) {
                            uint32_t mask = cap - 1;
                            for (int i = 0; i < n; i++) {
                                uint32_t h = (uint32_t)k_str[i]->hash & mask;
                                for (;;) {
                                    if (!slots[h].str) {
                                        slots[h].str = k_str[i];
                                        slots[h].target_off = k_tgt[i];
                                        break;
                                    }
                                    if (slots[h].str == k_str[i]) break; /* first match wins */
                                    h = (h + 1) & mask;
                                }
                            }
                            found[found_count++] = (AsterSwitchEntry){
                                .entry_off = (uint32_t)pos, .default_off = (uint32_t)cur,
                                .kind = 2, .min_val = 0, .span_or_mask = mask,
                                .i32_targets = NULL, .atom_slots = slots
                            };
                            for (int i = 0; i < n; i++)
                                if (k_pos[i] < 8192) seen_bits[k_pos[i] >> 3] |= (uint8_t)(1u << (k_pos[i] & 7));
                        }
                    }
                }
            }
        }
        pos += len;
    }
    if (!found_count)
        return;
    AsterSwitchGroup *g = js_malloc_rt(rt, sizeof(AsterSwitchGroup) + (found_count - 1) * sizeof(AsterSwitchEntry));
    if (!g) {
        for (uint32_t i = 0; i < found_count; i++) {
            js_free_rt(rt, found[i].i32_targets);
            js_free_rt(rt, found[i].atom_slots);
        }
        return;
    }
    g->count = (uint16_t)found_count;
    memcpy(g->entries, found, found_count * sizeof(AsterSwitchEntry));
    b->aster_switches = g;
}

static no_inline void js_maybe_init_prop_ic(JSRuntime *rt, JSFunctionBytecode *b)
{
    if (++b->aster_call_count != 2)
        return;
    aster_init_switches(rt, b);
    if (b->aster_ic || b->read_only_bytecode || !b->byte_code_buf || b->byte_code_len < 6)
        return;
    uint8_t *buf = b->byte_code_buf;
    int bc_len = b->byte_code_len;
    int pos = 0;
    uint32_t count = 0;
    while (pos < bc_len) {
        uint8_t op = buf[pos];
        int len = short_opcode_info(op).size;
        if (op == OP_get_field || op == OP_get_field2 ||
            op == OP_put_field || op == OP_define_field ||
            op == OP_get_arg_get_field || op == OP_get_loc_get_field) {
            if (pos + 5 <= bc_len) {
                uint32_t atom = get_u32(buf + pos + 1);
                if (atom < (1u << 20)) {
                    count++;
                    if (count == 1023)
                        break;
                }
            }
        }
        pos += len;
    }
    if (!count)
        return;
    JSPropIC *ic = js_mallocz_rt(rt, sizeof(JSPropIC) * count);
    if (!ic)
        return;
    pos = 0;
    uint32_t slot = 0;
    while (pos < bc_len && slot < count) {
        uint8_t op = buf[pos];
        int len = short_opcode_info(op).size;
        if (op == OP_get_field || op == OP_get_field2 ||
            op == OP_put_field || op == OP_define_field ||
            op == OP_get_arg_get_field || op == OP_get_loc_get_field) {
            if (pos + 5 <= bc_len) {
                uint32_t atom = get_u32(buf + pos + 1);
                if (atom < (1u << 20)) {
                    slot++;
                    put_u32(buf + pos + 1, atom | (slot << 20));
                }
            }
        }
        pos += len;
    }
    b->aster_ic = ic;
    b->aster_ic_count = (uint16_t)count;
    b->aster_ic_epoch = rt->proto_epoch;
}

static void free_bytecode_atoms(JSRuntime *rt,"""
)
replace(
    """            atom = get_u32(bc_buf + pos + 1);
            JS_FreeAtomRT(rt, atom);""",
    """            atom = get_u32(bc_buf + pos + 1);
            if (use_short_opcodes &&
                (op == OP_get_field || op == OP_get_field2 ||
                 op == OP_put_field || op == OP_define_field ||
                 op == OP_get_arg_get_field || op == OP_get_loc_get_field) &&
                !(atom & JS_ATOM_TAG_INT))
                atom &= 0xFFFFFu;
            JS_FreeAtomRT(rt, atom);"""
)
replace(
    """            atom = get_u32(bc_buf + pos + 1);
            if (bc_atom_to_idx(s, &val, atom))""",
    """            atom = get_u32(bc_buf + pos + 1);
            if ((op == OP_get_field || op == OP_get_field2 ||
                 op == OP_put_field || op == OP_define_field ||
                 op == OP_get_arg_get_field || op == OP_get_loc_get_field) &&
                !(atom & JS_ATOM_TAG_INT))
                atom &= 0xFFFFFu;
            if (bc_atom_to_idx(s, &val, atom))"""
)
replace(
    """        obj = js_create_from_ctor(ctx, new_target, JS_CLASS_OBJECT);
        if (JS_IsException(obj))
            return JS_EXCEPTION;
        ret = JS_CallInternal(ctx, func_obj, obj, new_target, argc, argv, flags);
        if (JS_VALUE_GET_TAG(ret) == JS_TAG_OBJECT ||
            JS_IsException(ret)) {
            JS_FreeValue(ctx, obj);
            return ret;
        } else {
            JS_FreeValue(ctx, ret);
            return obj;
        }""",
    """        obj = js_create_from_ctor(ctx, new_target, JS_CLASS_OBJECT);
        if (JS_IsException(obj))
            return JS_EXCEPTION;
        if (b->aster_init_prop_size > JS_PROP_INITIAL_SIZE &&
            JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT) {
            JSObject *po = JS_VALUE_GET_OBJ(obj);
            if (po->class_id == JS_CLASS_OBJECT && po->shape->prop_count == 0 &&
                js_malloc_usable_size(ctx, po->prop) < sizeof(JSProperty) * b->aster_init_prop_size) {
                JSProperty *np = js_realloc(ctx, po->prop, sizeof(JSProperty) * b->aster_init_prop_size);
                if (!np) {
                    JS_FreeValue(ctx, obj);
                    return JS_EXCEPTION;
                }
                po->prop = np;
            }
        }
        ret = JS_CallInternal(ctx, func_obj, obj, new_target, argc, argv, flags);
        if (JS_VALUE_GET_TAG(ret) == JS_TAG_OBJECT ||
            JS_IsException(ret)) {
            JS_FreeValue(ctx, obj);
            return ret;
        } else {
            if (JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT) {
                JSObject *po = JS_VALUE_GET_OBJ(obj);
                if (po->class_id == JS_CLASS_OBJECT &&
                    po->shape->prop_size > JS_PROP_INITIAL_SIZE &&
                    po->shape->prop_size <= 64)
                    b->aster_init_prop_size = (uint16_t)po->shape->prop_size;
            }
            JS_FreeValue(ctx, ret);
            return obj;
        }"""
)

# === Aster O2 Bytecode Passes (#1 Switch Tables, #2 OP_has_own, #4 Fused Ops) ===
replace(
    "static no_inline void js_maybe_init_prop_ic(JSRuntime *rt, JSFunctionBytecode *b);",
    """static no_inline void js_maybe_init_prop_ic(JSRuntime *rt, JSFunctionBytecode *b);
static void aster_free_switches(JSRuntime *rt, JSFunctionBytecode *b);
static no_inline const uint8_t *aster_switch_dispatch(JSFunctionBytecode *b, const uint8_t *dup_pc, JSValueConst v);

static no_inline JSValue aster_has_own_fast(JSContext *ctx, JSValueConst obj, JSValueConst key)
{
    if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
        JSObject *p = JS_VALUE_GET_OBJ(obj);
        if (likely(!p->is_exotic)) {
            if (likely(JS_VALUE_GET_TAG(key) == JS_TAG_STRING)) {
                JSString *s = JS_VALUE_GET_STRING(key);
                if (likely(s->atom_type == JS_ATOM_TYPE_STRING)) {
                    JSAtom atom = js_get_atom_index(ctx->rt, s);
                    JSProperty *pr;
                    return JS_NewBool(ctx, find_own_property(&pr, p, atom) != NULL);
                }
            } else if (JS_VALUE_GET_TAG(key) == JS_TAG_INT &&
                       (uint32_t)JS_VALUE_GET_INT(key) <= JS_ATOM_MAX_INT) {
                JSAtom atom = __JS_AtomFromUInt32(JS_VALUE_GET_INT(key));
                JSProperty *pr;
                return JS_NewBool(ctx, find_own_property(&pr, p, atom) != NULL);
            }
        }
    }
    JSValue o = JS_ToObject(ctx, obj);
    if (JS_IsException(o))
        return JS_EXCEPTION;
    JSAtom atom = JS_ValueToAtom(ctx, key);
    if (unlikely(atom == JS_ATOM_NULL)) {
        JS_FreeValue(ctx, o);
        return JS_EXCEPTION;
    }
    int ret = JS_GetOwnPropertyInternal(ctx, NULL, JS_VALUE_GET_OBJ(o), atom);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, o);
    if (ret < 0)
        return JS_EXCEPTION;
    return JS_NewBool(ctx, ret != 0);
}

static no_inline JSValue aster_op_has_own(JSContext *ctx, JSValueConst obj, JSValueConst key)
{
    if (likely(ctx->aster_has_own_valid))
        return aster_has_own_fast(ctx, obj, key);
    JSValue octor = JS_GetProperty(ctx, ctx->global_obj, JS_ATOM_Object);
    if (JS_IsException(octor))
        return JS_EXCEPTION;
    JSValue fn = JS_GetPropertyStr(ctx, octor, "hasOwn");
    if (JS_IsException(fn)) {
        JS_FreeValue(ctx, octor);
        return JS_EXCEPTION;
    }
    JSValueConst args[2] = { obj, key };
    JSValue ret = JS_Call(ctx, fn, octor, 2, args);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, octor);
    return ret;
}"""
)
replace(
    """    /* Object */
    obj1 = JS_NewCConstructor(ctx, JS_CLASS_OBJECT, "Object",
                              js_object_constructor, 1, JS_CFUNC_constructor_or_func, 0,
                              JS_UNDEFINED,
                              js_object_funcs, countof(js_object_funcs),
                              js_object_proto_funcs, countof(js_object_proto_funcs),
                              JS_NEW_CTOR_PROTO_EXIST);
    if (JS_IsException(obj1))
        return -1;
    JS_FreeValue(ctx, obj1);""",
    """    /* Object */
    obj1 = JS_NewCConstructor(ctx, JS_CLASS_OBJECT, "Object",
                              js_object_constructor, 1, JS_CFUNC_constructor_or_func, 0,
                              JS_UNDEFINED,
                              js_object_funcs, countof(js_object_funcs),
                              js_object_proto_funcs, countof(js_object_proto_funcs),
                              JS_NEW_CTOR_PROTO_EXIST);
    if (JS_IsException(obj1))
        return -1;
    ctx->aster_object_ctor = JS_VALUE_GET_OBJ(obj1);
    ctx->aster_atom_hasOwn = JS_NewAtom(ctx, "hasOwn");
    ctx->aster_has_own_valid = (ctx->aster_atom_hasOwn != JS_ATOM_NULL);
    JS_FreeValue(ctx, obj1);"""
)
replace(
    """    p = JS_VALUE_GET_OBJ(this_obj);
    if (unlikely(p->is_proto))
        ctx->rt->proto_epoch++;

 redo_prop_update:""",
    """    p = JS_VALUE_GET_OBJ(this_obj);
    if (unlikely(p->is_proto))
        ctx->rt->proto_epoch++;
    if (unlikely(ctx->aster_has_own_valid &&
                 ((p == JS_VALUE_GET_OBJ(ctx->global_obj) && prop == JS_ATOM_Object) ||
                  (p == ctx->aster_object_ctor && prop == ctx->aster_atom_hasOwn))))
        ctx->aster_has_own_valid = 0;

 redo_prop_update:"""
)
replace(
    """    } else {
        p = JS_VALUE_GET_OBJ(this_obj);
        p1 = JS_VALUE_GET_OBJ(obj);
        if (unlikely(p != p1))
            goto retry2;
    }""",
    """    } else {
        p = JS_VALUE_GET_OBJ(this_obj);
        p1 = JS_VALUE_GET_OBJ(obj);
        if (unlikely(ctx->aster_has_own_valid &&
                     ((p == JS_VALUE_GET_OBJ(ctx->global_obj) && prop == JS_ATOM_Object) ||
                      (p == ctx->aster_object_ctor && prop == ctx->aster_atom_hasOwn))))
            ctx->aster_has_own_valid = 0;
        if (unlikely(p != p1))
            goto retry2;
    }"""
)
replace(
    """    p = JS_VALUE_GET_OBJ(obj1);
    res = delete_property(ctx, p, prop);""",
    """    p = JS_VALUE_GET_OBJ(obj1);
    if (unlikely(ctx->aster_has_own_valid &&
                 ((p == JS_VALUE_GET_OBJ(ctx->global_obj) && prop == JS_ATOM_Object) ||
                  (p == ctx->aster_object_ctor && prop == ctx->aster_atom_hasOwn))))
        ctx->aster_has_own_valid = 0;
    res = delete_property(ctx, p, prop);"""
)
replace(
    """static JSValue js_object_hasOwnProperty(JSContext *ctx, JSValueConst this_val,
                                        int argc, JSValueConst *argv)
{
    JSValue obj;
    JSAtom atom;
    JSObject *p;
    BOOL ret;

    atom = JS_ValueToAtom(ctx, argv[0]); /* must be done first */
    if (unlikely(atom == JS_ATOM_NULL))
        return JS_EXCEPTION;
    obj = JS_ToObject(ctx, this_val);""",
    """static JSValue js_object_hasOwnProperty(JSContext *ctx, JSValueConst this_val,
                                        int argc, JSValueConst *argv)
{
    if (likely(JS_VALUE_GET_TAG(this_val) == JS_TAG_OBJECT &&
               !JS_VALUE_GET_OBJ(this_val)->is_exotic &&
               JS_VALUE_GET_TAG(argv[0]) == JS_TAG_STRING &&
               JS_VALUE_GET_STRING(argv[0])->atom_type == JS_ATOM_TYPE_STRING)) {
        JSAtom atom = js_get_atom_index(ctx->rt, JS_VALUE_GET_STRING(argv[0]));
        JSProperty *pr;
        return JS_NewBool(ctx, find_own_property(&pr, JS_VALUE_GET_OBJ(this_val), atom) != NULL);
    }
    JSValue obj;
    JSAtom atom;
    JSObject *p;
    BOOL ret;

    atom = JS_ValueToAtom(ctx, argv[0]); /* must be done first */
    if (unlikely(atom == JS_ATOM_NULL))
        return JS_EXCEPTION;
    obj = JS_ToObject(ctx, this_val);"""
)
replace(
    """static JSValue js_object_hasOwn(JSContext *ctx, JSValueConst this_val,
                                int argc, JSValueConst *argv)
{
    JSValue obj;
    JSAtom atom;
    JSObject *p;
    BOOL ret;

    obj = JS_ToObject(ctx, argv[0]);""",
    """static JSValue js_object_hasOwn(JSContext *ctx, JSValueConst this_val,
                                int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc;
    return aster_has_own_fast(ctx, argv[0], argv[1]);
    JSValue obj;
    JSAtom atom;
    JSObject *p;
    BOOL ret;

    obj = JS_ToObject(ctx, argv[0]);"""
)
replace(
    """        CASE(OP_put_var):
        CASE(OP_put_var_init):
            {
                int idx, ret;
                JSVarRef *var_ref;
                idx = get_u16(pc);
                pc += 2;
                var_ref = var_refs[idx];""",
    """        CASE(OP_put_var):
        CASE(OP_put_var_init):
            {
                int idx, ret;
                JSVarRef *var_ref;
                idx = get_u16(pc);
                pc += 2;
                if (unlikely(ctx->aster_has_own_valid && b->closure_var[idx].var_name == JS_ATOM_Object))
                    ctx->aster_has_own_valid = 0;
                var_ref = var_refs[idx];"""
)
replace(
    """        CASE(OP_dup):
            sp[0] = JS_DupValue(ctx, sp[-1]);
            sp++;
            BREAK;""",
    """        CASE(OP_dup):
            if (unlikely(b->aster_switches != NULL)) {
                const uint8_t *sw_pc = aster_switch_dispatch(b, pc - 1, sp[-1]);
                if (sw_pc) {
                    pc = sw_pc;
                    BREAK;
                }
            }
            sp[0] = JS_DupValue(ctx, sp[-1]);
            sp++;
            BREAK;
        CASE(OP_has_own):
            {
                sf->cur_pc = pc;
                ret_val = aster_op_has_own(ctx, sp[-2], sp[-1]);
                JS_FreeValue(ctx, sp[-1]);
                JS_FreeValue(ctx, sp[-2]);
                sp -= 2;
                if (unlikely(JS_IsException(ret_val)))
                    goto exception;
                *sp++ = ret_val;
            }
            BREAK;
        CASE(OP_strict_eq_if_false8):
        CASE(OP_strict_eq_if_true8):
            {
                JSValue op1 = sp[-2], op2 = sp[-1];
                int res;
                pc += 1;
                if (likely(JS_VALUE_GET_TAG(op1) == JS_VALUE_GET_TAG(op2))) {
                    int tag = JS_VALUE_GET_TAG(op1);
                    if (likely((uint32_t)tag <= JS_TAG_UNDEFINED)) {
                        res = (JS_VALUE_GET_INT(op1) == JS_VALUE_GET_INT(op2));
                        sp -= 2;
                        goto cmp_branch_done;
                    }
                    if (tag == JS_TAG_OBJECT) {
                        res = (JS_VALUE_GET_PTR(op1) == JS_VALUE_GET_PTR(op2));
                        JS_FreeValue(ctx, op1);
                        JS_FreeValue(ctx, op2);
                        sp -= 2;
                        goto cmp_branch_done;
                    }
                    if (tag == JS_TAG_STRING && JS_VALUE_GET_PTR(op1) == JS_VALUE_GET_PTR(op2)) {
                        res = 1;
                        JS_FreeValue(ctx, op1);
                        JS_FreeValue(ctx, op2);
                        sp -= 2;
                        goto cmp_branch_done;
                    }
                }
                res = js_strict_eq2(ctx, op1, op2, JS_EQ_STRICT);
                sp -= 2;
            cmp_branch_done:
                if (opcode == OP_strict_eq_if_false8 ? !res : res) {
                    int8_t rel = (int8_t)pc[-1];
                    pc += rel - 1;
                    if (unlikely(rel < 0 && js_poll_interrupts(ctx)))
                        goto exception;
                }
            }
            BREAK;
        CASE(OP_get_arg_get_field):
        CASE(OP_get_loc_get_field):
            {
                uint32_t raw = get_u32(pc);
                uint32_t idx = pc[4];
                uint32_t slot = raw >> 20;
                JSValue obj = (opcode == OP_get_arg_get_field) ? arg_buf[idx] : var_buf[idx];
                JSValue val;
                pc += 5;
                if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
                    JSObject *p = JS_VALUE_GET_OBJ(obj);
                    if (likely((uint32_t)(slot - 1) < 1023u)) {
                        JSPropIC *ic = &b->aster_ic[slot - 1];
                        if (likely(ic->shape_id == p->shape->shape_id)) {
                            if (likely(ic->flags == 1)) {
                                *sp++ = JS_DupValue(ctx, p->prop[ic->idx].u.value);
                                BREAK;
                            }
                            if (likely(ic->flags == 2 && b->aster_ic_epoch == rt->proto_epoch)) {
                                *sp++ = JS_DupValue(ctx, ic->u.holder->prop[ic->idx].u.value);
                                BREAK;
                            }
                        }
                    }
                }
                sf->cur_pc = pc;
                val = js_get_field_ic_miss(ctx, b, obj, raw);
                if (unlikely(JS_IsException(val)))
                    goto exception;
                *sp++ = val;
            }
            BREAK;"""
)
replace(
    """        case OP_if_true8:
        case OP_if_false8:
            diff = (int8_t)bc_buf[pos + 1];""",
    """        case OP_if_true8:
        case OP_if_false8:
        case OP_strict_eq_if_false8:
        case OP_strict_eq_if_true8:
            diff = (int8_t)bc_buf[pos + 1];"""
)
replace(
    """                add_pc2line_info(s, bc_out.size, line_num);
                put_short_code(&bc_out, op, idx);
                break;
            }
            goto no_change;
#if SHORT_OPCODES
        case OP_get_arg:
        case OP_get_var_ref:
            if (OPTIMIZE) {
                int idx;
                idx = get_u16(bc_buf + pos + 1);
                add_pc2line_info(s, bc_out.size, line_num);
                put_short_code(&bc_out, op, idx);
                break;
            }
            goto no_change;
#endif""",
    """#if SHORT_OPCODES
                if (code_match(&cc, pos_next, OP_get_field, -1) && cc.atom != JS_ATOM_length) {
                    if (cc.line_num >= 0) line_num = cc.line_num;
                    add_pc2line_info(s, bc_out.size, line_num);
                    dbuf_putc(&bc_out, OP_get_loc_get_field);
                    dbuf_put_u32(&bc_out, cc.atom);
                    dbuf_putc(&bc_out, idx);
                    pos_next = cc.pos;
                    break;
                }
#endif
                add_pc2line_info(s, bc_out.size, line_num);
                put_short_code(&bc_out, op, idx);
                break;
            }
            goto no_change;
#if SHORT_OPCODES
        case OP_get_arg:
            if (OPTIMIZE) {
                int idx = get_u16(bc_buf + pos + 1);
                if (idx < 256 && code_match(&cc, pos_next, OP_get_field, -1) && cc.atom != JS_ATOM_length) {
                    if (cc.line_num >= 0) line_num = cc.line_num;
                    add_pc2line_info(s, bc_out.size, line_num);
                    dbuf_putc(&bc_out, OP_get_arg_get_field);
                    dbuf_put_u32(&bc_out, cc.atom);
                    dbuf_putc(&bc_out, idx);
                    pos_next = cc.pos;
                    break;
                }
                add_pc2line_info(s, bc_out.size, line_num);
                put_short_code(&bc_out, op, idx);
                break;
            }
            goto no_change;
        case OP_get_var_ref:
            if (OPTIMIZE) {
                int idx;
                idx = get_u16(bc_buf + pos + 1);
                add_pc2line_info(s, bc_out.size, line_num);
                put_short_code(&bc_out, op, idx);
                break;
            }
            goto no_change;
        case OP_strict_eq:
        case OP_strict_neq:
            if (OPTIMIZE && code_match(&cc, pos_next, M2(OP_if_false, OP_if_true), -1)) {
                int fused = ((op == OP_strict_eq) == (cc.op == OP_if_false))
                            ? OP_strict_eq_if_false8 : OP_strict_eq_if_true8;
                int jlabel = find_jump_target(s, cc.label, &op1, NULL);
                LabelSlot *jls = &label_slots[jlabel];
                int can_fuse = 0;
                if (jls->addr == -1) {
                    int diff = jls->pos2 - (cc.pos - 5) - 1;
                    if (diff >= 0 && diff < 120) can_fuse = 1;
                } else {
                    int diff = jls->addr - (bc_out.size + 1);
                    if (diff == (int8_t)diff) can_fuse = 1;
                }
                if (can_fuse) {
                    if (cc.line_num >= 0) line_num = cc.line_num;
                    add_pc2line_info(s, bc_out.size, line_num);
                    jp = &s->jump_slots[s->jump_count++];
                    jp->op = fused;
                    jp->size = 1;
                    jp->pos = bc_out.size + 1;
                    jp->label = jlabel;
                    dbuf_putc(&bc_out, fused);
                    if (jls->addr == -1) {
                        dbuf_putc(&bc_out, 0);
                        if (!add_reloc(ctx, jls, bc_out.size - 1, 1))
                            goto fail;
                    } else {
                        dbuf_putc(&bc_out, (uint8_t)(int8_t)(jls->addr - bc_out.size));
                    }
                    pos_next = cc.pos;
                    break;
                }
                add_pc2line_info(s, bc_out.size, line_num);
                dbuf_putc(&bc_out, op);
                if (cc.line_num >= 0) line_num = cc.line_num;
                pos_next = cc.pos;
                label = jlabel;
                op = cc.op;
                goto has_label;
            }
            goto no_change;
        case OP_get_var:
            if (OPTIMIZE && !s->has_eval_call) {
                uint16_t vidx = get_u16(bc_buf + pos + 1);
                if (vidx < s->closure_var_count && s->closure_var[vidx].var_name == JS_ATOM_Object) {
                    int p1 = pos_next;
                    while (p1 < bc_len && bc_buf[p1] == OP_line_num) p1 += 5;
                    if (p1 + 5 <= bc_len && bc_buf[p1] == OP_get_field2) {
                        JSAtom ma = get_u32(bc_buf + p1 + 1);
                        JSAtomStruct *ms = (!(ma & JS_ATOM_TAG_INT) && ma < (uint32_t)ctx->rt->atom_size) ? ctx->rt->atom_array[ma] : NULL;
                        if (ms && !ms->is_wide_char && ms->len == 6 && !memcmp(ms->u.str8, "hasOwn", 6)) {
                            int p2 = p1 + 5;
                            while (p2 < bc_len && bc_buf[p2] == OP_line_num) p2 += 5;
                            if (p2 < bc_len) {
                                int o_op = bc_buf[p2];
                                int o_ok = (o_op == OP_get_loc || o_op == OP_get_arg || o_op == OP_get_var_ref ||
                                            o_op == OP_get_loc_check || o_op == OP_get_var_ref_check ||
                                            o_op == OP_get_var || o_op == OP_push_this);
                                int p3 = o_ok ? p2 + opcode_info[o_op].size : bc_len;
                                while (p3 < bc_len && bc_buf[p3] == OP_line_num) p3 += 5;
                                if (o_ok && p3 < bc_len) {
                                    int k_op = bc_buf[p3];
                                    int k_ok = (k_op == OP_get_loc || k_op == OP_get_arg || k_op == OP_get_var_ref ||
                                                k_op == OP_get_loc_check || k_op == OP_get_var_ref_check ||
                                                k_op == OP_get_var || k_op == OP_push_atom_value || k_op == OP_push_i32);
                                    int p4 = k_ok ? p3 + opcode_info[k_op].size : bc_len;
                                    while (p4 < bc_len && bc_buf[p4] == OP_line_num) p4 += 5;
                                    if (k_ok && p4 + 3 <= bc_len && bc_buf[p4] == OP_call_method && get_u16(bc_buf + p4 + 1) == 2) {
                                        JS_FreeAtom(ctx, ma);
                                        add_pc2line_info(s, bc_out.size, line_num);
                                        if (o_op == OP_get_loc || o_op == OP_get_arg || o_op == OP_get_var_ref)
                                            put_short_code(&bc_out, o_op, get_u16(bc_buf + p2 + 1));
                                        else
                                            dbuf_put(&bc_out, bc_buf + p2, opcode_info[o_op].size);
                                        if (k_op == OP_get_loc || k_op == OP_get_arg || k_op == OP_get_var_ref)
                                            put_short_code(&bc_out, k_op, get_u16(bc_buf + p3 + 1));
                                        else if (k_op == OP_push_i32)
                                            push_short_int(&bc_out, get_i32(bc_buf + p3 + 1));
                                        else if (k_op == OP_push_atom_value && get_u32(bc_buf + p3 + 1) == JS_ATOM_empty_string) {
                                            JS_FreeAtom(ctx, JS_ATOM_empty_string);
                                            dbuf_putc(&bc_out, OP_push_empty_string);
                                        } else
                                            dbuf_put(&bc_out, bc_buf + p3, opcode_info[k_op].size);
                                        dbuf_putc(&bc_out, OP_has_own);
                                        pos_next = p4 + 3;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            goto no_change;
#endif"""
)

opcodes_orig = (source / "quickjs-opcode.h").read_text()
opcodes_anchor = "DEF( typeof_is_function, 1, 1, 1, none)"
if opcodes_orig.count(opcodes_anchor) != 1:
    raise RuntimeError("quickjs-opcode.h anchor changed")
opcodes_patched = opcodes_orig.replace(
    opcodes_anchor,
    opcodes_anchor + """
DEF(            has_own, 1, 2, 1, none)
DEF(strict_eq_if_false8, 2, 2, 0, label8)
DEF( strict_eq_if_true8, 2, 2, 0, label8)
DEF(  get_arg_get_field, 6, 0, 1, atom_u8)
DEF(  get_loc_get_field, 6, 0, 1, atom_u8)""",
    1,
)
(output / "quickjs-opcode.h").write_text(opcodes_patched)

(output / "quickjs.c").write_text(text)
auxiliary = {}
lazy_orig = (source / "quickjs-lazy.h").read_text()
lazy_text = lazy_orig
for lbefore, lafter in [
    ("    b->arguments_allowed = fd->arguments_allowed;\n    b->defined_arg_count = fd->defined_arg_count;",
     "    b->arguments_allowed = fd->arguments_allowed;\n    b->aster_muted = fd->aster_muted;\n    b->defined_arg_count = fd->defined_arg_count;"),
    ("    fd->js_mode = b_lazy->js_mode;\n    fd->has_prototype = b_lazy->has_prototype;",
     "    fd->js_mode = b_lazy->js_mode;\n    fd->aster_muted = b_lazy->aster_muted;\n    fd->has_prototype = b_lazy->has_prototype;"),
    ("""        if (!capture_all && fd->lazy_ident_count == 0) {
            if (cur->is_eval)
                break;
            continue;
        }""",
     """        if (!capture_all && fd->lazy_ident_count == 0) {
            if (cur->is_eval || cur->is_materializing) {
                if (need_this || need_nt || need_sup || need_args)
                    goto check_parent_closures;
                break;
            }
            continue;
        }"""),
    ("""        if (cur->is_eval || cur->is_materializing) {
            for (int i = 0; i < cur->closure_var_count; ++i) {
                JSClosureVar *cv = &cur->closure_var[i];
                if (cv->closure_type == JS_CLOSURE_GLOBAL ||
                    cv->closure_type == JS_CLOSURE_GLOBAL_DECL ||
                    cv->closure_type == JS_CLOSURE_GLOBAL_REF)
                    continue;
                QJS_CHECK_AND_CAPTURE_NAME(cv->var_name, {
                    if (get_closure_var(ctx, fd, cur, JS_CLOSURE_REF, i,
                                        cv->var_name, cv->is_const, cv->is_lexical, cv->var_kind) < 0)
                        goto fail;
                });
            }
            break;
        }""",
     """        if (cur->is_eval || cur->is_materializing) {
            for (int i = 0; i < cur->closure_var_count; ++i) {
                JSClosureVar *cv = &cur->closure_var[i];
                if (cv->closure_type == JS_CLOSURE_GLOBAL ||
                    cv->closure_type == JS_CLOSURE_GLOBAL_DECL ||
                    cv->closure_type == JS_CLOSURE_GLOBAL_REF)
                    continue;
                if ((need_this && cv->var_name == JS_ATOM_this) ||
                    (need_nt && cv->var_name == JS_ATOM_new_target) ||
                    (need_sup && (cv->var_name == JS_ATOM_home_object ||
                                  cv->var_name == JS_ATOM_this_active_func)) ||
                    (need_args && cv->var_name == JS_ATOM_arguments)) {
                    if (get_closure_var(ctx, fd, cur, JS_CLOSURE_REF, i,
                                        cv->var_name, cv->is_const, cv->is_lexical, cv->var_kind) < 0)
                        goto fail;
                    if (cv->var_name == JS_ATOM_this) need_this = FALSE;
                    else if (cv->var_name == JS_ATOM_new_target) need_nt = FALSE;
                    else if (cv->var_name == JS_ATOM_home_object) need_sup = FALSE;
                    else if (cv->var_name == JS_ATOM_arguments) need_args = FALSE;
                    continue;
                }
                QJS_CHECK_AND_CAPTURE_NAME(cv->var_name, {
                    if (get_closure_var(ctx, fd, cur, JS_CLOSURE_REF, i,
                                        cv->var_name, cv->is_const, cv->is_lexical, cv->var_kind) < 0)
                        goto fail;
                });
            }
            break;
        }"""),
]:
    if lazy_text.count(lbefore) != 1:
        raise RuntimeError("quickjs-lazy.h patch precondition changed: " + lbefore[:100])
    lazy_text = lazy_text.replace(lbefore, lafter, 1)
(output / "quickjs-lazy.h").write_text(lazy_text)
auxiliary["quickjs-lazy.h"] = {"source_sha256": hashlib.sha256(lazy_orig.encode()).hexdigest(),
                               "patched_sha256": hashlib.sha256(lazy_text.encode()).hexdigest()}
for filename, function in [("cutils.c", "dbuf_default_realloc"), ("libunicode.c", "cr_default_realloc")]:
    before = (source / filename).read_text()
    pattern = r"(static void \*" + function + r"\(void \*opaque, void \*ptr, size_t size\)\s*\{)\s*return realloc\(ptr, size\);\s*\}"
    after, count = re.subn(pattern, r"\1\n    /* Explicit allocator required by Aster. */\n    (void)opaque; (void)ptr; (void)size; return NULL;\n}", before)
    if count != 1:
        raise RuntimeError("Allocator fallback patch precondition changed: " + filename)
    (output / filename).write_text(after)
    auxiliary[filename] = {"source_sha256": hashlib.sha256(before.encode()).hexdigest(),
                           "patched_sha256": hashlib.sha256(after.encode()).hexdigest()}
(output / "patches.json").write_text(json.dumps({
    "version": "2026-06-04", "source_sha256": hashlib.sha256(original.encode()).hexdigest(),
    "patched_sha256": hashlib.sha256(text.encode()).hexdigest(),
    "auxiliary": auxiliary,
    "changes": ["source-aware runtime errors and side-effect-free diagnostics", "live classic and async script muted-error provenance; weak Promise notification marker", "disable OS atomics", "unresolved module compilation, request enumeration/binding, namespace promise and host dynamic import hook", "consume internal synchronous-module promise rejection", "typed dynamic-buffer allocator callback", "require explicit allocators; remove libc heap fallbacks",
                "release module-namespace construction error after import promise rejection",
                "context class-prototype OOM unlink", "global uninitialized-vars OOM check", "retryable lazy native/global properties after OOM",
                "preserve unresolvable global ReferenceError through exotic prototypes",
                "separate reader and writer mode for structured session history data",
                "reject truncated compiler input and backpatches after OOM", "propagate constant-pool and variable-resolution failure",
                "transactional label rewriting and atom cleanup", "scalar Apple arm64 jump-relocation loop to avoid widened tail read", "reject failed closure indices before emitting bytecode", "Window RegExp numbered captures for exec and the string replacement fast path", "platform clocks/timezone/random seed"]
}, indent=2) + "\n")
