/*
 * XJS Engine — QuickJS C API Compatibility Shim (`xjs_qjs_shim.c`)
 * projects/xjs/bridge/qjs_compat/xjs_qjs_shim.c
 *
 * Implements the QuickJS C API surface used by Aster's Web Platform bindings
 * directly on top of C11 `libxjs` + `xjs_stdlib`.
 */
#include "xjs_qjs_internal.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

_Thread_local JSContext *xjs_qjs_tls_ctx = NULL;
_Thread_local JSRuntime *xjs_qjs_tls_rt  = NULL;
static _Thread_local JSValue   g_fin_val = 0;
static JSClassID g_next_class_id = 1;
static bool xjs_qjs_vm_oom(JSContext *ctx);

/* ─── Allocator Bridging ────────────────────────────────────────────────── */

static void *xjs_host_alloc_cb(void *opaque, size_t size)
{
    JSRuntime *rt = (JSRuntime *)opaque;
    if (!size) size = 1;
    if (rt && rt->has_custom_mf && rt->mf.js_malloc)
        return rt->mf.js_malloc(&rt->malloc_state, size);
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
    return NULL;
#else
    return malloc(size);
#endif
}

static void *xjs_host_realloc_cb(void *opaque, void *ptr, size_t old_size, size_t new_size)
{
    JSRuntime *rt = (JSRuntime *)opaque;
    if (rt && rt->has_custom_mf) {
        if (ptr && new_size > 0 && new_size < old_size && rt->mf.js_malloc && rt->mf.js_free) {
            void *shrunk = rt->mf.js_malloc(&rt->malloc_state, new_size);
            if (!shrunk) return NULL;
            memcpy(shrunk, ptr, new_size);
            rt->mf.js_free(&rt->malloc_state, ptr);
            return shrunk;
        }
        if (rt->mf.js_realloc)
            return rt->mf.js_realloc(&rt->malloc_state, ptr, new_size);
    }
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
    return NULL;
#else
    if (new_size == 0) { free(ptr); return NULL; }
    return realloc(ptr, new_size);
#endif
}

static void xjs_host_free_cb(void *opaque, void *ptr, size_t old_size)
{
    (void)old_size;
    if (!ptr) return;
    JSRuntime *rt = (JSRuntime *)opaque;
    if (rt && rt->has_custom_mf && rt->mf.js_free)
        rt->mf.js_free(&rt->malloc_state, ptr);
#if !defined(XJS_ASTER_EMBED) || defined(ASTER_QJS_HOST_COMPILER)
    else
        free(ptr);
#endif
}

static void *xjs_raw_malloc_rt(JSRuntime *rt, size_t size)
{
    if (!size) size = 1;
    if (rt && rt->has_custom_mf && rt->mf.js_malloc)
        return rt->mf.js_malloc(&rt->malloc_state, size);
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
    return NULL;
#else
    return malloc(size);
#endif
}

static void xjs_raw_free_rt(JSRuntime *rt, void *ptr)
{
    if (!ptr) return;
    if (rt) {
        uintptr_t off = (uintptr_t)ptr - (uintptr_t)rt->small_slots;
        if (off < sizeof(rt->small_slots)) {
            rt->small_used &= (uint8_t)~(1u << (off / sizeof(rt->small_slots[0])));
            return;
        }
    }
    if (rt && rt->has_custom_mf && rt->mf.js_free)
        rt->mf.js_free(&rt->malloc_state, ptr);
#if !defined(XJS_ASTER_EMBED) || defined(ASTER_QJS_HOST_COMPILER)
    else
        free(ptr);
#endif
}

static void *xjs_raw_realloc_rt(JSRuntime *rt, void *ptr, size_t size)
{
    if (rt && ptr) {
        uintptr_t off = (uintptr_t)ptr - (uintptr_t)rt->small_slots;
        if (off < sizeof(rt->small_slots)) {
            unsigned slot = (unsigned)(off / sizeof(rt->small_slots[0]));
            if (size == 0) {
                rt->small_used &= (uint8_t)~(1u << slot);
                return NULL;
            }
            if (size <= sizeof(rt->small_slots[0])) return ptr;
            void *grown = xjs_raw_malloc_rt(rt, size);
            if (!grown) return NULL;
            memcpy(grown, ptr, sizeof(rt->small_slots[0]));
            rt->small_used &= (uint8_t)~(1u << slot);
            return grown;
        }
    }
    if (rt && rt->has_custom_mf && rt->mf.js_realloc)
        return rt->mf.js_realloc(&rt->malloc_state, ptr, size);
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
    return NULL;
#else
    if (size == 0) { free(ptr); return NULL; }
    return realloc(ptr, size);
#endif
}

void *js_malloc_rt(JSRuntime *rt, size_t size)
{
    if (!size) size = 1;
    if (rt && size <= sizeof(rt->small_slots[0]) && rt->small_used != 0xFFu) {
        unsigned slot = 0;
        while (rt->small_used & (1u << slot)) ++slot;
        rt->small_used |= (uint8_t)(1u << slot);
        return rt->small_slots[slot];
    }
    return xjs_raw_malloc_rt(rt, size);
}

void js_free_rt(JSRuntime *rt, void *ptr)
{
    if (!ptr) return;
    if (rt) {
        uintptr_t off = (uintptr_t)ptr - (uintptr_t)rt->small_slots;
        if (off < sizeof(rt->small_slots)) {
            rt->small_used &= (uint8_t)~(1u << (off / sizeof(rt->small_slots[0])));
            return;
        }
    }
    xjs_raw_free_rt(rt, ptr);
}

void *js_realloc_rt(JSRuntime *rt, void *ptr, size_t size)
{
    if (rt && ptr) {
        uintptr_t off = (uintptr_t)ptr - (uintptr_t)rt->small_slots;
        if (off < sizeof(rt->small_slots)) {
            unsigned slot = (unsigned)(off / sizeof(rt->small_slots[0]));
            if (size == 0) {
                rt->small_used &= (uint8_t)~(1u << slot);
                return NULL;
            }
            if (size <= sizeof(rt->small_slots[0])) return ptr;
            void *grown = xjs_raw_malloc_rt(rt, size);
            if (!grown) return NULL;
            memcpy(grown, ptr, sizeof(rt->small_slots[0]));
            rt->small_used &= (uint8_t)~(1u << slot);
            return grown;
        }
    }
    return xjs_raw_realloc_rt(rt, ptr, size);
}

#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
extern int64_t aster_qjs_wall_time(void *owner);
extern int     aster_qjs_timezone(void *owner, int64_t milliseconds);

static inline JSRuntime *xjs_active_rt(void)
{
    if (xjs_qjs_tls_rt) return xjs_qjs_tls_rt;
    return xjs_qjs_tls_ctx ? xjs_qjs_tls_ctx->rt : NULL;
}

void *xjs_embed_malloc(size_t size)
{
    return xjs_raw_malloc_rt(xjs_active_rt(), size);
}

void *xjs_embed_calloc(size_t count, size_t size)
{
    if (count && size > SIZE_MAX / count) return NULL;
    size_t total = count * size;
    void *p = xjs_raw_malloc_rt(xjs_active_rt(), total);
    if (p && total) memset(p, 0, total);
    return p;
}

void *xjs_embed_realloc(void *ptr, size_t size)
{
    return xjs_raw_realloc_rt(xjs_active_rt(), ptr, size);
}

void xjs_embed_free(void *ptr)
{
    xjs_raw_free_rt(xjs_active_rt(), ptr);
}

char *xjs_embed_strdup(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)xjs_embed_malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

double xjs_aster_date_now(XjsVm *vm)
{
    JSRuntime *rt = (JSRuntime *)xjs_vm_allocator_opaque(vm);
    if (!rt) rt = xjs_active_rt();
    void *owner = rt ? rt->malloc_state.opaque : NULL;
    return (double)aster_qjs_wall_time(owner);
}

int xjs_aster_date_offset(XjsVm *vm, double ms)
{
    JSRuntime *rt = (JSRuntime *)xjs_vm_allocator_opaque(vm);
    if (!rt) rt = xjs_active_rt();
    void *owner = rt ? rt->malloc_state.opaque : NULL;
    if (!isfinite(ms)) return 0;
    return -aster_qjs_timezone(owner, (int64_t)floor(ms)) * 60;
}

double xjs_aster_monotonic_ms(void)
{
    JSRuntime *rt = xjs_active_rt();
    void *owner = rt ? rt->malloc_state.opaque : NULL;
    return (double)aster_qjs_wall_time(owner);
}
#endif

size_t js_malloc_usable_size_rt(JSRuntime *rt, const void *ptr)
{
    if (!ptr) return 0;
    if (rt && (uintptr_t)ptr - (uintptr_t)rt->small_slots < sizeof(rt->small_slots))
        return sizeof(rt->small_slots[0]);
    if (rt && rt->has_custom_mf && rt->mf.js_malloc_usable_size)
        return rt->mf.js_malloc_usable_size(ptr);
    return 0;
}

void *js_mallocz_rt(JSRuntime *rt, size_t size)
{
    void *p = js_malloc_rt(rt, size);
    if (p && size) memset(p, 0, size);
    return p;
}

void *js_malloc(JSContext *ctx, size_t size)
{
    void *p = js_malloc_rt(ctx ? ctx->rt : NULL, size);
    if (!p && ctx) JS_ThrowOutOfMemory(ctx);
    return p;
}
void  js_free(JSContext *ctx, void *ptr)       { js_free_rt(ctx ? ctx->rt : NULL, ptr); }
void *js_realloc(JSContext *ctx, void *ptr, size_t size)
{
    void *p = js_realloc_rt(ctx ? ctx->rt : NULL, ptr, size);
    if (!p && size != 0 && ctx) JS_ThrowOutOfMemory(ctx);
    return p;
}
size_t js_malloc_usable_size(JSContext *ctx, const void *ptr) { return js_malloc_usable_size_rt(ctx ? ctx->rt : NULL, ptr); }
void *js_mallocz(JSContext *ctx, size_t size)
{
    void *p = js_mallocz_rt(ctx ? ctx->rt : NULL, size);
    if (!p && ctx) JS_ThrowOutOfMemory(ctx);
    return p;
}

char *js_strdup(JSContext *ctx, const char *str)
{
    if (!str) return NULL;
    size_t n = strlen(str);
    char *p = (char *)js_malloc(ctx, n + 1);
    if (p) memcpy(p, str, n + 1);
    return p;
}

char *js_strndup(JSContext *ctx, const char *s, size_t n)
{
    if (!s) return NULL;
    size_t l = 0;
    while (l < n && s[l]) l++;
    char *p = (char *)js_malloc(ctx, l + 1);
    if (p) { memcpy(p, s, l); p[l] = '\0'; }
    return p;
}

/* ─── Runtime & Context Lifecycle ───────────────────────────────────────── */

static void unit_trace(void *opaque, void *native_ptr, XjsMarkFn mark, void *mark_ctx)
{
    (void)opaque;
    XjsQjsCompiledUnit *u = (XjsQjsCompiledUnit *)native_ptr;
    if (!u || !mark) return;
    if (!JS_IsUndefined(u->fn_val))        mark(mark_ctx, u->fn_val);
    if (!JS_IsUndefined(u->factory_fn))    mark(mark_ctx, u->factory_fn);
    if (!JS_IsUndefined(u->eval_promise))  mark(mark_ctx, u->eval_promise);
    if (!JS_IsUndefined(u->namespace_obj)) mark(mark_ctx, u->namespace_obj);
    if (!JS_IsUndefined(u->import_meta))   mark(mark_ctx, u->import_meta);
    if (!JS_IsUndefined(u->json_val))      mark(mark_ctx, u->json_val);
    if (u->req_deps) {
        for (uint32_t i = 0; i < u->mod_meta.req_count; i++) {
            if (!JS_IsUndefined(u->req_deps[i])) mark(mark_ctx, u->req_deps[i]);
        }
    }
}

static void unit_finalizer(void *opaque, void *native_ptr)
{
    JSContext *ctx = (JSContext *)opaque;
    JSRuntime *rt = ctx ? ctx->rt : NULL;
    XjsQjsCompiledUnit *u = (XjsQjsCompiledUnit *)native_ptr;
    if (!u) return;
    if (u->owns_bytecode) xjs_free_bytecode((uint8_t *)u->bytecode);
    free(u->filename);
    xjs_free_module_meta(&u->mod_meta);
    if (rt) {
        js_free_rt(rt, u->req_deps);
        js_free_rt(rt, u->req_bound);
    } else {
        free(u->req_deps);
        free(u->req_bound);
    }
    free(u->star_deps);
    free(u);
}

JSRuntime *JS_NewRuntime2(const JSMallocFunctions *mf, void *opaque)
{
    JSRuntime *rt = NULL;
    if (mf && mf->js_malloc) {
        JSMallocState st;
        memset(&st, 0, sizeof(st));
        st.malloc_limit = (size_t)-1;
        st.opaque = opaque;
        rt = (JSRuntime *)mf->js_malloc(&st, sizeof(JSRuntime));
        if (!rt) return NULL;
        memset(rt, 0, sizeof(*rt));
        rt->mf = *mf;
        rt->malloc_state = st;
        rt->has_custom_mf = true;
    } else {
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
        return NULL;
#else
        rt = (JSRuntime *)calloc(1, sizeof(JSRuntime));
        if (!rt) return NULL;
        rt->malloc_state.malloc_limit = (size_t)-1;
        rt->malloc_state.opaque = opaque;
#endif
    }
    xjs_qjs_tls_rt = rt;
    rt->atoms_cap = 128;
    rt->atoms = (XjsQjsAtomEntry *)js_mallocz_rt(rt, rt->atoms_cap * sizeof(XjsQjsAtomEntry));
    if (!rt->atoms) {
        if (rt->has_custom_mf && rt->mf.js_free) {
            JSMallocFunctions cmf = rt->mf;
            JSMallocState cst = rt->malloc_state;
            xjs_qjs_tls_rt = NULL;
            cmf.js_free(&cst, rt);
        } else {
#if !defined(XJS_ASTER_EMBED) || defined(ASTER_QJS_HOST_COMPILER)
            xjs_qjs_tls_rt = NULL;
            free(rt);
#endif
        }
        return NULL;
    }
    rt->atoms_len = 1; /* 0 == JS_ATOM_NULL */
    {
        static const struct { const char *s; uint8_t n; } k_rom_atoms[] = {
            {"", 0}, {"readystatechange", 16}, {"DOMContentLoaded", 16}, {"load", 4},
            {"pageshow", 8}, {"pagehide", 8}, {"unload", 6}, {"beforeunload", 12},
            {"error", 5}, {"abort", 5}, {"input", 5}, {"change", 6}, {"beforeinput", 11},
            {"click", 5}, {"keydown", 7}, {"keyup", 5}, {"focus", 5}, {"blur", 4},
        };
        for (size_t i = 0; i < sizeof(k_rom_atoms) / sizeof(k_rom_atoms[0]); i++) {
            uint32_t id = rt->atoms_len++;
            rt->atoms[id].str = (char *)(uintptr_t)k_rom_atoms[i].s;
            rt->atoms[id].len = k_rom_atoms[i].n;
            rt->atoms[id].is_symbol = false;
            rt->atoms[id].is_rom = true;
            rt->atoms[id].sym_id = 0;
            rt->atoms[id].refcount = 1;
        }
    }
    return rt;
}

JSRuntime *JS_NewRuntime(void)
{
    return JS_NewRuntime2(NULL, NULL);
}

static void destroy_ctx_aux(JSContext *ctx)
{
    while (ctx->cfuncs_head) {
        XjsQjsCFuncData *c = ctx->cfuncs_head;
        ctx->cfuncs_head = c->next;
        free(c->data);
        free(c);
    }
    free(ctx->class_protos);
    free(ctx->host_class_ids);
    free(ctx->cur_filename);
    free(ctx->err_filename);
    free(ctx);
}

void JS_FreeRuntime(JSRuntime *rt)
{
    if (!rt) return;
    xjs_qjs_tls_rt = rt;
    while (rt->retired_ctxs) {
        JSContext *rc = rt->retired_ctxs;
        rt->retired_ctxs = rc->next_ctx;
        destroy_ctx_aux(rc);
    }
    while (rt->jobs_head) {
        XjsQjsJob *j = rt->jobs_head;
        rt->jobs_head = j->next;
        free(j->argv);
        free(j);
    }
    while (rt->wide_views) {
        XjsQjsWideView *wv = rt->wide_views;
        rt->wide_views = wv->next;
        free(wv->u16);
        free(wv);
    }
    rt->wide_views_cnt = 0;
    if (rt->atoms) {
        for (uint32_t i = 1; i < rt->atoms_len; i++) {
            if (!rt->atoms[i].is_rom) free(rt->atoms[i].str);
        }
        free(rt->atoms);
    }
    free(rt->atom_ht);
    if (rt->classes) {
        for (uint32_t i = 0; i < rt->classes_cap; i++) free(rt->classes[i].tag);
        free(rt->classes);
    }
    if (rt->has_custom_mf && rt->mf.js_free) {
        JSMallocFunctions cmf = rt->mf;
        JSMallocState cst = rt->malloc_state;
        if (xjs_qjs_tls_rt == rt) xjs_qjs_tls_rt = NULL;
        cmf.js_free(&cst, rt);
    } else {
#if !defined(XJS_ASTER_EMBED) || defined(ASTER_QJS_HOST_COMPILER)
        if (xjs_qjs_tls_rt == rt) xjs_qjs_tls_rt = NULL;
        free(rt);
#endif
    }
}

void *JS_GetRuntimeOpaque(JSRuntime *rt) { return rt ? rt->opaque : NULL; }
void  JS_SetRuntimeOpaque(JSRuntime *rt, void *opaque) { if (rt) rt->opaque = opaque; }

void JS_SetMemoryLimit(JSRuntime *rt, size_t limit)
{
    if (!rt) return;
    rt->memory_limit = limit;
    rt->malloc_state.malloc_limit = limit ? limit : (size_t)-1;
}

void JS_SetGCThreshold(JSRuntime *rt, size_t gc_threshold)
{
    if (!rt) return;
    rt->gc_threshold = gc_threshold;
    if (rt->primary_ctx && rt->primary_ctx->vm)
        xjs_set_gc_byte_threshold(rt->primary_ctx->vm, gc_threshold == (size_t)-1 ? 0 : gc_threshold);
}
void JS_SetMaxStackSize(JSRuntime *rt, size_t stack_size)  { if (rt) rt->max_stack_size = stack_size; }
void JS_UpdateStackTop(JSRuntime *rt) { (void)rt; }
void JS_SetStripInfo(JSRuntime *rt, int flags)
{
    if (rt) { rt->strip_flags = flags; rt->strip_explicit = true; }
}
int  JS_GetStripInfo(JSRuntime *rt) { return rt ? rt->strip_flags : 0; }
void JS_SetLazyCompile(JSRuntime *rt, JS_BOOL enabled) { if (rt) rt->lazy_compile = enabled != 0; }

void JS_ComputeMemoryUsage(JSRuntime *rt, JSMemoryUsage *s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    if (!rt) return;
    s->malloc_size = (int64_t)rt->malloc_state.malloc_size;
    s->malloc_count = (int64_t)rt->malloc_state.malloc_count;
    s->malloc_limit = (int64_t)rt->malloc_state.malloc_limit;
    if (rt->primary_ctx && rt->primary_ctx->vm) {
        XjsStats st;
        xjs_stats(rt->primary_ctx->vm, &st);
        s->memory_used_size = (int64_t)st.live_bytes;
        s->obj_count = (int64_t)st.live_objects;
        if (s->malloc_size == 0) s->malloc_size = (int64_t)st.live_bytes;
    }
}

static _Thread_local XjsMarkFn g_gc_mark_fn = NULL;
static _Thread_local void     *g_gc_mark_ctx = NULL;

void JS_MarkValue(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    (void)rt; (void)mark_func;
    if (xjs_qjs_may_need_root(val) && g_gc_mark_fn) {
        g_gc_mark_fn(g_gc_mark_ctx, val);
    }
}

void JS_RunGC(JSRuntime *rt)
{
    if (rt) xjs_qjs_tls_rt = rt;
    if (rt && rt->primary_ctx && rt->primary_ctx->vm) {
        xjs_qjs_flush_fast_dup(rt->primary_ctx);
        rt->primary_ctx->local_mask = 0;
        xjs_gc_collect(rt->primary_ctx->vm);
    }
}

JS_BOOL JS_IsLiveObject(JSRuntime *rt, JSValueConst obj)
{
    (void)rt;
    return JS_IsObject(obj);
}

static int xjs_qjs_interrupt_tramp(void *opaque);
static XjsVal xjs_global_dyn_import_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv);
static XjsVal xjs_mod_def_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv);
static XjsVal xjs_mod_star_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv);
static XjsVal xjs_mod_run_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv);
static XjsVal xjs_qjs_job_runner_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv);

static void xjs_qjs_trace_rt_roots(void *opaque, XjsMarkFn mark, void *mark_ctx)
{
    JSRuntime *rt = (JSRuntime *)opaque;
    if (!rt || !mark) return;
    for (unsigned k = 0; k < 4; ++k) {
        if (rt->cstr_ptrs[k] != NULL && xjs_qjs_may_need_root(rt->cstr_vals[k]))
            mark(mark_ctx, rt->cstr_vals[k]);
    }
    for (JSContext *c = rt->primary_ctx; c; c = c->next_ctx) {
        for (uint32_t i = 0; i < c->class_protos_cap; i++) {
            if (xjs_qjs_may_need_root(c->class_protos[i]))
                mark(mark_ctx, c->class_protos[i]);
        }
    }
    for (JSContext *c = rt->retired_ctxs; c; c = c->next_ctx) {
        for (uint32_t i = 0; i < c->class_protos_cap; i++) {
            if (xjs_qjs_may_need_root(c->class_protos[i]))
                mark(mark_ctx, c->class_protos[i]);
        }
    }
}

static void xjs_qjs_rejection(void *opaque, XjsVal promise, XjsVal reason, bool handled)
{
    JSContext *ctx = opaque;
    JSRuntime *rt = ctx->rt;
    if (rt->rej_tracker) {
        JSContext *prev = xjs_qjs_tls_ctx;
        JSContext *target = rt->active_ctx ? rt->active_ctx : ctx;
        xjs_qjs_set_active(target);
        rt->rej_tracker(target, promise, reason, handled, rt->rej_opaque);
        xjs_qjs_set_active(prev);
    }
}

JSContext *JS_NewContext(JSRuntime *rt)
{
    if (!rt) return NULL;
    xjs_qjs_tls_rt = rt;
    JSContext *prev_active = rt->active_ctx;
    JSContext *ctx = (JSContext *)calloc(1, sizeof(JSContext));
    if (!ctx) return NULL;
    ctx->rt = rt;
    ctx->refcount = 1;
    ctx->oom_error = JS_UNDEFINED;

    if (!rt->primary_ctx) {
        XjsConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        if (rt->has_custom_mf) {
            cfg.allocator.opaque  = rt;
            cfg.allocator.alloc   = xjs_host_alloc_cb;
            cfg.allocator.realloc = xjs_host_realloc_cb;
            cfg.allocator.free    = xjs_host_free_cb;
        }
        cfg.memory_limit = rt->memory_limit;
        cfg.quiet_print  = false;

        size_t frames = rt->max_stack_size / 1024u;
        if (frames < XJS_DEFAULT_FRAMES) frames = XJS_DEFAULT_FRAMES;
        if (frames > XJS_MAX_FRAMES) frames = XJS_MAX_FRAMES;
        ctx->vm = xjs_vm_create_with_frames(&cfg, (uint32_t)frames);
        if (!ctx->vm) { free(ctx); return NULL; }
        ctx->owns_vm = true;
        ctx->realm = xjs_realm_primary(ctx->vm);
        if (rt->gc_threshold && rt->gc_threshold != (size_t)-1)
            xjs_set_gc_byte_threshold(ctx->vm, rt->gc_threshold);
        rt->active_ctx = ctx;
#if !defined(XJS_ASTER_EMBED) && (defined(__linux__) || defined(__APPLE__))
        const char *disable_jit = getenv("XJS_DISABLE_JIT");
        if (disable_jit && !strcmp(disable_jit, "1")) xjs_set_jit_enabled(ctx->vm, false);
#endif
        xjs_set_rejection_tracker(ctx->vm, xjs_qjs_rejection, ctx);
        xjs_set_roots_tracer(ctx->vm, xjs_qjs_trace_rt_roots, rt);
        ctx->unit_host_class = xjs_register_host_class(ctx->vm, ctx, unit_trace, unit_finalizer);
    } else {
        rt->primary_ctx->local_mask = 0;
        ctx->vm = rt->primary_ctx->vm;
        ctx->owns_vm = false;
        ctx->unit_host_class = rt->primary_ctx->unit_host_class;
        ctx->realm = xjs_realm_create(ctx->vm);
        if (!ctx->realm) {
            free(ctx);
            if (prev_active) xjs_qjs_set_active(prev_active);
            return NULL;
        }
        rt->active_ctx = ctx;
        xjs_realm_activate(ctx->vm, ctx->realm);
    }

    xjs_install_stdlib(ctx->vm);
    {
        bool lines = !(rt->strip_flags & JS_STRIP_DEBUG);
        bool source = lines && !(rt->strip_flags & JS_STRIP_SOURCE);
        xjs_set_script_debug(ctx->vm, lines, source);
    }
    ctx->oom_error = xjs_new_error(ctx->vm, 0, "out of memory");
    if (!JS_IsUndefined(ctx->oom_error)) xjs_pin(ctx->vm, ctx->oom_error);
    XjsVal dyn_fn = xjs_new_native_function(ctx->vm, xjs_global_dyn_import_cb, ctx);
    if (!JS_IsUndefined(dyn_fn)) xjs_set_global(ctx->vm, "__dynamic_import", dyn_fn);
    ctx->mod_def_fn    = xjs_new_native_function(ctx->vm, xjs_mod_def_cb, ctx);
    ctx->mod_star_fn   = xjs_new_native_function(ctx->vm, xjs_mod_star_cb, ctx);
    ctx->mod_run_fn    = xjs_new_native_function(ctx->vm, xjs_mod_run_cb, ctx);
    ctx->job_runner_fn = xjs_new_native_function(ctx->vm, xjs_qjs_job_runner_cb, ctx);
    XjsStats stats;
    xjs_stats(ctx->vm, &stats);
    if (!ctx->unit_host_class || JS_IsUndefined(ctx->oom_error) ||
        JS_IsUndefined(ctx->mod_def_fn) || JS_IsUndefined(ctx->mod_star_fn) ||
        JS_IsUndefined(ctx->mod_run_fn) || JS_IsUndefined(ctx->job_runner_fn) || stats.oom_triggered) {
        JS_FreeContext(ctx);
        if (prev_active && prev_active != ctx) xjs_qjs_set_active(prev_active);
        return NULL;
    }
    if (!rt->primary_ctx) {
        rt->primary_ctx = ctx;
    } else {
        ctx->next_ctx = rt->primary_ctx->next_ctx;
        rt->primary_ctx->next_ctx = ctx;
        /* Share already-registered runtime host class IDs across contexts on the same VM. */
        if (rt->primary_ctx->host_class_ids_cap > 0) {
            uint32_t cap = rt->primary_ctx->host_class_ids_cap;
            ctx->host_class_ids = (uint16_t *)calloc(cap, sizeof(uint16_t));
            if (!ctx->host_class_ids) {
                JS_FreeContext(ctx);
                if (prev_active && prev_active != ctx) xjs_qjs_set_active(prev_active);
                return NULL;
            }
            memcpy(ctx->host_class_ids, rt->primary_ctx->host_class_ids, cap * sizeof(uint16_t));
            ctx->host_class_ids_cap = cap;
        }
    }
    if (rt->interrupt_fn) {
        if (ctx->owns_vm) xjs_set_interrupt_handler(ctx->vm, xjs_qjs_interrupt_tramp, rt);
        if (xjs_qjs_interrupt_tramp(rt)) {
            JS_FreeContext(ctx);
            if (prev_active && prev_active != ctx) xjs_qjs_set_active(prev_active);
            return NULL;
        }
    }
    xjs_qjs_set_active(ctx);
    return ctx;
}

JSContext *JS_DupContext(JSContext *ctx)
{
    if (ctx) ctx->refcount++;
    return ctx;
}

void JS_FreeContext(JSContext *ctx)
{
    if (!ctx || ctx->retired) return;
    if (ctx->refcount > 1) { ctx->refcount--; return; }
    JSRuntime *rt = ctx->rt;
    if (!ctx->owns_vm && rt && rt->primary_ctx && rt->primary_ctx != ctx) {
        xjs_qjs_flush_latin1(ctx);
        if (ctx->vm && !JS_IsUndefined(ctx->oom_error)) {
            xjs_unpin(ctx->vm, ctx->oom_error);
            ctx->oom_error = JS_UNDEFINED;
        }
        JSContext **link = &rt->primary_ctx;
        while (*link && *link != ctx) link = &(*link)->next_ctx;
        if (*link) *link = ctx->next_ctx;
        ctx->retired = true;
        ctx->next_ctx = rt->retired_ctxs;
        rt->retired_ctxs = ctx;
        if (xjs_qjs_tls_ctx == ctx) xjs_qjs_tls_ctx = rt->primary_ctx;
        if (rt->active_ctx == ctx) xjs_qjs_set_active(rt->primary_ctx);
        return;
    }
    xjs_qjs_set_active(ctx);
    if (ctx->vm && ctx->owns_vm) {
        if (!JS_IsUndefined(ctx->oom_error)) xjs_unpin(ctx->vm, ctx->oom_error);
        xjs_vm_destroy(ctx->vm);
        ctx->vm = NULL;
    }
    if (xjs_qjs_tls_ctx == ctx) xjs_qjs_tls_ctx = NULL;
    if (rt) {
        if (rt->active_ctx == ctx) rt->active_ctx = NULL;
        JSContext **link = &rt->primary_ctx;
        while (*link && *link != ctx) link = &(*link)->next_ctx;
        if (*link) *link = ctx->next_ctx;
    }
    destroy_ctx_aux(ctx);
}

void *JS_GetContextOpaque(JSContext *ctx) { return ctx ? ctx->opaque : NULL; }
void  JS_SetContextOpaque(JSContext *ctx, void *opaque) { if (ctx) ctx->opaque = opaque; }
JSRuntime *JS_GetRuntime(JSContext *ctx) { return ctx ? ctx->rt : NULL; }

/* ─── Atoms ─────────────────────────────────────────────────────────────── */

static uint32_t qjs_atom_hash(const char *s, size_t len)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
    return h;
}

static bool qjs_atom_ht_rehash(JSRuntime *rt, uint32_t ncap)
{
    uint32_t *nht = (uint32_t *)malloc(ncap * sizeof(uint32_t));
    if (!nht) return false;
    memset(nht, 0, ncap * sizeof(uint32_t));
    uint32_t mask = ncap - 1;
    uint32_t used = 0;
    for (uint32_t i = 1; i < rt->atoms_len; i++) {
        if (rt->atoms[i].is_symbol || !rt->atoms[i].str || rt->atoms[i].refcount == 0) continue;
        uint32_t slot = qjs_atom_hash(rt->atoms[i].str, rt->atoms[i].len) & mask;
        while (nht[slot] != 0) slot = (slot + 1) & mask;
        nht[slot] = i;
        used++;
    }
    free(rt->atom_ht);
    rt->atom_ht = nht;
    rt->atom_ht_cap = ncap;
    rt->atom_ht_used = used;
    return true;
}

static JSAtom alloc_atom_str(JSRuntime *rt, const char *str, size_t len)
{
    if (!rt || !str) return JS_ATOM_NULL;
    uint32_t h = qjs_atom_hash(str, len);
    if (rt->atom_ht && rt->atom_ht_cap > 0) {
        uint32_t mask = rt->atom_ht_cap - 1;
        uint32_t slot = h & mask;
        while (rt->atom_ht[slot] != 0) {
            uint32_t id = rt->atom_ht[slot];
            if (id != UINT32_MAX && rt->atoms[id].str && rt->atoms[id].len == len &&
                (len == 0 || memcmp(rt->atoms[id].str, str, len) == 0)) {
                rt->atoms[id].refcount++;
                return id;
            }
            slot = (slot + 1) & mask;
        }
    } else {
        for (uint32_t i = 1; i < rt->atoms_len; i++) {
            if (!rt->atoms[i].is_symbol && rt->atoms[i].str && rt->atoms[i].refcount > 0 &&
                rt->atoms[i].len == len && (len == 0 || memcmp(rt->atoms[i].str, str, len) == 0)) {
                rt->atoms[i].refcount++;
                return i;
            }
        }
    }
    if (rt->atom_free_head == 0 && rt->atoms_len + 1 > rt->atoms_cap) {
        uint32_t ncap = rt->atoms_cap ? rt->atoms_cap * 2 : 128;
        XjsQjsAtomEntry *na = (XjsQjsAtomEntry *)realloc(rt->atoms, ncap * sizeof(XjsQjsAtomEntry));
        if (!na) return JS_ATOM_NULL;
        rt->atoms = na;
        rt->atoms_cap = ncap;
    }
    uint32_t need_ht = (rt->atom_ht ? rt->atom_ht_used : rt->atoms_len) + 2;
    if (need_ht * 2 > rt->atom_ht_cap) {
        uint32_t live_atoms = 0;
        for (uint32_t i = 1; i < rt->atoms_len; i++) {
            if (!rt->atoms[i].is_symbol && rt->atoms[i].str && rt->atoms[i].refcount > 0) live_atoms++;
        }
        uint32_t ncap = rt->atom_ht_cap ? rt->atom_ht_cap : 256;
        while ((live_atoms + 2) * 4 > ncap) ncap *= 2;
        if (!qjs_atom_ht_rehash(rt, ncap) && rt->atom_ht && rt->atom_ht_used + 1 >= rt->atom_ht_cap) {
            return JS_ATOM_NULL;
        }
    }
    const char *rom_s = (rt->primary_ctx && rt->primary_ctx->vm)
                            ? xjs_find_rom_atom_cstr(rt->primary_ctx->vm, str, len)
                            : NULL;
    char *copy = NULL;
    if (rom_s != NULL) {
        copy = (char *)(uintptr_t)rom_s;
    } else {
        copy = (char *)malloc(len + 1);
        if (!copy) return JS_ATOM_NULL;
        if (len) memcpy(copy, str, len);
        copy[len] = '\0';
    }
    uint32_t id;
    if (rt->atom_free_head != 0) {
        id = rt->atom_free_head;
        rt->atom_free_head = rt->atoms[id].sym_id;
    } else {
        id = rt->atoms_len++;
    }
    rt->atoms[id].str = copy;
    rt->atoms[id].len = len;
    rt->atoms[id].is_symbol = false;
    rt->atoms[id].is_rom = (rom_s != NULL);
    rt->atoms[id].sym_id = 0;
    rt->atoms[id].refcount = 1;
    if (rt->atom_ht && rt->atom_ht_cap > 0) {
        uint32_t mask = rt->atom_ht_cap - 1;
        uint32_t slot = h & mask;
        uint32_t tomb = UINT32_MAX;
        while (rt->atom_ht[slot] != 0) {
            if (rt->atom_ht[slot] == UINT32_MAX && tomb == UINT32_MAX) tomb = slot;
            slot = (slot + 1) & mask;
        }
        if (tomb != UINT32_MAX) {
            rt->atom_ht[tomb] = id;
        } else {
            rt->atom_ht[slot] = id;
            rt->atom_ht_used++;
        }
    }
    return id;
}

static JSAtom alloc_atom_sym(JSRuntime *rt, uint32_t sym_id)
{
    if (!rt) return JS_ATOM_NULL;
    for (uint32_t i = 1; i < rt->atoms_len; i++) {
        if (rt->atoms[i].is_symbol && rt->atoms[i].sym_id == sym_id) {
            rt->atoms[i].refcount++;
            return i;
        }
    }
    if (rt->atoms_len + 1 > rt->atoms_cap) {
        uint32_t ncap = rt->atoms_cap ? rt->atoms_cap * 2 : 128;
        XjsQjsAtomEntry *na = (XjsQjsAtomEntry *)realloc(rt->atoms, ncap * sizeof(XjsQjsAtomEntry));
        if (!na) return JS_ATOM_NULL;
        rt->atoms = na;
        rt->atoms_cap = ncap;
    }
    uint32_t id = rt->atoms_len++;
    rt->atoms[id].str = NULL;
    rt->atoms[id].len = 0;
    rt->atoms[id].is_symbol = true;
    rt->atoms[id].is_rom = false;
    rt->atoms[id].sym_id = sym_id;
    rt->atoms[id].refcount = 1;
    return id;
}

JSAtom JS_NewAtomLen(JSContext *ctx, const char *str, size_t len)
{
    xjs_qjs_set_active(ctx);
    if (!ctx) return JS_ATOM_NULL;
    JSAtom a = alloc_atom_str(ctx->rt, str ? str : "", len);
    if (a == JS_ATOM_NULL) JS_ThrowOutOfMemory(ctx);
    return a;
}

JSAtom JS_NewAtom(JSContext *ctx, const char *str)
{
    return JS_NewAtomLen(ctx, str ? str : "", str ? strlen(str) : 0);
}

JSAtom JS_NewAtomUInt32(JSContext *ctx, uint32_t n)
{
    char buf[32];
    int l = snprintf(buf, sizeof(buf), "%u", (unsigned)n);
    return JS_NewAtomLen(ctx, buf, (size_t)l);
}

JSAtom JS_DupAtom(JSContext *ctx, JSAtom v)
{
    if (ctx && ctx->rt && v > 0 && v < ctx->rt->atoms_len)
        ctx->rt->atoms[v].refcount++;
    return v;
}

void JS_FreeAtomRT(JSRuntime *rt, JSAtom v)
{
    if (!rt || v == 0 || v >= rt->atoms_len || rt->atoms[v].refcount == 0) return;
    if (--rt->atoms[v].refcount == 0 && !rt->atoms[v].is_symbol && rt->atoms[v].str) {
        if (rt->atom_ht && rt->atom_ht_cap > 0) {
            uint32_t mask = rt->atom_ht_cap - 1;
            uint32_t slot = qjs_atom_hash(rt->atoms[v].str, rt->atoms[v].len) & mask;
            while (rt->atom_ht[slot] != 0) {
                if (rt->atom_ht[slot] == v) {
                    rt->atom_ht[slot] = UINT32_MAX;
                    break;
                }
                slot = (slot + 1) & mask;
            }
        }
        if (!rt->atoms[v].is_rom) free(rt->atoms[v].str);
        rt->atoms[v].str = NULL;
        rt->atoms[v].is_rom = false;
        rt->atoms[v].len = 0;
        rt->atoms[v].sym_id = rt->atom_free_head;
        rt->atom_free_head = v;
    }
}

void JS_FreeAtom(JSContext *ctx, JSAtom v) { JS_FreeAtomRT(ctx ? ctx->rt : NULL, v); }

XjsVal xjs_qjs_atom_to_xjs_key(JSContext *ctx, JSAtom atom)
{
    if (!ctx || !ctx->rt) return JS_UNDEFINED;
    if (atom == 0 || atom >= ctx->rt->atoms_len) return xjs_intern_key(ctx->vm, "", 0);
    XjsQjsAtomEntry *e = &ctx->rt->atoms[atom];
    if (e->is_symbol) return xjs_well_known_symbol(e->sym_id);
    return xjs_intern_key(ctx->vm, e->str, e->len);
}

JSAtom xjs_qjs_xjs_key_to_atom(JSContext *ctx, XjsVal key)
{
    if (!ctx || !ctx->rt) return JS_ATOM_NULL;
    xjs_qjs_publish(ctx, key);
    if (xjs_is_symbol(key)) return alloc_atom_sym(ctx->rt, xjs_symbol_id(key));
    XjsVal sv = xjs_to_string(ctx->vm, key);
    size_t l = 0; const char *s = xjs_as_cstr(ctx->vm, sv, &l);
    return alloc_atom_str(ctx->rt, s ? s : "", l);
}

XjsVal xjs_qjs_name_to_xjs_key(JSContext *ctx, const char *name)
{
    if (!ctx) return JS_UNDEFINED;
    if (!name) return xjs_intern_key(ctx->vm, "", 0);
    if (strncmp(name, "[Symbol.", 8) == 0) {
        static const char *wk[12] = {
            "iterator]", "asyncIterator]", "toStringTag]", "hasInstance]", "toPrimitive]",
            "species]", "match]", "replace]", "search]", "split]", "isConcatSpreadable]", "unscopables]"
        };
        for (uint32_t i = 0; i < 12; i++) {
            if (strcmp(name + 8, wk[i]) == 0) return xjs_well_known_symbol(i);
        }
    }
    return xjs_intern_key(ctx->vm, name, strlen(name));
}

JSValue JS_AtomToValue(JSContext *ctx, JSAtom atom)
{
    xjs_qjs_set_active(ctx);
    JSValue out = xjs_qjs_atom_to_xjs_key(ctx, atom);
    xjs_qjs_own_host(ctx, out);
    return out;
}

JSValue JS_AtomToString(JSContext *ctx, JSAtom atom)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->rt || atom == 0 || atom >= ctx->rt->atoms_len) {
        JSValue empty = xjs_string(ctx->vm, "", 0);
        xjs_qjs_own_host(ctx, empty);
        return empty;
    }
    XjsQjsAtomEntry *e = &ctx->rt->atoms[atom];
    if (e->is_symbol) {
        XjsVal sym = xjs_well_known_symbol(e->sym_id);
        XjsVal desc = xjs_symbol_desc(ctx->vm, sym);
        size_t dl = 0; const char *ds = xjs_is_string(desc) ? xjs_as_cstr(ctx->vm, desc, &dl) : "";
        char buf[128];
        int n = snprintf(buf, sizeof(buf), "Symbol(%.*s)", (int)(dl < 100 ? dl : 100), ds ? ds : "");
        JSValue out = xjs_string(ctx->vm, buf, (size_t)n);
        xjs_qjs_own_host(ctx, out);
        return out;
    }
    JSValue out = xjs_string(ctx->vm, e->str, e->len);
    xjs_qjs_own_host(ctx, out);
    return out;
}

const char *JS_AtomToCStringLen(JSContext *ctx, size_t *plen, JSAtom atom)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->rt || atom == 0 || atom >= ctx->rt->atoms_len) {
        if (plen) *plen = 0;
        return js_strdup(ctx, "");
    }
    XjsQjsAtomEntry *e = &ctx->rt->atoms[atom];
    if (e->is_symbol) {
        JSValue sv = JS_AtomToString(ctx, atom);
        const char *s = JS_ToCStringLen(ctx, plen, sv);
        JS_FreeValue(ctx, sv);
        return s;
    }
    if (plen) *plen = e->len;
    char *copy = (char *)js_malloc(ctx, e->len + 1);
    if (copy) { memcpy(copy, e->str, e->len); copy[e->len] = '\0'; }
    return copy;
}

JSAtom JS_ValueToAtom(JSContext *ctx, JSValueConst val)
{
    xjs_qjs_set_active(ctx);
    return xjs_qjs_xjs_key_to_atom(ctx, val);
}

/* ─── Value Refcounting, Constructors, Coercions & Exceptions ───────────── */

static void xjs_class_finalizer_tramp(void *opaque, void *native_ptr);

JSValue JS_DupValue(JSContext *ctx, JSValueConst v)
{
    if (!xjs_qjs_may_need_root(v) || !ctx || !ctx->vm) return v;
    xjs_qjs_publish(ctx, v);
    if (v == ctx->fast_dup_cand && ctx->fast_dup_cnt == 0 && v != 0) {
        ctx->fast_dup_cnt = 1;
        return v;
    }
    xjs_pin(ctx->vm, v);
    return v;
}

JSValue JS_DupValueRT(JSRuntime *rt, JSValueConst v)
{
    if (rt) {
        xjs_qjs_tls_rt = rt;
        xjs_qjs_publish(rt->primary_ctx, v);
    }
    if (xjs_qjs_may_need_root(v) && rt && rt->primary_ctx && rt->primary_ctx->vm) xjs_pin(rt->primary_ctx->vm, v);
    return v;
}

static void xjs_qjs_drop_wide_view(JSRuntime *rt, JSValue v)
{
    if (!rt || !rt->wide_views || !xjs_is_string(v)) return;
    XjsQjsWideView **pp = &rt->wide_views;
    while (*pp) {
        if ((*pp)->val == v) {
            XjsQjsWideView *wv = *pp;
            *pp = wv->next;
            if (rt->wide_views_cnt > 0) rt->wide_views_cnt--;
            free(wv->u16);
            free(wv);
            return;
        }
        pp = &(*pp)->next;
    }
}

void JS_FreeValue(JSContext *ctx, JSValue v)
{
    if (ctx) xjs_qjs_flush_latin1(ctx);
    if (!xjs_qjs_may_need_root(v) || !ctx || !ctx->vm) return;
    if (ctx->rt && ctx->rt->wide_views) xjs_qjs_drop_wide_view(ctx->rt, v);
    if (v == ctx->fast_dup_cand && ctx->fast_dup_cnt != 0) {
        ctx->fast_dup_cnt = 0;
        return;
    }
    if (ctx->rt->in_gc_cb) {
        xjs_qjs_publish(ctx, v);
    } else if (ctx->local_mask && (v & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_OBJ) {
        unsigned i = (unsigned)v & 63;
        uint64_t bit = UINT64_C(1) << i;
        if ((ctx->local_mask & bit) && ctx->local_slot[i] == (uint32_t)v)
            ctx->local_mask &= ~bit;
    }
    xjs_unpin(ctx->vm, v);
}

void JS_FreeValueRT(JSRuntime *rt, JSValue v)
{
    if (rt) {
        xjs_qjs_tls_rt = rt;
        if (rt->wide_views) xjs_qjs_drop_wide_view(rt, v);
    }
    xjs_qjs_publish(rt ? rt->primary_ctx : NULL, v);
    if (xjs_qjs_may_need_root(v) && rt && rt->primary_ctx && rt->primary_ctx->vm) xjs_unpin(rt->primary_ctx->vm, v);
}

JSValue JS_NewBigInt64(JSContext *ctx, int64_t v)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->vm) return JS_EXCEPTION;
    JSValue out = xjs_bigint_from_bits(ctx->vm, (uint64_t)v, true);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, out);
    return out;
}

JSValue JS_NewBigUint64(JSContext *ctx, uint64_t v)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->vm) return JS_EXCEPTION;
    JSValue out = xjs_bigint_from_bits(ctx->vm, v, false);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, out);
    return out;
}

JSValue JS_NewStringLen(JSContext *ctx, const char *str1, size_t len1)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->vm) return JS_EXCEPTION;
    JSValue out = xjs_string(ctx->vm, str1 ? str1 : "", len1);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, out);
    return out;
}

JSValue JS_NewString(JSContext *ctx, const char *str)
{
    return JS_NewStringLen(ctx, str ? str : "", str ? strlen(str) : 0);
}

JSValue JS_NewAtomString(JSContext *ctx, const char *str) { return JS_NewString(ctx, str); }

JSValue JS_NewDate(JSContext *ctx, double epoch_ms)
{
    xjs_qjs_set_active(ctx);
    XjsVal dc = xjs_get_global(ctx->vm, "Date");
    XjsVal arg = xjs_f64(epoch_ms), out = JS_UNDEFINED;
    if (xjs_construct(ctx->vm, dc, 1, &arg, &out) != XJS_OK) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, out);
    return out;
}

int JS_ToBool(JSContext *ctx, JSValueConst val)
{
    (void)ctx;
    if (JS_IsException(val)) return -1;
    if (xjs_is_string(val) && ctx && ctx->vm) {
        size_t l = 0; xjs_as_cstr(ctx->vm, val, &l);
        return l > 0 ? 1 : 0;
    }
    return xjs_as_bool(val) ? 1 : 0;
}

int __JS_ToFloat64Slow(JSContext *ctx, double *pres, JSValueConst val)
{
    xjs_qjs_borrow(ctx);
    xjs_qjs_publish(ctx, val);
    if (JS_IsNumber(val)) {
        if (pres) *pres = JS_VALUE_GET_FLOAT64(val);
        return 0;
    }
    if (!ctx || !ctx->vm) return -1;
    double d = xjs_coerce_number(ctx->vm, val);
    if (xjs_has_exception(ctx->vm)) {
        if (pres) *pres = NAN;
        return -1;
    }
    if (pres) *pres = d;
    return 0;
}

int __JS_ToInt32Slow(JSContext *ctx, int32_t *pres, JSValueConst val)
{
    double d = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) { if (pres) *pres = 0; return -1; }
    if (d >= INT32_MIN && d <= INT32_MAX) {
        if (pres) *pres = (int32_t)d;
        return 0;
    }
    if (!isfinite(d)) { if (pres) *pres = 0; return 0; }
    double t = trunc(d);
    double r = fmod(t, 4294967296.0);
    if (r < 0.0) r += 4294967296.0;
    uint32_t u = (uint32_t)r;
    if (pres) *pres = (int32_t)u;
    return 0;
}

int JS_ToUint32(JSContext *ctx, uint32_t *pres, JSValueConst val)
{
    int32_t i = 0;
    if (JS_ToInt32(ctx, &i, val) < 0) { if (pres) *pres = 0; return -1; }
    if (pres) *pres = (uint32_t)i;
    return 0;
}

int JS_ToInt64(JSContext *ctx, int64_t *pres, JSValueConst val)
{
    double d = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) { if (pres) *pres = 0; return -1; }
    if (!isfinite(d) || d == 0.0) { if (pres) *pres = 0; return 0; }
    if (pres) *pres = (int64_t)trunc(d);
    return 0;
}

int JS_ToBigInt64(JSContext *ctx, int64_t *pres, JSValueConst val)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->vm) return -1;
    XjsVal bv = xjs_is_bigint(val) ? val : xjs_to_bigint(ctx->vm, val);
    if (xjs_has_exception(ctx->vm)) { if (pres) *pres = 0; return -1; }
    if (pres) *pres = (int64_t)xjs_bigint_bits(ctx->vm, bv);
    return 0;
}

int JS_ToIndex(JSContext *ctx, uint64_t *plen, JSValueConst val)
{
    if (JS_IsUndefined(val)) { if (plen) *plen = 0; return 0; }
    double d = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) return -1;
    if (isnan(d) || d == 0.0) { if (plen) *plen = 0; return 0; }
    double t = trunc(d);
    if (t < 0.0 || t > 9007199254740991.0) {
        JS_ThrowRangeError(ctx, "invalid index");
        return -1;
    }
    if (plen) *plen = (uint64_t)t;
    return 0;
}

XjsVal xjs_coerce_string(XjsVm *vm, XjsVal v);

JSValue JS_ToString(JSContext *ctx, JSValueConst val)
{
    xjs_qjs_borrow(ctx);
    xjs_qjs_publish(ctx, val);
    if (JS_IsString(val)) {
        xjs_qjs_own_host(ctx, val);
        return val;
    }
    JSValue out = xjs_coerce_string(ctx->vm, val);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, out);
    return out;
}

const char *JS_ToCStringLen2(JSContext *ctx, size_t *plen, JSValueConst val1, JS_BOOL cesu8)
{
    (void)cesu8;
    xjs_qjs_flush_latin1(ctx);
    bool owned_sv = !JS_IsString(val1);
    JSValue sv = owned_sv ? JS_ToString(ctx, val1) : val1;
    if (JS_IsException(sv)) { if (plen) *plen = 0; return NULL; }
    size_t l = 0;
    const char *s = xjs_as_cstr(ctx->vm, sv, &l);
    if (!s || xjs_qjs_vm_oom(ctx)) {
        if (owned_sv) JS_FreeValue(ctx, sv);
        if (plen) *plen = 0;
        JS_ThrowOutOfMemory(ctx);
        return NULL;
    }
    if (plen) *plen = l;
    JSRuntime *rt = ctx->rt;
    char *copy;
    const unsigned slots = sizeof(rt->cstr) / sizeof(rt->cstr[0]);
    if (l < sizeof(rt->cstr[0]) && rt->cstr_used != (1u << slots) - 1) {
        unsigned slot = 0;
        while (rt->cstr_used & (1u << slot)) ++slot;
        rt->cstr_used |= (uint8_t)(1u << slot);
        copy = rt->cstr[slot];
    } else if (l >= sizeof(rt->cstr[0]) && xjs_is_string(sv) && ((uint32_t)sv & UINT32_C(0x80000000)) == 0) {
        for (unsigned k = 0; k < 4; ++k) {
            if (rt->cstr_ptrs[k] == NULL) {
                rt->cstr_ptrs[k] = s;
                rt->cstr_vals[k] = sv;
                if (owned_sv) JS_FreeValue(ctx, sv);
                return s;
            }
        }
        copy = (char *)js_malloc(ctx, l + 1);
    } else {
        copy = (char *)js_malloc(ctx, l + 1);
    }
    if (!copy) {
        if (owned_sv) JS_FreeValue(ctx, sv);
        return NULL;
    }
    if (s && l) memcpy(copy, s, l);
    copy[l] = '\0';
    if (owned_sv) JS_FreeValue(ctx, sv);
    return copy;
}

void JS_FreeCString(JSContext *ctx, const char *ptr)
{
    if (ctx && ptr) {
        JSRuntime *rt = ctx->rt;
        uintptr_t off = (uintptr_t)ptr - (uintptr_t)rt->cstr;
        if (off < sizeof(rt->cstr)) {
            rt->cstr_used &= (uint8_t)~(1u << (off / sizeof(rt->cstr[0])));
            return;
        }
        for (unsigned k = 0; k < 4; ++k) {
            if (rt->cstr_ptrs[k] == ptr) {
                rt->cstr_ptrs[k] = NULL;
                rt->cstr_vals[k] = JS_UNDEFINED;
                return;
            }
        }
    }
    js_free(ctx, (void *)ptr);
}

JS_BOOL JS_IsFunction(JSContext *ctx, JSValueConst val)
{
    if (xjs_is_function(val)) return 1;
    if (ctx && ctx->vm && xjs_is_object(val)) {
        uint8_t k = 0;
        if (xjs_obj_get_special(ctx->vm, val, &k, NULL, NULL, NULL, NULL) &&
            (k == XJS_OBJ_BOUND_FN || k == XJS_OBJ_PROXY))
            return 1;
    }
    return 0;
}

JS_BOOL JS_IsConstructor(JSContext *ctx, JSValueConst val)
{
    return JS_IsFunction(ctx, val);
}

JS_BOOL JS_IsArray(JSContext *ctx, JSValueConst val)
{
    (void)ctx;
    return xjs_is_array(val) ? 1 : 0;
}

JS_BOOL JS_IsError(JSContext *ctx, JSValueConst val)
{
    xjs_qjs_publish(ctx, val);
    if (!ctx || !ctx->vm || !xjs_is_object(val)) return 0;
    return xjs_instanceof(ctx->vm, val, xjs_get_global(ctx->vm, "Error")) ? 1 : 0;
}

int JS_IsInstanceOf(JSContext *ctx, JSValueConst val, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->vm) return 0;
    return xjs_instanceof(ctx->vm, val, obj) ? 1 : 0;
}

JS_BOOL JS_StrictEq(JSContext *ctx, JSValueConst op1, JSValueConst op2)
{
    if (!ctx || !ctx->vm) return op1 == op2;
    return xjs_strict_eq(ctx->vm, op1, op2) ? 1 : 0;
}

JSValue JS_Throw(JSContext *ctx, JSValue obj)
{
    xjs_qjs_set_active(ctx);
    if (ctx && ctx->vm) xjs_throw(ctx->vm, obj);
    xjs_qjs_consume_host(ctx, obj);
    return JS_EXCEPTION;
}

JSValue JS_GetException(JSContext *ctx)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || !ctx->vm) return JS_UNDEFINED;
    JSValue ex = xjs_get_exception(ctx->vm);
    xjs_clear_exception(ctx->vm);
    xjs_qjs_own_host(ctx, ex);
    return ex;
}

JS_BOOL JS_HasException(JSContext *ctx)
{
    return (ctx && ctx->vm && xjs_has_exception(ctx->vm)) ? 1 : 0;
}

static JSValue throw_fmt_err(JSContext *ctx, const char *ename, const char *fmt, va_list ap)
{
    char buf[512];
    vsnprintf(buf, sizeof(buf), fmt ? fmt : "", ap);
    XjsVal ctor = xjs_get_global(ctx->vm, ename);
    XjsVal msg = xjs_string(ctx->vm, buf, strlen(buf));
    XjsVal err = JS_UNDEFINED;
    if (xjs_is_function(ctor) && xjs_construct(ctx->vm, ctor, 1, &msg, &err) == XJS_OK) {
        xjs_throw(ctx->vm, err);
        return JS_EXCEPTION;
    }
    xjs_throw(ctx->vm, xjs_new_error(ctx->vm, 0, buf));
    return JS_EXCEPTION;
}

JSValue JS_NewError(JSContext *ctx)
{
    XjsVal ctor = xjs_get_global(ctx->vm, "Error");
    XjsVal out = JS_UNDEFINED;
    if (!xjs_is_function(ctor) || xjs_construct(ctx->vm, ctor, 0, NULL, &out) != XJS_OK)
        out = xjs_new_error(ctx->vm, 0, "");
    xjs_qjs_own_host(ctx, out);
    return out;
}

JSValue JS_ThrowSyntaxError(JSContext *ctx, const char *fmt, ...)
{ va_list ap; va_start(ap, fmt); JSValue r = throw_fmt_err(ctx, "SyntaxError", fmt, ap); va_end(ap); return r; }
JSValue JS_ThrowTypeError(JSContext *ctx, const char *fmt, ...)
{ va_list ap; va_start(ap, fmt); JSValue r = throw_fmt_err(ctx, "TypeError", fmt, ap); va_end(ap); return r; }
JSValue JS_ThrowReferenceError(JSContext *ctx, const char *fmt, ...)
{ va_list ap; va_start(ap, fmt); JSValue r = throw_fmt_err(ctx, "ReferenceError", fmt, ap); va_end(ap); return r; }
JSValue JS_ThrowRangeError(JSContext *ctx, const char *fmt, ...)
{ va_list ap; va_start(ap, fmt); JSValue r = throw_fmt_err(ctx, "RangeError", fmt, ap); va_end(ap); return r; }
JSValue JS_ThrowInternalError(JSContext *ctx, const char *fmt, ...)
{ va_list ap; va_start(ap, fmt); JSValue r = throw_fmt_err(ctx, "Error", fmt, ap); va_end(ap); return r; }
JSValue JS_ThrowOutOfMemory(JSContext *ctx)
{
    xjs_qjs_set_active(ctx);
    if (ctx && ctx->vm) {
        xjs_clear_oom(ctx->vm);
        xjs_throw(ctx->vm, !JS_IsUndefined(ctx->oom_error) ? ctx->oom_error : JS_UNDEFINED);
    }
    return JS_EXCEPTION;
}

/* ─── Host Classes & Exotic Dispatch ────────────────────────────────────── */

JSClassID JS_NewClassID(JSClassID *pclass_id)
{
    if (pclass_id && *pclass_id != 0) return *pclass_id;
    JSClassID id = g_next_class_id++;
    if (pclass_id) *pclass_id = id;
    return id;
}

XjsQjsClassSlot *xjs_qjs_get_class_slot(JSRuntime *rt, JSClassID cid)
{
    /* The API uses a 32-bit ID, but QuickJS only registers 16-bit
     * classes. Reject larger IDs before doubling the table size. */
    if (!rt || cid == 0 || cid > UINT16_MAX) return NULL;
    if (cid >= rt->classes_cap) {
        uint32_t ncap = rt->classes_cap ? rt->classes_cap * 2 : 64;
        while (ncap <= cid) ncap *= 2;
        XjsQjsClassSlot *nc = (XjsQjsClassSlot *)realloc(rt->classes, ncap * sizeof(XjsQjsClassSlot));
        if (!nc) return NULL;
        memset(nc + rt->classes_cap, 0, (ncap - rt->classes_cap) * sizeof(XjsQjsClassSlot));
        rt->classes = nc;
        rt->classes_cap = ncap;
    }
    return &rt->classes[cid];
}

static XjsQjsClassSlot *xjs_tag_to_slot(void *opaque, JSContext **out_ctx)
{
    XjsQjsClassTag *tag = (XjsQjsClassTag *)opaque;
    if (!tag || !tag->rt || tag->cid == 0 || tag->cid >= tag->rt->classes_cap) return NULL;
    if (out_ctx) {
        JSContext *active = tag->rt->active_ctx ? tag->rt->active_ctx : tag->rt->primary_ctx;
        *out_ctx = active ? active : xjs_qjs_tls_ctx;
    }
    return &tag->rt->classes[tag->cid];
}

/* Index-only exotic classes (e.g. CSSStyleDeclaration) use ordinary
 * prototype accessors for named keys. Sending those through define_own
 * would silently shadow the setter with an own data property. */
static bool exotic_key(XjsVm *vm, const XjsQjsClassSlot *slot, XjsVal key)
{
    if (!slot->index_only_exotic) return true;
    if (xjs_is_i32(key)) return xjs_as_i32(key) >= 0;
    if (JS_IsNumber(key)) {
        double d = xjs_as_f64(key);
        return d >= 0.0 && d < (double)UINT32_MAX && floor(d) == d;
    }
    size_t len = 0;
    const char *s = xjs_as_cstr(vm, key, &len);
    return xjs_qjs_parse_index(s, len, NULL);
}

static bool xjs_exotic_get_recv_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key, XjsVal recv, XjsVal *out_val)
{
    (void)vm;
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || slot->in_exotic_get) return false;
    if (!exotic_key(vm, slot, key)) return false;
    slot->in_exotic_get = true;
    JSAtom atom = xjs_qjs_xjs_key_to_atom(ctx, key);
    bool handled = false;
    if (atom == JS_ATOM_NULL) {
        JS_ThrowOutOfMemory(ctx);
        *out_val = JS_UNDEFINED;
        handled = true;
    } else if (slot->exotic_copy.get_property) {
        JSValue r = slot->exotic_copy.get_property(ctx, obj, atom, recv);
        if (JS_IsException(r)) {
            *out_val = JS_UNDEFINED;
        } else {
            xjs_qjs_consume_host(ctx, r);
            *out_val = r;
        }
        handled = true;
    } else if (slot->exotic_copy.get_own_property) {
        JSPropertyDescriptor desc;
        memset(&desc, 0, sizeof(desc));
        desc.value = desc.getter = desc.setter = JS_UNDEFINED;
        int rc = slot->exotic_copy.get_own_property(ctx, &desc, obj, atom);
        if (rc < 0) {
            *out_val = JS_UNDEFINED;
            handled = true;
        } else if (rc > 0) {
            if (desc.flags & JS_PROP_GETSET) {
                if (JS_IsFunction(ctx, desc.getter)) {
                    JSValue r = JS_Call(ctx, desc.getter, recv, 0, NULL);
                    if (JS_IsException(r)) *out_val = JS_UNDEFINED;
                    else { xjs_qjs_consume_host(ctx, r); *out_val = r; }
                } else {
                    *out_val = JS_UNDEFINED;
                }
            } else {
                xjs_qjs_consume_host(ctx, desc.value);
                *out_val = desc.value;
            }
            JS_FreeValue(ctx, desc.getter);
            JS_FreeValue(ctx, desc.setter);
            handled = true;
        }
    }
    if (atom != JS_ATOM_NULL) JS_FreeAtom(ctx, atom);
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_get = false;
    return handled;
}

static bool xjs_exotic_get_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key, XjsVal *out_val)
{
    return xjs_exotic_get_recv_tramp(vm, opaque, obj, key, obj, out_val);
}

static int xjs_exotic_set_ext_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key, XjsVal val, XjsVal recv, bool strict)
{
    (void)vm;
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || slot->in_exotic_set) return -1;
    if (!exotic_key(vm, slot, key)) return -1;
    slot->in_exotic_set = true;
    JSAtom atom = xjs_qjs_xjs_key_to_atom(ctx, key);
    int res = -1;
    if (atom == JS_ATOM_NULL) {
        JS_ThrowOutOfMemory(ctx);
        res = 0;
    } else if (slot->exotic_copy.set_property) {
        int rc = slot->exotic_copy.set_property(ctx, obj, atom, val, recv, strict ? JS_PROP_THROW : 0);
        res = rc < 0 ? 0 : (rc ? 1 : 0);
    } else if (slot->exotic_copy.define_own_property && obj == recv) {
        bool define = true;
        bool own_shape_prop = false;
        {
            bool prev_desc = slot->in_exotic_desc;
            slot->in_exotic_desc = true;
            own_shape_prop = xjs_obj_get_desc(vm, obj, key, NULL, NULL, NULL, NULL);
            slot->in_exotic_desc = prev_desc;
        }
        if (own_shape_prop) {
            define = false;
        } else {
            XjsVal holder = obj;
            for (unsigned depth = 0; depth < 32 && xjs_is_object(holder); ++depth) {
                uint8_t attr;
                if (xjs_obj_get_desc(vm, holder, key, &attr, NULL, NULL, NULL)) {
                    define = !(attr & XJS_PROP_ACCESSOR) && (attr & XJS_PROP_WRITABLE);
                    break;
                }
                holder = xjs_get_proto(vm, holder);
            }
        }
        if (define) {
            int rc = slot->exotic_copy.define_own_property(ctx, obj, atom, val, JS_UNDEFINED, JS_UNDEFINED,
                                                           JS_PROP_HAS_VALUE | JS_PROP_HAS_WRITABLE |
                                                           JS_PROP_HAS_ENUMERABLE | JS_PROP_HAS_CONFIGURABLE |
                                                           JS_PROP_C_W_E | (strict ? JS_PROP_THROW : 0));
            res = rc < 0 ? 0 : (rc ? 1 : 0);
        }
    }
    if (atom != JS_ATOM_NULL) JS_FreeAtom(ctx, atom);
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_set = false;
    return res;
}

static bool xjs_exotic_set_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key, XjsVal val)
{
    return xjs_exotic_set_ext_tramp(vm, opaque, obj, key, val, obj, true) >= 0;
}

static int xjs_exotic_desc_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key, uint8_t *out_flags,
                                 XjsVal *out_val, XjsVal *out_get, XjsVal *out_set)
{
    (void)vm;
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || !slot->exotic_copy.get_own_property || slot->in_exotic_desc) return 0;
    if (!exotic_key(vm, slot, key)) return 0;
    slot->in_exotic_desc = true;
    JSAtom atom = xjs_qjs_xjs_key_to_atom(ctx, key);
    if (atom == JS_ATOM_NULL) {
        slot->in_exotic_desc = false;
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    JSPropertyDescriptor desc;
    memset(&desc, 0, sizeof(desc));
    desc.value = desc.getter = desc.setter = JS_UNDEFINED;
    bool want_desc = (out_flags || out_val || out_get || out_set);
    int rc = slot->exotic_copy.get_own_property(ctx, want_desc ? &desc : NULL, obj, atom);
    JS_FreeAtom(ctx, atom);
    if (rc > 0 && want_desc) {
        uint8_t xf = 0;
        if (desc.flags & JS_PROP_WRITABLE)     xf |= XJS_PROP_WRITABLE;
        if (desc.flags & JS_PROP_ENUMERABLE)   xf |= XJS_PROP_ENUMERABLE;
        if (desc.flags & JS_PROP_CONFIGURABLE) xf |= XJS_PROP_CONFIGURABLE;
        if (desc.flags & JS_PROP_GETSET)       xf |= XJS_PROP_ACCESSOR;
        xjs_qjs_consume_host(ctx, desc.value);
        xjs_qjs_consume_host(ctx, desc.getter);
        xjs_qjs_consume_host(ctx, desc.setter);
        if (out_flags) *out_flags = xf;
        if (out_val)   *out_val   = desc.value;
        if (out_get)   *out_get   = desc.getter;
        if (out_set)   *out_set   = desc.setter;
    }
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_desc = false;
    return rc;
}

static int xjs_exotic_define_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key, uint32_t present,
                                   XjsVal val, XjsVal getter, XjsVal setter, uint8_t flags, bool throw_err)
{
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || slot->in_exotic_define) return -1;
    if (!exotic_key(vm, slot, key)) return -1;
    if (!slot->exotic_copy.define_own_property) return -1;
    slot->in_exotic_define = true;
    JSAtom atom = xjs_qjs_xjs_key_to_atom(ctx, key);
    if (atom == JS_ATOM_NULL) {
        slot->in_exotic_define = false;
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    int qf = throw_err ? JS_PROP_THROW : 0;
    if (present & 1u) { qf |= JS_PROP_HAS_ENUMERABLE;   if (flags & XJS_PROP_ENUMERABLE)   qf |= JS_PROP_ENUMERABLE; }
    if (present & 2u) { qf |= JS_PROP_HAS_CONFIGURABLE; if (flags & XJS_PROP_CONFIGURABLE) qf |= JS_PROP_CONFIGURABLE; }
    if (present & 4u) { qf |= JS_PROP_HAS_VALUE; }
    if (present & 8u) { qf |= JS_PROP_HAS_WRITABLE;     if (flags & XJS_PROP_WRITABLE)     qf |= JS_PROP_WRITABLE; }
    if (present & 16u) { qf |= JS_PROP_HAS_GET; }
    if (present & 32u) { qf |= JS_PROP_HAS_SET; }
    int rc = slot->exotic_copy.define_own_property(ctx, obj, atom, val, getter, setter, qf);
    JS_FreeAtom(ctx, atom);
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_define = false;
    return rc < 0 ? 0 : (rc ? 1 : 0);
}

static int xjs_exotic_prevent_tramp(XjsVm *vm, void *opaque, XjsVal obj)
{
    (void)vm;
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || !slot->exotic_copy.prevent_extensions || slot->in_exotic_prevent) return -1;
    slot->in_exotic_prevent = true;
    int rc = slot->exotic_copy.prevent_extensions(ctx, obj);
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_prevent = false;
    return rc < 0 ? 0 : (rc ? 1 : 0);
}

static int xjs_exotic_extensible_tramp(XjsVm *vm, void *opaque, XjsVal obj)
{
    (void)vm;
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || !slot->exotic_copy.is_extensible || slot->in_exotic_extensible) return -1;
    slot->in_exotic_extensible = true;
    int rc = slot->exotic_copy.is_extensible(ctx, obj);
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_extensible = false;
    return rc < 0 ? 0 : (rc ? 1 : 0);
}

static int xjs_exotic_has_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key)
{
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || slot->in_exotic_has) return -1;
    if (!exotic_key(vm, slot, key)) return -1;
    slot->in_exotic_has = true;
    JSAtom atom = xjs_qjs_xjs_key_to_atom(ctx, key);
    int res = -1;
    if (atom == JS_ATOM_NULL) {
        JS_ThrowOutOfMemory(ctx);
        res = 0;
    } else if (slot->exotic_copy.has_property) {
        res = slot->exotic_copy.has_property(ctx, obj, atom);
    } else if (slot->exotic_copy.get_own_property) {
        int rc = slot->exotic_copy.get_own_property(ctx, NULL, obj, atom);
        if (rc > 0) res = 1;
        else if (rc < 0) res = 0;
    }
    if (atom != JS_ATOM_NULL) JS_FreeAtom(ctx, atom);
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_has = false;
    return res;
}

static int xjs_exotic_del_tramp(XjsVm *vm, void *opaque, XjsVal obj, XjsVal key)
{
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    if (!ctx || !slot || !slot->has_exotic || !slot->exotic_copy.delete_property || slot->in_exotic_del) return -1;
    if (!exotic_key(vm, slot, key)) return -1;
    slot->in_exotic_del = true;
    JSAtom atom = xjs_qjs_xjs_key_to_atom(ctx, key);
    int res = -1;
    if (atom == JS_ATOM_NULL) {
        JS_ThrowOutOfMemory(ctx);
        res = 0;
    } else {
        res = slot->exotic_copy.delete_property(ctx, obj, atom);
        JS_FreeAtom(ctx, atom);
    }
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_del = false;
    return res;
}

static XjsVal xjs_exotic_keys_ext_tramp(XjsVm *vm, void *opaque, XjsVal obj, bool enum_only, uint8_t sym_mode)
{
    JSContext *ctx = NULL;
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, &ctx);
    XjsVal arr = xjs_new_array(vm);
    if (!ctx || !slot || !slot->has_exotic || !slot->exotic_copy.get_own_property_names || slot->in_exotic_keys) return arr;
    slot->in_exotic_keys = true;
    JSPropertyEnum *tab = NULL;
    uint32_t len = 0;
    if (slot->exotic_copy.get_own_property_names(ctx, &tab, &len, obj) == 0 && tab) {
        for (uint32_t i = 0; i < len; i++) {
            JSAtom a = tab[i].atom;
            bool is_sym = (a > 0 && a < ctx->rt->atoms_len && ctx->rt->atoms[a].is_symbol);
            if (sym_mode == 0 && is_sym) continue;
            if (sym_mode == 2 && !is_sym) continue;
            if (enum_only && !tab[i].is_enumerable) continue;
            xjs_arr_push(vm, arr, xjs_qjs_atom_to_xjs_key(ctx, a));
        }
        JS_FreePropertyEnum(ctx, tab, len);
    }
    slot = xjs_tag_to_slot(opaque, NULL);
    if (slot) slot->in_exotic_keys = false;
    return arr;
}

static XjsVal xjs_exotic_keys_tramp(XjsVm *vm, void *opaque, XjsVal obj)
{
    return xjs_exotic_keys_ext_tramp(vm, opaque, obj, false, 0);
}

static _Thread_local void     *g_fin_ptr = NULL;
static _Thread_local JSClassID g_fin_cid = 0;

static void xjs_class_trace_tramp(void *opaque, void *native_ptr, XjsMarkFn mark_fn, void *mark_ctx)
{
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, NULL);
    if (!slot || !slot->def.gc_mark || !slot->rt) return;
    JSValue sentinel = 0xFFFA0000FFFFFFFFULL;
    JSValue prev_v = g_fin_val;
    void *prev_p = g_fin_ptr;
    JSClassID prev_c = g_fin_cid;
    XjsMarkFn prev_m = g_gc_mark_fn;
    void *prev_mc = g_gc_mark_ctx;
    g_fin_val = sentinel;
    g_fin_ptr = native_ptr;
    g_fin_cid = slot->qjs_class_id;
    g_gc_mark_fn = mark_fn;
    g_gc_mark_ctx = mark_ctx;
    /* A collection may recycle object indices, including host cycles. */
    if (slot->rt->primary_ctx) slot->rt->primary_ctx->local_mask = 0;
    slot->rt->in_gc_cb++;
    slot->def.gc_mark(slot->rt, sentinel, NULL);
    slot->rt->in_gc_cb--;
    g_fin_val = prev_v;
    g_fin_ptr = prev_p;
    g_fin_cid = prev_c;
    g_gc_mark_fn = prev_m;
    g_gc_mark_ctx = prev_mc;
}

static void xjs_class_finalizer_tramp(void *opaque, void *native_ptr)
{
    XjsQjsClassSlot *slot = xjs_tag_to_slot(opaque, NULL);
    if (!slot || !slot->def.finalizer || !slot->rt) return;
    JSValue sentinel = 0xFFFA0000FFFFFFFFULL;
    JSValue prev_v = g_fin_val;
    void *prev_p = g_fin_ptr;
    JSClassID prev_c = g_fin_cid;
    g_fin_val = sentinel;
    g_fin_ptr = native_ptr;
    g_fin_cid = slot->qjs_class_id;
    slot->rt->in_gc_cb++;
    slot->def.finalizer(slot->rt, sentinel);
    slot->rt->in_gc_cb--;
    g_fin_val = prev_v;
    g_fin_ptr = prev_p;
    g_fin_cid = prev_c;
}

uint16_t xjs_qjs_ensure_host_class(JSContext *ctx, JSClassID cid)
{
    if (!ctx || !ctx->rt || !ctx->vm || cid == 0) return 0;
    XjsQjsClassSlot *slot = xjs_qjs_get_class_slot(ctx->rt, cid);
    if (!slot) return 0;
    if (cid >= ctx->host_class_ids_cap) {
        uint32_t ncap = ctx->host_class_ids_cap ? ctx->host_class_ids_cap * 2 : 64;
        while (ncap <= cid) ncap *= 2;
        uint16_t *nh = (uint16_t *)realloc(ctx->host_class_ids, ncap * sizeof(uint16_t));
        if (!nh) return 0;
        memset(nh + ctx->host_class_ids_cap, 0, (ncap - ctx->host_class_ids_cap) * sizeof(uint16_t));
        ctx->host_class_ids = nh;
        ctx->host_class_ids_cap = ncap;
    }
    if (ctx->host_class_ids[cid] == 0) {
        slot->rt = ctx->rt;
        slot->qjs_class_id = cid;
        if (!slot->tag) {
            slot->tag = (XjsQjsClassTag *)malloc(sizeof(XjsQjsClassTag));
            if (!slot->tag) return 0;
            slot->tag->rt = ctx->rt;
            slot->tag->cid = cid;
        }
        uint16_t hid = slot->xjs_host_class_id;
        if (hid == 0) {
            hid = xjs_register_host_class(ctx->vm, slot->tag,
                                          slot->def.gc_mark ? xjs_class_trace_tramp : NULL,
                                          xjs_class_finalizer_tramp);
            if (hid == 0) return 0;
            slot->xjs_host_class_id = hid;
            if (slot->has_exotic && hid != 0) {
                xjs_set_host_class_exotic(ctx->vm, hid,
                                          xjs_exotic_get_tramp, xjs_exotic_set_tramp,
                                          xjs_exotic_has_tramp, xjs_exotic_del_tramp,
                                          xjs_exotic_keys_tramp);
                xjs_set_host_class_exotic_ext(ctx->vm, hid,
                                              xjs_exotic_get_recv_tramp, xjs_exotic_set_ext_tramp,
                                              xjs_exotic_desc_tramp, xjs_exotic_define_tramp,
                                              xjs_exotic_prevent_tramp, xjs_exotic_extensible_tramp,
                                              xjs_exotic_keys_ext_tramp);
                if (slot->index_only_exotic) xjs_host_exotic_indices_only(ctx->vm, hid);
            }
        }
        ctx->host_class_ids[cid] = hid;
    }
    return ctx->host_class_ids[cid];
}

void xjs_qjs_set_index_only_exotic(JSRuntime *rt, JSClassID cid)
{
    XjsQjsClassSlot *slot = xjs_qjs_get_class_slot(rt, cid);
    if (!slot) return;
    slot->index_only_exotic = true;
    for (JSContext *ctx = rt->primary_ctx; ctx; ctx = ctx->next_ctx) {
        if (cid < ctx->host_class_ids_cap && ctx->host_class_ids[cid])
            xjs_host_exotic_indices_only(ctx->vm, ctx->host_class_ids[cid]);
    }
}

int JS_NewClass(JSRuntime *rt, JSClassID class_id, const JSClassDef *class_def)
{
    if (rt) xjs_qjs_tls_rt = rt;
    XjsQjsClassSlot *slot = xjs_qjs_get_class_slot(rt, class_id);
    if (!slot || !class_def) return -1;
    if (rt->primary_ctx) rt->primary_ctx->local_mask = 0;
    slot->registered = true;
    slot->def = *class_def;
    slot->rt = rt;
    slot->qjs_class_id = class_id;
    if (class_def->exotic) {
        slot->exotic_copy = *class_def->exotic;
        slot->has_exotic = true;
    } else {
        slot->has_exotic = false;
    }
    if (rt->primary_ctx && xjs_qjs_ensure_host_class(rt->primary_ctx, class_id) == 0) {
        slot->registered = false;
        return -1;
    }
    return 0;
}

int JS_IsRegisteredClass(JSRuntime *rt, JSClassID class_id)
{
    if (!rt || class_id == 0 || class_id >= rt->classes_cap) return 0;
    return rt->classes[class_id].registered ? 1 : 0;
}

void JS_SetClassProto(JSContext *ctx, JSClassID class_id, JSValue obj)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || class_id == 0 || class_id > UINT16_MAX) return;
    if (class_id >= ctx->class_protos_cap) {
        uint32_t ncap = ctx->class_protos_cap ? ctx->class_protos_cap * 2 : 64;
        while (ncap <= class_id) ncap *= 2;
        JSValue *np = (JSValue *)realloc(ctx->class_protos, ncap * sizeof(JSValue));
        if (!np) return;
        for (uint32_t i = ctx->class_protos_cap; i < ncap; i++) np[i] = JS_NULL;
        ctx->class_protos = np;
        ctx->class_protos_cap = ncap;
    }
    ctx->class_protos[class_id] = obj;
    xjs_qjs_consume_host(ctx, obj);
}

JSValue JS_GetClassProto(JSContext *ctx, JSClassID class_id)
{
    xjs_qjs_set_active(ctx);
    if (!ctx || class_id == 0 || class_id >= ctx->class_protos_cap) return JS_NULL;
    JSValue p = ctx->class_protos[class_id];
    xjs_pin(ctx->vm, p);
    return p;
}

JSClassID JS_GetClassID(JSValueConst v)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_object(v)) return JS_INVALID_CLASS_ID;
    uint16_t hid = xjs_obj_get_class_id(ctx->vm, v);
    if (hid == 0) return JS_INVALID_CLASS_ID;
    for (uint32_t i = 1; i < ctx->host_class_ids_cap; i++) {
        if (ctx->host_class_ids[i] == hid) return i;
    }
    return JS_INVALID_CLASS_ID;
}

int JS_SetOpaque(JSValue obj, void *opaque)
{
    if (__builtin_expect(obj == UINT64_C(0xFFFA0000FFFFFFFF), 0) && g_fin_val != 0) {
        g_fin_ptr = opaque;
        return 0;
    }
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_object(obj)) return -1;
    uint16_t hid = xjs_obj_get_class_id(ctx->vm, obj);
    xjs_obj_set_native(ctx->vm, obj, hid, opaque);
    return 0;
}

void *JS_GetOpaque(JSValueConst obj, JSClassID class_id)
{
    if (__builtin_expect(obj == UINT64_C(0xFFFA0000FFFFFFFF), 0) && g_fin_val != 0) {
        if (class_id == 0 || class_id == g_fin_cid) return g_fin_ptr;
        return NULL;
    }
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || (obj & XJS_QJS_TAG_MASK) != XJS_QJS_TAG_OBJ) return NULL;
    if (class_id == 0) return xjs_get_native_ptr(ctx->vm, obj, 0);
    uint16_t hid = (class_id < ctx->host_class_ids_cap) ? ctx->host_class_ids[class_id] : 0;
    if (hid == 0) return NULL;
    return xjs_get_native_ptr(ctx->vm, obj, hid);
}

void *JS_GetOpaque2(JSContext *ctx, JSValueConst obj, JSClassID class_id)
{
    if (__builtin_expect(obj == UINT64_C(0xFFFA0000FFFFFFFF), 0) && g_fin_val != 0) {
        if (class_id == 0 || class_id == g_fin_cid) return g_fin_ptr;
    } else if (ctx && ctx->vm && (obj & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_OBJ) {
        void *fast_p = NULL;
        if (class_id == 0) {
            fast_p = xjs_get_native_ptr(ctx->vm, obj, 0);
        } else if (class_id < ctx->host_class_ids_cap && ctx->host_class_ids[class_id] != 0) {
            fast_p = xjs_get_native_ptr(ctx->vm, obj, ctx->host_class_ids[class_id]);
        }
        if (__builtin_expect(fast_p != NULL, 1)) return fast_p;
    }
    xjs_qjs_borrow(ctx);
    void *p = JS_GetOpaque(obj, class_id);
    if (!p) {
        const char *exp = (ctx && ctx->rt && class_id < ctx->rt->classes_cap && ctx->rt->classes[class_id].def.class_name)
            ? ctx->rt->classes[class_id].def.class_name : "?";
        JSClassID got_cid = JS_GetClassID(obj);
        const char *got = (ctx && ctx->rt && got_cid != JS_INVALID_CLASS_ID && got_cid < ctx->rt->classes_cap && ctx->rt->classes[got_cid].def.class_name)
            ? ctx->rt->classes[got_cid].def.class_name
            : (JS_IsUndefined(obj) ? "undefined" : JS_IsNull(obj) ? "null" : JS_IsObject(obj) ? "Object" : "non-object");
        JS_ThrowTypeError(ctx, "invalid receiver (expected %s, got %s)", exp, got);
    }
    return p;
}

/* ─── Objects & Properties ──────────────────────────────────────────────── */

JSValue JS_GetGlobalObject(JSContext *ctx)
{
    xjs_qjs_borrow(ctx);
    if (!ctx || !ctx->vm) return JS_UNDEFINED;
    JSValue g = xjs_global_object(ctx->vm);
    xjs_qjs_own_host(ctx, g);
    return g;
}

JSValue JS_NewObjectProtoClass(JSContext *ctx, JSValueConst proto, JSClassID class_id)
{
    xjs_qjs_borrow(ctx);
    xjs_qjs_publish(ctx, proto);
    if (!ctx || !ctx->vm) return JS_EXCEPTION;
    JSValue obj = xjs_new_object_proto(ctx->vm, proto);
    if (!xjs_is_object(obj)) return JS_ThrowOutOfMemory(ctx);
    if (class_id > 0) {
        uint16_t hid = xjs_qjs_ensure_host_class(ctx, class_id);
        if (!hid) return JS_ThrowOutOfMemory(ctx);
        xjs_obj_set_native(ctx->vm, obj, hid, NULL);
        XjsQjsClassSlot *slot = xjs_qjs_get_class_slot(ctx->rt, class_id);
        if (slot && slot->has_exotic)
            xjs_obj_set_special(ctx->vm, obj, XJS_OBJ_EXOTIC, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED, 0.0);
        xjs_pin(ctx->vm, obj);
        XjsStats stats;
        xjs_stats(ctx->vm, &stats);
        if (stats.oom_triggered) return JS_ThrowOutOfMemory(ctx);
        if (slot && !slot->has_exotic && !slot->def.call && slot->def.finalizer && slot->def.gc_mark &&
            slot->tag && !g_fin_val && ctx == ctx->rt->primary_ctx && !ctx->next_ctx) {
            unsigned i = (unsigned)obj & 63;
            ctx->local_mask |= UINT64_C(1) << i;
            ctx->local_slot[i] = (uint32_t)obj;
        }
    } else {
        xjs_qjs_own_host(ctx, obj);
    }
    return obj;
}

JSValue JS_NewObjectClass(JSContext *ctx, int class_id)
{
    xjs_qjs_borrow(ctx);
    JSValue proto = (class_id > 0 && (uint32_t)class_id < ctx->class_protos_cap)
        ? ctx->class_protos[class_id] : xjs_class_get_proto(ctx->vm, xjs_get_global(ctx->vm, "Object"));
    return JS_NewObjectProtoClass(ctx, proto, (JSClassID)class_id);
}

JSValue JS_NewObjectProto(JSContext *ctx, JSValueConst proto)
{
    xjs_qjs_set_active(ctx);
    return JS_NewObjectProtoClass(ctx, proto, 0);
}

JSValue JS_NewObject(JSContext *ctx)
{
    xjs_qjs_set_active(ctx);
    JSValue obj = xjs_new_object(ctx->vm);
    if (!xjs_is_object(obj)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, obj);
    return obj;
}

JSValue JS_NewArray(JSContext *ctx)
{
    xjs_qjs_set_active(ctx);
    JSValue arr = xjs_new_array(ctx->vm);
    if (!xjs_is_array(arr)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, arr);
    return arr;
}

JSValue JS_GetPropertyInternal(JSContext *ctx, JSValueConst obj, JSAtom prop,
                               JSValueConst receiver, JS_BOOL throw_ref_error)
{
    (void)throw_ref_error;
    XjsVal v;
    if (ctx && ctx->vm && ctx->rt && prop > 0 && prop < ctx->rt->atoms_len && !ctx->rt->atoms[prop].is_symbol &&
        obj == receiver) {
        xjs_qjs_borrow(ctx);
        if (xjs_obj_try_get_data(ctx->vm, obj, ctx->rt->atoms[prop].str, ctx->rt->atoms[prop].len, &v)) {
            xjs_qjs_own_host(ctx, v);
            return v;
        }
    }
    xjs_qjs_set_active(ctx);
    if (ctx && ctx->rt && prop > 0 && prop < ctx->rt->atoms_len && !ctx->rt->atoms[prop].is_symbol) {
        v = xjs_obj_get(ctx->vm, obj, ctx->rt->atoms[prop].str);
    } else {
        XjsVal k = xjs_qjs_atom_to_xjs_key(ctx, prop);
        v = xjs_obj_get_val(ctx->vm, obj, k);
    }
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, v);
    return v;
}

JSValue JS_GetPropertyStr(JSContext *ctx, JSValueConst this_obj, const char *prop)
{
    XjsVal v;
    const char *k = prop ? prop : "";
    if (ctx && ctx->vm) {
        xjs_qjs_borrow(ctx);
        if (xjs_obj_try_get_data(ctx->vm, this_obj, k, strlen(k), &v)) {
            xjs_qjs_own_host(ctx, v);
            return v;
        }
    }
    xjs_qjs_set_active(ctx);
    v = xjs_obj_get(ctx->vm, this_obj, k);
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, v);
    return v;
}

JSValue JS_GetPropertyUint32(JSContext *ctx, JSValueConst this_obj, uint32_t idx)
{
    XjsVal v;
    if (ctx && ctx->vm) {
        xjs_qjs_borrow(ctx);
        if (xjs_arr_try_get_elem(ctx->vm, this_obj, idx, &v)) {
            xjs_qjs_own_host(ctx, v);
            return v;
        }
    }
    xjs_qjs_set_active(ctx);
    v = xjs_obj_get_val(ctx->vm, this_obj, xjs_i32((int32_t)idx));
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, v);
    return v;
}

int JS_SetPropertyInternal(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                           JSValue val, JSValueConst receiver, int flags)
{
    (void)receiver; (void)flags;
    xjs_qjs_set_active(ctx);
    if (JS_IsException(val)) return -1;
    bool ok;
    if (ctx && ctx->rt && prop > 0 && prop < ctx->rt->atoms_len && !ctx->rt->atoms[prop].is_symbol) {
        ok = xjs_obj_set(ctx->vm, this_obj, ctx->rt->atoms[prop].str, val);
    } else {
        XjsVal k = xjs_qjs_atom_to_xjs_key(ctx, prop);
        ok = xjs_obj_set_val(ctx->vm, this_obj, k, val);
    }
    xjs_qjs_consume_host(ctx, val);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    return xjs_has_exception(ctx->vm) ? -1 : (ok ? 1 : 0);
}

int JS_SetPropertyStr(JSContext *ctx, JSValueConst this_obj, const char *prop, JSValue val)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsException(val)) return -1;
    bool ok = xjs_obj_set(ctx->vm, this_obj, prop ? prop : "", val);
    xjs_qjs_consume_host(ctx, val);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    return xjs_has_exception(ctx->vm) ? -1 : (ok ? 1 : 0);
}

int JS_SetPropertyUint32(JSContext *ctx, JSValueConst this_obj, uint32_t idx, JSValue val)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsException(val)) return -1;
    bool ok = xjs_obj_set_val(ctx->vm, this_obj, xjs_i32((int32_t)idx), val);
    xjs_qjs_consume_host(ctx, val);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    return xjs_has_exception(ctx->vm) ? -1 : (ok ? 1 : 0);
}

int JS_HasProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop)
{
    xjs_qjs_set_active(ctx);
    return xjs_obj_has(ctx->vm, this_obj, xjs_qjs_atom_to_xjs_key(ctx, prop)) ? 1 : 0;
}

int JS_DeleteProperty(JSContext *ctx, JSValueConst obj, JSAtom prop, int flags)
{
    xjs_qjs_set_active(ctx);
    XjsVal k = xjs_qjs_atom_to_xjs_key(ctx, prop);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    JSClassID cid = (flags & JS_PROP_NO_EXOTIC) ? JS_GetClassID(obj) : 0;
    XjsQjsClassSlot *slot = cid ? xjs_qjs_get_class_slot(ctx->rt, cid) : NULL;
    bool prev_no_del = slot ? slot->in_exotic_del : false;
    if (slot) slot->in_exotic_del = true;
    bool ok = xjs_obj_delete(ctx->vm, obj, k);
    if (slot) slot->in_exotic_del = prev_no_del;
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (xjs_has_exception(ctx->vm)) return -1;
    if (!ok && (flags & JS_PROP_THROW)) {
        JS_ThrowTypeError(ctx, "Cannot delete property");
        return -1;
    }
    return ok ? 1 : 0;
}

int JS_SetPrototype(JSContext *ctx, JSValueConst obj, JSValueConst proto_val)
{
    xjs_qjs_set_active(ctx);
    bool ok = xjs_set_proto(ctx->vm, obj, proto_val);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    return xjs_has_exception(ctx->vm) ? -1 : (ok ? 1 : 0);
}

JSValue JS_GetPrototype(JSContext *ctx, JSValueConst val)
{
    xjs_qjs_set_active(ctx);
    JSValue p = xjs_get_proto(ctx->vm, val);
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
    xjs_qjs_own_host(ctx, p);
#endif
    return p;
}

int JS_IsExtensible(JSContext *ctx, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    bool ok = xjs_obj_is_extensible(ctx->vm, obj);
    return xjs_has_exception(ctx->vm) ? -1 : (ok ? 1 : 0);
}

int JS_PreventExtensions(JSContext *ctx, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    bool ok = xjs_reflect_prevent(ctx->vm, obj);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    return xjs_has_exception(ctx->vm) ? -1 : (ok ? 1 : 0);
}

static bool xjs_qjs_vm_oom(JSContext *ctx)
{
    if (!ctx || !ctx->vm) return true;
    XjsStats st;
    xjs_stats(ctx->vm, &st);
    return st.oom_triggered;
}

int JS_GetOwnPropertyNames(JSContext *ctx, JSPropertyEnum **ptab, uint32_t *plen,
                           JSValueConst obj, int flags)
{
    xjs_qjs_set_active(ctx);
    if (ptab) *ptab = NULL;
    if (plen) *plen = 0;
    uint8_t inc_non_enum = (flags & JS_GPN_ENUM_ONLY) ? 0 : 1;
    uint8_t sym_mode = 0;
    if ((flags & JS_GPN_STRING_MASK) && (flags & JS_GPN_SYMBOL_MASK)) sym_mode = 1;
    else if (flags & JS_GPN_SYMBOL_MASK) sym_mode = 2;
    else sym_mode = 0;
    XjsVal keys = xjs_obj_own_keys(ctx->vm, obj, inc_non_enum, sym_mode);
    if (xjs_has_exception(ctx->vm)) return -1;
    if (!xjs_is_array(keys) || xjs_qjs_vm_oom(ctx)) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    uint32_t n = xjs_arr_len(ctx->vm, keys);
    JSPropertyEnum *tab = n ? (JSPropertyEnum *)js_malloc(ctx, n * sizeof(JSPropertyEnum)) : NULL;
    if (n && !tab) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    for (uint32_t i = 0; i < n; i++) {
        tab[i].atom = xjs_qjs_xjs_key_to_atom(ctx, xjs_arr_get(ctx->vm, keys, i));
        if (tab[i].atom == JS_ATOM_NULL) {
            for (uint32_t j = 0; j < i; j++) JS_FreeAtom(ctx, tab[j].atom);
            js_free(ctx, tab);
            JS_ThrowOutOfMemory(ctx);
            return -1;
        }
        tab[i].is_enumerable = 1;
    }
    if (ptab) *ptab = tab;
    if (plen) *plen = n;
    return 0;
}

void JS_FreePropertyEnum(JSContext *ctx, JSPropertyEnum *tab, uint32_t len)
{
    if (!tab) return;
    for (uint32_t i = 0; i < len; i++) JS_FreeAtom(ctx, tab[i].atom);
    js_free(ctx, tab);
}

int JS_GetOwnProperty(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    xjs_qjs_set_active(ctx);
    uint8_t xf = 0;
    XjsVal v = JS_UNDEFINED, g = JS_UNDEFINED, s = JS_UNDEFINED;
    XjsVal k = xjs_qjs_atom_to_xjs_key(ctx, prop);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (!xjs_obj_get_desc(ctx->vm, obj, k, &xf, &v, &g, &s))
        return xjs_has_exception(ctx->vm) ? -1 : 0;
    if (desc) {
        int qf = 0;
        if (xf & XJS_PROP_CONFIGURABLE) qf |= JS_PROP_CONFIGURABLE;
        if (xf & XJS_PROP_WRITABLE)     qf |= JS_PROP_WRITABLE;
        if (xf & XJS_PROP_ENUMERABLE)   qf |= JS_PROP_ENUMERABLE;
        if (xf & XJS_PROP_ACCESSOR)     qf |= JS_PROP_GETSET;
        desc->flags = qf;
        desc->value = v;
        desc->getter = g;
        desc->setter = s;
        xjs_qjs_own_host(ctx, v);
        xjs_qjs_own_host(ctx, g);
        xjs_qjs_own_host(ctx, s);
    }
    return 1;
}

static uint8_t qjs_flags_to_xjs(int qf)
{
    uint8_t xf = 0;
    if (qf & JS_PROP_WRITABLE)     xf |= XJS_PROP_WRITABLE;
    if (qf & JS_PROP_ENUMERABLE)   xf |= XJS_PROP_ENUMERABLE;
    if (qf & JS_PROP_CONFIGURABLE) xf |= XJS_PROP_CONFIGURABLE;
    if ((qf & JS_PROP_GETSET) || (qf & (JS_PROP_HAS_GET | JS_PROP_HAS_SET))) xf |= XJS_PROP_ACCESSOR;
    return xf;
}

int JS_DefineProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                      JSValueConst val, JSValueConst getter, JSValueConst setter, int flags)
{
    xjs_qjs_set_active(ctx);
    XjsVal k = xjs_qjs_atom_to_xjs_key(ctx, prop);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    JSClassID cid = (flags & JS_PROP_NO_EXOTIC) ? JS_GetClassID(this_obj) : 0;
    XjsQjsClassSlot *slot = cid ? xjs_qjs_get_class_slot(ctx->rt, cid) : NULL;
    bool prev_no_ex = slot ? slot->in_exotic_define : false;
    bool prev_no_desc = slot ? slot->in_exotic_desc : false;
    if (slot) { slot->in_exotic_define = true; slot->in_exotic_desc = true; }
    uint8_t cur_f = 0;
    XjsVal cur_v = JS_UNDEFINED, cur_g = JS_UNDEFINED, cur_s = JS_UNDEFINED;
    bool ex = xjs_obj_get_desc(ctx->vm, this_obj, k, &cur_f, &cur_v, &cur_g, &cur_s);
    uint8_t xf = ex ? cur_f : 0;
    XjsVal fv = ex ? cur_v : JS_UNDEFINED, fg = ex ? cur_g : JS_UNDEFINED, fs = ex ? cur_s : JS_UNDEFINED;
    if (flags & (JS_PROP_HAS_GET | JS_PROP_HAS_SET)) {
        xf |= XJS_PROP_ACCESSOR;
        xf &= (uint8_t)~XJS_PROP_WRITABLE;
        if (flags & JS_PROP_HAS_GET) fg = getter;
        if (flags & JS_PROP_HAS_SET) fs = setter;
    } else if (flags & (JS_PROP_HAS_VALUE | JS_PROP_HAS_WRITABLE)) {
        xf &= (uint8_t)~XJS_PROP_ACCESSOR;
        if (flags & JS_PROP_HAS_VALUE) fv = val;
        if (flags & JS_PROP_HAS_WRITABLE) {
            if (flags & JS_PROP_WRITABLE) xf |= XJS_PROP_WRITABLE;
            else xf &= (uint8_t)~XJS_PROP_WRITABLE;
        }
    }
    if (flags & JS_PROP_HAS_ENUMERABLE) {
        if (flags & JS_PROP_ENUMERABLE) xf |= XJS_PROP_ENUMERABLE;
        else xf &= (uint8_t)~XJS_PROP_ENUMERABLE;
    }
    if (flags & JS_PROP_HAS_CONFIGURABLE) {
        if (flags & JS_PROP_CONFIGURABLE) xf |= XJS_PROP_CONFIGURABLE;
        else xf &= (uint8_t)~XJS_PROP_CONFIGURABLE;
    }
    bool ok = xjs_obj_define_prop(ctx->vm, this_obj, k, xf, fv, fg, fs);
    if (slot) { slot->in_exotic_define = prev_no_ex; slot->in_exotic_desc = prev_no_desc; }
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (xjs_has_exception(ctx->vm)) return -1;
    if (!ok && (flags & JS_PROP_THROW)) {
        JS_ThrowTypeError(ctx, "Cannot redefine property");
        return -1;
    }
    return ok ? 1 : 0;
}

int JS_DefinePropertyValue(JSContext *ctx, JSValueConst this_obj, JSAtom prop, JSValue val, int flags)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsException(val)) return -1;
    int def_flags = (flags & (JS_PROP_C_W_E | JS_PROP_THROW | JS_PROP_NO_EXOTIC)) |
                    JS_PROP_HAS_VALUE | JS_PROP_HAS_WRITABLE | JS_PROP_HAS_ENUMERABLE | JS_PROP_HAS_CONFIGURABLE;
    int rc = JS_DefineProperty(ctx, this_obj, prop, val, JS_UNDEFINED, JS_UNDEFINED, def_flags);
    xjs_qjs_consume_host(ctx, val);
    return rc;
}

int JS_DefinePropertyValueUint32(JSContext *ctx, JSValueConst this_obj, uint32_t idx, JSValue val, int flags)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsException(val)) return -1;
    XjsVal idx_key = idx <= (uint32_t)INT32_MAX ? xjs_i32((int32_t)idx) : xjs_f64((double)idx);
    bool ok = (xjs_is_array(this_obj) && (flags & JS_PROP_C_W_E) == JS_PROP_C_W_E &&
               !(flags & JS_PROP_NO_EXOTIC) && xjs_obj_is_extensible(ctx->vm, this_obj))
        ? xjs_arr_set(ctx->vm, this_obj, idx, val)
        : xjs_obj_define_prop(ctx->vm, this_obj, idx_key,
                              qjs_flags_to_xjs(flags), val, JS_UNDEFINED, JS_UNDEFINED);
    xjs_qjs_consume_host(ctx, val);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (xjs_has_exception(ctx->vm)) return -1;
    if (!ok && (flags & JS_PROP_THROW)) {
        JS_ThrowTypeError(ctx, "Cannot define indexed property");
        return -1;
    }
    return ok ? 1 : 0;
}

int JS_DefinePropertyValueStr(JSContext *ctx, JSValueConst this_obj, const char *prop, JSValue val, int flags)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsException(val)) return -1;
    XjsVal k = xjs_qjs_name_to_xjs_key(ctx, prop);
    if (xjs_qjs_vm_oom(ctx)) { xjs_qjs_consume_host(ctx, val); JS_ThrowOutOfMemory(ctx); return -1; }
    bool ok = xjs_obj_define_prop(ctx->vm, this_obj, k,
                                  qjs_flags_to_xjs(flags), val, JS_UNDEFINED, JS_UNDEFINED);
    xjs_qjs_consume_host(ctx, val);
    if (xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (xjs_has_exception(ctx->vm)) return -1;
    if (!ok && (flags & JS_PROP_THROW)) {
        JS_ThrowTypeError(ctx, "Cannot define property");
        return -1;
    }
    return ok ? 1 : 0;
}

int JS_DefinePropertyGetSet(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                            JSValue getter, JSValue setter, int flags)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsException(getter) || JS_IsException(setter)) {
        if (!JS_IsException(getter)) xjs_qjs_consume_host(ctx, getter);
        if (!JS_IsException(setter)) xjs_qjs_consume_host(ctx, setter);
        return -1;
    }
    int def_flags = (flags & (JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE | JS_PROP_THROW | JS_PROP_NO_EXOTIC)) |
                    JS_PROP_HAS_GET | JS_PROP_HAS_SET | JS_PROP_HAS_ENUMERABLE | JS_PROP_HAS_CONFIGURABLE;
    int rc = JS_DefineProperty(ctx, this_obj, prop, JS_UNDEFINED, getter, setter, def_flags);
    xjs_qjs_consume_host(ctx, getter);
    xjs_qjs_consume_host(ctx, setter);
    return rc;
}

/* ─── C Function Trampolines & Property Lists ───────────────────────────── */

static XjsVal xjs_cfunc_tramp(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv)
{
    (void)vm;
    XjsQjsCFuncData *c = (XjsQjsCFuncData *)ud;
    JSContext *ctx = c->ctx;
    JSContext *prev = xjs_qjs_tls_ctx;
    if (__builtin_expect(prev != ctx, 0)) xjs_qjs_tls_ctx = ctx;
    JSValue prev_dup = ctx->fast_dup_cand;
    uint32_t prev_cnt = ctx->fast_dup_cnt;
    ctx->fast_dup_cand = this_v;
    ctx->fast_dup_cnt = 0;
    XjsVal padded_argv[32];
    const XjsVal *call_argv = argv;
    if (__builtin_expect(c->length > argc && c->length <= 32, 0)) {
        for (int i = 0; i < argc; i++) padded_argv[i] = argv[i];
        for (int i = argc; i < c->length; i++) padded_argv[i] = JS_UNDEFINED;
        call_argv = padded_argv;
    }
    JSValue res = JS_UNDEFINED;
    if (__builtin_expect(c->data_fn != NULL, 0)) {
        res = c->data_fn(ctx, this_v, argc, (JSValueConst *)call_argv, c->magic, c->data);
    } else {
        switch (c->cproto) {
            case JS_CFUNC_generic:
                res = c->fn.generic(ctx, this_v, argc, (JSValueConst *)call_argv);
                break;
            case JS_CFUNC_constructor: {
                XjsVal nt = xjs_get_new_target(ctx->vm);
                if (xjs_is_undefined(nt)) res = JS_ThrowTypeError(ctx, "must be called with new");
                else { ctx->fast_dup_cand = nt; res = c->fn.generic(ctx, nt, argc, (JSValueConst *)call_argv); }
                break;
            }
            case JS_CFUNC_constructor_or_func: {
                XjsVal nt = xjs_get_new_target(ctx->vm);
                XjsVal arg_this = !xjs_is_undefined(nt) ? nt : JS_UNDEFINED;
                ctx->fast_dup_cand = arg_this;
                res = c->fn.generic(ctx, arg_this, argc, (JSValueConst *)call_argv);
                break;
            }
            case JS_CFUNC_generic_magic:
                res = c->fn.generic_magic(ctx, this_v, argc, (JSValueConst *)call_argv, c->magic);
                break;
            case JS_CFUNC_constructor_magic: {
                XjsVal nt = xjs_get_new_target(ctx->vm);
                if (xjs_is_undefined(nt)) res = JS_ThrowTypeError(ctx, "must be called with new");
                else { ctx->fast_dup_cand = nt; res = c->fn.generic_magic(ctx, nt, argc, (JSValueConst *)call_argv, c->magic); }
                break;
            }
            case JS_CFUNC_constructor_or_func_magic: {
                XjsVal nt = xjs_get_new_target(ctx->vm);
                XjsVal arg_this = !xjs_is_undefined(nt) ? nt : JS_UNDEFINED;
                ctx->fast_dup_cand = arg_this;
                res = c->fn.generic_magic(ctx, arg_this, argc, (JSValueConst *)call_argv, c->magic);
                break;
            }
            case JS_CFUNC_getter:
                res = c->fn.getter(ctx, this_v);
                break;
            case JS_CFUNC_setter:
                res = c->fn.setter(ctx, this_v, argc > 0 ? argv[0] : JS_UNDEFINED);
                break;
            case JS_CFUNC_getter_magic:
                res = c->fn.getter_magic(ctx, this_v, c->magic);
                break;
            case JS_CFUNC_setter_magic:
                res = c->fn.setter_magic(ctx, this_v, argc > 0 ? argv[0] : JS_UNDEFINED, c->magic);
                break;
            default:
                break;
        }
    }
    xjs_qjs_flush_latin1(ctx);
    uint32_t pending_dup = ctx->fast_dup_cnt;
    JSValue cand = ctx->fast_dup_cand;
    ctx->fast_dup_cand = prev_dup;
    ctx->fast_dup_cnt = prev_cnt;
    if (__builtin_expect(xjs_qjs_tls_ctx != prev, 0)) xjs_qjs_borrow(prev);
    if (__builtin_expect(JS_IsException(res), 0)) {
        if (pending_dup && ctx->vm) xjs_pin(ctx->vm, cand);
        if (!xjs_has_exception(ctx->vm)) xjs_throw(ctx->vm, xjs_new_error(ctx->vm, 0, "native exception"));
        return JS_UNDEFINED;
    }
    if (pending_dup) {
        if (res == cand && xjs_qjs_needs_pin(ctx, res)) {
            xjs_qjs_publish(ctx, res);
            return res;
        }
        if (ctx->vm) xjs_pin(ctx->vm, cand);
    }
    xjs_qjs_consume_host(ctx, res);
    return res;
}

static XjsQjsCFuncData *alloc_cfunc_rec(JSContext *ctx)
{
    XjsQjsCFuncData *c = (XjsQjsCFuncData *)calloc(1, sizeof(XjsQjsCFuncData));
    if (!c) return NULL;
    c->ctx = ctx;
    c->next = ctx->cfuncs_head;
    ctx->cfuncs_head = c;
    return c;
}

JSValue JS_NewCFunction2(JSContext *ctx, JSCFunction *func, const char *name,
                         int length, JSCFunctionEnum cproto, int magic)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCFuncData *c = alloc_cfunc_rec(ctx);
    if (!c) return JS_ThrowOutOfMemory(ctx);
    c->cproto = cproto;
    c->magic = magic;
    c->length = length;
    c->fn.generic = func;
    bool is_ctor = (cproto == JS_CFUNC_constructor || cproto == JS_CFUNC_constructor_magic ||
                    cproto == JS_CFUNC_constructor_or_func || cproto == JS_CFUNC_constructor_or_func_magic);
    XjsVal fv = is_ctor
        ? xjs_new_native_ctor(ctx->vm, xjs_cfunc_tramp, c, name ? name : "")
        : xjs_new_native_function(ctx->vm, xjs_cfunc_tramp, c);
    if (JS_IsUndefined(fv) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (length >= 0 && length <= UINT8_MAX) {
        fv = xjs_native_info(ctx->vm, fv, name, (uint8_t)length);
        return xjs_qjs_vm_oom(ctx) ? JS_ThrowOutOfMemory(ctx) : fv;
    }
    if (name && !is_ctor) {
        xjs_obj_define_prop(ctx->vm, fv, xjs_string(ctx->vm, "name", 4), XJS_PROP_CONFIGURABLE,
                            xjs_string(ctx->vm, name, strlen(name)), JS_UNDEFINED, JS_UNDEFINED);
    }
    xjs_obj_define_prop(ctx->vm, fv, xjs_string(ctx->vm, "length", 6), XJS_PROP_CONFIGURABLE,
                        xjs_i32(length), JS_UNDEFINED, JS_UNDEFINED);
    return xjs_qjs_vm_oom(ctx) ? JS_ThrowOutOfMemory(ctx) : fv;
}

JSValue JS_NewCFunctionData(JSContext *ctx, JSCFunctionData *func,
                            int length, int magic, int data_len, JSValueConst *data)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCFuncData *c = alloc_cfunc_rec(ctx);
    if (!c) return JS_ThrowOutOfMemory(ctx);
    c->data_fn = func;
    c->magic = magic;
    c->length = length;
    c->data_len = data_len;
    if (data_len > 0 && data) {
        c->data = (JSValue *)malloc((size_t)data_len * sizeof(JSValue));
        if (!c->data) { c->data_len = 0; return JS_ThrowOutOfMemory(ctx); }
        for (int i = 0; i < data_len; i++) {
            c->data[i] = data[i];
            xjs_pin(ctx->vm, data[i]);
            if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        }
    }
    XjsVal fv = xjs_new_native_function(ctx->vm, xjs_cfunc_tramp, c);
    if (JS_IsUndefined(fv) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (length >= 0 && length <= UINT8_MAX) {
        fv = xjs_native_info(ctx->vm, fv, "", (uint8_t)length);
        return xjs_qjs_vm_oom(ctx) ? JS_ThrowOutOfMemory(ctx) : fv;
    }
    xjs_obj_define_prop(ctx->vm, fv, xjs_string(ctx->vm, "length", 6), XJS_PROP_CONFIGURABLE,
                        xjs_i32(length), JS_UNDEFINED, JS_UNDEFINED);
    return xjs_qjs_vm_oom(ctx) ? JS_ThrowOutOfMemory(ctx) : fv;
}

int JS_SetConstructor(JSContext *ctx, JSValueConst func_obj, JSValueConst proto)
{
    xjs_qjs_set_active(ctx);
    xjs_class_set_proto(ctx->vm, func_obj, proto);
    bool ok1 = xjs_obj_define_prop(ctx->vm, func_obj, xjs_intern_key(ctx->vm, "prototype", 9), 0, proto, JS_UNDEFINED, JS_UNDEFINED);
    bool ok2 = ok1 && xjs_obj_define_prop(ctx->vm, proto, xjs_intern_key(ctx->vm, "constructor", 11),
                                          XJS_PROP_WRITABLE | XJS_PROP_CONFIGURABLE, func_obj, JS_UNDEFINED, JS_UNDEFINED);
    if (!ok2 || xjs_qjs_vm_oom(ctx)) {
        if (!xjs_has_exception(ctx->vm)) JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    return 0;
}

int JS_SetPropertyFunctionList(JSContext *ctx, JSValueConst obj,
                               const JSCFunctionListEntry *tab, int len)
{
    xjs_qjs_set_active(ctx);
    for (int i = 0; i < len; i++) {
        const JSCFunctionListEntry *e = &tab[i];
        XjsVal key = xjs_qjs_name_to_xjs_key(ctx, e->name);
        if (JS_IsUndefined(key) || xjs_qjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); return -1; }
        uint8_t xf = qjs_flags_to_xjs(e->prop_flags);
        bool ok = true;
        switch (e->def_type) {
            case JS_DEF_CFUNC: {
                JSValue fv = JS_NewCFunction2(ctx, e->u.func.cfunc.generic, e->name,
                                              e->u.func.length, (JSCFunctionEnum)e->u.func.cproto, e->magic);
                if (JS_IsException(fv)) return -1;
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, fv, JS_UNDEFINED, JS_UNDEFINED);
                break;
            }
            case JS_DEF_CGETSET:
            case JS_DEF_CGETSET_MAGIC: {
                bool is_m = (e->def_type == JS_DEF_CGETSET_MAGIC);
                JSValue g = JS_UNDEFINED, s = JS_UNDEFINED;
                if (e->u.getset.get.generic) {
                    g = JS_NewCFunction2(ctx, e->u.getset.get.generic, e->name, 0,
                                         is_m ? JS_CFUNC_getter_magic : JS_CFUNC_getter, e->magic);
                    if (JS_IsException(g)) return -1;
                }
                if (e->u.getset.set.generic) {
                    s = JS_NewCFunction2(ctx, e->u.getset.set.generic, e->name, 1,
                                         is_m ? JS_CFUNC_setter_magic : JS_CFUNC_setter, e->magic);
                    if (JS_IsException(s)) return -1;
                }
                ok = xjs_obj_define_prop(ctx->vm, obj, key, (xf | XJS_PROP_ACCESSOR) & (uint8_t)~XJS_PROP_WRITABLE,
                                         JS_UNDEFINED, g, s);
                break;
            }
            case JS_DEF_PROP_STRING: {
                JSValue sv = JS_NewString(ctx, e->u.str);
                if (JS_IsException(sv) || xjs_qjs_vm_oom(ctx)) {
                    if (!JS_IsException(sv)) xjs_qjs_consume_host(ctx, sv);
                    JS_ThrowOutOfMemory(ctx);
                    return -1;
                }
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, sv, JS_UNDEFINED, JS_UNDEFINED);
                xjs_qjs_consume_host(ctx, sv);
                break;
            }
            case JS_DEF_PROP_INT32:
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, JS_NewInt32(ctx, e->u.i32), JS_UNDEFINED, JS_UNDEFINED);
                break;
            case JS_DEF_PROP_INT64:
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, JS_NewInt64(ctx, e->u.i64), JS_UNDEFINED, JS_UNDEFINED);
                break;
            case JS_DEF_PROP_DOUBLE:
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, JS_NewFloat64(ctx, e->u.f64), JS_UNDEFINED, JS_UNDEFINED);
                break;
            case JS_DEF_PROP_BOOL:
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, JS_NewBool(ctx, e->u.i32), JS_UNDEFINED, JS_UNDEFINED);
                break;
            case JS_DEF_PROP_UNDEFINED:
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED);
                break;
            case JS_DEF_OBJECT: {
                JSValue sub = JS_NewObject(ctx);
                if (JS_IsException(sub)) return -1;
                if (JS_SetPropertyFunctionList(ctx, sub, e->u.prop_list.tab, e->u.prop_list.len) < 0) {
                    xjs_qjs_consume_host(ctx, sub);
                    return -1;
                }
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, sub, JS_UNDEFINED, JS_UNDEFINED);
                xjs_qjs_consume_host(ctx, sub);
                break;
            }
            case JS_DEF_ALIAS: {
                XjsVal target = obj;
                if (e->u.alias.base == 1) {
                    target = xjs_class_get_proto(ctx->vm, xjs_get_global(ctx->vm, "Array"));
                }
                XjsVal av = xjs_obj_get(ctx->vm, target, e->u.alias.name);
                if (xjs_has_exception(ctx->vm)) return -1;
                ok = xjs_obj_define_prop(ctx->vm, obj, key, xf, av, JS_UNDEFINED, JS_UNDEFINED);
                break;
            }
            default:
                break;
        }
        if (!ok || xjs_qjs_vm_oom(ctx) || xjs_has_exception(ctx->vm)) {
            if (!xjs_has_exception(ctx->vm)) JS_ThrowOutOfMemory(ctx);
            return -1;
        }
    }
    return 0;
}

/* ─── Calls, Eval, Bytecode Serialization & JSON ────────────────────────── */

JSValue JS_Call(JSContext *ctx, JSValueConst func_obj, JSValueConst this_obj, int argc, JSValueConst *argv)
{
    if ((unsigned)argc > XJS_MAX_ARGS || (argc && !argv)) return JS_EXCEPTION;
    JSContext *prev = xjs_qjs_tls_ctx;
    xjs_qjs_borrow(ctx);
    if (ctx->local_mask) {
        xjs_qjs_publish(ctx, func_obj);
        xjs_qjs_publish(ctx, this_obj);
        for (int i = 0; i < argc; ++i) xjs_qjs_publish(ctx, argv[i]);
    }
    XjsVal out = JS_UNDEFINED;
    XjsStatus st = xjs_call(ctx->vm, func_obj, this_obj, argc, (const XjsVal *)argv, &out);
    if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
        JS_ThrowOutOfMemory(ctx);
        st = XJS_ERR_EXCEPTION;
    } else if (st == XJS_OK) {
        xjs_qjs_own_host(ctx, out);
    }
    if (prev && prev != ctx) xjs_qjs_borrow(prev);
    else xjs_qjs_tls_ctx = prev;
    return st == XJS_OK ? out : JS_EXCEPTION;
}

JSValue JS_Invoke(JSContext *ctx, JSValueConst this_val, JSAtom atom, int argc, JSValueConst *argv)
{
    JSValue fn = JS_GetProperty(ctx, this_val, atom);
    if (JS_IsException(fn)) return JS_EXCEPTION;
    JSValue r = JS_Call(ctx, fn, this_val, argc, argv);
    JS_FreeValue(ctx, fn);
    return r;
}

JSValue JS_CallConstructor(JSContext *ctx, JSValueConst func_obj, int argc, JSValueConst *argv)
{
    JSContext *prev = xjs_qjs_tls_ctx;
    xjs_qjs_set_active(ctx);
    XjsVal out = JS_UNDEFINED;
    XjsStatus st = xjs_construct(ctx->vm, func_obj, argc, (const XjsVal *)argv, &out);
    if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
        JS_ThrowOutOfMemory(ctx);
        st = XJS_ERR_EXCEPTION;
    } else if (st == XJS_OK) {
        xjs_qjs_own_host(ctx, out);
    }
    if (prev && prev != ctx) xjs_qjs_borrow(prev);
    else xjs_qjs_tls_ctx = prev;
    return st == XJS_OK ? out : JS_EXCEPTION;
}

JSValue JS_CallConstructor2(JSContext *ctx, JSValueConst func_obj, JSValueConst new_target, int argc, JSValueConst *argv)
{
    JSContext *prev = xjs_qjs_tls_ctx;
    xjs_qjs_set_active(ctx);
    XjsVal out = JS_UNDEFINED;
    XjsStatus st = xjs_construct_target(ctx->vm, func_obj, new_target, argc, (const XjsVal *)argv, &out);
    if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
        JS_ThrowOutOfMemory(ctx);
        st = XJS_ERR_EXCEPTION;
    } else if (st == XJS_OK) {
        xjs_qjs_own_host(ctx, out);
    }
    if (prev && prev != ctx) xjs_qjs_borrow(prev);
    else xjs_qjs_tls_ctx = prev;
    return st == XJS_OK ? out : JS_EXCEPTION;
}

XjsQjsCompiledUnit *xjs_qjs_get_unit(JSContext *ctx, JSValueConst v)
{
    if (!ctx || !ctx->vm || !xjs_is_object(v)) return NULL;
    return (XjsQjsCompiledUnit *)xjs_get_native_ptr(ctx->vm, v, ctx->unit_host_class);
}

XjsQjsCompiledUnit *xjs_qjs_mod_to_unit(JSContext *ctx, JSModuleDef *m)
{
    if (!m) return NULL;
    uintptr_t raw = (uintptr_t)m;
#if UINTPTR_MAX > 0xFFFFFFFFu
    if (((uint64_t)raw & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_OBJ)
        return xjs_qjs_get_unit(ctx, (JSValue)raw);
#else
    if (raw < 0x1000000u) {
        XjsQjsCompiledUnit *by_id = xjs_qjs_get_unit(ctx, XJS_QJS_TAG_OBJ | (uint64_t)raw);
        if (by_id) return by_id;
    }
#endif
    return (XjsQjsCompiledUnit *)m;
}

JSValue xjs_qjs_make_unit(JSContext *ctx, XjsQjsCompiledUnit *u)
{
    JSValue unit = xjs_new_host_object(ctx->vm, ctx->unit_host_class, u);
    if (JS_IsUndefined(unit)) {
        unit_finalizer(NULL, u);
        return JS_ThrowOutOfMemory(ctx);
    }
    u->self_val = unit;
    return JS_DupValue(ctx, unit);
}

XjsQjsCompiledUnit *xjs_qjs_new_unit(const char *name)
{
    XjsQjsCompiledUnit *u = calloc(1, sizeof(*u));
    if (!u) return NULL;
    u->filename = strdup(name ? name : "<eval>");
    if (!u->filename) { free(u); return NULL; }
    u->fn_val = u->factory_fn = u->eval_promise = JS_UNDEFINED;
    u->namespace_obj = u->import_meta = u->json_val = u->self_val = JS_UNDEFINED;
    return u;
}

JSValue xjs_qjs_dynamic_import_call(JSContext *ctx, const char *base_override, int argc, const XjsVal *argv)
{
    xjs_qjs_set_active(ctx);
    JSValue funcs[2] = { JS_UNDEFINED, JS_UNDEFINED };
    JSValue p = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(p)) return JS_EXCEPTION;

    if (argc >= 3 && xjs_is_i32(argv[2]) && xjs_as_i32(argv[2]) != 0) {
        JS_ThrowSyntaxError(ctx, "unsupported import phase");
        JSValue err = JS_GetException(ctx);
        JS_FreeValue(ctx, JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err));
        JS_FreeValue(ctx, err);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        xjs_unpin(ctx->vm, p);
        return p;
    }

    JSValue spec_v = argc > 0 ? JS_ToString(ctx, argv[0]) : JS_NewString(ctx, "undefined");
    if (JS_IsException(spec_v)) {
        JSValue err = JS_GetException(ctx);
        JS_FreeValue(ctx, JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err));
        JS_FreeValue(ctx, err);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        xjs_unpin(ctx->vm, p);
        return p;
    }
    JSValue opts = argc > 1 ? argv[1] : JS_UNDEFINED;
    JSValue attrs = JS_UNDEFINED;
    if (!JS_IsUndefined(opts)) {
        if (!JS_IsObject(opts)) {
            JS_FreeValue(ctx, spec_v);
            JS_ThrowTypeError(ctx, "import() options must be an object");
            JSValue err = JS_GetException(ctx);
            JS_FreeValue(ctx, JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err));
            JS_FreeValue(ctx, err);
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            xjs_unpin(ctx->vm, p);
            return p;
        }
        attrs = JS_GetPropertyStr(ctx, opts, "with");
        if (JS_IsException(attrs)) {
            JS_FreeValue(ctx, spec_v);
            JSValue err = JS_GetException(ctx);
            JS_FreeValue(ctx, JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err));
            JS_FreeValue(ctx, err);
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            xjs_unpin(ctx->vm, p);
            return p;
        }
        if (!JS_IsUndefined(attrs) && !JS_IsObject(attrs)) {
            JS_FreeValue(ctx, attrs);
            JS_FreeValue(ctx, spec_v);
            JS_ThrowTypeError(ctx, "import() 'with' attribute must be an object");
            JSValue err = JS_GetException(ctx);
            JS_FreeValue(ctx, JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err));
            JS_FreeValue(ctx, err);
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            xjs_unpin(ctx->vm, p);
            return p;
        }
    }
    const char *spec_s = JS_ToCString(ctx, spec_v);
    const char *base = base_override;
    if (!base || !base[0]) base = xjs_active_script_name(ctx->vm, NULL);
    if (!base || !base[0]) base = ctx->cur_filename ? ctx->cur_filename : "<eval>";

    if (ctx->rt && ctx->rt->dyn_import_fn && spec_s) {
        JSValueConst cfuncs[2] = { funcs[0], funcs[1] };
        ctx->rt->dyn_import_fn(ctx, base, spec_s, attrs, cfuncs, ctx->rt->dyn_import_opaque);
    } else {
        JS_ThrowTypeError(ctx, "dynamic import is not supported in this host");
        JSValue err = JS_GetException(ctx);
        JS_FreeValue(ctx, JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err));
        JS_FreeValue(ctx, err);
    }
    JS_FreeCString(ctx, spec_s);
    JS_FreeValue(ctx, spec_v);
    JS_FreeValue(ctx, attrs);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    /* Unpin p once before returning into JS register R[a] so VM GC manages it */
    xjs_unpin(ctx->vm, p);
    return p;
}

static XjsVal xjs_global_dyn_import_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv)
{
    (void)vm; (void)this_v;
    return xjs_qjs_dynamic_import_call((JSContext *)ud, NULL, argc, argv);
}

static JSValue mod_dyn_import_data_cb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv,
                                      int magic, JSValue *func_data)
{
    (void)this_val; (void)magic;
    size_t blen = 0;
    const char *base = (func_data && xjs_is_string(func_data[0])) ? xjs_as_cstr(ctx->vm, func_data[0], &blen) : NULL;
    JSValue p = xjs_qjs_dynamic_import_call(ctx, base, argc, (const XjsVal *)argv);
    return JS_IsException(p) ? p : JS_DupValue(ctx, p);
}

static JSValue xjs_qjs_ensure_module_ns(JSContext *ctx, XjsQjsCompiledUnit *u)
{
    if (!u) return JS_NewObjectProto(ctx, JS_NULL);
    if (JS_IsUndefined(u->namespace_obj)) {
        u->namespace_obj = xjs_new_object_proto(ctx->vm, JS_NULL);
        if (!xjs_is_object(u->namespace_obj) || xjs_qjs_vm_oom(ctx)) {
            u->namespace_obj = JS_UNDEFINED;
            return JS_ThrowOutOfMemory(ctx);
        }
        XjsVal tag_sym = xjs_well_known_symbol(7); /* Symbol.toStringTag */
        if (!xjs_is_undefined(tag_sym)) {
            xjs_obj_define_prop(ctx->vm, u->namespace_obj, tag_sym, 0,
                                xjs_string(ctx->vm, "Module", 6), JS_UNDEFINED, JS_UNDEFINED);
        }
        if (u->is_json_module) {
            xjs_obj_define_prop(ctx->vm, u->namespace_obj, xjs_intern_key(ctx->vm, "default", 7),
                                XJS_PROP_ENUMERABLE | XJS_PROP_WRITABLE,
                                u->json_val, JS_UNDEFINED, JS_UNDEFINED);
        }
    }
    return u->namespace_obj;
}

static JSValue xjs_qjs_ensure_import_meta(JSContext *ctx, XjsQjsCompiledUnit *u)
{
    if (!u) return JS_NewObjectProto(ctx, JS_NULL);
    if (JS_IsUndefined(u->import_meta)) {
        u->import_meta = xjs_new_object_proto(ctx->vm, JS_NULL);
        if (!xjs_is_object(u->import_meta) || xjs_qjs_vm_oom(ctx)) {
            u->import_meta = JS_UNDEFINED;
            return JS_ThrowOutOfMemory(ctx);
        }
        if (u->filename) {
            JS_SetPropertyStr(ctx, u->import_meta, "url", JS_NewString(ctx, u->filename));
        }
    }
    return u->import_meta;
}

static JSValue mod_star_fwd_data_cb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv,
                                    int magic, JSValue *func_data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic;
    XjsVal v = xjs_obj_get_val(ctx->vm, func_data[0], func_data[1]);
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, v);
    return v;
}

static void mod_apply_stars(JSContext *ctx, XjsQjsCompiledUnit *u)
{
    if (!u || !u->star_count || !u->req_deps) return;
    JSValue dst_ns = xjs_qjs_ensure_module_ns(ctx, u);
    if (JS_IsException(dst_ns)) return;
    XjsVal def_key = xjs_intern_key(ctx->vm, "default", 7);
    for (uint32_t s = 0; s < u->star_count; s++) {
        uint32_t dep_idx = u->star_deps[s];
        if (dep_idx >= u->mod_meta.req_count || JS_IsUndefined(u->req_deps[dep_idx])) continue;
        XjsQjsCompiledUnit *dep_u = xjs_qjs_get_unit(ctx, u->req_deps[dep_idx]);
        if (!dep_u) continue;
        JSValue src_ns = xjs_qjs_ensure_module_ns(ctx, dep_u);
        if (JS_IsException(src_ns)) return;
        XjsVal keys = xjs_obj_own_keys(ctx->vm, src_ns, 0, 0);
        uint32_t n = xjs_is_array(keys) ? xjs_arr_len(ctx->vm, keys) : 0;
        for (uint32_t i = 0; i < n; i++) {
            XjsVal k = xjs_arr_get(ctx->vm, keys, i);
            if (xjs_strict_eq(ctx->vm, k, def_key)) continue;
            if (xjs_obj_has_own(ctx->vm, dst_ns, k)) continue;
            JSValueConst data_vals[2] = { src_ns, k };
            JSValue getter = JS_NewCFunctionData(ctx, mod_star_fwd_data_cb, 0, 0, 2, data_vals);
            if (JS_IsException(getter) || xjs_qjs_vm_oom(ctx)) return;
            xjs_obj_define_prop(ctx->vm, dst_ns, k, XJS_PROP_ENUMERABLE | XJS_PROP_ACCESSOR,
                                JS_UNDEFINED, getter, JS_UNDEFINED);
        }
    }
}

static JSValue xjs_qjs_eval_module_unit(JSContext *ctx, XjsQjsCompiledUnit *u);

static XjsVal xjs_mod_def_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv)
{
    (void)this_v;
    JSContext *ctx = (JSContext *)ud;
    XjsQjsCompiledUnit *u = ctx ? ctx->active_mod_unit : NULL;
    if (!u || argc < 2) return JS_UNDEFINED;
    JSValue ns = xjs_qjs_ensure_module_ns(ctx, u);
    if (!JS_IsException(ns)) {
        xjs_obj_define_prop(vm, ns, argv[0], XJS_PROP_ENUMERABLE | XJS_PROP_ACCESSOR,
                            JS_UNDEFINED, argv[1], JS_UNDEFINED);
    }
    return JS_UNDEFINED;
}

static XjsVal xjs_mod_star_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv)
{
    (void)vm; (void)this_v;
    JSContext *ctx = (JSContext *)ud;
    XjsQjsCompiledUnit *u = ctx ? ctx->active_mod_unit : NULL;
    if (!u || argc < 1 || !xjs_is_i32(argv[0])) return JS_UNDEFINED;
    uint32_t dep_idx = (uint32_t)xjs_as_i32(argv[0]);
    for (uint32_t i = 0; i < u->star_count; i++) {
        if (u->star_deps[i] == dep_idx) return JS_UNDEFINED;
    }
    if (u->star_count + 1 > u->star_cap) {
        uint32_t ncap = u->star_cap ? u->star_cap * 2 : 4;
        uint32_t *nd = (uint32_t *)realloc(u->star_deps, ncap * sizeof(uint32_t));
        if (!nd) return JS_UNDEFINED;
        u->star_deps = nd;
        u->star_cap = ncap;
    }
    u->star_deps[u->star_count++] = dep_idx;
    return JS_UNDEFINED;
}

static XjsVal xjs_mod_run_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv)
{
    (void)this_v;
    JSContext *ctx = (JSContext *)ud;
    XjsQjsCompiledUnit *u = ctx ? ctx->active_mod_unit : NULL;
    if (!u) return JS_UNDEFINED;

    XjsVal wait_arr = JS_UNDEFINED;
    if (u->req_deps) {
        for (uint32_t i = 0; i < u->mod_meta.req_count; i++) {
            XjsQjsCompiledUnit *dep_u = xjs_qjs_get_unit(ctx, u->req_deps[i]);
            if (!dep_u || dep_u->in_run_stack) continue;
            JSValue dep_p = xjs_qjs_eval_module_unit(ctx, dep_u);
            if (JS_IsException(dep_p)) return JS_UNDEFINED;
            int pst = xjs_promise_state(vm, dep_p);
            if (pst == 2) {
                xjs_promise_mark_handled(vm, dep_p);
                XjsVal reason = xjs_promise_result(vm, dep_p);
                JS_FreeValue(ctx, dep_p);
                xjs_throw(vm, reason);
                return JS_UNDEFINED;
            }
            if (pst == 0) {
                if (JS_IsUndefined(wait_arr)) wait_arr = xjs_new_array(vm);
                if (!JS_IsUndefined(wait_arr)) xjs_arr_push(vm, wait_arr, dep_p);
            }
            JS_FreeValue(ctx, dep_p);
        }
    }
    mod_apply_stars(ctx, u);
    for (int k = 0; k + 1 < argc; k += 2) {
        if (!xjs_is_i32(argv[k])) continue;
        uint32_t dep_idx = (uint32_t)xjs_as_i32(argv[k]);
        if (dep_idx < u->mod_meta.req_count && u->req_deps) {
            XjsQjsCompiledUnit *dep_u = xjs_qjs_get_unit(ctx, u->req_deps[dep_idx]);
            JSValue dep_ns = dep_u ? xjs_qjs_ensure_module_ns(ctx, dep_u) : JS_UNDEFINED;
            if (!JS_IsException(dep_ns) && !xjs_obj_has_own(vm, dep_ns, argv[k + 1])) {
                size_t el = 0;
                const char *es = xjs_as_cstr(vm, argv[k + 1], &el);
                JS_ThrowSyntaxError(ctx, "The requested module '%s' does not provide an export named '%.*s'",
                                    u->mod_meta.reqs[dep_idx].specifier, (int)el, es ? es : "");
                return JS_UNDEFINED;
            }
        }
    }
    if (JS_IsUndefined(wait_arr)) return JS_UNDEFINED;
    uint32_t wn = xjs_arr_len(vm, wait_arr);
    if (wn == 0) return JS_UNDEFINED;
    if (wn == 1) return xjs_arr_get(vm, wait_arr, 0);
    XjsVal prom_ctor = xjs_get_global(vm, "Promise");
    XjsVal all_fn = xjs_obj_get(vm, prom_ctor, "all");
    XjsVal all_p = JS_UNDEFINED;
    if (xjs_call(vm, all_fn, prom_ctor, 1, &wait_arr, &all_p) != XJS_OK) return JS_UNDEFINED;
    return all_p;
}

static bool resolve_eager_module_deps(JSContext *ctx, XjsQjsCompiledUnit *u)
{
    if (!u || !u->is_module || u->ready) return true;
    if (u->mod_meta.req_count == 0) { u->ready = true; return true; }
    JSRuntime *rt = ctx->rt;
    if (!rt || (!rt->mod_loader && !rt->mod_loader2)) {
        JS_ThrowReferenceError(ctx, "could not load module '%s'", u->mod_meta.reqs[0].specifier);
        return false;
    }
    if (!u->req_deps) {
        u->req_deps = (JSValue *)js_mallocz(ctx, (size_t)u->mod_meta.req_count * sizeof(JSValue));
        if (!u->req_deps) { JS_ThrowOutOfMemory(ctx); return false; }
        for (uint32_t i = 0; i < u->mod_meta.req_count; i++) u->req_deps[i] = JS_UNDEFINED;
    }
    if (!u->req_bound) {
        u->req_bound = (uint8_t *)js_mallocz(ctx, u->mod_meta.req_count);
        if (!u->req_bound) { JS_ThrowOutOfMemory(ctx); return false; }
    }
    for (uint32_t i = 0; i < u->mod_meta.req_count; i++) {
        if (u->req_bound[i]) continue;
        const XjsModuleReq *req = &u->mod_meta.reqs[i];
        JSValue attrs = JS_UNDEFINED;
        if (req->attr_count > 0) {
            attrs = JS_NewObject(ctx);
            if (JS_IsException(attrs)) return false;
            xjs_pin(ctx->vm, attrs);
            for (uint32_t a = 0; a < req->attr_count; a++) {
                if (JS_DefinePropertyValueStr(ctx, attrs, req->attrs[a].key,
                                              JS_NewString(ctx, req->attrs[a].val), JS_PROP_C_W_E) < 0) {
                    xjs_unpin(ctx->vm, attrs);
                    JS_FreeValue(ctx, attrs);
                    return false;
                }
            }
            if (rt->mod_check_attrs && rt->mod_check_attrs(ctx, rt->mod_opaque, attrs) < 0) {
                xjs_unpin(ctx->vm, attrs);
                JS_FreeValue(ctx, attrs);
                return false;
            }
        }
        char *norm = NULL;
        const char *mod_name = req->specifier;
        if (rt->mod_norm) {
            norm = rt->mod_norm(ctx, u->filename ? u->filename : "<module>", req->specifier, rt->mod_opaque);
            if (!norm) {
                if (!JS_IsUndefined(attrs)) { xjs_unpin(ctx->vm, attrs); JS_FreeValue(ctx, attrs); }
                return false;
            }
            mod_name = norm;
        }
        JSModuleDef *dep_m = rt->mod_loader2
            ? rt->mod_loader2(ctx, mod_name, rt->mod_opaque, attrs)
            : rt->mod_loader(ctx, mod_name, rt->mod_opaque);
        if (norm) js_free(ctx, norm);
        if (!JS_IsUndefined(attrs)) { xjs_unpin(ctx->vm, attrs); JS_FreeValue(ctx, attrs); }
        XjsQjsCompiledUnit *dep_u = xjs_qjs_mod_to_unit(ctx, dep_m);
        if (!dep_u || JS_IsUndefined(dep_u->self_val)) {
            if (!xjs_has_exception(ctx->vm))
                JS_ThrowReferenceError(ctx, "could not load module '%s'", req->specifier);
            return false;
        }
        u->req_deps[i] = dep_u->self_val;
        u->req_bound[i] = 1;
        if (!resolve_eager_module_deps(ctx, dep_u)) return false;
    }
    u->ready = true;
    return true;
}

static JSValue xjs_qjs_eval_module_unit(JSContext *ctx, XjsQjsCompiledUnit *u)
{
    if (!u || !u->is_module) return JS_ThrowTypeError(ctx, "expected compiled module");
    if (u->is_json_module) {
        if (JS_IsException(xjs_qjs_ensure_module_ns(ctx, u)) || xjs_qjs_vm_oom(ctx))
            return JS_ThrowOutOfMemory(ctx);
        if (JS_IsUndefined(u->eval_promise)) {
            XjsVal p = xjs_new_promise(ctx->vm);
            if (JS_IsUndefined(p) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
            xjs_promise_resolve(ctx->vm, p, JS_UNDEFINED);
            u->eval_promise = p;
            u->eval_state = 2;
            u->evaluated = true;
        }
        xjs_pin(ctx->vm, u->eval_promise);
        return u->eval_promise;
    }
    if (u->eval_state != 0 && !JS_IsUndefined(u->eval_promise)) {
        xjs_pin(ctx->vm, u->eval_promise);
        return u->eval_promise;
    }
    if (!u->ready && !resolve_eager_module_deps(ctx, u)) return JS_EXCEPTION;

    if (!u->linked) {
        xjs_set_compile_context(ctx->vm, u->muted, true, 0);
        XjsStatus st = xjs_link_bytecode(ctx->vm, u->bytecode, u->len, 0, &u->fn_val);
        xjs_set_compile_context(ctx->vm, false, false, 0);
        if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        if (st != XJS_OK) return JS_ThrowSyntaxError(ctx, "invalid module XJB bytecode");
        if (u->owns_bytecode) {
            xjs_free_bytecode((uint8_t *)u->bytecode);
            u->owns_bytecode = false;
        }
        u->linked = true;
        u->bytecode = xjs_bytecode_view(ctx->vm, u->fn_val, &u->len, NULL);
    }
    if (JS_IsUndefined(u->factory_fn)) {
        XjsStatus st = xjs_eval_compiled(ctx->vm, u->fn_val, &u->factory_fn);
        if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        if (st != XJS_OK || !xjs_is_function(u->factory_fn))
            return JS_ThrowSyntaxError(ctx, "failed to instantiate module factory");
    }

    JSValue deps_arr = xjs_new_array(ctx->vm);
    if (!xjs_is_array(deps_arr) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    for (uint32_t i = 0; i < u->mod_meta.req_count; i++) {
        XjsQjsCompiledUnit *dep_u = u->req_deps ? xjs_qjs_get_unit(ctx, u->req_deps[i]) : NULL;
        if (!dep_u) return JS_ThrowSyntaxError(ctx, "unbound module dependency");
        JSValue dep_ns = xjs_qjs_ensure_module_ns(ctx, dep_u);
        if (JS_IsException(dep_ns) || !xjs_arr_push(ctx->vm, deps_arr, dep_ns) || xjs_qjs_vm_oom(ctx))
            return JS_ThrowOutOfMemory(ctx);
    }

    JSValue ns = xjs_qjs_ensure_module_ns(ctx, u);
    JSValue meta = xjs_qjs_ensure_import_meta(ctx, u);
    if (JS_IsException(ns) || JS_IsException(meta) || xjs_qjs_vm_oom(ctx))
        return JS_ThrowOutOfMemory(ctx);

    JSValue base_str = JS_NewString(ctx, u->filename ? u->filename : "<module>");
    if (JS_IsException(base_str) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    JSValue dyn_fn = JS_NewCFunctionData(ctx, mod_dyn_import_data_cb, 1, 0, 1, (JSValueConst *)&base_str);
    JS_FreeValue(ctx, base_str);
    if (JS_IsException(dyn_fn) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);

    char *old_fn = ctx->cur_filename;
    int old_muted = ctx->cur_muted;
    ctx->cur_filename = u->filename ? strdup(u->filename) : NULL;
    ctx->cur_muted = u->muted ? 1 : 0;

    u->eval_state = 1;
    u->in_run_stack = true;
    XjsQjsCompiledUnit *prev_mod = ctx->active_mod_unit;
    ctx->active_mod_unit = u;

    XjsVal args[6] = { deps_arr, meta, ctx->mod_def_fn, ctx->mod_star_fn, ctx->mod_run_fn, dyn_fn };
    XjsVal prom = JS_UNDEFINED;
    XjsStatus st = xjs_call(ctx->vm, u->factory_fn, JS_UNDEFINED, 6, args, &prom);

    ctx->active_mod_unit = prev_mod;
    u->in_run_stack = false;
    free(ctx->cur_filename);
    ctx->cur_filename = old_fn;
    ctx->cur_muted = old_muted;

    if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
        u->eval_state = 3;
        return JS_ThrowOutOfMemory(ctx);
    }
    if (st != XJS_OK) {
        u->eval_state = 3;
        return JS_EXCEPTION;
    }
    mod_apply_stars(ctx, u);
    u->eval_promise = prom;
    u->evaluated = true;
    u->eval_state = (xjs_promise_state(ctx->vm, prom) == 2) ? 3 : 2;
    xjs_pin(ctx->vm, prom);
    return prom;
}

static void capture_err_site(JSContext *ctx)
{
    free(ctx->err_filename);
    ctx->err_filename = NULL;
    const char *ufn = NULL;
    size_t ufn_len = 0;
    int uline = 0, ucol = 0;
    bool umuted = false;
    if (ctx->vm && xjs_take_uncaught_site(ctx->vm, &ufn, &ufn_len, &uline, &ucol, &umuted)) {
        if (ufn && ufn_len > 0) {
            ctx->err_filename = (char *)malloc(ufn_len + 1u);
            if (ctx->err_filename) {
                memcpy(ctx->err_filename, ufn, ufn_len);
                ctx->err_filename[ufn_len] = '\0';
            }
        }
        ctx->err_line = uline;
        ctx->err_col = ucol;
        ctx->err_muted = umuted ? 1 : 0;
        ctx->err_captured = 1;
        return;
    }
    ctx->err_filename = ctx->cur_filename ? strdup(ctx->cur_filename) : NULL;
    ctx->err_line = ctx->cur_line;
    ctx->err_col = ctx->cur_col;
    ctx->err_muted = ctx->cur_muted;
    ctx->err_captured = 1;
}

static JSValue eval_script(JSContext *ctx, const char *input, size_t len,
                           const char *filename, int eval_flags, uint32_t line_no,
                           uint32_t col_no, XjsQjsCompiledUnit *compiled)
{
    JSContext *prev = xjs_qjs_tls_ctx;
    xjs_qjs_set_active(ctx);
    bool is_module = ((eval_flags & JS_EVAL_TYPE_MASK) == JS_EVAL_TYPE_MODULE);
    bool host_classic = (eval_flags & (1 << 11)) != 0; /* ASTER_QJS_HOST_CLASSIC */
    bool flag_muted = (eval_flags & (1 << 10)) != 0;   /* ASTER_QJS_EVAL_MUTED */
    bool eff_muted = flag_muted || (!host_classic && !is_module && !compiled && xjs_running_script_muted(ctx->vm));
    char *old_fn = ctx->cur_filename;
    int old_line = ctx->cur_line, old_col = ctx->cur_col, old_muted = ctx->cur_muted;
    ctx->cur_filename = filename ? strdup(filename) : NULL;
    ctx->cur_line = (int)(line_no + 1u);
    ctx->cur_col = (int)(col_no + 1u);
    ctx->cur_muted = eff_muted ? 1 : 0;

    JSValue result = JS_UNDEFINED;
    if (!compiled) {
        /* Serializing a script strips source unless the host explicitly
         * requests FULL debug info. Author eval keeps its source by default. */
        bool lines = !(ctx->rt->strip_flags & JS_STRIP_DEBUG);
        bool source = lines && !(ctx->rt->strip_flags & JS_STRIP_SOURCE) &&
            (!(eval_flags & JS_EVAL_FLAG_COMPILE_ONLY) || ctx->rt->strip_explicit);
        xjs_set_script_debug(ctx->vm, lines, source);
    }
    if (!compiled && is_module) {
        uint8_t *buf = NULL;
        size_t size = 0;
        XjsModuleMeta mod_meta;
        memset(&mod_meta, 0, sizeof(mod_meta));
        XjsStatus st = xjs_compile_module_for(ctx->vm, input ? input : "", len,
                                              filename, &mod_meta, &buf, &size);
        if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
            xjs_free_module_meta(&mod_meta);
            result = JS_ThrowOutOfMemory(ctx);
        } else if (st != XJS_OK) {
            xjs_free_module_meta(&mod_meta);
            result = JS_ThrowSyntaxError(ctx, "%s", xjs_last_error_msg(ctx->vm));
            capture_err_site(ctx);
        } else {
            XjsQjsCompiledUnit *u = xjs_qjs_new_unit(filename);
            if (!u) {
                xjs_free_module_meta(&mod_meta);
                xjs_free_bytecode(buf);
                result = JS_ThrowOutOfMemory(ctx);
            } else {
                u->bytecode = buf;
                u->len = size;
                u->owns_bytecode = true;
                u->is_module = true;
                u->muted = flag_muted;
                u->mod_meta = mod_meta;
                if (mod_meta.req_count == 0) u->ready = true;
                JSValue unit_val = xjs_qjs_make_unit(ctx, u);
                if (JS_IsException(unit_val)) {
                    result = JS_EXCEPTION;
                } else if (!(eval_flags & (1 << 8)) && !resolve_eager_module_deps(ctx, u)) {
                    JS_FreeValue(ctx, unit_val);
                    result = JS_EXCEPTION;
                } else if (eval_flags & JS_EVAL_FLAG_COMPILE_ONLY) {
                    result = unit_val;
                } else {
                    result = xjs_qjs_eval_module_unit(ctx, u);
                    JS_FreeValue(ctx, unit_val);
                }
            }
        }
    } else if (eval_flags & JS_EVAL_FLAG_COMPILE_ONLY) {
        uint8_t *buf = NULL;
        size_t size = 0;
        XjsStatus st = xjs_compile_bytecode_for(ctx->vm, input ? input : "", len,
                                                filename, &buf, &size);
        if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
            result = JS_ThrowOutOfMemory(ctx);
        } else if (st != XJS_OK) {
            result = JS_ThrowSyntaxError(ctx, "%s", xjs_last_error_msg(ctx->vm));
            capture_err_site(ctx);
        } else {
            XjsQjsCompiledUnit *u = xjs_qjs_new_unit(filename);
            if (!u) {
                xjs_free_bytecode(buf);
                result = JS_ThrowOutOfMemory(ctx);
            } else {
                u->bytecode = buf;
                u->len = size;
                u->owns_bytecode = true;
                u->is_module = false;
                u->muted = eff_muted;
                result = xjs_qjs_make_unit(ctx, u);
            }
        }
    } else {
        XjsVal out = JS_UNDEFINED;
        XjsStatus st = XJS_OK;
        if (!compiled) {
            xjs_set_compile_context(ctx->vm, eff_muted, host_classic, col_no);
            st = xjs_eval_at(ctx->vm, input ? input : "", len, filename, line_no + 1u, &out);
            xjs_set_compile_context(ctx->vm, false, false, 0);
        } else {
            if (!compiled->linked) {
                xjs_set_compile_context(ctx->vm, compiled->muted, true, 0);
                st = xjs_link_bytecode(ctx->vm, compiled->bytecode, compiled->len, 0, &compiled->fn_val);
                xjs_set_compile_context(ctx->vm, false, false, 0);
                if (st == XJS_OK) {
                    if (compiled->owns_bytecode) xjs_free_bytecode((uint8_t *)compiled->bytecode);
                    compiled->owns_bytecode = false;
                    compiled->linked = true;
                    compiled->bytecode = xjs_bytecode_view(ctx->vm, compiled->fn_val, &compiled->len, NULL);
                }
            }
            if (st == XJS_OK) st = xjs_eval_compiled(ctx->vm, compiled->fn_val, &out);
        }
        if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) {
            result = JS_ThrowOutOfMemory(ctx);
        } else if (st == XJS_ERR_SYNTAX) {
            /* Capture BEFORE JS_ThrowSyntaxError since xjs_throw clears uncaught_captured! */
            capture_err_site(ctx);
            result = JS_ThrowSyntaxError(ctx, "%s", xjs_last_error_msg(ctx->vm));
        } else if (st == XJS_ERR_INVALID) {
            capture_err_site(ctx);
            result = JS_ThrowSyntaxError(ctx, "invalid XJB script");
        } else if (st != XJS_OK) {
            capture_err_site(ctx);
            result = JS_EXCEPTION;
        } else {
            result = out;
        }
    }

    if (!compiled) {
        bool lines = !(ctx->rt->strip_flags & JS_STRIP_DEBUG);
        bool source = lines && !(ctx->rt->strip_flags & JS_STRIP_SOURCE);
        xjs_set_script_debug(ctx->vm, lines, source);
    }
    free(ctx->cur_filename);
    ctx->cur_filename = old_fn;
    ctx->cur_line = old_line;
    ctx->cur_col = old_col;
    ctx->cur_muted = old_muted;
    if (!JS_IsException(result) && !(eval_flags & JS_EVAL_FLAG_COMPILE_ONLY) && !is_module)
        xjs_qjs_own_host(ctx, result);
    if (prev && prev != ctx) xjs_qjs_borrow(prev);
    else xjs_qjs_tls_ctx = prev;
    return result;
}

JSValue xjs_qjs_eval_source_internal(JSContext *ctx, const char *input, size_t len,
                                     const char *filename, int eval_flags, uint32_t line_no, uint32_t col_no)
{
    return eval_script(ctx, input, len, filename, eval_flags, line_no, col_no, NULL);
}

JSValue JS_Eval(JSContext *ctx, const char *input, size_t input_len, const char *filename, int eval_flags)
{
    return xjs_qjs_eval_source_internal(ctx, input, input_len, filename, eval_flags, 0, 0);
}

JSValue JS_EvalFunction(JSContext *ctx, JSValue fun_obj)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, fun_obj);
    if (u) {
        JSValue result;
        if (u->is_module) {
            result = xjs_qjs_eval_module_unit(ctx, u);
            if (JS_IsException(result)) capture_err_site(ctx);
        } else {
            result = eval_script(ctx, NULL, 0, u->filename, u->muted ? (1 << 10) : 0, 0, 0, u);
            u->evaluated = true;
        }
        JS_FreeValue(ctx, fun_obj);
        return result;
    }
    if (JS_IsFunction(ctx, fun_obj)) {
        JSValue result = JS_Call(ctx, fun_obj, JS_UNDEFINED, 0, NULL);
        JS_FreeValue(ctx, fun_obj);
        return result;
    }
    return fun_obj;
}

/* Script units are raw XJB files. Storage values retain XJSC/XJSU/XJSJ. */
uint8_t *JS_WriteObject(JSContext *ctx, size_t *psize, JSValueConst obj, int flags)
{
    xjs_qjs_set_active(ctx);
    if (psize) *psize = 0;
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, obj);
    if (u) {
        if (!u->bytecode || !(flags & JS_WRITE_OBJ_BYTECODE) || (flags & JS_WRITE_OBJ_BSWAP)) {
            JS_ThrowTypeError(ctx, "expected little-endian XJB bytecode");
            return NULL;
        }
        uint8_t *buf = js_malloc(ctx, u->len);
        if (!buf) { JS_ThrowOutOfMemory(ctx); return NULL; }
        memcpy(buf, u->bytecode, u->len);
        if (psize) *psize = u->len;
        return buf;
    }
    if (JS_IsUndefined(obj)) {
        uint8_t *buf = (uint8_t *)js_malloc(ctx, 4);
        if (!buf) return NULL;
        memcpy(buf, "XJSU", 4);
        if (psize) *psize = 4;
        return buf;
    }
    XjsVal js = xjs_json_stringify_val(ctx->vm, obj);
    if (xjs_is_undefined(js)) {
        uint8_t *buf = (uint8_t *)js_malloc(ctx, 4);
        if (!buf) return NULL;
        memcpy(buf, "XJSU", 4);
        if (psize) *psize = 4;
        return buf;
    }
    size_t l = 0;
    const char *s = xjs_as_cstr(ctx->vm, js, &l);
    uint8_t *buf = (uint8_t *)js_malloc(ctx, 4u + l);
    if (!buf) return NULL;
    memcpy(buf, "XJSJ", 4);
    if (s && l) memcpy(buf + 4, s, l);
    if (psize) *psize = 4u + l;
    return buf;
}

JSValue JS_ReadObject(JSContext *ctx, const uint8_t *buf, size_t buf_len, int flags)
{
    xjs_qjs_set_active(ctx);
    if (!buf || buf_len < 4) return JS_ThrowSyntaxError(ctx, "invalid bytecode object");
#if defined(XJS_ASTER_EMBED) || defined(ASTER_QJS_HOST_COMPILER) || defined(XJS_WITH_ASTER_HOOKS)
    if (memcmp(buf, "XJSC", 4) == 0) {
        return xjs_qjs_read_storage_bytes(ctx, buf, buf_len, NULL, 0, true);
    }
#endif
    if (memcmp(buf, "XJSU", 4) == 0) return JS_UNDEFINED;
    if (memcmp(buf, "XJSJ", 4) == 0) {
        return JS_ParseJSON(ctx, (const char *)(buf + 4), buf_len - 4, "<storage>");
    }
    if ((flags & JS_READ_OBJ_BYTECODE) && memcmp(buf, "XJB", 3) == 0) {
        XjsVal fn = JS_UNDEFINED;
        uint32_t mode = (flags & JS_READ_OBJ_ROM_DATA) ? XJS_BYTECODE_ROM_DATA : 0;
        XjsStatus st = xjs_link_bytecode(ctx->vm, buf, buf_len, mode, &fn);
        if (st == XJS_ERR_OOM || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        if (st != XJS_OK) return JS_ThrowSyntaxError(ctx, "invalid XJB bytecode");
        const char *name = NULL;
        const uint8_t *image = xjs_bytecode_view(ctx->vm, fn, &buf_len, &name);
        XjsQjsCompiledUnit *u = xjs_qjs_new_unit(name);
        if (!u) return JS_ThrowOutOfMemory(ctx);
        u->bytecode = image;
        u->len = buf_len;
        u->fn_val = fn;
        u->linked = true;
        return xjs_qjs_make_unit(ctx, u);
    }
    return JS_ThrowSyntaxError(ctx, "unsupported serialized object format");
}

JSValue JS_ParseJSON(JSContext *ctx, const char *buf, size_t buf_len, const char *filename)
{
    (void)filename;
    xjs_qjs_set_active(ctx);
    XjsVal sv = xjs_string(ctx->vm, buf ? buf : "", buf_len);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    XjsVal res = xjs_json_parse_val(ctx->vm, sv);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, res);
    return res;
}

JSValue JS_JSONStringify(JSContext *ctx, JSValueConst obj, JSValueConst replacer, JSValueConst space0)
{
    (void)replacer; (void)space0;
    xjs_qjs_set_active(ctx);
    XjsVal res = xjs_json_stringify_val(ctx->vm, obj);
    if (xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (xjs_has_exception(ctx->vm)) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, res);
    return res;
}

/* ─── ArrayBuffers & TypedArrays ────────────────────────────────────────── */

static int xjs_kind_to_qjs_ta(uint8_t k)
{
    switch (k) {
        case 0:  return JS_TYPED_ARRAY_UINT8;
        case 1:  return JS_TYPED_ARRAY_INT32;
        case 2:  return JS_TYPED_ARRAY_FLOAT32;
        case 3:  return JS_TYPED_ARRAY_FLOAT64;
        case 4:  return JS_TYPED_ARRAY_UINT32;
        case 5:  return JS_TYPED_ARRAY_INT8;
        case 6:  return JS_TYPED_ARRAY_UINT8C;
        case 7:  return JS_TYPED_ARRAY_INT16;
        case 8:  return JS_TYPED_ARRAY_UINT16;
        case 9:  return JS_TYPED_ARRAY_BIG_INT64;
        case 10: return JS_TYPED_ARRAY_BIG_UINT64;
        case 13: return JS_TYPED_ARRAY_FLOAT16;
        default: return -1;
    }
}

static JSValue new_buffer_copy(JSContext *ctx, const uint8_t *buf, size_t len, JS_BOOL shared)
{
    xjs_qjs_set_active(ctx);
    if (len > UINT32_MAX) return JS_ThrowRangeError(ctx, "ArrayBuffer too large");
    XjsVal ab = xjs_new_typed_array(ctx->vm, shared ? 14 : 12, (uint32_t)len);
    if (xjs_is_undefined(ab)) return xjs_qjs_vm_oom(ctx) ? JS_ThrowOutOfMemory(ctx) : JS_EXCEPTION;
    uint8_t *dst = xjs_typed_data(ctx->vm, ab, NULL);
    if (dst && buf && len) memcpy(dst, buf, len);
    xjs_qjs_own_host(ctx, ab);
    return ab;
}

JSValue JS_NewArrayBufferCopy(JSContext *ctx, const uint8_t *buf, size_t len)
{
    return new_buffer_copy(ctx, buf, len, 0);
}

JSValue JS_NewArrayBuffer(JSContext *ctx, uint8_t *buf, size_t len,
                          JSFreeArrayBufferDataFunc *free_func, void *opaque, JS_BOOL is_shared)
{
    JSValue ab = new_buffer_copy(ctx, buf, len, is_shared);
    if (free_func) free_func(ctx->rt, opaque, buf);
    return ab;
}

void JS_DetachArrayBuffer(JSContext *ctx, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    if (xjs_typed_kind(ctx->vm, obj) == 12) xjs_detach_array_buffer(ctx->vm, obj);
}

JS_BOOL JS_IsArrayBuffer(JSValueConst obj)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    return (ctx && ctx->vm && xjs_is_typed_array(obj) && xjs_typed_kind(ctx->vm, obj) == 12) ? 1 : 0;
}

uint8_t *JS_GetArrayBuffer(JSContext *ctx, size_t *psize, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    if (!xjs_is_buffer_kind(xjs_typed_kind(ctx->vm, obj)) || (xjs_typed_state(ctx->vm, obj, NULL) & XJS_DETACHED)) {
        if (psize) *psize = 0;
        JS_ThrowTypeError(ctx, "invalid or detached ArrayBuffer");
        return NULL;
    }
    return xjs_typed_data(ctx->vm, obj, psize);
}

JSValue JS_NewTypedArray(JSContext *ctx, int argc, JSValueConst *argv, JSTypedArrayEnum array_type)
{
    xjs_qjs_set_active(ctx);
    static const char *names[12] = {
        "Uint8ClampedArray", "Int8Array", "Uint8Array", "Int16Array", "Uint16Array",
        "Int32Array", "Uint32Array", "BigInt64Array", "BigUint64Array",
        "Float16Array", "Float32Array", "Float64Array"
    };
    int idx = (int)array_type;
    if (idx < 0 || idx >= 12) return JS_ThrowRangeError(ctx, "invalid typed array type");
    XjsVal ctor = xjs_get_global(ctx->vm, names[idx]);
    XjsVal out = JS_UNDEFINED;
    if (xjs_construct(ctx->vm, ctor, argc, (const XjsVal *)argv, &out) != XJS_OK)
        return xjs_qjs_vm_oom(ctx) ? JS_ThrowOutOfMemory(ctx) : JS_EXCEPTION;
    xjs_qjs_own_host(ctx, out);
    return out;
}

JSValue JS_GetTypedArrayBuffer(JSContext *ctx, JSValueConst obj, size_t *pbyte_offset,
                               size_t *pbyte_length, size_t *pbytes_per_element)
{
    xjs_qjs_set_active(ctx);
    int kind = xjs_typed_kind(ctx->vm, obj);
    if (!xjs_typed_elements(kind) || (xjs_typed_state(ctx->vm, obj, NULL) & XJS_INVALID_VIEW))
        return JS_ThrowTypeError(ctx, "invalid or detached TypedArray");
    uint32_t blen = 0, boff = 0;
    XjsVal backing = JS_UNDEFINED;
    xjs_typed_info(ctx->vm, obj, NULL, NULL, &blen, &boff, &backing);
    if (xjs_is_undefined(backing)) return JS_EXCEPTION;
    if (pbyte_offset) *pbyte_offset = boff;
    if (pbyte_length) *pbyte_length = blen;
    if (pbytes_per_element) *pbytes_per_element = xjs_typed_width((uint8_t)kind);
    xjs_qjs_own_host(ctx, backing);
    return backing;
}

int JS_GetTypedArrayType(JSValueConst obj)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_typed_array(obj)) return -1;
    return xjs_kind_to_qjs_ta((uint8_t)xjs_typed_kind(ctx->vm, obj));
}

/* ─── Promises, Jobs & Modules ──────────────────────────────────────────── */

JSValue JS_NewPromiseCapability(JSContext *ctx, JSValue *resolving_funcs)
{
    xjs_qjs_set_active(ctx);
    XjsVal p = xjs_new_promise(ctx->vm);
    if (JS_IsUndefined(p) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (resolving_funcs) {
        resolving_funcs[0] = xjs_promise_resolver(p, false);
        resolving_funcs[1] = xjs_promise_resolver(p, true);
        xjs_qjs_own_host(ctx, resolving_funcs[0]);
        xjs_qjs_own_host(ctx, resolving_funcs[1]);
    }
    xjs_pin(ctx->vm, p);
    return p;
}

JSPromiseStateEnum JS_PromiseState(JSContext *ctx, JSValue promise)
{
    int st = (ctx && ctx->vm) ? xjs_promise_state(ctx->vm, promise) : -1;
    if (st < 0) return (JSPromiseStateEnum)-1;
    if (st == 1) return JS_PROMISE_FULFILLED;
    if (st == 2) return JS_PROMISE_REJECTED;
    return JS_PROMISE_PENDING;
}

JSValue JS_PromiseResult(JSContext *ctx, JSValue promise)
{
    if (!ctx || !ctx->vm) return JS_UNDEFINED;
    XjsVal r = xjs_promise_result(ctx->vm, promise);
    xjs_qjs_own_host(ctx, r);
    return r;
}

void JS_SetHostPromiseRejectionTracker(JSRuntime *rt, JSHostPromiseRejectionTracker *cb, void *opaque)
{
    if (rt) { rt->rej_tracker = cb; rt->rej_opaque = opaque; }
}

static int xjs_qjs_interrupt_tramp(void *opaque)
{
    JSRuntime *rt = (JSRuntime *)opaque;
    if (!rt || !rt->interrupt_fn) return 0;
    return rt->interrupt_fn(rt, rt->interrupt_opaque);
}

void JS_SetInterruptHandler(JSRuntime *rt, JSInterruptHandler *cb, void *opaque)
{
    if (!rt) return;
    rt->interrupt_fn = cb;
    rt->interrupt_opaque = opaque;
    for (JSContext *ctx = rt->primary_ctx; ctx; ctx = ctx->next_ctx) {
        xjs_set_interrupt_handler(ctx->vm, cb ? xjs_qjs_interrupt_tramp : NULL, rt);
    }
}

void JS_SetModuleLoaderFunc(JSRuntime *rt, JSModuleNormalizeFunc *module_normalize,
                            JSModuleLoaderFunc *module_loader, void *opaque)
{
    if (rt) { rt->mod_norm = module_normalize; rt->mod_loader = module_loader; rt->mod_loader2 = NULL; rt->mod_opaque = opaque; }
}

void JS_SetModuleLoaderFunc2(JSRuntime *rt, JSModuleNormalizeFunc *module_normalize,
                             JSModuleLoaderFunc2 *module_loader,
                             JSModuleCheckSupportedImportAttributes *module_check_attrs, void *opaque)
{
    if (rt) { rt->mod_norm = module_normalize; rt->mod_loader2 = module_loader; rt->mod_check_attrs = module_check_attrs; rt->mod_opaque = opaque; }
}

JSValue JS_GetImportMeta(JSContext *ctx, JSModuleDef *m)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_mod_to_unit(ctx, m);
    JSValue meta = xjs_qjs_ensure_import_meta(ctx, u);
    if (JS_IsException(meta) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_pin(ctx->vm, meta);
    return meta;
}

JSAtom JS_GetModuleName(JSContext *ctx, JSModuleDef *m)
{
    XjsQjsCompiledUnit *u = xjs_qjs_mod_to_unit(ctx, m);
    return JS_NewAtom(ctx, (u && u->filename) ? u->filename : "");
}

JSValue JS_GetModuleNamespace(JSContext *ctx, JSModuleDef *m)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_mod_to_unit(ctx, m);
    JSValue ns = xjs_qjs_ensure_module_ns(ctx, u);
    if (JS_IsException(ns) || xjs_qjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_pin(ctx->vm, ns);
    return ns;
}

int JS_ResolveModule(JSContext *ctx, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, obj);
    if (!u || !u->is_module) return 0;
    return resolve_eager_module_deps(ctx, u) ? 0 : -1;
}

static XjsVal xjs_qjs_job_runner_cb(XjsVm *vm, void *ud, XjsVal this_v, int argc, const XjsVal *argv)
{
    (void)vm; (void)this_v; (void)argc; (void)argv;
    JSContext * fallback_ctx = (JSContext *)ud;
    JSRuntime *rt = fallback_ctx ? fallback_ctx->rt : NULL;
    if (!rt || !rt->jobs_head) return JS_UNDEFINED;
    XjsQjsJob *j = rt->jobs_head;
    rt->jobs_head = j->next;
    if (!rt->jobs_head) rt->jobs_tail = NULL;
    JSContext *ctx = j->ctx;
    rt->last_job_ctx = ctx;
    JSContext *prev = xjs_qjs_tls_ctx;
    xjs_qjs_set_active(ctx);
    JSValue r = j->fn(ctx, j->argc, (JSValueConst *)j->argv);
    bool threw = JS_IsException(r);
    if (!threw) xjs_qjs_consume_host(ctx, r);
    for (int i = 0; i < j->argc; i++) xjs_unpin(ctx->vm, j->argv[i]);
    free(j->argv);
    free(j);
    if (threw) {
        rt->last_job_failed = true;
        if (prev && prev != ctx) xjs_qjs_borrow(prev);
        return JS_UNDEFINED;
    }
    if (prev && prev != ctx) xjs_qjs_borrow(prev);
    return JS_UNDEFINED;
}

int JS_EnqueueJob(JSContext *ctx, JSJobFunc *job_func, int argc, JSValueConst *argv)
{
    if (!ctx || !ctx->rt || !ctx->vm || !job_func) return -1;
    XjsQjsJob *j = (XjsQjsJob *)calloc(1, sizeof(XjsQjsJob));
    if (!j) { JS_ThrowOutOfMemory(ctx); return -1; }
    j->ctx = ctx;
    j->fn = job_func;
    j->argc = argc;
    if (argc > 0 && argv) {
        j->argv = (JSValue *)malloc((size_t)argc * sizeof(JSValue));
        if (!j->argv) { free(j); JS_ThrowOutOfMemory(ctx); return -1; }
        for (int i = 0; i < argc; i++) {
            j->argv[i] = argv[i];
            xjs_qjs_publish(ctx, argv[i]);
            xjs_pin(ctx->vm, argv[i]);
            if (xjs_qjs_vm_oom(ctx)) {
                for (int k = 0; k < i; k++) xjs_unpin(ctx->vm, j->argv[k]);
                free(j->argv);
                free(j);
                JS_ThrowOutOfMemory(ctx);
                return -1;
            }
        }
    }
    if (!xjs_enqueue_callback(ctx->vm, ctx->job_runner_fn, JS_UNDEFINED) || xjs_qjs_vm_oom(ctx)) {
        for (int i = 0; i < argc; i++) xjs_unpin(ctx->vm, j->argv[i]);
        free(j->argv);
        free(j);
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    if (ctx->rt->jobs_tail) ctx->rt->jobs_tail->next = j;
    else ctx->rt->jobs_head = j;
    ctx->rt->jobs_tail = j;
    return 0;
}

JS_BOOL JS_IsJobPending(JSRuntime *rt)
{
    if (!rt) return 0;
    if (rt->jobs_head) return 1;
    if (rt->primary_ctx && rt->primary_ctx->vm && xjs_has_pending_jobs(rt->primary_ctx->vm)) return 1;
    return 0;
}

int JS_ExecutePendingJob(JSRuntime *rt, JSContext **pctx)
{
    if (!rt) return 0;
    xjs_qjs_tls_rt = rt;
    if (rt->primary_ctx && rt->primary_ctx->vm && xjs_has_pending_jobs(rt->primary_ctx->vm)) {
        rt->last_job_ctx = NULL;
        rt->last_job_failed = false;
        JSContext *prev = xjs_qjs_tls_ctx;
        JSContext *def_ctx = rt->active_ctx ? rt->active_ctx : rt->primary_ctx;
        xjs_qjs_set_active(def_ctx);
        int rc = xjs_step_microtask(rt->primary_ctx->vm);
        if (pctx) *pctx = rt->last_job_ctx ? rt->last_job_ctx : def_ctx;
        if (rt->last_job_failed) rc = -1;
        if (prev && prev != xjs_qjs_tls_ctx) xjs_qjs_borrow(prev);
        else xjs_qjs_tls_ctx = prev;
        return rc;
    }
    if (rt->jobs_head) {
        XjsQjsJob *j = rt->jobs_head;
        rt->jobs_head = j->next;
        if (!rt->jobs_head) rt->jobs_tail = NULL;
        JSContext *ctx = j->ctx;
        if (pctx) *pctx = ctx;
        JSContext *prev = xjs_qjs_tls_ctx;
        xjs_qjs_set_active(ctx);
        JSValue r = j->fn(ctx, j->argc, (JSValueConst *)j->argv);
        bool threw = JS_IsException(r);
        if (!threw) xjs_qjs_consume_host(ctx, r);
        for (int i = 0; i < j->argc; i++) xjs_unpin(ctx->vm, j->argv[i]);
        free(j->argv);
        free(j);
        if (prev && prev != ctx) xjs_qjs_borrow(prev);
        else xjs_qjs_tls_ctx = prev;
        return threw ? -1 : 1;
    }
    if (pctx) *pctx = NULL;
    return 0;
}
