/*
 * XJS Engine — Internal Shared State for QuickJS-API Shim & Aster Hooks
 * projects/xjs/bridge/qjs_compat/xjs_qjs_internal.h
 */
#ifndef XJS_QJS_INTERNAL_H
#define XJS_QJS_INTERNAL_H

#include "quickjs.h"
#include "xjs.h"
#include "xjs_stdlib.h"
#include <stdlib.h>
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
#include "xjs_embed_alloc.h"
#endif

typedef struct XjsQjsAtomEntry {
    char    *str;
    size_t   len;
    bool     is_symbol;
    bool     is_rom;
    uint32_t sym_id;
    uint32_t refcount;
} XjsQjsAtomEntry;

typedef struct XjsQjsClassTag {
    JSRuntime *rt;
    JSClassID  cid;
} XjsQjsClassTag;

/* A canonical array index excludes leading zeros and 2^32 - 1. */
static inline bool xjs_qjs_parse_index(const char *s, size_t len, uint32_t *out)
{
    if (!s || len == 0 || len > 10 || (len > 1 && s[0] == '0')) return false;
    uint64_t value = 0;
    for (size_t i = 0; i < len; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        value = value * 10 + (unsigned)(s[i] - '0');
    }
    if (value >= UINT32_MAX) return false;
    if (out) *out = (uint32_t)value;
    return true;
}

typedef struct XjsQjsClassSlot {
    bool                 registered;
    bool                 index_only_exotic;
    JSClassDef           def;
    JSClassExoticMethods exotic_copy;
    bool                 has_exotic;
    bool                 in_exotic_get;
    bool                 in_exotic_set;
    bool                 in_exotic_has;
    bool                 in_exotic_del;
    bool                 in_exotic_keys;
    bool                 in_exotic_desc;
    bool                 in_exotic_define;
    bool                 in_exotic_prevent;
    bool                 in_exotic_extensible;
    uint16_t             xjs_host_class_id;
    JSRuntime           *rt;
    JSClassID            qjs_class_id;
    XjsQjsClassTag      *tag;
} XjsQjsClassSlot;

typedef struct XjsQjsJob {
    JSContext       *ctx;
    JSJobFunc       *fn;
    int              argc;
    JSValue         *argv;
    struct XjsQjsJob *next;
} XjsQjsJob;

typedef struct XjsQjsWideView {
    JSValue                val;
    uint16_t              *u16;
    size_t                 u16_len;
    struct XjsQjsWideView *next;
} XjsQjsWideView;

typedef struct XjsQjsCFuncData {
    JSContext       *ctx;
    JSCFunctionEnum  cproto;
    int              magic;
    int              length;
    JSCFunctionType  fn;
    JSCFunctionData *data_fn;
    int              data_len;
    JSValue         *data;
    struct XjsQjsCFuncData *next;
} XjsQjsCFuncData;

typedef struct XjsQjsCompiledUnit {
    const uint8_t *bytecode;
    size_t         len;
    char          *filename;
    bool           owns_bytecode;
    bool           is_module;
    bool           muted;
    bool           linked;
    bool           ready;
    bool           in_run_stack;
    uint8_t        eval_state; /* 0=unstarted, 1=started, 2=evaluated, 3=failed */
    XjsVal         fn_val;
    XjsVal         factory_fn;
    XjsVal         eval_promise;
    XjsModuleMeta  mod_meta;
    JSValue       *req_deps;
    uint8_t       *req_bound;
    uint32_t      *star_deps;
    uint32_t       star_count;
    uint32_t       star_cap;
    JSValue        namespace_obj;
    JSValue        import_meta;
    JSValue        json_val;
    bool           is_json_module;
    bool           evaluated;
    JSValue        self_val;
} XjsQjsCompiledUnit;

struct JSRuntime {
    JSMallocFunctions mf;
    JSMallocState     malloc_state;
    bool              has_custom_mf;
    void             *opaque;
    size_t            memory_limit;
    size_t            gc_threshold;
    size_t            max_stack_size;
    int               strip_flags;
    bool              strip_explicit;
    bool              lazy_compile;

    XjsQjsAtomEntry  *atoms;
    uint32_t          atoms_len;
    uint32_t          atoms_cap;
    uint32_t          atom_free_head;
    uint32_t         *atom_ht;
    uint32_t          atom_ht_cap;
    uint32_t          atom_ht_used;

    XjsQjsClassSlot  *classes;
    uint32_t          classes_cap;

    JSContext        *primary_ctx;
    JSContext        *active_ctx;
    JSContext        *retired_ctxs;
    JSContext        *last_job_ctx;
    bool              last_job_failed;

    JSHostPromiseRejectionTracker *rej_tracker;
    void             *rej_opaque;
    JSInterruptHandler *interrupt_fn;
    void             *interrupt_opaque;

    JSModuleNormalizeFunc *mod_norm;
    JSModuleLoaderFunc    *mod_loader;
    JSModuleLoaderFunc2   *mod_loader2;
    JSModuleCheckSupportedImportAttributes *mod_check_attrs;
    void                  *mod_opaque;

    void (*dyn_import_fn)(JSContext *, const char *, const char *, JSValueConst, JSValueConst[2], void *);
    void *dyn_import_opaque;

    XjsQjsJob        *jobs_head;
    XjsQjsJob        *jobs_tail;
    XjsQjsWideView   *wide_views;
    uint32_t          wide_views_cnt;

    /* Borrowed by JS_ToCStringLen2 until the matching JS_FreeCString.
     * A nested call or collection must never overwrite an active view. */
    uint32_t          in_gc_cb;
    uint8_t           cstr_used;
    char              cstr[4][32];
    const char       *cstr_ptrs[4];
    JSValue           cstr_vals[4];
    uint8_t           small_used;
    _Alignas(8) uint8_t small_slots[8][128];
};

struct JSContext {
    JSRuntime        *rt;
    JSContext        *next_ctx;
    XjsVm            *vm;
    XjsRealm         *realm;
    bool              owns_vm;
    bool              retired;
    void             *opaque;
    uint32_t          refcount;
    JSValue           fast_dup_cand;
    uint32_t          fast_dup_cnt;

    /* Only newly created, unpublished wrappers can be released on the last
     * native pin. An index collision abandons the old candidate to the GC.
     * No allocation, no change to JSValue or to the VM object layout. */
    uint64_t          local_mask;
    uint32_t          local_slot[64];
    JSValue          *class_protos;
    uint32_t          class_protos_cap;

    uint16_t         *host_class_ids;
    uint32_t          host_class_ids_cap;

    uint16_t          unit_host_class;
    uint16_t          module_host_class;
    JSValue           oom_error;
    XjsQjsCompiledUnit *active_mod_unit;
    XjsVal            mod_def_fn;
    XjsVal            mod_star_fn;
    XjsVal            mod_run_fn;
    XjsVal            job_runner_fn;

    XjsQjsCFuncData  *cfuncs_head;
    JSValue           pending_latin1_val;
    size_t            pending_latin1_len;

    /* Current script / error site tracking */
    char             *cur_filename;
    int               cur_line;
    int               cur_col;
    int               cur_muted;
    int               err_captured;
    char             *err_filename;
    int               err_line;
    int               err_col;
    int               err_muted;
};

/* Thread-local active context & runtime for context-less QuickJS & embed alloc calls */
extern _Thread_local JSContext *xjs_qjs_tls_ctx;
extern _Thread_local JSRuntime *xjs_qjs_tls_rt;

static inline void xjs_qjs_flush_latin1(JSContext *ctx)
{
    if (ctx && ctx->pending_latin1_val != 0) {
        JSValue sv = ctx->pending_latin1_val;
        size_t len = ctx->pending_latin1_len;
        ctx->pending_latin1_val = 0;
        ctx->pending_latin1_len = 0;
        if (ctx->vm) xjs_finalize_latin1_buffer(ctx->vm, sv, len);
    }
}

/* Use set_active by default. A call that can transfer references to the VM
 * invalidates all candidates. Only use borrow for a known boundary, and
 * publish every value that can escape through it, including receivers,
 * prototype links, native results and user-defined conversions. */
static inline void xjs_qjs_borrow(JSContext *ctx)
{
    if (ctx) {
        xjs_qjs_flush_latin1(ctx);
        if (xjs_qjs_tls_ctx != ctx) xjs_qjs_tls_ctx = ctx;
        if (ctx->rt) {
            if (xjs_qjs_tls_rt != ctx->rt) xjs_qjs_tls_rt = ctx->rt;
            if (ctx->rt->active_ctx != ctx) {
                ctx->rt->active_ctx = ctx;
                if (ctx->vm && ctx->realm) xjs_realm_activate(ctx->vm, ctx->realm);
            }
        }
    }
}

static inline void xjs_qjs_flush_fast_dup(JSContext *ctx)
{
    if (ctx && ctx->fast_dup_cnt) {
        ctx->fast_dup_cnt = 0;
        if (ctx->vm) xjs_pin(ctx->vm, ctx->fast_dup_cand);
    }
}

static inline void xjs_qjs_publish(JSContext *ctx, JSValue v)
{
    if (ctx && ctx->local_mask && (v & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_OBJ) {
        unsigned i = (unsigned)v & 63;
        if (ctx->local_slot[i] == (uint32_t)v) ctx->local_mask &= ~(UINT64_C(1) << i);
    }
}

static inline void xjs_qjs_set_active(JSContext *ctx)
{
    xjs_qjs_flush_fast_dup(ctx);
    xjs_qjs_borrow(ctx);
    if (ctx) ctx->local_mask = 0;
}

/* All numbers and the singleton primitives sort at or below JS_UNINITIALIZED.
 * Symbols and heap BigInts share the primitive tag and still need rooting. */
static inline bool xjs_qjs_may_need_root(JSValueConst v)
{
    return v > JS_UNINITIALIZED;
}

static inline bool xjs_qjs_needs_pin(JSContext *ctx, JSValue v)
{
#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
    return ctx && ctx->vm && xjs_qjs_may_need_root(v);
#else
    return (v & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_OBJ && ctx && ctx->vm && xjs_obj_get_class_id(ctx->vm, v) != 0;
#endif
}

static inline void xjs_qjs_own_host(JSContext *ctx, JSValue v)
{
    xjs_qjs_publish(ctx, v);
    if (xjs_qjs_needs_pin(ctx, v))
        xjs_pin(ctx->vm, v);
}

static inline void xjs_qjs_consume_host(JSContext *ctx, JSValue v)
{
    xjs_qjs_publish(ctx, v);
    if (xjs_qjs_needs_pin(ctx, v))
        xjs_unpin(ctx->vm, v);
}

XjsVal xjs_qjs_atom_to_xjs_key(JSContext *ctx, JSAtom atom);
JSAtom xjs_qjs_xjs_key_to_atom(JSContext *ctx, XjsVal key);
XjsVal xjs_qjs_name_to_xjs_key(JSContext *ctx, const char *name);
XjsQjsClassSlot *xjs_qjs_get_class_slot(JSRuntime *rt, JSClassID cid);
uint16_t xjs_qjs_ensure_host_class(JSContext *ctx, JSClassID cid);
void xjs_qjs_set_index_only_exotic(JSRuntime *rt, JSClassID cid);
void xjs_host_exotic_indices_only(XjsVm *vm, uint16_t class_id);
XjsQjsCompiledUnit *xjs_qjs_get_unit(JSContext *ctx, JSValueConst v);
XjsQjsCompiledUnit *xjs_qjs_mod_to_unit(JSContext *ctx, JSModuleDef *m);
JSValue xjs_qjs_make_unit(JSContext *ctx, XjsQjsCompiledUnit *u);
XjsQjsCompiledUnit *xjs_qjs_new_unit(const char *name);
JSValue xjs_qjs_eval_source_internal(JSContext *ctx, const char *input, size_t len,
                                     const char *filename, int eval_flags, uint32_t line_no, uint32_t col_no);
JSValue xjs_qjs_dynamic_import_call(JSContext *ctx, const char *base_override, int argc, const XjsVal *argv);
JSValue xjs_qjs_read_storage_bytes(JSContext *ctx, const uint8_t *buf, size_t len,
                                   const JSValue *transfers, uint32_t transfer_count, bool pin_root);

#endif /* XJS_QJS_INTERNAL_H */
