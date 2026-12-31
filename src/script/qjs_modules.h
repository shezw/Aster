/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_QJS_MODULES_H
#define ASTER_QJS_MODULES_H
#include "quickjs.h"
#include <stdbool.h>
/* Private adapter for the pinned QuickJS source; no engine types enter Aster's
 * public ABI. COMPILE_ONLY is required when suppressing dependency resolution. */
#define ASTER_QJS_EVAL_MUTED (1 << 10)
#define ASTER_QJS_HOST_CLASSIC (1 << 11)
JSValue aster_qjs_content_function(JSContext *,int,JSValueConst *,const char *);
JSValue aster_qjs_eval_at(JSContext *,const char *,size_t,const char *,int,uint32_t,uint32_t);
int aster_qjs_running_script_muted(JSContext *);
/* An owned filename atom. The embedder releases it after delivery. */
typedef struct { JSAtom filename; int line, column, muted, captured; } AsterQJSErrorSite;
AsterQJSErrorSite aster_qjs_take_error_site(JSContext *);
AsterQJSErrorSite aster_qjs_current_site(JSContext *);
JSValue aster_qjs_error_text(JSContext *,JSValueConst);
JSValue aster_qjs_error_stack(JSContext *,JSValueConst);
void aster_qjs_consume_module_rejection(JSContext *,JSValueConst);
int aster_qjs_promise_handled(JSValueConst);
int aster_qjs_exchange_reported(JSValueConst,int);
#define ASTER_QJS_MODULE_UNRESOLVED (1 << 8)
#define ASTER_QJS_READ_STORAGE (1 << 9)
int aster_qjs_idb_key_object(JSValueConst);
JSValue aster_qjs_idb_key(JSContext *,JSValueConst);
JSValue aster_qjs_idb_read_key(JSContext *,const uint8_t *,size_t);
JSValue aster_qjs_structured_clone(JSContext *,JSValueConst value,JSValueConst options,int *uncloneable);
uint8_t *aster_qjs_write_storage(JSContext *,size_t *,JSValueConst,int *uncloneable);
/* Only use with a live, flattened JS_ToString result. Do not expose the new
 * Latin-1 string to script until all length bytes have been initialized. */
typedef struct {
    size_t length;
    const uint8_t *bytes;
    const uint16_t *wide;
} AsterQJSStringView;
AsterQJSStringView aster_qjs_string_view(JSValueConst);
void aster_qjs_set_index_only_exotic(JSRuntime *, JSClassID);
static inline bool aster_qjs_ascii_view(JSValueConst val, const char **data, size_t *length)
{
    if (!JS_IsString(val)) return false;
    AsterQJSStringView v = aster_qjs_string_view(val);
    if (!v.bytes) return false;
    for (size_t i = 0; i < v.length; ++i)
        if (v.bytes[i] >= 0x80) return false;
    *data = (const char *)v.bytes;
    *length = v.length;
    return true;
}
JSValue aster_qjs_from_utf16(JSContext *, const uint16_t *, size_t length);
int aster_qjs_readonly_property(JSContext *,int flags,JSAtom);
int aster_qjs_atom_array_index(JSContext *,JSAtom,uint32_t *);
JSValue aster_qjs_object_from_constructor(JSContext *, JSValueConst, JSClassID);
JSValue aster_qjs_new_latin1(JSContext *,size_t length,uint8_t **bytes);
#ifdef XJS_QJS_TAG_MASK
JSValue aster_qjs_dup_traced(JSContext *, JSValueConst);
JSValue aster_qjs_own_traced(JSContext *, JSValue);
void aster_qjs_prepare_teardown(JSContext *);
static inline void aster_qjs_free_traced(JSRuntime *rt, JSValue v) { (void)rt; (void)v; }
static inline void aster_qjs_free_traced_ctx(JSContext *ctx, JSValue v) { (void)ctx; (void)v; }
#else
static inline JSValue aster_qjs_dup_traced(JSContext *ctx, JSValueConst v) { return JS_DupValue(ctx, v); }
static inline JSValue aster_qjs_own_traced(JSContext *ctx, JSValue v) { (void)ctx; return v; }
static inline void aster_qjs_prepare_teardown(JSContext *ctx) { (void)ctx; }
static inline void aster_qjs_free_traced(JSRuntime *rt, JSValue v) { JS_FreeValueRT(rt, v); }
static inline void aster_qjs_free_traced_ctx(JSContext *ctx, JSValue v) { JS_FreeValue(ctx, v); }
#endif
/* A fixed, unshared Web IDL ArrayBufferView. The borrowed bytes are only
 * valid while the view is live and no JavaScript code is called. */
typedef enum {
    ASTER_QJS_INVALID_VIEW, ASTER_QJS_INTEGER_VIEW, ASTER_QJS_OTHER_VIEW
} AsterQJSViewKind;
AsterQJSViewKind aster_qjs_fixed_view(JSValueConst, uint8_t **, size_t *);
typedef void AsterQJSDynamicImport(JSContext *,const char *base,const char *specifier,
                                 JSValueConst attributes,JSValueConst resolving[2],void *);
void aster_qjs_set_dynamic_import(JSRuntime *,AsterQJSDynamicImport *,void *);
int aster_qjs_enable_regexp_captures(JSContext *);
int aster_qjs_module_request_count(JSValueConst);
JSValue aster_qjs_module_request(JSContext *,JSValueConst,unsigned index);
JSValue aster_qjs_module_request_attributes(JSContext *,JSValueConst,unsigned index);
JSValue aster_qjs_new_json_module(JSContext *,const char *name,JSValue val);
int aster_qjs_module_bind(JSValueConst module,unsigned index,JSValueConst dependency);
int aster_qjs_module_ready(JSValueConst);
JSValue aster_qjs_module_namespace_promise(JSContext *,JSValueConst module,JSValueConst evaluation);

typedef struct {
    uint32_t func_id;
    uint32_t bc_len;
    uint16_t arg_count;
    uint16_t var_count;
    uint16_t stack_size;
    uint8_t  flags; /* bit0: eval, bit1: generator, bit2: async, bit3: has_try */
    uint32_t ops_total;
    uint32_t ops_native_direct;
    uint32_t ops_native_helper;
    uint32_t ops_fallback;
} AsterQJSFuncInfo;

typedef struct {
    uint32_t func_count;
    uint32_t native_func_count;
    uint32_t fallback_func_count;
    uint32_t eval_func_count;
    uint32_t gen_async_func_count;
    uint64_t total_bc_bytes;
    uint64_t ops_total;
    uint64_t ops_native_direct;
    uint64_t ops_native_helper;
    uint64_t ops_fallback;
    uint64_t op_hist[256];
} AsterQJSBcStats;

typedef void (*AsterQJSFuncVisitor)(const AsterQJSFuncInfo *info, void *opaque);
int aster_qjs_inspect_bytecode(JSContext *ctx, JSValueConst obj,
                               AsterQJSBcStats *stats,
                               AsterQJSFuncVisitor visitor, void *opaque);

/* ---- PBT Multi-Arch NATV Execution Engine ABI ---- */

typedef struct AsterJitState AsterJitState;
typedef struct AsterJsAbiTable AsterJsAbiTable;
typedef void (*AsterJitEntry)(AsterJitState *st);

struct AsterJitState {
    JSContext *ctx;
    void *sf;                    /* JSStackFrame * */
    JSValue *sp;                 /* Operand stack pointer (in/out) */
    void *b;                     /* JSFunctionBytecode * */
    const AsterJsAbiTable *abi;  /* Zero-reloc ABI helper table */
    void *var_refs;              /* JSVarRef ** (closure vars of cur_func) */
    JSValue *orig_argv;          /* Original argv for arguments/...rest */
    const uint8_t *bailout_pc;   /* Set when status == 2 (OSR bailout) */
    int32_t orig_argc;
    int32_t status;              /* 0=return, 1=exception, 2=bailout_to_interp */
    JSValue ret_val;             /* Valid when status == 0 */
    JSValue this_obj;
    JSValue new_target;
};

struct AsterJsAbiTable {
    void (*free_val)(JSContext *ctx, void *ptr, int32_t tag);
    int (*poll_interrupts)(JSContext *ctx);
    int (*op_to_bool)(AsterJitState *st, JSValue *sp);
    JSValue *(*op_binop)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_unop)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_loc_arith)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_field)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_array)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_call)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_misc)(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode);
    JSValue *(*op_tdz_error)(AsterJitState *st, JSValue *sp, uint32_t pc_off);
};

typedef struct {
    uint16_t ptr_size;
    uint16_t jsvalue_size;
    uint16_t jsvalue_tag_off;
    uint16_t prop_ic_size;
    uint16_t st_ctx, st_sf, st_sp, st_b, st_abi, st_var_refs, st_bailout_pc, st_status, st_ret_val;
    uint16_t sf_arg_buf, sf_var_buf, sf_cur_pc;
    uint16_t bc_buf, bc_cpool, bc_ic, bc_ic_count;
    uint16_t obj_shape, obj_prop;
    uint16_t shape_id;
    uint16_t ic_shape_id, ic_idx, ic_flags;
    uint16_t var_ref_pvalue;
    uint16_t ctx_interrupt_counter;
} AsterQJSLayout;

typedef struct {
    void *func_bc;               /* JSFunctionBytecode * */
    const uint8_t *bc_buf;
    uint32_t func_id;
    uint32_t bc_len;
    uint16_t arg_count;
    uint16_t var_count;
    uint16_t stack_size;
    uint8_t  flags;              /* bit0: eval, bit1: gen, bit2: async, bit3: has_try */
} AsterQJSTreeFunc;

void aster_qjs_get_layout(AsterQJSLayout *out);
uint64_t aster_qjs_layout_hash(const AsterQJSLayout *lay);
const AsterJsAbiTable *aster_qjs_get_abi_table(void);
int aster_qjs_collect_funcs(JSContext *ctx, JSValueConst obj,
                            AsterQJSTreeFunc **out_funcs, uint32_t *out_count);
void aster_qjs_free_funcs(JSContext *ctx, AsterQJSTreeFunc *funcs);
void aster_qjs_bind_jit_entry(void *func_bc, AsterJitEntry entry);
void aster_qjs_register_jit_pool(JSRuntime *rt, void *base, size_t len,
                                 void (*free_fn)(void *, size_t));
#endif
