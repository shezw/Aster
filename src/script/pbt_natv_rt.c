/* Aster | PBT Multi-Arch NATV Runtime Loader & Executable Pool | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "pbt_natv.h"
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <sys/mman.h>
#elif defined(__linux__) || defined(__unix__)
#include <sys/mman.h>
#endif

#ifndef SHORT_OPCODES
#define SHORT_OPCODES 1
#endif

enum {
#define DEF(id, size, n_pop, n_push, f) OP_##id,
#define def(id, size, n_pop, n_push, f)
#include "quickjs-opcode.h"
#undef DEF
#undef def
    PBT_OP_COUNT
};

int pbt_qjs_opcode_size(uint8_t op)
{
    static const uint8_t sizes[PBT_OP_COUNT] = {
#define DEF(id, size, n_pop, n_push, f) (size),
#define def(id, size, n_pop, n_push, f)
#include "quickjs-opcode.h"
#undef DEF
#undef def
    };
    return op < PBT_OP_COUNT ? (int)sizes[op] : 0;
}

void pbt_nb_init(PbtNatvBuf *b, uint32_t bc_len)
{
    memset(b, 0, sizeof(*b));
    b->bc_len = bc_len;
    if (bc_len) {
        b->bc_to_ins = (uint32_t *)malloc((size_t)(bc_len + 1u) * sizeof(uint32_t));
        if (!b->bc_to_ins) {
            b->oom = true;
            return;
        }
        for (uint32_t i = 0; i <= bc_len; ++i)
            b->bc_to_ins[i] = UINT32_MAX;
    }
}

void pbt_nb_free(PbtNatvBuf *b)
{
    free(b->code);
    free(b->fixups);
    free(b->bc_to_ins);
    memset(b, 0, sizeof(*b));
}

void pbt_nb_emit(PbtNatvBuf *b, uint32_t ins)
{
    if (b->oom || b->failed) return;
    if (b->count == b->cap) {
        uint32_t ncap = b->cap ? b->cap * 2u : 256u;
        uint32_t *nc = (uint32_t *)realloc(b->code, (size_t)ncap * sizeof(uint32_t));
        if (!nc) { b->oom = true; return; }
        b->code = nc;
        b->cap = ncap;
    }
    b->code[b->count++] = ins;
}

void pbt_nb_add_fixup(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_bc, uint8_t kind, uint8_t epilogue_id)
{
    if (b->oom || b->failed) return;
    if (b->fixup_count == b->fixup_cap) {
        uint32_t ncap = b->fixup_cap ? b->fixup_cap * 2u : 64u;
        PbtFixup *nf = (PbtFixup *)realloc(b->fixups, (size_t)ncap * sizeof(PbtFixup));
        if (!nf) { b->oom = true; return; }
        b->fixups = nf;
        b->fixup_cap = ncap;
    }
    b->fixups[b->fixup_count++] = (PbtFixup){
        .ins_idx = ins_idx,
        .target_bc = target_bc,
        .kind = kind,
        .epilogue_id = epilogue_id
    };
}

const PbtNatvBackend *pbt_natv_backend(PbtArch arch)
{
    switch (arch) {
    case PBT_ARCH_ARM64: return &pbt_backend_arm64;
    case PBT_ARCH_ARM32: return &pbt_backend_arm32;
    default:             return NULL;
    }
}

static inline int16_t  rt_rd_i16(const uint8_t *p) { return (int16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int32_t  rt_rd_i32(const uint8_t *p)
{ return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)); }

/* SPEC §4 Tier-3 static selector: compile only loop/compute/IC-dominated functions
 * that genuinely outperform QuickJS's bytecode interpreter without bloating NATV. */
static bool pbt_natv_should_compile(const AsterQJSTreeFunc *fn, uint32_t *out_score)
{
    if (out_score) *out_score = 0;
    if (!fn || !fn->bc_buf || fn->bc_len < 16u || fn->bc_len > 2048u)
        return false;
    if ((fn->flags & 6u) != 0) /* generator or async */
        return false;

    const uint8_t *bc = fn->bc_buf;
    uint32_t bc_len = fn->bc_len;
    bool has_back_edge = false;
    uint32_t fast_ops = 0, abi_ops = 0, call_ops = 0, bailout_ops = 0;

    for (uint32_t pos = 0; pos < bc_len; ) {
        uint8_t op = bc[pos];
        int sz = pbt_qjs_opcode_size(op);
        if (sz <= 0 || pos + (uint32_t)sz > bc_len) return false;
        const uint8_t *pc = bc + pos + 1u;

        switch (op) {
        case OP_goto8: case OP_if_false8: case OP_if_true8: {
            int32_t target = (int32_t)pos + 1 + (int8_t)pc[0];
            if (target <= (int32_t)pos) has_back_edge = true;
            ++fast_ops;
            break;
        }
        case OP_goto16: {
            int32_t target = (int32_t)pos + 1 + rt_rd_i16(pc);
            if (target <= (int32_t)pos) has_back_edge = true;
            ++fast_ops;
            break;
        }
        case OP_goto: case OP_if_false: case OP_if_true: {
            int32_t target = (int32_t)pos + 1 + rt_rd_i32(pc);
            if (target <= (int32_t)pos) has_back_edge = true;
            ++fast_ops;
            break;
        }
        case OP_push_i32: case OP_push_const: case OP_push_const8:
        case OP_push_minus1: case OP_push_0: case OP_push_1: case OP_push_2:
        case OP_push_3: case OP_push_4: case OP_push_5: case OP_push_6: case OP_push_7:
        case OP_push_i8: case OP_push_i16:
        case OP_undefined: case OP_null: case OP_push_false: case OP_push_true:
        case OP_drop: case OP_nip: case OP_nip1: case OP_dup: case OP_dup1: case OP_dup2: case OP_dup3:
        case OP_insert2: case OP_insert3: case OP_insert4:
        case OP_perm3: case OP_perm4: case OP_perm5:
        case OP_swap: case OP_swap2: case OP_rot3l: case OP_rot3r:
        case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
        case OP_get_loc8: case OP_get_loc:
        case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
        case OP_put_loc8: case OP_put_loc:
        case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
        case OP_set_loc8: case OP_set_loc:
        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3: case OP_get_arg:
        case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3: case OP_put_arg:
        case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3: case OP_set_arg:
        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3: case OP_get_var_ref:
        case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3: case OP_put_var_ref:
        case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3: case OP_set_var_ref:
        case OP_set_loc_uninitialized: case OP_get_loc_check: case OP_put_loc_check: case OP_set_loc_check:
        case OP_get_var_ref_check: case OP_put_var_ref_check:
        case OP_catch: case OP_nip_catch:
        case OP_return: case OP_return_undef:
        case OP_add: case OP_sub: case OP_mul:
        case OP_and: case OP_or: case OP_xor: case OP_shl: case OP_sar: case OP_shr:
        case OP_lt: case OP_lte: case OP_gt: case OP_gte:
        case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq:
        case OP_inc: case OP_dec: case OP_not:
        case OP_inc_loc: case OP_dec_loc: case OP_add_loc:
        case OP_is_undefined: case OP_is_null: case OP_is_undefined_or_null:
        case OP_get_field: case OP_get_field2: case OP_put_field:
            ++fast_ops;
            break;

        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
        case OP_call: case OP_call_method: case OP_call_constructor: case OP_apply:
            ++call_ops;
            ++abi_ops;
            break;

        case OP_define_field:
        case OP_get_length: case OP_get_array_el: case OP_get_array_el2:
        case OP_put_array_el: case OP_define_array_el:
        case OP_div: case OP_mod: case OP_pow: case OP_in: case OP_instanceof:
        case OP_neg: case OP_plus: case OP_post_inc: case OP_post_dec:
        case OP_lnot: case OP_typeof: case OP_typeof_is_undefined: case OP_typeof_is_function:
        case OP_object: case OP_array_from: case OP_fclosure: case OP_fclosure8:
        case OP_push_empty_string: case OP_push_atom_value: case OP_push_this:
        case OP_get_var: case OP_get_var_undef: case OP_put_var: case OP_put_var_init:
        case OP_set_name: case OP_set_name_computed: case OP_set_proto:
        case OP_close_loc: case OP_delete: case OP_to_object: case OP_to_propkey:
        case OP_special_object: case OP_rest: case OP_throw: case OP_throw_error:
        case OP_check_ctor: case OP_check_ctor_return: case OP_push_bigint_i32:
            ++abi_ops;
            break;

        default:
            ++bailout_ops;
            break;
        }
        pos += (uint32_t)sz;
    }

    if (bailout_ops > 0) return false;
    bool eligible = (has_back_edge && fast_ops >= 8u && fast_ops >= abi_ops * 2u) ||
                    (!has_back_edge && fast_ops >= 10u && abi_ops <= 2u && call_ops <= 2u);
    if (!eligible) return false;
    if (out_score)
        *out_score = (has_back_edge ? 4u : 1u) * (fast_ops * 8u) / (abi_ops + 1u);
    return true;
}

typedef struct {
    uint32_t idx;
    uint32_t score;
} PbtCand;

static int cmp_cand_desc(const void *a, const void *b)
{
    const PbtCand *ca = (const PbtCand *)a;
    const PbtCand *cb = (const PbtCand *)b;
    if (cb->score != ca->score) return (cb->score > ca->score) ? 1 : -1;
    return (ca->idx > cb->idx) ? 1 : (ca->idx < cb->idx ? -1 : 0);
}

bool pbt_natv_compile_tree(JSContext *ctx, JSValueConst obj,
                           PbtArch target_arch, const AsterQJSLayout *lay,
                           uint8_t **out_code, size_t *out_code_len,
                           PbtJsFuncEntry **out_fdir, uint32_t *out_fcount)
{
    if (out_code) *out_code = NULL;
    if (out_code_len) *out_code_len = 0;
    if (out_fdir) *out_fdir = NULL;
    if (out_fcount) *out_fcount = 0;

    const PbtNatvBackend *be = pbt_natv_backend(target_arch);
    if (!be || !lay || !be->emit_stubs || !be->emit_func) return false;

    AsterQJSTreeFunc *funcs = NULL;
    uint32_t fcount = 0;
    if (aster_qjs_collect_funcs(ctx, obj, &funcs, &fcount) != 0)
        return false;

    PbtJsFuncEntry *fdir = fcount ? (PbtJsFuncEntry *)calloc(fcount, sizeof(*fdir)) : NULL;
    if (fcount && !fdir) {
        aster_qjs_free_funcs(ctx, funcs);
        return false;
    }

    bool force_all = getenv("ASTER_PBT_FORCE_JIT") != NULL;
    size_t total_bc_len = 0;
    PbtCand *cands = fcount ? (PbtCand *)malloc((size_t)fcount * sizeof(*cands)) : NULL;
    uint32_t cand_cnt = 0;
    if (fcount && !cands) {
        free(fdir);
        aster_qjs_free_funcs(ctx, funcs);
        return false;
    }

    for (uint32_t i = 0; i < fcount; ++i) {
        const AsterQJSTreeFunc *fn = &funcs[i];
        total_bc_len += fn->bc_len;
        fdir[i] = (PbtJsFuncEntry){
            .func_id = fn->func_id,
            .bc_offset = 0,
            .bc_len = fn->bc_len,
            .natv_offset = 0,
            .natv_len = 0,
            .arg_count = fn->arg_count,
            .var_count = fn->var_count,
            .stack_size = fn->stack_size,
            .tier = PBT_FN_TIER_FALLBACK,
            .flags = fn->flags
        };
        if ((fn->flags & 6u) != 0 || fn->bc_len == 0)
            continue;
        uint32_t score = 1u;
        if (force_all || pbt_natv_should_compile(fn, &score)) {
            cands[cand_cnt++] = (PbtCand){ .idx = i, .score = score };
        }
    }

    if (!force_all && cand_cnt > 1u)
        qsort(cands, cand_cnt, sizeof(*cands), cmp_cand_desc);

    /* Hard NATV size budget: never allow native section to bloat beyond 0.67x total bytecode
     * (minimum 32 KB floor for tiny microbenchmarks). */
    size_t max_natv_bytes = force_all ? (16u * 1024u * 1024u)
                                      : (total_bc_len < 49152u ? 32768u : (total_bc_len * 2u / 3u));

    uint8_t *blob = NULL;
    size_t blob_len = 0, blob_cap = 0;
    PbtNatvStubs stubs;
    memset(&stubs, 0, sizeof(stubs));

    if (cand_cnt > 0) {
        /* Emit shared per-image runtime stubs at offset 0 of SEC_JS_NATV. */
        PbtNatvBuf sb;
        pbt_nb_init(&sb, 0);
        bool sok = !sb.oom && be->emit_stubs(&sb, lay, &stubs) && !sb.oom && !sb.failed && sb.count > 0;
        if (!sok) {
            pbt_nb_free(&sb);
            free(cands);
            free(fdir);
            aster_qjs_free_funcs(ctx, funcs);
            return false;
        }
        size_t stub_bytes = (size_t)sb.count * 4u;
        blob_cap = stub_bytes + 4096u;
        blob = (uint8_t *)malloc(blob_cap);
        if (!blob) {
            pbt_nb_free(&sb);
            free(cands);
            free(fdir);
            aster_qjs_free_funcs(ctx, funcs);
            return false;
        }
        memcpy(blob, sb.code, stub_bytes);
        blob_len = stub_bytes;
        pbt_nb_free(&sb);
    }

    uint32_t compiled_cnt = 0;
    for (uint32_t ci = 0; ci < cand_cnt; ++ci) {
        uint32_t i = cands[ci].idx;
        const AsterQJSTreeFunc *fn = &funcs[i];
        size_t aligned_off = (blob_len + 15u) & ~(size_t)15u;
        if (aligned_off >= max_natv_bytes)
            break;

        PbtNatvBuf nb;
        pbt_nb_init(&nb, fn->bc_len);
        bool ok = !nb.oom && be->emit_func(&nb, fn, lay, &stubs, (uint32_t)(aligned_off / 4u)) &&
                  !nb.oom && !nb.failed && nb.count > 0;
        if (ok) {
            size_t code_bytes = (size_t)nb.count * 4u;
            size_t need = aligned_off + code_bytes;
            if (need <= max_natv_bytes) {
                if (need > blob_cap) {
                    size_t ncap = blob_cap ? blob_cap * 2u : 4096u;
                    while (ncap < need) ncap *= 2u;
                    uint8_t *nbuf = (uint8_t *)realloc(blob, ncap);
                    if (!nbuf) {
                        pbt_nb_free(&nb);
                        free(blob);
                        free(cands);
                        free(fdir);
                        aster_qjs_free_funcs(ctx, funcs);
                        return false;
                    }
                    blob = nbuf;
                    blob_cap = ncap;
                }
                if (aligned_off > blob_len)
                    memset(blob + blob_len, 0, aligned_off - blob_len);
                memcpy(blob + aligned_off, nb.code, code_bytes);
                blob_len = need;
                fdir[i].natv_offset = (uint32_t)aligned_off;
                fdir[i].natv_len = (uint32_t)code_bytes;
                fdir[i].tier = PBT_FN_TIER_NATIVE;
                ++compiled_cnt;
            }
        }
        pbt_nb_free(&nb);
    }

    if (compiled_cnt == 0) {
        free(blob);
        blob = NULL;
        blob_len = 0;
    }

    free(cands);
    aster_qjs_free_funcs(ctx, funcs);
    if (out_code) *out_code = blob; else free(blob);
    if (out_code_len) *out_code_len = blob_len;
    if (out_fdir) *out_fdir = fdir; else free(fdir);
    if (out_fcount) *out_fcount = fcount;
    return true;
}

typedef struct {
    void *next;
    void *self;
    size_t len;
    void (*free_fn)(void *, size_t);
    void *exec_base;
} PbtExecPoolNode;

static void pbt_unmap_exec(void *node_ptr, size_t len)
{
    PbtExecPoolNode *n = (PbtExecPoolNode *)node_ptr;
    if (!n) return;
#if defined(__APPLE__) || defined(__linux__) || defined(__unix__)
    if (n->exec_base && len)
        munmap(n->exec_base, len);
#else
    (void)len;
#endif
    free(n);
}

static void *pbt_alloc_exec_copy(const uint8_t *code, size_t len, size_t *out_map_len)
{
    *out_map_len = 0;
    if (!code || !len) return NULL;
    size_t map_len = (len + 4095u) & ~(size_t)4095u;
#if defined(__APPLE__) && (defined(__aarch64__) || defined(_M_ARM64))
    void *mem = mmap(NULL, map_len, PROT_READ | PROT_WRITE | PROT_EXEC,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
    if (mem == MAP_FAILED) return NULL;
    pthread_jit_write_protect_np(0);
    memcpy(mem, code, len);
    pthread_jit_write_protect_np(1);
    sys_icache_invalidate(mem, len);
    *out_map_len = map_len;
    return mem;
#elif defined(__linux__) || defined(__unix__)
    void *mem = mmap(NULL, map_len, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) return NULL;
    memcpy(mem, code, len);
    if (mprotect(mem, map_len, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, map_len);
        return NULL;
    }
    __builtin___clear_cache((char *)mem, (char *)mem + len);
    *out_map_len = map_len;
    return mem;
#else
    (void)map_len;
    return NULL;
#endif
}

static void *pbt_map_exec_section(int fd, size_t file_offset,
                                  const uint8_t *code, size_t len, size_t *out_map_len)
{
    *out_map_len = 0;
    if (!code || !len) return NULL;
#if defined(__linux__)
    /* True zero-copy demand-paged executable mapping directly from 4KB-aligned file offset. */
    if (fd >= 0 && (file_offset & 4095u) == 0) {
        size_t map_len = (len + 4095u) & ~(size_t)4095u;
        void *mem = mmap(NULL, map_len, PROT_READ | PROT_EXEC, MAP_PRIVATE, fd, (off_t)file_offset);
        if (mem != MAP_FAILED) {
            *out_map_len = map_len;
            return mem;
        }
    }
#else
    (void)fd;
    (void)file_offset;
#endif
    return pbt_alloc_exec_copy(code, len, out_map_len);
}

bool pbt_natv_bind_image_fd(JSContext *ctx, JSValueConst obj,
                            const uint8_t *natv_code, size_t natv_len,
                            int fd, size_t file_offset,
                            const PbtJsFuncEntry *fdir, uint32_t fdir_count,
                            uint32_t total_fcount)
{
    if (!ctx || !natv_code || !natv_len || !fdir || !fdir_count)
        return false;
    AsterQJSTreeFunc *funcs = NULL;
    uint32_t actual_count = 0;
    if (aster_qjs_collect_funcs(ctx, obj, &funcs, &actual_count) != 0)
        return false;
    if (total_fcount && actual_count != total_fcount) {
        aster_qjs_free_funcs(ctx, funcs);
        return false;
    }
    /* Verify every directory entry stays inside natv_len and matches exact func_id + bc_len. */
    uint32_t native_count = 0;
    for (uint32_t i = 0; i < fdir_count; ++i) {
        uint32_t fid = fdir[i].func_id;
        if (fid >= actual_count || fdir[i].bc_len != funcs[fid].bc_len) {
            aster_qjs_free_funcs(ctx, funcs);
            return false;
        }
        if (fdir[i].tier == PBT_FN_TIER_NATIVE && fdir[i].natv_len > 0) {
            if ((fdir[i].natv_offset & 3u) != 0 ||
                fdir[i].natv_offset > natv_len ||
                fdir[i].natv_len > natv_len - fdir[i].natv_offset) {
                aster_qjs_free_funcs(ctx, funcs);
                return false;
            }
            ++native_count;
        }
    }
    if (!native_count) {
        aster_qjs_free_funcs(ctx, funcs);
        return false;
    }

    size_t map_len = 0;
    void *exec_base = pbt_map_exec_section(fd, file_offset, natv_code, natv_len, &map_len);
    if (!exec_base) {
        aster_qjs_free_funcs(ctx, funcs);
        return false;
    }

    PbtExecPoolNode *node = (PbtExecPoolNode *)calloc(1, sizeof(*node));
    if (!node) {
#if defined(__APPLE__) || defined(__linux__) || defined(__unix__)
        munmap(exec_base, map_len);
#endif
        aster_qjs_free_funcs(ctx, funcs);
        return false;
    }
    node->exec_base = exec_base;
    aster_qjs_register_jit_pool(JS_GetRuntime(ctx), node, map_len, pbt_unmap_exec);
    for (uint32_t i = 0; i < fdir_count; ++i) {
        if (fdir[i].tier == PBT_FN_TIER_NATIVE && fdir[i].natv_len > 0) {
            uintptr_t addr = (uintptr_t)exec_base + (uintptr_t)fdir[i].natv_offset;
            aster_qjs_bind_jit_entry(funcs[fdir[i].func_id].func_bc, (AsterJitEntry)addr);
        }
    }
    aster_qjs_free_funcs(ctx, funcs);
    return true;
}

bool pbt_natv_bind_image(JSContext *ctx, JSValueConst obj,
                         const uint8_t *natv_code, size_t natv_len,
                         const PbtJsFuncEntry *fdir, uint32_t fcount)
{
    return pbt_natv_bind_image_fd(ctx, obj, natv_code, natv_len, -1, 0, fdir, fcount, 0);
}

bool pbt_natv_compile_and_bind_host(JSContext *ctx, JSValueConst obj)
{
    PbtArch arch = pbt_host_arch();
    if (!pbt_natv_backend(arch)) return false;
    AsterQJSLayout lay;
    aster_qjs_get_layout(&lay);
    uint8_t *code = NULL;
    size_t code_len = 0;
    PbtJsFuncEntry *fdir = NULL;
    uint32_t fcount = 0;
    if (!pbt_natv_compile_tree(ctx, obj, arch, &lay, &code, &code_len, &fdir, &fcount))
        return false;
    bool ok = code_len > 0 && pbt_natv_bind_image(ctx, obj, code, code_len, fdir, fcount);
    free(code);
    free(fdir);
    return ok;
}

JSValue pbt_script_load_jsb_fd(JSContext *ctx, const uint8_t *jsb, size_t jsb_len,
                               int fd, size_t base_file_offset, bool rom_data_ok,
                               const uint8_t *expected_sha256, bool *out_natv_bound)
{
    if (out_natv_bound) *out_natv_bound = false;
    if (!ctx || !jsb || jsb_len < sizeof(PbtJsbHeader))
        return JS_UNDEFINED;

    AsterQJSLayout lay;
    aster_qjs_get_layout(&lay);
    uint64_t expected_abi = aster_qjs_layout_hash(&lay);
    if (!pbt_validate_jsb(jsb, jsb_len, expected_abi))
        return JS_UNDEFINED;

    PbtJsbHeader h;
    memcpy(&h, jsb, sizeof(h));
    if (expected_sha256 && memcmp(h.source_sha256, expected_sha256, 32) != 0)
        return JS_UNDEFINED;

    const PbtSectionEntry *secs = (const PbtSectionEntry *)(jsb + sizeof(h));
    const PbtSectionEntry *bc_sec = pbt_find_section(secs, h.section_count, PBT_SEC_JS_BC, PBT_ARCH_NONE);
    if (!bc_sec || !bc_sec->size)
        return JS_UNDEFINED;

    int read_flags = JS_READ_OBJ_BYTECODE | (rom_data_ok ? JS_READ_OBJ_ROM_DATA : 0);
    JSValue obj = JS_ReadObject(ctx, jsb + bc_sec->offset, bc_sec->size, read_flags);
    if (JS_IsException(obj))
        return JS_UNDEFINED;

    PbtArch host = pbt_host_arch();
    const PbtSectionEntry *fdir_sec = pbt_find_section(secs, h.section_count, PBT_SEC_JS_FUNC_DIR, PBT_ARCH_NONE);
    const PbtSectionEntry *natv_sec = pbt_find_section(secs, h.section_count, PBT_SEC_JS_NATV, host);
    if (fdir_sec && natv_sec && natv_sec->size > 0 &&
        fdir_sec->size == (uint32_t)fdir_sec->count * (uint32_t)sizeof(PbtJsFuncEntry)) {
        const PbtJsFuncEntry *fdir = (const PbtJsFuncEntry *)(jsb + fdir_sec->offset);
        size_t natv_file_off = base_file_offset + (size_t)natv_sec->offset;
        bool bound = pbt_natv_bind_image_fd(ctx, obj, jsb + natv_sec->offset, natv_sec->size,
                                            fd, natv_file_off, fdir, fdir_sec->count, h.func_count);
        if (out_natv_bound) *out_natv_bound = bound;
    }
    return obj;
}

JSValue pbt_script_load_jsb(JSContext *ctx, const uint8_t *jsb, size_t jsb_len,
                            const uint8_t *expected_sha256, bool *out_natv_bound)
{
    return pbt_script_load_jsb_fd(ctx, jsb, jsb_len, -1, 0, false, expected_sha256, out_natv_bound);
}

JSValue pbt_script_load_from_bundle_fd(JSContext *ctx, const uint8_t *bundle, size_t bundle_len,
                                       int fd, bool rom_data_ok,
                                       const uint8_t *source_sha256, bool *out_natv_bound)
{
    if (out_natv_bound) *out_natv_bound = false;
    if (!ctx || !bundle || !source_sha256 || !pbt_validate_bundle(bundle, bundle_len))
        return JS_UNDEFINED;
    const PbtBundleEntry *e = pbt_bundle_find(bundle, bundle_len, NULL, source_sha256);
    if (!e || e->kind != PBT_ENTRY_JSB)
        return JS_UNDEFINED;
    return pbt_script_load_jsb_fd(ctx, bundle + e->payload_offset, e->payload_size,
                                  fd, (size_t)e->payload_offset, rom_data_ok,
                                  source_sha256, out_natv_bound);
}

JSValue pbt_script_load_from_bundle(JSContext *ctx, const uint8_t *bundle, size_t bundle_len,
                                    const uint8_t *source_sha256, bool *out_natv_bound)
{
    return pbt_script_load_from_bundle_fd(ctx, bundle, bundle_len, -1, false, source_sha256, out_natv_bound);
}
