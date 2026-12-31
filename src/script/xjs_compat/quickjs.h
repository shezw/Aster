/*
 * XJS Engine — QuickJS-Compatible C11 Embedding Header for Aster
 * projects/xjs/bridge/qjs_compat/quickjs.h
 *
 * Drop-in replacement for QuickJS's `quickjs.h` backed by pure-CX `libxjs`.
 * JSValue is a 64-bit NaN-boxed XjsVal directly (zero wrapper allocation).
 */
#ifndef QUICKJS_H
#define QUICKJS_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef JS_BOOL
#define JS_BOOL int
#endif

#if defined(__GNUC__) || defined(__clang__)
#define __js_printf_like(f, a) __attribute__((format(printf, f, a)))
#else
#define __js_printf_like(f, a)
#endif

typedef struct JSRuntime JSRuntime;
typedef struct JSContext JSContext;
typedef struct JSObject JSObject;
typedef struct JSClass JSClass;
typedef struct JSModuleDef JSModuleDef;
typedef struct JSGCObjectHeader JSGCObjectHeader;

typedef uint32_t JSClassID;
typedef uint32_t JSAtom;
typedef uint64_t JSValue;
typedef uint64_t JSValueConst;

/* ─── NaN-Boxed XjsVal <-> QuickJS Tag Mapping ──────────────────────────── */
#define XJS_QJS_TAG_MASK    UINT64_C(0xFFFF000000000000)
#define XJS_QJS_QNAN_PREFIX UINT64_C(0xFFF8000000000000)
#define XJS_QJS_TAG_INT32   UINT64_C(0xFFF8000000000000)
#define XJS_QJS_TAG_PRIM    UINT64_C(0xFFF9000000000000)
#define XJS_QJS_TAG_OBJ     UINT64_C(0xFFFA000000000000)
#define XJS_QJS_TAG_ARR     UINT64_C(0xFFFB000000000000)
#define XJS_QJS_TAG_STR     UINT64_C(0xFFFC000000000000)
#define XJS_QJS_TAG_FUNC    UINT64_C(0xFFFD000000000000)
#define XJS_QJS_TAG_TYPED   UINT64_C(0xFFFE000000000000)
#define XJS_QJS_TAG_PROMISE UINT64_C(0xFFFF000000000000)
#define XJS_QJS_CANON_NAN   UINT64_C(0x7FF8000000000000)

#define JS_UNDEFINED     UINT64_C(0xFFF9000000000000)
#define JS_NULL          UINT64_C(0xFFF9000000000001)
#define JS_FALSE         UINT64_C(0xFFF9000000000002)
#define JS_TRUE          UINT64_C(0xFFF9000000000003)
#define JS_EXCEPTION     UINT64_C(0xFFF9000000000004)
#define JS_UNINITIALIZED UINT64_C(0xFFF9000000000005)

enum {
    JS_TAG_FIRST             = -9,
    JS_TAG_BIG_INT           = -9,
    JS_TAG_SYMBOL            = -8,
    JS_TAG_STRING            = -7,
    JS_TAG_MODULE            = -3,
    JS_TAG_FUNCTION_BYTECODE = -2,
    JS_TAG_OBJECT            = -1,

    JS_TAG_INT               = 0,
    JS_TAG_BOOL              = 1,
    JS_TAG_NULL              = 2,
    JS_TAG_UNDEFINED         = 3,
    JS_TAG_UNINITIALIZED     = 4,
    JS_TAG_CATCH_OFFSET      = 5,
    JS_TAG_EXCEPTION         = 6,
    JS_TAG_SHORT_BIG_INT     = 7,
    JS_TAG_FLOAT64           = 8
};

static inline int JS_VALUE_GET_TAG(JSValueConst v)
{
    uint64_t hi = v & XJS_QJS_TAG_MASK;
    if ((v & XJS_QJS_QNAN_PREFIX) != XJS_QJS_QNAN_PREFIX) return JS_TAG_FLOAT64;
    if (hi == XJS_QJS_TAG_INT32) return JS_TAG_INT;
    if (hi == XJS_QJS_TAG_STR)   return JS_TAG_STRING;
    if (hi == XJS_QJS_TAG_PRIM) {
        uint32_t lo = (uint32_t)v;
        if (lo == 0u) return JS_TAG_UNDEFINED;
        if (lo == 1u) return JS_TAG_NULL;
        if (lo == 2u || lo == 3u) return JS_TAG_BOOL;
        if (lo == 4u) return JS_TAG_EXCEPTION;
        if (lo == 5u) return JS_TAG_UNINITIALIZED;
        if (lo & 0x80000000u) return JS_TAG_SYMBOL;
        if (lo & 0x40000000u) return JS_TAG_BIG_INT;
        if (lo & 0x20000000u) return JS_TAG_CATCH_OFFSET;
        return JS_TAG_UNDEFINED;
    }
    return JS_TAG_OBJECT;
}

static inline int JS_VALUE_GET_NORM_TAG(JSValueConst v) { return JS_VALUE_GET_TAG(v); }

static inline int32_t JS_VALUE_GET_INT(JSValueConst v)
{
    return (int32_t)(uint32_t)v;
}

static inline JS_BOOL JS_VALUE_GET_BOOL(JSValueConst v)
{
    return v == JS_TRUE;
}

static inline double JS_VALUE_GET_FLOAT64(JSValueConst v)
{
    if ((v & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_INT32) return (double)(int32_t)(uint32_t)v;
    double d = 0.0;
    memcpy(&d, &v, sizeof(d));
    return d;
}

static inline void *JS_VALUE_GET_PTR(JSValueConst v)
{
    return (void *)(uintptr_t)v;
}

static inline JS_BOOL JS_IsNumber(JSValueConst v)
{
    return v < XJS_QJS_TAG_PRIM;
}
static inline JS_BOOL JS_IsBigInt(JSContext *ctx, JSValueConst v)
{
    (void)ctx;
    int tag = JS_VALUE_GET_TAG(v);
    return tag == JS_TAG_BIG_INT || tag == JS_TAG_SHORT_BIG_INT;
}
static inline JS_BOOL JS_IsBool(JSValueConst v)          { return v == JS_TRUE || v == JS_FALSE; }
static inline JS_BOOL JS_IsNull(JSValueConst v)          { return v == JS_NULL; }
static inline JS_BOOL JS_IsUndefined(JSValueConst v)     { return v == JS_UNDEFINED; }
static inline JS_BOOL JS_IsException(JSValueConst v)     { return v == JS_EXCEPTION; }
static inline JS_BOOL JS_IsUninitialized(JSValueConst v) { return v == JS_UNINITIALIZED; }
static inline JS_BOOL JS_IsString(JSValueConst v)        { return (v & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_STR; }
static inline JS_BOOL JS_IsSymbol(JSValueConst v)        { return JS_VALUE_GET_TAG(v) == JS_TAG_SYMBOL; }
static inline JS_BOOL JS_IsObject(JSValueConst v)
{
    return v >= XJS_QJS_TAG_OBJ && (v & XJS_QJS_TAG_MASK) != XJS_QJS_TAG_STR;
}

static inline JSValue JS_NewBool(JSContext *ctx, JS_BOOL val)
{
    (void)ctx;
    return val ? JS_TRUE : JS_FALSE;
}
static inline JSValue JS_NewInt32(JSContext *ctx, int32_t val)
{
    (void)ctx;
    return XJS_QJS_TAG_INT32 | (uint64_t)(uint32_t)val;
}
static inline JSValue JS_NewCatchOffset(JSContext *ctx, int32_t val)
{
    (void)ctx;
    return XJS_QJS_TAG_PRIM | (uint64_t)(0x20000000u | ((uint32_t)val & 0x1FFFFFFFu));
}
static inline JSValue JS_NewFloat64(JSContext *ctx, double d)
{
    (void)ctx;
    if (d != d) return XJS_QJS_CANON_NAN;
    if (d >= -2147483648.0 && d <= 2147483647.0) {
        int32_t iv = (int32_t)d;
        if ((double)iv == d) {
            uint64_t bits = 0;
            memcpy(&bits, &d, 8);
            if (iv != 0 || bits == 0) return XJS_QJS_TAG_INT32 | (uint64_t)(uint32_t)iv;
        }
    }
    uint64_t bits = 0;
    memcpy(&bits, &d, 8);
    if ((bits & XJS_QJS_QNAN_PREFIX) == XJS_QJS_QNAN_PREFIX) return XJS_QJS_CANON_NAN;
    return bits;
}
static inline JSValue JS_NewInt64(JSContext *ctx, int64_t val)
{
    if (val >= INT32_MIN && val <= INT32_MAX) return JS_NewInt32(ctx, (int32_t)val);
    return JS_NewFloat64(ctx, (double)val);
}
static inline JSValue JS_NewUint32(JSContext *ctx, uint32_t val)
{
    if (val <= 0x7FFFFFFFu) return JS_NewInt32(ctx, (int32_t)val);
    return JS_NewFloat64(ctx, (double)val);
}

/* ─── Property & Eval Flags ─────────────────────────────────────────────── */
#define JS_PROP_CONFIGURABLE  (1 << 0)
#define JS_PROP_WRITABLE      (1 << 1)
#define JS_PROP_ENUMERABLE    (1 << 2)
#define JS_PROP_C_W_E         (JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE | JS_PROP_ENUMERABLE)
#define JS_PROP_LENGTH        (1 << 3)
#define JS_PROP_TMASK         (3 << 4)
#define JS_PROP_NORMAL        (0 << 4)
#define JS_PROP_GETSET        (1 << 4)
#define JS_PROP_VARREF        (2 << 4)
#define JS_PROP_AUTOINIT      (3 << 4)

#define JS_PROP_HAS_SHIFT        8
#define JS_PROP_HAS_CONFIGURABLE (1 << 8)
#define JS_PROP_HAS_WRITABLE     (1 << 9)
#define JS_PROP_HAS_ENUMERABLE   (1 << 10)
#define JS_PROP_HAS_GET          (1 << 11)
#define JS_PROP_HAS_SET          (1 << 12)
#define JS_PROP_HAS_VALUE        (1 << 13)
#define JS_PROP_THROW            (1 << 14)
#define JS_PROP_THROW_STRICT     (1 << 15)
#define JS_PROP_NO_ADD           (1 << 16)
#define JS_PROP_NO_EXOTIC        (1 << 17)

#define JS_GPN_STRING_MASK  (1 << 0)
#define JS_GPN_SYMBOL_MASK  (1 << 1)
#define JS_GPN_PRIVATE_MASK (1 << 2)
#define JS_GPN_ENUM_ONLY    (1 << 4)
#define JS_GPN_SET_ENUM     (1 << 5)

#define JS_EVAL_TYPE_GLOBAL     (0 << 0)
#define JS_EVAL_TYPE_MODULE     (1 << 0)
#define JS_EVAL_TYPE_DIRECT     (2 << 0)
#define JS_EVAL_TYPE_INDIRECT   (3 << 0)
#define JS_EVAL_TYPE_MASK       (3 << 0)
#define JS_EVAL_FLAG_STRICT     (1 << 3)
#define JS_EVAL_FLAG_UNUSED     (1 << 4)
#define JS_EVAL_FLAG_COMPILE_ONLY (1 << 5)
#define JS_EVAL_FLAG_BACKTRACE_BARRIER (1 << 6)
#define JS_EVAL_FLAG_ASYNC      (1 << 7)

#define JS_STRIP_SOURCE (1 << 0)
#define JS_STRIP_DEBUG  (1 << 1)

#define JS_WRITE_OBJ_BYTECODE  (1 << 0)
#define JS_WRITE_OBJ_BSWAP     (1 << 1)
#define JS_WRITE_OBJ_SAB       (1 << 2)
#define JS_WRITE_OBJ_REFERENCE (1 << 3)

#define JS_READ_OBJ_BYTECODE  (1 << 0)
#define JS_READ_OBJ_ROM_DATA  (1 << 1)
#define JS_READ_OBJ_SAB       (1 << 2)
#define JS_READ_OBJ_REFERENCE (1 << 3)

#define JS_PARSE_JSON_EXT (1 << 0)
#define JS_INVALID_CLASS_ID 0
#define JS_ATOM_NULL 0
#define JS_CALL_FLAG_CONSTRUCTOR (1 << 0)

/* ─── Callback & Struct Definitions ─────────────────────────────────────── */
typedef JSValue JSCFunction(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv);
typedef JSValue JSCFunctionMagic(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic);
typedef JSValue JSCFunctionData(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic, JSValue *func_data);

typedef struct JSMallocState {
    size_t malloc_count;
    size_t malloc_size;
    size_t malloc_limit;
    void *opaque;
} JSMallocState;

typedef struct JSMallocFunctions {
    void *(*js_malloc)(JSMallocState *s, size_t size);
    void (*js_free)(JSMallocState *s, void *ptr);
    void *(*js_realloc)(JSMallocState *s, void *ptr, size_t size);
    size_t (*js_malloc_usable_size)(const void *ptr);
} JSMallocFunctions;

typedef struct JSMemoryUsage {
    int64_t malloc_size, malloc_limit, memory_used_size;
    int64_t malloc_count;
    int64_t memory_used_count;
    int64_t atom_count, atom_size;
    int64_t str_count, str_size;
    int64_t obj_count, obj_size;
    int64_t prop_count, prop_size;
    int64_t shape_count, shape_size;
    int64_t js_func_count, js_func_size, js_func_code_size;
    int64_t js_func_pc2line_count, js_func_pc2line_size;
    int64_t c_func_count, array_count;
    int64_t fast_array_count, fast_array_elements;
    int64_t binary_object_count, binary_object_size;
} JSMemoryUsage;

typedef void JS_MarkFunc(JSRuntime *rt, JSGCObjectHeader *gp);
typedef void JSClassFinalizer(JSRuntime *rt, JSValue val);
typedef void JSClassGCMark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func);
typedef JSValue JSClassCall(JSContext *ctx, JSValueConst func_obj,
                            JSValueConst this_val, int argc, JSValueConst *argv,
                            int flags);

typedef struct JSPropertyEnum {
    JS_BOOL is_enumerable;
    JSAtom atom;
} JSPropertyEnum;

typedef struct JSPropertyDescriptor {
    int flags;
    JSValue value;
    JSValue getter;
    JSValue setter;
} JSPropertyDescriptor;

typedef struct JSClassExoticMethods {
    int (*get_own_property)(JSContext *ctx, JSPropertyDescriptor *desc,
                            JSValueConst obj, JSAtom prop);
    int (*get_own_property_names)(JSContext *ctx, JSPropertyEnum **ptab,
                                  uint32_t *plen, JSValueConst obj);
    int (*delete_property)(JSContext *ctx, JSValueConst obj, JSAtom prop);
    int (*define_own_property)(JSContext *ctx, JSValueConst this_obj,
                               JSAtom prop, JSValueConst val,
                               JSValueConst getter, JSValueConst setter,
                               int flags);
    int (*has_property)(JSContext *ctx, JSValueConst obj, JSAtom atom);
    JSValue (*get_property)(JSContext *ctx, JSValueConst obj, JSAtom atom,
                            JSValueConst receiver);
    int (*set_property)(JSContext *ctx, JSValueConst obj, JSAtom atom,
                        JSValueConst value, JSValueConst receiver, int flags);
    JSValue (*get_prototype)(JSContext *ctx, JSValueConst obj);
    int (*set_prototype)(JSContext *ctx, JSValueConst obj, JSValueConst proto_val);
    int (*is_extensible)(JSContext *ctx, JSValueConst obj);
    int (*prevent_extensions)(JSContext *ctx, JSValueConst obj);
} JSClassExoticMethods;

typedef struct JSClassDef {
    const char *class_name;
    JSClassFinalizer *finalizer;
    JSClassGCMark *gc_mark;
    JSClassCall *call;
    JSClassExoticMethods *exotic;
} JSClassDef;

typedef enum JSTypedArrayEnum {
    JS_TYPED_ARRAY_UINT8C = 0,
    JS_TYPED_ARRAY_INT8,
    JS_TYPED_ARRAY_UINT8,
    JS_TYPED_ARRAY_INT16,
    JS_TYPED_ARRAY_UINT16,
    JS_TYPED_ARRAY_INT32,
    JS_TYPED_ARRAY_UINT32,
    JS_TYPED_ARRAY_BIG_INT64,
    JS_TYPED_ARRAY_BIG_UINT64,
    JS_TYPED_ARRAY_FLOAT16,
    JS_TYPED_ARRAY_FLOAT32,
    JS_TYPED_ARRAY_FLOAT64
} JSTypedArrayEnum;

typedef enum JSPromiseStateEnum {
    JS_PROMISE_PENDING = 0,
    JS_PROMISE_FULFILLED = 1,
    JS_PROMISE_REJECTED = 2
} JSPromiseStateEnum;

typedef enum JSCFunctionEnum {
    JS_CFUNC_generic,
    JS_CFUNC_generic_magic,
    JS_CFUNC_constructor,
    JS_CFUNC_constructor_magic,
    JS_CFUNC_constructor_or_func,
    JS_CFUNC_constructor_or_func_magic,
    JS_CFUNC_constructor_or_func_flags,
    JS_CFUNC_f_f,
    JS_CFUNC_f_f_f,
    JS_CFUNC_getter,
    JS_CFUNC_setter,
    JS_CFUNC_getter_magic,
    JS_CFUNC_setter_magic,
    JS_CFUNC_iterator_next
} JSCFunctionEnum;

typedef union JSCFunctionType {
    JSCFunction *generic;
    JSValue (*generic_magic)(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic);
    JSCFunction *constructor;
    JSValue (*constructor_magic)(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int magic);
    JSCFunction *constructor_or_func;
    JSValue (*constructor_or_func_flags)(JSContext *ctx, JSValueConst func_obj, JSValueConst this_val, int argc, JSValueConst *argv, int flags);
    double (*f_f)(double);
    double (*f_f_f)(double, double);
    JSValue (*getter)(JSContext *ctx, JSValueConst this_val);
    JSValue (*setter)(JSContext *ctx, JSValueConst this_val, JSValueConst val);
    JSValue (*getter_magic)(JSContext *ctx, JSValueConst this_val, int magic);
    JSValue (*setter_magic)(JSContext *ctx, JSValueConst this_val, JSValueConst val, int magic);
    JSValue (*iterator_next)(JSContext *ctx, JSValueConst this_val,
                             int argc, JSValueConst *argv, int *pdone, int magic);
} JSCFunctionType;

typedef struct JSCFunctionListEntry {
    const char *name;
    uint8_t prop_flags;
    uint8_t def_type;
    int16_t magic;
    union {
        struct {
            uint8_t length;
            uint8_t cproto;
            JSCFunctionType cfunc;
        } func;
        struct {
            JSCFunctionType get;
            JSCFunctionType set;
        } getset;
        struct {
            const char *name;
            int base;
        } alias;
        struct {
            const struct JSCFunctionListEntry *tab;
            int len;
        } prop_list;
        const char *str;
        int32_t i32;
        int64_t i64;
        double f64;
    } u;
} JSCFunctionListEntry;

#define JS_DEF_CFUNC          0
#define JS_DEF_CGETSET        1
#define JS_DEF_CGETSET_MAGIC  2
#define JS_DEF_PROP_STRING    3
#define JS_DEF_PROP_INT32     4
#define JS_DEF_PROP_INT64     5
#define JS_DEF_PROP_DOUBLE    6
#define JS_DEF_PROP_UNDEFINED 7
#define JS_DEF_OBJECT         8
#define JS_DEF_ALIAS          9
#define JS_DEF_PROP_ATOM     10
#define JS_DEF_PROP_BOOL     11

#define JS_CFUNC_DEF(name, length, func1) \
    { name, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE, JS_DEF_CFUNC, 0, { .func = { length, JS_CFUNC_generic, { .generic = func1 } } } }
#define JS_CFUNC_MAGIC_DEF(name, length, func1, magic) \
    { name, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE, JS_DEF_CFUNC, magic, { .func = { length, JS_CFUNC_generic_magic, { .generic_magic = func1 } } } }
#define JS_CFUNC_SPECIAL_DEF(name, length, cproto, func1) \
    { name, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE, JS_DEF_CFUNC, 0, { .func = { length, JS_CFUNC_ ## cproto, { .cproto = func1 } } } }
#define JS_CGETSET_DEF(name, fgetter, fsetter) \
    { name, JS_PROP_CONFIGURABLE, JS_DEF_CGETSET, 0, { .getset = { { .getter = fgetter }, { .setter = fsetter } } } }
#define JS_CGETSET_MAGIC_DEF(name, fgetter, fsetter, magic) \
    { name, JS_PROP_CONFIGURABLE, JS_DEF_CGETSET_MAGIC, magic, { .getset = { { .getter_magic = fgetter }, { .setter_magic = fsetter } } } }
#define JS_PROP_STRING_DEF(name, cstr, prop_flags) \
    { name, prop_flags, JS_DEF_PROP_STRING, 0, { .str = cstr } }
#define JS_PROP_INT32_DEF(name, val, prop_flags) \
    { name, prop_flags, JS_DEF_PROP_INT32, 0, { .i32 = val } }
#define JS_PROP_INT64_DEF(name, val, prop_flags) \
    { name, prop_flags, JS_DEF_PROP_INT64, 0, { .i64 = val } }
#define JS_PROP_DOUBLE_DEF(name, val, prop_flags) \
    { name, prop_flags, JS_DEF_PROP_DOUBLE, 0, { .f64 = val } }
#define JS_PROP_UNDEFINED_DEF(name, prop_flags) \
    { name, prop_flags, JS_DEF_PROP_UNDEFINED, 0, { .i32 = 0 } }
#define JS_PROP_BOOL_DEF(name, val, prop_flags) \
    { name, prop_flags, JS_DEF_PROP_BOOL, 0, { .i32 = val } }
#define JS_OBJECT_DEF(name, tab, len, prop_flags) \
    { name, prop_flags, JS_DEF_OBJECT, 0, { .prop_list = { tab, len } } }
#define JS_ALIAS_DEF(name, from) \
    { name, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE, JS_DEF_ALIAS, 0, { .alias = { from, -1 } } }
#define JS_ALIAS_BASE_DEF(name, from, base) \
    { name, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE, JS_DEF_ALIAS, 0, { .alias = { from, base } } }

typedef void JSFreeArrayBufferDataFunc(JSRuntime *rt, void *opaque, void *ptr);
typedef void JSHostPromiseRejectionTracker(JSContext *ctx, JSValueConst promise,
                                           JSValueConst reason, JS_BOOL is_handled, void *opaque);
typedef int JSInterruptHandler(JSRuntime *rt, void *opaque);
typedef char *JSModuleNormalizeFunc(JSContext *ctx, const char *module_base_name,
                                    const char *module_name, void *opaque);
typedef JSModuleDef *JSModuleLoaderFunc(JSContext *ctx, const char *module_name, void *opaque);
typedef JSModuleDef *JSModuleLoaderFunc2(JSContext *ctx, const char *module_name, void *opaque,
                                         JSValueConst attributes);
typedef int JSModuleCheckSupportedImportAttributes(JSContext *ctx, void *opaque,
                                                   JSValueConst attributes);
typedef JSValue JSJobFunc(JSContext *ctx, int argc, JSValueConst *argv);
typedef int JSModuleInitFunc(JSContext *ctx, JSModuleDef *m);

/* ─── Runtime, Context, Memory, GC ──────────────────────────────────────── */
JSRuntime *JS_NewRuntime(void);
JSRuntime *JS_NewRuntime2(const JSMallocFunctions *mf, void *opaque);
void       JS_FreeRuntime(JSRuntime *rt);
void      *JS_GetRuntimeOpaque(JSRuntime *rt);
void       JS_SetRuntimeOpaque(JSRuntime *rt, void *opaque);
void       JS_SetMemoryLimit(JSRuntime *rt, size_t limit);
void       JS_SetGCThreshold(JSRuntime *rt, size_t gc_threshold);
void       JS_SetMaxStackSize(JSRuntime *rt, size_t stack_size);
void       JS_UpdateStackTop(JSRuntime *rt);
void       JS_SetStripInfo(JSRuntime *rt, int flags);
int        JS_GetStripInfo(JSRuntime *rt);
void       JS_SetLazyCompile(JSRuntime *rt, JS_BOOL enabled);
void       JS_ComputeMemoryUsage(JSRuntime *rt, JSMemoryUsage *s);
void       JS_MarkValue(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func);
void       JS_RunGC(JSRuntime *rt);
JS_BOOL    JS_IsLiveObject(JSRuntime *rt, JSValueConst obj);

JSContext *JS_NewContext(JSRuntime *rt);
void       JS_FreeContext(JSContext *ctx);
JSContext *JS_DupContext(JSContext *ctx);
void      *JS_GetContextOpaque(JSContext *ctx);
void       JS_SetContextOpaque(JSContext *ctx, void *opaque);
JSRuntime *JS_GetRuntime(JSContext *ctx);

void  *js_malloc_rt(JSRuntime *rt, size_t size);
void   js_free_rt(JSRuntime *rt, void *ptr);
void  *js_realloc_rt(JSRuntime *rt, void *ptr, size_t size);
size_t js_malloc_usable_size_rt(JSRuntime *rt, const void *ptr);
void  *js_mallocz_rt(JSRuntime *rt, size_t size);

void  *js_malloc(JSContext *ctx, size_t size);
void   js_free(JSContext *ctx, void *ptr);
void  *js_realloc(JSContext *ctx, void *ptr, size_t size);
size_t js_malloc_usable_size(JSContext *ctx, const void *ptr);
void  *js_mallocz(JSContext *ctx, size_t size);
char  *js_strdup(JSContext *ctx, const char *str);
char  *js_strndup(JSContext *ctx, const char *s, size_t n);

/* ─── Values, Refcounting, Coercions, Exceptions ────────────────────────── */
JSValue JS_DupValue(JSContext *ctx, JSValueConst v);
JSValue JS_DupValueRT(JSRuntime *rt, JSValueConst v);
void    JS_FreeValue(JSContext *ctx, JSValue v);
void    JS_FreeValueRT(JSRuntime *rt, JSValue v);

JSValue JS_NewBigInt64(JSContext *ctx, int64_t v);
JSValue JS_NewBigUint64(JSContext *ctx, uint64_t v);
JSValue JS_NewStringLen(JSContext *ctx, const char *str1, size_t len1);
JSValue JS_NewString(JSContext *ctx, const char *str);
JSValue JS_NewAtomString(JSContext *ctx, const char *str);
JSValue JS_NewDate(JSContext *ctx, double epoch_ms);

int     JS_ToBool(JSContext *ctx, JSValueConst val);
int     __JS_ToInt32Slow(JSContext *ctx, int32_t *pres, JSValueConst val);
static inline int JS_ToInt32(JSContext *ctx, int32_t *pres, JSValueConst val)
{
    if (__builtin_expect((val & XJS_QJS_TAG_MASK) == XJS_QJS_TAG_INT32, 1)) {
        if (pres) *pres = (int32_t)(uint32_t)val;
        return 0;
    }
    return __JS_ToInt32Slow(ctx, pres, val);
}
int     JS_ToUint32(JSContext *ctx, uint32_t *pres, JSValueConst val);
int     JS_ToInt64(JSContext *ctx, int64_t *pres, JSValueConst val);
int     JS_ToIndex(JSContext *ctx, uint64_t *plen, JSValueConst val);
int     __JS_ToFloat64Slow(JSContext *ctx, double *pres, JSValueConst val);
static inline int JS_ToFloat64(JSContext *ctx, double *pres, JSValueConst val)
{
    if (__builtin_expect(val < XJS_QJS_TAG_PRIM, 1)) {
        if (pres) *pres = JS_VALUE_GET_FLOAT64(val);
        return 0;
    }
    return __JS_ToFloat64Slow(ctx, pres, val);
}
int     JS_ToBigInt64(JSContext *ctx, int64_t *pres, JSValueConst val);
JSValue JS_ToString(JSContext *ctx, JSValueConst val);
const char *JS_ToCStringLen2(JSContext *ctx, size_t *plen, JSValueConst val1, JS_BOOL cesu8);
static inline const char *JS_ToCStringLen(JSContext *ctx, size_t *plen, JSValueConst val1)
{
    return JS_ToCStringLen2(ctx, plen, val1, 0);
}
static inline const char *JS_ToCString(JSContext *ctx, JSValueConst val1)
{
    return JS_ToCStringLen2(ctx, NULL, val1, 0);
}
void    JS_FreeCString(JSContext *ctx, const char *ptr);

JS_BOOL JS_IsFunction(JSContext *ctx, JSValueConst val);
JS_BOOL JS_IsConstructor(JSContext *ctx, JSValueConst val);
JS_BOOL JS_IsArray(JSContext *ctx, JSValueConst val);
JS_BOOL JS_IsError(JSContext *ctx, JSValueConst val);
int     JS_IsInstanceOf(JSContext *ctx, JSValueConst val, JSValueConst obj);
JS_BOOL JS_StrictEq(JSContext *ctx, JSValueConst op1, JSValueConst op2);

JSValue JS_Throw(JSContext *ctx, JSValue obj);
JSValue JS_GetException(JSContext *ctx);
JS_BOOL JS_HasException(JSContext *ctx);
JSValue JS_NewError(JSContext *ctx);
JSValue JS_ThrowSyntaxError(JSContext *ctx, const char *fmt, ...) __js_printf_like(2, 3);
JSValue JS_ThrowTypeError(JSContext *ctx, const char *fmt, ...) __js_printf_like(2, 3);
JSValue JS_ThrowReferenceError(JSContext *ctx, const char *fmt, ...) __js_printf_like(2, 3);
JSValue JS_ThrowRangeError(JSContext *ctx, const char *fmt, ...) __js_printf_like(2, 3);
JSValue JS_ThrowInternalError(JSContext *ctx, const char *fmt, ...) __js_printf_like(2, 3);
JSValue JS_ThrowOutOfMemory(JSContext *ctx);

/* ─── Atoms ─────────────────────────────────────────────────────────────── */
JSAtom      JS_NewAtomLen(JSContext *ctx, const char *str, size_t len);
JSAtom      JS_NewAtom(JSContext *ctx, const char *str);
JSAtom      JS_NewAtomUInt32(JSContext *ctx, uint32_t n);
JSAtom      JS_DupAtom(JSContext *ctx, JSAtom v);
void        JS_FreeAtom(JSContext *ctx, JSAtom v);
void        JS_FreeAtomRT(JSRuntime *rt, JSAtom v);
JSValue     JS_AtomToValue(JSContext *ctx, JSAtom atom);
JSValue     JS_AtomToString(JSContext *ctx, JSAtom atom);
const char *JS_AtomToCStringLen(JSContext *ctx, size_t *plen, JSAtom atom);
static inline const char *JS_AtomToCString(JSContext *ctx, JSAtom atom)
{
    return JS_AtomToCStringLen(ctx, NULL, atom);
}
JSAtom      JS_ValueToAtom(JSContext *ctx, JSValueConst val);

/* ─── Classes, Objects, Properties, Prototypes ──────────────────────────── */
JSClassID JS_NewClassID(JSClassID *pclass_id);
JSClassID JS_GetClassID(JSValueConst v);
int       JS_NewClass(JSRuntime *rt, JSClassID class_id, const JSClassDef *class_def);
int       JS_IsRegisteredClass(JSRuntime *rt, JSClassID class_id);
void      JS_SetClassProto(JSContext *ctx, JSClassID class_id, JSValue obj);
JSValue   JS_GetClassProto(JSContext *ctx, JSClassID class_id);

JSValue   JS_GetGlobalObject(JSContext *ctx);
JSValue   JS_NewObjectProtoClass(JSContext *ctx, JSValueConst proto, JSClassID class_id);
JSValue   JS_NewObjectClass(JSContext *ctx, int class_id);
JSValue   JS_NewObjectProto(JSContext *ctx, JSValueConst proto);
JSValue   JS_NewObject(JSContext *ctx);
JSValue   JS_NewArray(JSContext *ctx);

int       JS_SetOpaque(JSValue obj, void *opaque);
void     *JS_GetOpaque(JSValueConst obj, JSClassID class_id);
void     *JS_GetOpaque2(JSContext *ctx, JSValueConst obj, JSClassID class_id);

JSValue   JS_GetPropertyInternal(JSContext *ctx, JSValueConst obj, JSAtom prop,
                                 JSValueConst receiver, JS_BOOL throw_ref_error);
static inline JSValue JS_GetProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop)
{
    return JS_GetPropertyInternal(ctx, this_obj, prop, this_obj, 0);
}
JSValue   JS_GetPropertyStr(JSContext *ctx, JSValueConst this_obj, const char *prop);
JSValue   JS_GetPropertyUint32(JSContext *ctx, JSValueConst this_obj, uint32_t idx);

int       JS_SetPropertyInternal(JSContext *ctx, JSValueConst this_obj,
                                 JSAtom prop, JSValue val, JSValueConst receiver, int flags);
static inline int JS_SetProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop, JSValue val)
{
    return JS_SetPropertyInternal(ctx, this_obj, prop, val, this_obj, JS_PROP_THROW);
}
int       JS_SetPropertyStr(JSContext *ctx, JSValueConst this_obj, const char *prop, JSValue val);
int       JS_SetPropertyUint32(JSContext *ctx, JSValueConst this_obj, uint32_t idx, JSValue val);
int       JS_HasProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop);
int       JS_DeleteProperty(JSContext *ctx, JSValueConst obj, JSAtom prop, int flags);
int       JS_SetPrototype(JSContext *ctx, JSValueConst obj, JSValueConst proto_val);
JSValue   JS_GetPrototype(JSContext *ctx, JSValueConst val);
int       JS_IsExtensible(JSContext *ctx, JSValueConst obj);
int       JS_PreventExtensions(JSContext *ctx, JSValueConst obj);

int       JS_GetOwnPropertyNames(JSContext *ctx, JSPropertyEnum **ptab, uint32_t *plen,
                                 JSValueConst obj, int flags);
void      JS_FreePropertyEnum(JSContext *ctx, JSPropertyEnum *tab, uint32_t len);
int       JS_GetOwnProperty(JSContext *ctx, JSPropertyDescriptor *desc,
                            JSValueConst obj, JSAtom prop);
int       JS_DefineProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                            JSValueConst val, JSValueConst getter, JSValueConst setter, int flags);
int       JS_DefinePropertyValue(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                                 JSValue val, int flags);
int       JS_DefinePropertyValueUint32(JSContext *ctx, JSValueConst this_obj, uint32_t idx,
                                       JSValue val, int flags);
int       JS_DefinePropertyValueStr(JSContext *ctx, JSValueConst this_obj, const char *prop,
                                    JSValue val, int flags);
int       JS_DefinePropertyGetSet(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                                  JSValue getter, JSValue setter, int flags);

/* ─── C Functions, Calls, Eval, JSON, Buffers, Promises, Modules ────────── */
JSValue   JS_NewCFunction2(JSContext *ctx, JSCFunction *func, const char *name,
                           int length, JSCFunctionEnum cproto, int magic);
JSValue   JS_NewCFunctionData(JSContext *ctx, JSCFunctionData *func,
                              int length, int magic, int data_len, JSValueConst *data);
static inline JSValue JS_NewCFunction(JSContext *ctx, JSCFunction *func, const char *name, int length)
{
    return JS_NewCFunction2(ctx, func, name, length, JS_CFUNC_generic, 0);
}
static inline JSValue JS_NewCFunctionMagic(JSContext *ctx, JSCFunctionMagic *func, const char *name,
                                           int length, JSCFunctionEnum cproto, int magic)
{
    JSCFunctionType ft;
    ft.generic_magic = func;
    return JS_NewCFunction2(ctx, ft.generic, name, length, cproto, magic);
}
int       JS_SetConstructor(JSContext *ctx, JSValueConst func_obj, JSValueConst proto);
int       JS_SetPropertyFunctionList(JSContext *ctx, JSValueConst obj,
                                     const JSCFunctionListEntry *tab, int len);

JSValue   JS_Call(JSContext *ctx, JSValueConst func_obj, JSValueConst this_obj,
                  int argc, JSValueConst *argv);
JSValue   JS_Invoke(JSContext *ctx, JSValueConst this_val, JSAtom atom,
                    int argc, JSValueConst *argv);
JSValue   JS_CallConstructor(JSContext *ctx, JSValueConst func_obj,
                             int argc, JSValueConst *argv);
JSValue   JS_CallConstructor2(JSContext *ctx, JSValueConst func_obj, JSValueConst new_target,
                              int argc, JSValueConst *argv);

JSValue   JS_Eval(JSContext *ctx, const char *input, size_t input_len,
                  const char *filename, int eval_flags);
JSValue   JS_EvalFunction(JSContext *ctx, JSValue fun_obj);
uint8_t  *JS_WriteObject(JSContext *ctx, size_t *psize, JSValueConst obj, int flags);
JSValue   JS_ReadObject(JSContext *ctx, const uint8_t *buf, size_t buf_len, int flags);
JSValue   JS_ParseJSON(JSContext *ctx, const char *buf, size_t buf_len, const char *filename);
JSValue   JS_JSONStringify(JSContext *ctx, JSValueConst obj, JSValueConst replacer, JSValueConst space0);

JSValue   JS_NewArrayBuffer(JSContext *ctx, uint8_t *buf, size_t len,
                            JSFreeArrayBufferDataFunc *free_func, void *opaque, JS_BOOL is_shared);
JSValue   JS_NewArrayBufferCopy(JSContext *ctx, const uint8_t *buf, size_t len);
void      JS_DetachArrayBuffer(JSContext *ctx, JSValueConst obj);
uint8_t  *JS_GetArrayBuffer(JSContext *ctx, size_t *psize, JSValueConst obj);
JS_BOOL   JS_IsArrayBuffer(JSValueConst obj);
JSValue   JS_NewTypedArray(JSContext *ctx, int argc, JSValueConst *argv, JSTypedArrayEnum array_type);
JSValue   JS_GetTypedArrayBuffer(JSContext *ctx, JSValueConst obj, size_t *pbyte_offset,
                                 size_t *pbyte_length, size_t *pbytes_per_element);
int       JS_GetTypedArrayType(JSValueConst obj);

JSValue   JS_NewPromiseCapability(JSContext *ctx, JSValue *resolving_funcs);
JSPromiseStateEnum JS_PromiseState(JSContext *ctx, JSValue promise);
JSValue   JS_PromiseResult(JSContext *ctx, JSValue promise);
void      JS_SetHostPromiseRejectionTracker(JSRuntime *rt, JSHostPromiseRejectionTracker *cb, void *opaque);
void      JS_SetInterruptHandler(JSRuntime *rt, JSInterruptHandler *cb, void *opaque);

void      JS_SetModuleLoaderFunc(JSRuntime *rt, JSModuleNormalizeFunc *module_normalize,
                                 JSModuleLoaderFunc *module_loader, void *opaque);
void      JS_SetModuleLoaderFunc2(JSRuntime *rt, JSModuleNormalizeFunc *module_normalize,
                                  JSModuleLoaderFunc2 *module_loader,
                                  JSModuleCheckSupportedImportAttributes *module_check_attrs,
                                  void *opaque);
JSValue   JS_GetImportMeta(JSContext *ctx, JSModuleDef *m);
JSAtom    JS_GetModuleName(JSContext *ctx, JSModuleDef *m);
JSValue   JS_GetModuleNamespace(JSContext *ctx, JSModuleDef *m);
int       JS_ResolveModule(JSContext *ctx, JSValueConst obj);

int       JS_EnqueueJob(JSContext *ctx, JSJobFunc *job_func, int argc, JSValueConst *argv);
JS_BOOL   JS_IsJobPending(JSRuntime *rt);
int       JS_ExecutePendingJob(JSRuntime *rt, JSContext **pctx);

#ifdef __cplusplus
}
#endif

#endif /* QUICKJS_H */
