/* Aster | QuickJS PBT Multi-Arch NATV Execution Engine ABI Helpers | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

typedef struct AsterJitPool {
    struct AsterJitPool *next;
    void *base;
    size_t len;
    void (*free_fn)(void *, size_t);
} AsterJitPool;

static void aster_qjs_free_jit_pools(JSRuntime *rt)
{
    AsterJitPool *p = rt->aster_jit_pools;
    rt->aster_jit_pools = NULL;
    while (p) {
        AsterJitPool *next = p->next;
        if (p->free_fn && p->base)
            p->free_fn(p->base, p->len);
        p = next;
    }
}

void aster_qjs_register_jit_pool(JSRuntime *rt, void *node_mem, size_t len,
                                 void (*free_fn)(void *, size_t))
{
    if (!rt || !node_mem || !free_fn)
        return;
    /* Caller passes a self-owned AsterJitPool* header (base points to node_mem) so
     * free_fn unmaps the executable pages and frees the node outside Aster's JS heap. */
    AsterJitPool *p = (AsterJitPool *)node_mem;
    p->next = rt->aster_jit_pools;
    p->base = node_mem;
    p->len = len;
    p->free_fn = free_fn;
    rt->aster_jit_pools = p;
}

void aster_qjs_bind_jit_entry(void *func_bc, AsterJitEntry entry)
{
    JSFunctionBytecode *b = func_bc;
    if (b)
        b->aster_jit_entry = (void *)entry;
}

static void aster_qjs_collect_fb(JSContext *ctx, JSFunctionBytecode *b,
                                 AsterQJSTreeFunc **arr, uint32_t *count, uint32_t *cap)
{
#if CONFIG_LAZY_COMPILE
    if (b && b->is_lazy)
        b = qjs_materialize_bytecode(ctx, b);
#endif
    if (!b || !b->byte_code_buf || b->byte_code_len <= 0)
        return;
    if (*count == *cap) {
        uint32_t ncap = *cap ? *cap * 2 : 64;
        AsterQJSTreeFunc *n = js_realloc(ctx, *arr, ncap * sizeof(*n));
        if (!n)
            return;
        *arr = n;
        *cap = ncap;
    }
    uint8_t flags = 0;
    if (b->is_direct_or_indirect_eval) flags |= 1u;
    if (b->func_kind == JS_FUNC_GENERATOR || b->func_kind == JS_FUNC_ASYNC_GENERATOR) flags |= 2u;
    if (b->func_kind == JS_FUNC_ASYNC || b->func_kind == JS_FUNC_ASYNC_GENERATOR) flags |= 4u;
    /* Scan bytecode for OP_catch / OP_eval / OP_with_* */
    const uint8_t *buf = b->byte_code_buf;
    int pos = 0, len = b->byte_code_len;
    while (pos < len) {
        uint8_t op = buf[pos];
        int sz = short_opcode_info(op).size;
        if (sz <= 0 || pos + sz > len) break;
        if (op == OP_catch) flags |= 8u;
        pos += sz;
    }
    uint32_t id = *count;
    (*arr)[id] = (AsterQJSTreeFunc){
        .func_bc = b,
        .bc_buf = b->byte_code_buf,
        .func_id = id,
        .bc_len = (uint32_t)b->byte_code_len,
        .arg_count = b->arg_count,
        .var_count = b->var_count,
        .stack_size = b->stack_size,
        .flags = flags
    };
    *count = id + 1;
    for (int i = 0; i < b->cpool_count; ++i) {
        if (JS_VALUE_GET_TAG(b->cpool[i]) == JS_TAG_FUNCTION_BYTECODE) {
            aster_qjs_collect_fb(ctx, JS_VALUE_GET_PTR(b->cpool[i]), arr, count, cap);
        }
    }
}

int aster_qjs_collect_funcs(JSContext *ctx, JSValueConst obj,
                            AsterQJSTreeFunc **out_funcs, uint32_t *out_count)
{
    if (!out_funcs || !out_count) return -1;
    *out_funcs = NULL;
    *out_count = 0;
    JSFunctionBytecode *root = NULL;
    uint32_t tag = JS_VALUE_GET_TAG(obj);
    if (tag == JS_TAG_FUNCTION_BYTECODE) {
        root = JS_VALUE_GET_PTR(obj);
    } else if (tag == JS_TAG_MODULE) {
        JSModuleDef *m = JS_VALUE_GET_PTR(obj);
        if (m && JS_VALUE_GET_TAG(m->func_obj) == JS_TAG_OBJECT) {
            JSObject *p = JS_VALUE_GET_OBJ(m->func_obj);
            if (p->class_id == JS_CLASS_BYTECODE_FUNCTION)
                root = p->u.func.function_bytecode;
        }
    } else if (tag == JS_TAG_OBJECT) {
        JSObject *p = JS_VALUE_GET_OBJ(obj);
        if (p->class_id == JS_CLASS_BYTECODE_FUNCTION)
            root = p->u.func.function_bytecode;
    }
    if (!root) return -1;
    uint32_t cap = 0;
    aster_qjs_collect_fb(ctx, root, out_funcs, out_count, &cap);
    return 0;
}

void aster_qjs_free_funcs(JSContext *ctx, AsterQJSTreeFunc *funcs)
{
    js_free(ctx, funcs);
}

void aster_qjs_get_layout(AsterQJSLayout *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->ptr_size        = (uint16_t)sizeof(void *);
    out->jsvalue_size    = (uint16_t)sizeof(JSValue);
#ifdef JS_NAN_BOXING
    out->jsvalue_tag_off = 4;
#else
    out->jsvalue_tag_off = (uint16_t)offsetof(JSValue, tag);
#endif
    out->prop_ic_size    = (uint16_t)sizeof(JSPropIC);
    out->st_ctx          = (uint16_t)offsetof(AsterJitState, ctx);
    out->st_sf           = (uint16_t)offsetof(AsterJitState, sf);
    out->st_sp           = (uint16_t)offsetof(AsterJitState, sp);
    out->st_b            = (uint16_t)offsetof(AsterJitState, b);
    out->st_abi          = (uint16_t)offsetof(AsterJitState, abi);
    out->st_var_refs     = (uint16_t)offsetof(AsterJitState, var_refs);
    out->st_bailout_pc   = (uint16_t)offsetof(AsterJitState, bailout_pc);
    out->st_status       = (uint16_t)offsetof(AsterJitState, status);
    out->st_ret_val      = (uint16_t)offsetof(AsterJitState, ret_val);
    out->sf_arg_buf      = (uint16_t)offsetof(JSStackFrame, arg_buf);
    out->sf_var_buf      = (uint16_t)offsetof(JSStackFrame, var_buf);
    out->sf_cur_pc       = (uint16_t)offsetof(JSStackFrame, cur_pc);
    out->bc_buf          = (uint16_t)offsetof(JSFunctionBytecode, byte_code_buf);
    out->bc_cpool        = (uint16_t)offsetof(JSFunctionBytecode, cpool);
    out->bc_ic           = (uint16_t)offsetof(JSFunctionBytecode, aster_ic);
    out->bc_ic_count     = (uint16_t)offsetof(JSFunctionBytecode, aster_ic_count);
    out->obj_shape       = (uint16_t)offsetof(JSObject, shape);
    out->obj_prop        = (uint16_t)offsetof(JSObject, prop);
    out->shape_id        = (uint16_t)offsetof(JSShape, shape_id);
    out->ic_shape_id     = (uint16_t)offsetof(JSPropIC, shape_id);
    out->ic_idx          = (uint16_t)offsetof(JSPropIC, idx);
    out->ic_flags        = (uint16_t)offsetof(JSPropIC, flags);
    out->var_ref_pvalue  = (uint16_t)offsetof(JSVarRef, pvalue);
    out->ctx_interrupt_counter = (uint16_t)offsetof(JSContext, interrupt_counter);
}

uint64_t aster_qjs_layout_hash(const AsterQJSLayout *lay)
{
    uint64_t h = UINT64_C(0x5042544A53313001);
    const uint16_t *p = (const uint16_t *)lay;
    size_t n = sizeof(*lay) / sizeof(uint16_t);
    for (size_t i = 0; i < n; ++i) {
        h ^= (uint64_t)p[i];
        h *= UINT64_C(1099511628211);
    }
    h ^= (uint64_t)OP_COUNT;
    h *= UINT64_C(1099511628211);
    return h;
}

static void aster_jit_free_val(JSContext *ctx, void *ptr, int32_t tag)
{
    __JS_FreeValue(ctx, JS_MKPTR(tag, ptr));
}

static int aster_jit_poll_interrupts(JSContext *ctx)
{
    return __js_poll_interrupts(ctx);
}

static int aster_jit_op_to_bool(AsterJitState *st, JSValue *sp)
{
    JSContext *ctx = st->ctx;
    JSValue val = sp[-1];
    int r = JS_ToBool(ctx, val);
    JS_FreeValue(ctx, val);
    if (unlikely(r < 0)) st->sp = sp - 1;
    return r;
}

static JSValue *aster_jit_op_binop(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    sf->cur_pc = b->byte_code_buf + pc_off + 1;
    int ret = -1;
    switch (opcode) {
    case OP_add:        ret = js_add_slow(ctx, sp); break;
    case OP_sub:
    case OP_mul:
    case OP_div:
    case OP_mod:
    case OP_pow:        ret = js_binary_arith_slow(ctx, sp, (OPCodeEnum)opcode); break;
    case OP_shl:
    case OP_sar:
    case OP_shr:
    case OP_and:
    case OP_xor:
    case OP_or:         ret = js_binary_logic_slow(ctx, sp, (OPCodeEnum)opcode); break;
    case OP_lt:
    case OP_lte:
    case OP_gt:
    case OP_gte:        ret = js_relational_slow(ctx, sp, (OPCodeEnum)opcode); break;
    case OP_eq:         ret = js_eq_slow(ctx, sp, FALSE); break;
    case OP_neq:        ret = js_eq_slow(ctx, sp, TRUE); break;
    case OP_strict_eq:  ret = js_strict_eq_slow(ctx, sp, FALSE); break;
    case OP_strict_neq: ret = js_strict_eq_slow(ctx, sp, TRUE); break;
    case OP_in:         ret = js_operator_in(ctx, sp); break;
    case OP_instanceof: ret = js_operator_instanceof(ctx, sp); break;
    default:            st->sp = sp; return NULL;
    }
    if (unlikely(ret < 0)) { st->sp = sp; return NULL; }
    return sp - 1;
}

static JSValue *aster_jit_op_unop(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    sf->cur_pc = b->byte_code_buf + pc_off + 1;
    switch (opcode) {
    case OP_neg:
    case OP_plus:
    case OP_dec:
    case OP_inc:
        if (unlikely(js_unary_arith_slow(ctx, sp, (OPCodeEnum)opcode) < 0)) {
            st->sp = sp; return NULL;
        }
        return sp;
    case OP_post_dec:
    case OP_post_inc:
        if (unlikely(js_post_inc_slow(ctx, sp, (OPCodeEnum)opcode) < 0)) {
            st->sp = sp; return NULL;
        }
        return sp + 1;
    case OP_not:
        if (unlikely(js_not_slow(ctx, sp) < 0)) {
            st->sp = sp; return NULL;
        }
        return sp;
    case OP_lnot: {
        int r = JS_ToBool(ctx, sp[-1]);
        JS_FreeValue(ctx, sp[-1]);
        if (unlikely(r < 0)) { st->sp = sp - 1; return NULL; }
        sp[-1] = JS_NewBool(ctx, !r);
        return sp;
    }
    case OP_typeof: {
        JSAtom atom = js_operator_typeof(ctx, sp[-1]);
        JS_FreeValue(ctx, sp[-1]);
        sp[-1] = JS_AtomToString(ctx, atom);
        if (unlikely(JS_IsException(sp[-1]))) { st->sp = sp - 1; return NULL; }
        return sp;
    }
    case OP_typeof_is_undefined: {
        int r = (js_operator_typeof(ctx, sp[-1]) == JS_ATOM_undefined);
        JS_FreeValue(ctx, sp[-1]);
        sp[-1] = JS_NewBool(ctx, r);
        return sp;
    }
    case OP_typeof_is_function: {
        int r = (js_operator_typeof(ctx, sp[-1]) == JS_ATOM_function);
        JS_FreeValue(ctx, sp[-1]);
        sp[-1] = JS_NewBool(ctx, r);
        return sp;
    }
    default:
        st->sp = sp; return NULL;
    }
}

static JSValue *aster_jit_op_loc_arith(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    int idx = b->byte_code_buf[pc_off + 1];
    sf->cur_pc = b->byte_code_buf + pc_off + 2;
    JSValue *pv = &sf->var_buf[idx];
    if (opcode == OP_add_loc) {
        JSValue op2 = sp[-1];
        if (JS_VALUE_IS_BOTH_INT(*pv, op2)) {
            int64_t r = (int64_t)JS_VALUE_GET_INT(*pv) + JS_VALUE_GET_INT(op2);
            *pv = ((int)r != r) ? __JS_NewFloat64(ctx, (double)r) : JS_NewInt32(ctx, (int)r);
            return sp - 1;
        }
        if (JS_VALUE_IS_BOTH_FLOAT(*pv, op2)) {
            *pv = __JS_NewFloat64(ctx, JS_VALUE_GET_FLOAT64(*pv) + JS_VALUE_GET_FLOAT64(op2));
            return sp - 1;
        }
        sp[-1] = *pv;
        sp[0] = op2;
        *pv = JS_UNDEFINED;
        if (unlikely(js_add_slow(ctx, sp + 1) < 0)) {
            st->sp = sp + 1; return NULL;
        }
        *pv = sp[-1];
        return sp - 1;
    } else {
        OPCodeEnum uop = (opcode == OP_inc_loc) ? OP_inc : OP_dec;
        sp[0] = *pv;
        *pv = JS_UNDEFINED;
        if (unlikely(js_unary_arith_slow(ctx, sp + 1, uop) < 0)) {
            st->sp = sp + 1; return NULL;
        }
        *pv = sp[0];
        return sp;
    }
}

static JSValue *aster_jit_op_field(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSRuntime *rt = ctx->rt;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    const uint8_t *pc = b->byte_code_buf + pc_off + 1;
    uint32_t raw = get_u32(pc);
    uint32_t slot = raw >> 20;
    sf->cur_pc = pc + 4;

    if (opcode == OP_get_field || opcode == OP_get_field2) {
        JSValue obj = sp[-1];
        JSValue val;
        if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
            JSObject *p = JS_VALUE_GET_OBJ(obj);
            if (likely(b->aster_ic && (uint32_t)(slot - 1) < (uint32_t)b->aster_ic_count)) {
                JSPropIC *ic = &b->aster_ic[slot - 1];
                if (likely(ic->shape_id == p->shape->shape_id)) {
                    if (ic->flags == 1) {
                        val = JS_DupValue(ctx, p->prop[ic->idx].u.value);
                        goto got_field;
                    }
                    if (ic->flags == 2 && b->aster_ic_epoch == rt->proto_epoch) {
                        val = JS_DupValue(ctx, ic->u.holder->prop[ic->idx].u.value);
                        goto got_field;
                    }
                    if (ic->flags == 6 && b->aster_ic_epoch == rt->proto_epoch) {
                        JSObject *getter = ic->u.holder->prop[ic->idx].u.getset.getter;
                        if (getter->u.cfunc.cproto == JS_CFUNC_getter_magic)
                            val = getter->u.cfunc.c_function.getter_magic(ctx, obj, getter->u.cfunc.magic);
                        else
                            val = getter->u.cfunc.c_function.getter(ctx, obj);
                        if (unlikely(JS_IsException(val))) { st->sp = sp; return NULL; }
                        goto got_field;
                    }
                }
            }
        }
        val = js_get_field_ic_miss(ctx, b, obj, raw);
        if (unlikely(JS_IsException(val))) { st->sp = sp; return NULL; }
    got_field:
        if (opcode == OP_get_field2) {
            sp[0] = val;
            return sp + 1;
        }
        JS_FreeValue(ctx, obj);
        sp[-1] = val;
        return sp;
    }

    if (opcode == OP_put_field) {
        JSValue obj = sp[-2];
        if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
            JSObject *p = JS_VALUE_GET_OBJ(obj);
            if (likely(b->aster_ic && (uint32_t)(slot - 1) < (uint32_t)b->aster_ic_count)) {
                JSPropIC *ic = &b->aster_ic[slot - 1];
                if (likely(ic->shape_id == p->shape->shape_id)) {
                    if (ic->flags == 3) {
                        set_value(ctx, &p->prop[ic->idx].u.value, sp[-1]);
                        JS_FreeValue(ctx, obj);
                        return sp - 2;
                    }
                    if (ic->flags == 7 && b->aster_ic_epoch == rt->proto_epoch) {
                        JSObject *setter = ic->u.holder->prop[ic->idx].u.getset.setter;
                        JSValue res;
                        if (setter->u.cfunc.cproto == JS_CFUNC_setter_magic)
                            res = setter->u.cfunc.c_function.setter_magic(ctx, obj, sp[-1], setter->u.cfunc.magic);
                        else
                            res = setter->u.cfunc.c_function.setter(ctx, obj, sp[-1]);
                        JS_FreeValue(ctx, sp[-1]);
                        JS_FreeValue(ctx, obj);
                        if (unlikely(JS_IsException(res))) { st->sp = sp - 2; return NULL; }
                        JS_FreeValue(ctx, res);
                        return sp - 2;
                    }
                    if (ic->flags == 4 && b->aster_ic_epoch == rt->proto_epoch &&
                        !p->is_exotic && p->extensible && !p->is_proto) {
                        JSShape *sh = p->shape;
                        JSShape *new_sh = ic->u.to_shape;
                        if (likely(new_sh->prop_size <= sh->prop_size ||
                                   js_malloc_usable_size(ctx, p->prop) >= sizeof(p->prop[0]) * new_sh->prop_size)) {
                            p->shape = js_dup_shape(new_sh);
                            js_free_shape(rt, sh);
                            p->prop[ic->idx].u.value = sp[-1];
                            JS_FreeValue(ctx, obj);
                            return sp - 2;
                        }
                    }
                }
            }
        }
        int ret = js_put_field_ic_miss(ctx, b, obj, sp[-1], raw);
        JS_FreeValue(ctx, obj);
        if (unlikely(ret < 0)) { st->sp = sp - 2; return NULL; }
        return sp - 2;
    }

    if (opcode == OP_define_field) {
        if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_OBJECT &&
                   b->aster_ic && (uint32_t)(slot - 1) < (uint32_t)b->aster_ic_count)) {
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
                    return sp - 1;
                }
            }
        }
        int ret = js_define_field_ic_miss(ctx, b, sp[-2], sp[-1], raw);
        if (unlikely(ret < 0)) { st->sp = sp - 1; return NULL; }
        return sp - 1;
    }
    st->sp = sp;
    return NULL;
}

static JSValue *aster_jit_op_array(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    sf->cur_pc = b->byte_code_buf + pc_off + 1;

    if (opcode == OP_get_length) {
        JSValue obj = sp[-1];
        JSValue val;
        if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
            JSObject *p = JS_VALUE_GET_OBJ(obj);
            if (likely(p->class_id == JS_CLASS_ARRAY && p->fast_array)) {
                val = JS_DupValue(ctx, p->prop[0].u.value);
                JS_FreeValue(ctx, obj);
                sp[-1] = val;
                return sp;
            }
        } else if (JS_VALUE_GET_TAG(obj) == JS_TAG_STRING) {
            JSString *str = JS_VALUE_GET_STRING(obj);
            val = JS_NewInt32(ctx, str->len);
            JS_FreeValue(ctx, obj);
            sp[-1] = val;
            return sp;
        }
        val = JS_GetProperty(ctx, obj, JS_ATOM_length);
        JS_FreeValue(ctx, obj);
        if (unlikely(JS_IsException(val))) { st->sp = sp - 1; return NULL; }
        sp[-1] = val;
        return sp;
    }

    if (opcode == OP_get_array_el || opcode == OP_get_array_el2) {
        JSValue val;
        if (likely(JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_OBJECT &&
                   JS_VALUE_GET_TAG(sp[-1]) == JS_TAG_INT)) {
            JSObject *p = JS_VALUE_GET_OBJ(sp[-2]);
            uint32_t idx = (uint32_t)JS_VALUE_GET_INT(sp[-1]);
            if (likely(p->class_id == JS_CLASS_ARRAY && p->fast_array && idx < p->u.array.count)) {
                val = JS_DupValue(ctx, p->u.array.u.values[idx]);
                goto got_el;
            }
        }
        val = JS_GetPropertyValue(ctx, sp[-2], JS_DupValue(ctx, sp[-1]));
        if (unlikely(JS_IsException(val))) { st->sp = sp; return NULL; }
    got_el:
        JS_FreeValue(ctx, sp[-1]);
        if (opcode == OP_get_array_el2) {
            sp[-1] = val;
            return sp;
        }
        JS_FreeValue(ctx, sp[-2]);
        sp[-2] = val;
        return sp - 1;
    }

    if (opcode == OP_put_array_el) {
        if (likely(JS_VALUE_GET_TAG(sp[-3]) == JS_TAG_OBJECT &&
                   JS_VALUE_GET_TAG(sp[-2]) == JS_TAG_INT)) {
            JSObject *p = JS_VALUE_GET_OBJ(sp[-3]);
            uint32_t idx = (uint32_t)JS_VALUE_GET_INT(sp[-2]);
            if (likely(p->class_id == JS_CLASS_ARRAY && p->fast_array && idx < p->u.array.count)) {
                set_value(ctx, &p->u.array.u.values[idx], sp[-1]);
                JS_FreeValue(ctx, sp[-3]);
                return sp - 3;
            }
        }
        int ret = JS_SetPropertyValue(ctx, sp[-3], sp[-2], sp[-1], JS_PROP_THROW_STRICT);
        JS_FreeValue(ctx, sp[-3]);
        if (unlikely(ret < 0)) { st->sp = sp - 3; return NULL; }
        return sp - 3;
    }

    if (opcode == OP_define_array_el) {
        int ret = JS_DefinePropertyValueValue(ctx, sp[-3], JS_DupValue(ctx, sp[-2]), sp[-1],
                                              JS_PROP_C_W_E | JS_PROP_THROW);
        if (unlikely(ret < 0)) { st->sp = sp - 1; return NULL; }
        return sp - 1;
    }
    st->sp = sp;
    return NULL;
}

static JSValue *aster_jit_op_call(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    const uint8_t *pc = b->byte_code_buf + pc_off + 1;

    if (opcode >= OP_call0 && opcode <= OP_call3) {
        int argc = (int)(opcode - OP_call0);
        JSValue *argv = sp - argc;
        sf->cur_pc = pc;
        JSValue ret = JS_CallInternal(ctx, argv[-1], JS_UNDEFINED, JS_UNDEFINED, argc, argv, 0);
        if (unlikely(JS_IsException(ret))) { st->sp = sp; return NULL; }
        for (int i = -1; i < argc; ++i) JS_FreeValue(ctx, argv[i]);
        sp -= argc + 1;
        *sp++ = ret;
        return sp;
    }
    if (opcode == OP_call) {
        int argc = get_u16(pc);
        JSValue *argv = sp - argc;
        sf->cur_pc = pc + 2;
        JSValue ret = JS_CallInternal(ctx, argv[-1], JS_UNDEFINED, JS_UNDEFINED, argc, argv, 0);
        if (unlikely(JS_IsException(ret))) { st->sp = sp; return NULL; }
        for (int i = -1; i < argc; ++i) JS_FreeValue(ctx, argv[i]);
        sp -= argc + 1;
        *sp++ = ret;
        return sp;
    }
    if (opcode == OP_call_method) {
        int argc = get_u16(pc);
        JSValue *argv = sp - argc;
        sf->cur_pc = pc + 2;
        JSValue ret = JS_CallInternal(ctx, argv[-1], argv[-2], JS_UNDEFINED, argc, argv, 0);
        if (unlikely(JS_IsException(ret))) { st->sp = sp; return NULL; }
        for (int i = -2; i < argc; ++i) JS_FreeValue(ctx, argv[i]);
        sp -= argc + 2;
        *sp++ = ret;
        return sp;
    }
    if (opcode == OP_call_constructor) {
        int argc = get_u16(pc);
        JSValue *argv = sp - argc;
        sf->cur_pc = pc + 2;
        JSValue ret = JS_CallConstructorInternal(ctx, argv[-2], argv[-1], argc, argv, 0);
        if (unlikely(JS_IsException(ret))) { st->sp = sp; return NULL; }
        for (int i = -2; i < argc; ++i) JS_FreeValue(ctx, argv[i]);
        sp -= argc + 2;
        *sp++ = ret;
        return sp;
    }
    if (opcode == OP_apply) {
        int magic = get_u16(pc);
        sf->cur_pc = pc + 2;
        JSValue ret = js_function_apply(ctx, sp[-3], 2, (JSValueConst *)&sp[-2], magic);
        if (unlikely(JS_IsException(ret))) { st->sp = sp; return NULL; }
        JS_FreeValue(ctx, sp[-3]);
        JS_FreeValue(ctx, sp[-2]);
        JS_FreeValue(ctx, sp[-1]);
        sp -= 3;
        *sp++ = ret;
        return sp;
    }
    st->sp = sp;
    return NULL;
}

static JSValue *aster_jit_op_misc(AsterJitState *st, JSValue *sp, uint32_t pc_off, uint32_t opcode)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    JSVarRef **var_refs = st->var_refs;
    const uint8_t *pc = b->byte_code_buf + pc_off + 1;
    int sz = short_opcode_info(opcode).size;
    sf->cur_pc = b->byte_code_buf + pc_off + sz;

    switch (opcode) {
    case OP_object: {
        JSValue v = JS_NewObject(ctx);
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_array_from: {
        int argc = get_u16(pc);
        JSValue v = js_create_array_free(ctx, argc, sp - argc);
        sp -= argc;
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_fclosure:
    case OP_fclosure8: {
        uint32_t idx = (opcode == OP_fclosure8) ? *pc : get_u32(pc);
        JSValue bfunc = JS_DupValue(ctx, b->cpool[idx]);
        JSValue v = js_closure(ctx, bfunc, var_refs, sf, FALSE);
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_push_empty_string: {
        JSValue v = JS_AtomToString(ctx, JS_ATOM_empty_string);
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_push_atom_value: {
        JSAtom atom = get_u32(pc);
        JSValue v = JS_AtomToValue(ctx, atom);
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_push_this: {
        JSValue val;
        if (!(b->js_mode & JS_MODE_STRICT)) {
            uint32_t tag = JS_VALUE_GET_TAG(st->this_obj);
            if (likely(tag == JS_TAG_OBJECT))
                val = JS_DupValue(ctx, st->this_obj);
            else if (tag == JS_TAG_NULL || tag == JS_TAG_UNDEFINED)
                val = JS_DupValue(ctx, ctx->global_obj);
            else {
                val = JS_ToObject(ctx, st->this_obj);
                if (unlikely(JS_IsException(val))) { st->sp = sp; return NULL; }
            }
        } else {
            val = JS_DupValue(ctx, st->this_obj);
        }
        *sp++ = val;
        return sp;
    }
    case OP_get_var:
    case OP_get_var_undef: {
        int idx = get_u16(pc);
        JSValue val = *var_refs[idx]->pvalue;
        if (unlikely(JS_IsUninitialized(val))) {
            JSClosureVar *cv = &b->closure_var[idx];
            if (cv->is_lexical) {
                JS_ThrowReferenceErrorUninitialized(ctx, cv->var_name);
                st->sp = sp; return NULL;
            }
            JSValue gv = JS_GetPropertyInternal(ctx, ctx->global_obj, cv->var_name,
                                                ctx->global_obj, (int)(opcode - OP_get_var_undef));
            if (unlikely(JS_IsException(gv))) { st->sp = sp; return NULL; }
            sp[0] = gv;
        } else {
            sp[0] = JS_DupValue(ctx, val);
        }
        return sp + 1;
    }
    case OP_put_var:
    case OP_put_var_init: {
        int idx = get_u16(pc);
        JSVarRef *vr = var_refs[idx];
        if (unlikely(JS_IsUninitialized(*vr->pvalue) || vr->is_const)) {
            JSClosureVar *cv = &b->closure_var[idx];
            if (vr->is_lexical) {
                if (opcode == OP_put_var_init) {
                    set_value(ctx, vr->pvalue, sp[-1]);
                    return sp - 1;
                }
                if (JS_IsUninitialized(*vr->pvalue))
                    JS_ThrowReferenceErrorUninitialized(ctx, cv->var_name);
                else
                    JS_ThrowTypeErrorReadOnly(ctx, JS_PROP_THROW, cv->var_name);
                st->sp = sp; return NULL;
            }
            int ret = JS_HasProperty(ctx, ctx->global_obj, cv->var_name);
            if (unlikely(ret < 0)) { st->sp = sp; return NULL; }
            if (ret == 0 && is_strict_mode(ctx)) {
                JS_ThrowReferenceErrorNotDefined(ctx, cv->var_name);
                st->sp = sp; return NULL;
            }
            ret = JS_SetPropertyInternal(ctx, ctx->global_obj, cv->var_name, sp[-1],
                                         ctx->global_obj, JS_PROP_THROW_STRICT);
            if (unlikely(ret < 0)) { st->sp = sp - 1; return NULL; }
            return sp - 1;
        }
        set_value(ctx, vr->pvalue, sp[-1]);
        return sp - 1;
    }
    case OP_set_name: {
        JSAtom atom = get_u32(pc);
        if (unlikely(JS_DefineObjectName(ctx, sp[-1], atom, JS_PROP_CONFIGURABLE) < 0)) {
            st->sp = sp; return NULL;
        }
        return sp;
    }
    case OP_set_name_computed: {
        if (unlikely(JS_DefineObjectNameComputed(ctx, sp[-1], sp[-2], JS_PROP_CONFIGURABLE) < 0)) {
            st->sp = sp; return NULL;
        }
        return sp;
    }
    case OP_set_proto: {
        JSValue proto = sp[-1];
        if (JS_VALUE_GET_TAG(proto) == JS_TAG_OBJECT || JS_IsNull(proto)) {
            if (unlikely(JS_SetPrototypeInternal(ctx, sp[-2], proto, TRUE) < 0)) {
                JS_FreeValue(ctx, proto);
                st->sp = sp - 1; return NULL;
            }
        }
        JS_FreeValue(ctx, proto);
        return sp - 1;
    }
    case OP_close_loc: {
        int idx = get_u16(pc);
        close_lexical_var(ctx, b, sf, idx);
        return sp;
    }
    case OP_delete: {
        if (unlikely(js_operator_delete(ctx, sp) < 0)) { st->sp = sp; return NULL; }
        return sp - 1;
    }
    case OP_to_object: {
        JSValue v = JS_ToObject(ctx, sp[-1]);
        JS_FreeValue(ctx, sp[-1]);
        if (unlikely(JS_IsException(v))) { st->sp = sp - 1; return NULL; }
        sp[-1] = v;
        return sp;
    }
    case OP_to_propkey: {
        if (JS_VALUE_GET_TAG(sp[-1]) != JS_TAG_INT &&
            JS_VALUE_GET_TAG(sp[-1]) != JS_TAG_STRING &&
            JS_VALUE_GET_TAG(sp[-1]) != JS_TAG_SYMBOL) {
            JSValue v = JS_ToPropertyKey(ctx, sp[-1]);
            JS_FreeValue(ctx, sp[-1]);
            if (unlikely(JS_IsException(v))) { st->sp = sp - 1; return NULL; }
            sp[-1] = v;
        }
        return sp;
    }
    case OP_special_object: {
        int arg = *pc;
        JSObject *p = JS_VALUE_GET_OBJ(sf->cur_func);
        JSValue v = JS_UNDEFINED;
        switch (arg) {
        case OP_SPECIAL_OBJECT_ARGUMENTS:
            v = js_build_arguments(ctx, st->orig_argc, (JSValueConst *)st->orig_argv);
            break;
        case OP_SPECIAL_OBJECT_MAPPED_ARGUMENTS:
            v = js_build_mapped_arguments(ctx, st->orig_argc, (JSValueConst *)st->orig_argv,
                                          sf, min_int(st->orig_argc, b->arg_count));
            break;
        case OP_SPECIAL_OBJECT_THIS_FUNC:
            v = JS_DupValue(ctx, sf->cur_func);
            break;
        case OP_SPECIAL_OBJECT_NEW_TARGET:
            v = JS_DupValue(ctx, st->new_target);
            break;
        case OP_SPECIAL_OBJECT_HOME_OBJECT:
            v = p->u.func.home_object ? JS_DupValue(ctx, JS_MKPTR(JS_TAG_OBJECT, p->u.func.home_object)) : JS_UNDEFINED;
            break;
        case OP_SPECIAL_OBJECT_VAR_OBJECT:
            v = JS_NewObjectProto(ctx, JS_NULL);
            break;
        case OP_SPECIAL_OBJECT_IMPORT_META:
            v = js_import_meta(ctx);
            break;
        default:
            st->sp = sp; return NULL;
        }
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_rest: {
        int first = min_int(get_u16(pc), st->orig_argc);
        JSValue v = js_create_array(ctx, st->orig_argc - first, (JSValueConst *)(st->orig_argv + first));
        if (unlikely(JS_IsException(v))) { st->sp = sp; return NULL; }
        *sp++ = v;
        return sp;
    }
    case OP_throw: {
        JS_Throw(ctx, sp[-1]);
        st->sp = sp - 1;
        return NULL;
    }
    case OP_throw_error: {
        JSAtom atom = get_u32(pc);
        int type = pc[4];
        if (type == 0) JS_ThrowTypeErrorReadOnly(ctx, JS_PROP_THROW, atom);
        else if (type == 1) JS_ThrowSyntaxErrorVarRedeclaration(ctx, atom);
        else if (type == 2) JS_ThrowReferenceErrorUninitialized(ctx, atom);
        else if (type == 3) JS_ThrowReferenceError(ctx, "unsupported reference to 'super'");
        else JS_ThrowTypeError(ctx, "iterator does not have a throw method");
        st->sp = sp;
        return NULL;
    }
    case OP_check_ctor: {
        if (JS_IsUndefined(st->new_target)) {
            JS_ThrowTypeError(ctx, "class constructors must be invoked with 'new'");
            st->sp = sp; return NULL;
        }
        return sp;
    }
    case OP_check_ctor_return: {
        if (!JS_IsObject(sp[-1])) {
            if (!JS_IsUndefined(sp[-1])) {
                JS_ThrowTypeError(ctx, "derived class constructor must return an object or undefined");
                st->sp = sp; return NULL;
            }
            sp[0] = JS_TRUE;
        } else {
            sp[0] = JS_FALSE;
        }
        return sp + 1;
    }
    case OP_push_bigint_i32: {
        *sp++ = __JS_NewShortBigInt(ctx, (int)get_u32(pc));
        return sp;
    }
    default:
        st->sp = sp; return NULL;
    }
}

static JSValue *aster_jit_op_tdz_error(AsterJitState *st, JSValue *sp, uint32_t pc_off)
{
    JSContext *ctx = st->ctx;
    JSStackFrame *sf = st->sf;
    JSFunctionBytecode *b = st->b;
    sf->cur_pc = b->byte_code_buf + pc_off + 3;
    JS_ThrowReferenceErrorUninitialized(ctx, JS_ATOM_NULL);
    st->sp = sp;
    return NULL;
}

static const AsterJsAbiTable aster_js_abi_table = {
    .free_val        = aster_jit_free_val,
    .poll_interrupts = aster_jit_poll_interrupts,
    .op_to_bool      = aster_jit_op_to_bool,
    .op_binop        = aster_jit_op_binop,
    .op_unop         = aster_jit_op_unop,
    .op_loc_arith    = aster_jit_op_loc_arith,
    .op_field        = aster_jit_op_field,
    .op_array        = aster_jit_op_array,
    .op_call         = aster_jit_op_call,
    .op_misc         = aster_jit_op_misc,
    .op_tdz_error    = aster_jit_op_tdz_error
};

const AsterJsAbiTable *aster_qjs_get_abi_table(void)
{
    return &aster_js_abi_table;
}
