/* Aster | PBT NATV ARM32 (ARMv7-A) Zero-Relocation PIC Emitter | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pbt_natv.h"
#include <stddef.h>
#include <stdint.h>

#ifndef SHORT_OPCODES
#define SHORT_OPCODES 1
#endif

enum {
#define DEF(id, size, n_pop, n_push, f) OP_##id,
#define def(id, size, n_pop, n_push, f)
#include "quickjs-opcode.h"
#undef DEF
#undef def
    A32_OP_COUNT
};

/* Pinned callee-saved registers (AAPCS):
 * r4=st, r5=ctx, r6=sp, r7=var_buf, r8=arg_buf,
 * r9=abi, r10=b, r11=cpool; r0..r3, r12(ip) = scratch; r13=sp_hw, r14=lr, r15=pc */
enum {
    A_ST    = 4,
    A_CTX   = 5,
    A_SP    = 6,
    A_VAR   = 7,
    A_ARG   = 8,
    A_ABI   = 9,
    A_BC    = 10,
    A_CPOOL = 11,
    A_IP    = 12
};

enum {
    A32_EQ = 0, A32_NE = 1, A32_HS = 2, A32_LO = 3,
    A32_MI = 4, A32_PL = 5, A32_VS = 6, A32_VC = 7,
    A32_HI = 8, A32_LS = 9, A32_GE = 10, A32_LT = 11,
    A32_GT = 12, A32_LE = 13, A32_AL = 14
};

/* 32-bit ABI table slot byte offsets (4 bytes each). */
enum {
    A32_ABI_FREE_VAL        = 0 * 4,
    A32_ABI_POLL_INTERRUPTS = 1 * 4,
    A32_ABI_OP_TO_BOOL      = 2 * 4,
    A32_ABI_OP_BINOP        = 3 * 4,
    A32_ABI_OP_UNOP         = 4 * 4,
    A32_ABI_OP_LOC_ARITH    = 5 * 4,
    A32_ABI_OP_FIELD        = 6 * 4,
    A32_ABI_OP_ARRAY        = 7 * 4,
    A32_ABI_OP_CALL         = 8 * 4,
    A32_ABI_OP_MISC         = 9 * 4,
    A32_ABI_OP_TDZ_ERROR    = 10 * 4
};

static inline uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int16_t  rd_i16(const uint8_t *p) { return (int16_t)rd_u16(p); }
static inline uint32_t rd_u32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline int32_t  rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }

static inline void a32_emit(PbtNatvBuf *b, uint32_t ins) { pbt_nb_emit(b, ins); }

/* ---- ARMv7-A Core Encoders ---- */
static inline void a32_push(PbtNatvBuf *b, uint32_t mask) { a32_emit(b, 0xE92D0000u | (mask & 0xffffu)); }
static inline void a32_pop(PbtNatvBuf *b, uint32_t mask)  { a32_emit(b, 0xE8BD0000u | (mask & 0xffffu)); }
static inline void a32_mov_r(PbtNatvBuf *b, int d, int m) { a32_emit(b, 0xE1A00000u | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_mov_cc_i8(PbtNatvBuf *b, int cc, int d, uint8_t imm)
{ a32_emit(b, ((uint32_t)cc << 28) | 0x03A00000u | ((uint32_t)d << 12) | (uint32_t)imm); }
static inline void a32_mvn_r(PbtNatvBuf *b, int d, int m) { a32_emit(b, 0xE1E00000u | ((uint32_t)d << 12) | (uint32_t)m); }

static void a32_mov_u32(PbtNatvBuf *b, int d, uint32_t imm)
{
    if (imm <= 0xffu) {
        a32_emit(b, 0xE3A00000u | ((uint32_t)d << 12) | imm);
        return;
    }
    if ((~imm) <= 0xffu) {
        a32_emit(b, 0xE3E00000u | ((uint32_t)d << 12) | (~imm));
        return;
    }
    uint32_t lo = imm & 0xffffu;
    a32_emit(b, 0xE3000000u | ((lo & 0xf000u) << 4) | ((uint32_t)d << 12) | (lo & 0xfffu));
    uint32_t hi = imm >> 16;
    if (hi)
        a32_emit(b, 0xE3400000u | ((hi & 0xf000u) << 4) | ((uint32_t)d << 12) | (hi & 0xfffu));
}

static inline void a32_add_i8(PbtNatvBuf *b, int d, int n, uint8_t imm)
{ a32_emit(b, 0xE2800000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | imm); }
static inline void a32_adds_i8(PbtNatvBuf *b, int d, int n, uint8_t imm)
{ a32_emit(b, 0xE2900000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | imm); }
static inline void a32_sub_i8(PbtNatvBuf *b, int d, int n, uint8_t imm)
{ a32_emit(b, 0xE2400000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | imm); }
static inline void a32_subs_i8(PbtNatvBuf *b, int d, int n, uint8_t imm)
{ a32_emit(b, 0xE2500000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | imm); }

static inline void a32_add_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE0800000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_add_r_lsl(PbtNatvBuf *b, int d, int n, int m, uint32_t sh)
{ a32_emit(b, 0xE0800000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | ((sh & 31u) << 7) | (uint32_t)m); }
static inline void a32_adds_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE0900000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_subs_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE0500000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_smull(PbtNatvBuf *b, int dlo, int dhi, int n, int m)
{ a32_emit(b, 0xE0C00090u | ((uint32_t)dhi << 16) | ((uint32_t)dlo << 12) | ((uint32_t)m << 8) | (uint32_t)n); }
static inline void a32_and_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE0000000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_and_i8(PbtNatvBuf *b, int d, int n, uint8_t imm)
{ a32_emit(b, 0xE2000000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | imm); }
static inline void a32_orr_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE1800000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_orrs_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE1900000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_eor_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE0200000u | ((uint32_t)n << 16) | ((uint32_t)d << 12) | (uint32_t)m); }
static inline void a32_lsl_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE1A00010u | ((uint32_t)d << 12) | ((uint32_t)m << 8) | (uint32_t)n); }
static inline void a32_lsr_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE1A00030u | ((uint32_t)d << 12) | ((uint32_t)m << 8) | (uint32_t)n); }
static inline void a32_asr_r(PbtNatvBuf *b, int d, int n, int m)
{ a32_emit(b, 0xE1A00050u | ((uint32_t)d << 12) | ((uint32_t)m << 8) | (uint32_t)n); }

static inline void a32_cmp_r(PbtNatvBuf *b, int n, int m)
{ a32_emit(b, 0xE1500000u | ((uint32_t)n << 16) | (uint32_t)m); }
static inline void a32_cmp_r_asr31(PbtNatvBuf *b, int n, int m)
{ a32_emit(b, 0xE1500FC0u | ((uint32_t)n << 16) | (uint32_t)m); }
static inline void a32_cmp_i8(PbtNatvBuf *b, int n, uint8_t imm)
{ a32_emit(b, 0xE3500000u | ((uint32_t)n << 16) | imm); }
static inline void a32_cmn_i8(PbtNatvBuf *b, int n, uint8_t imm)
{ a32_emit(b, 0xE3700000u | ((uint32_t)n << 16) | imm); }

static inline void a32_ldr(PbtNatvBuf *b, int t, int n, int soff)
{
    uint32_t u = (soff >= 0) ? 1u : 0u;
    uint32_t a = (uint32_t)(soff >= 0 ? soff : -soff);
    a32_emit(b, 0xE5100000u | (u << 23) | ((uint32_t)n << 16) | ((uint32_t)t << 12) | (a & 0xfffu));
}
static inline void a32_ldr_reg(PbtNatvBuf *b, int t, int n, int m)
{ a32_emit(b, 0xE7900000u | ((uint32_t)n << 16) | ((uint32_t)t << 12) | (uint32_t)m); }
static inline void a32_str(PbtNatvBuf *b, int t, int n, int soff)
{
    uint32_t u = (soff >= 0) ? 1u : 0u;
    uint32_t a = (uint32_t)(soff >= 0 ? soff : -soff);
    a32_emit(b, 0xE5000000u | (u << 23) | ((uint32_t)n << 16) | ((uint32_t)t << 12) | (a & 0xfffu));
}
static inline void a32_ldrd(PbtNatvBuf *b, int t_even, int n, int soff)
{
    uint32_t u = (soff >= 0) ? 1u : 0u;
    uint32_t a = (uint32_t)(soff >= 0 ? soff : -soff);
    a32_emit(b, 0xE14000D0u | (u << 23) | ((uint32_t)n << 16) | ((uint32_t)t_even << 12) |
                ((a & 0xf0u) << 4) | (a & 0xfu));
}
static inline void a32_strd(PbtNatvBuf *b, int t_even, int n, int soff)
{
    uint32_t u = (soff >= 0) ? 1u : 0u;
    uint32_t a = (uint32_t)(soff >= 0 ? soff : -soff);
    a32_emit(b, 0xE14000F0u | (u << 23) | ((uint32_t)n << 16) | ((uint32_t)t_even << 12) |
                ((a & 0xf0u) << 4) | (a & 0xfu));
}
static inline void a32_strd_post8(PbtNatvBuf *b, int t_even, int n)
{ a32_emit(b, 0xE0C000F8u | ((uint32_t)n << 16) | ((uint32_t)t_even << 12)); }
static inline void a32_ldrd_pre_m8(PbtNatvBuf *b, int t_even, int n)
{ a32_emit(b, 0xE16000D8u | ((uint32_t)n << 16) | ((uint32_t)t_even << 12)); }
static inline void a32_mla(PbtNatvBuf *b, int rd, int rn, int rm, int ra)
{ a32_emit(b, 0xE0200090u | ((uint32_t)rd << 16) | ((uint32_t)ra << 12) | ((uint32_t)rm << 8) | (uint32_t)rn); }
static inline void a32_ldrb(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a32_emit(b, 0xE5D00000u | ((uint32_t)n << 16) | ((uint32_t)t << 12) | (uoff & 0xfffu)); }
static inline void a32_ldrh(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a32_emit(b, 0xE1D000B0u | ((uint32_t)n << 16) | ((uint32_t)t << 12) | ((uoff & 0xf0u) << 4) | (uoff & 0xfu)); }

static inline uint32_t a32_b(PbtNatvBuf *b, int cc)
{ uint32_t idx = b->count; a32_emit(b, ((uint32_t)cc << 28) | 0x0A000000u); return idx; }
static inline void a32_bl_abs(PbtNatvBuf *b, int cc, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = (int32_t)target_abs_ins - (int32_t)cur_abs_ins - 2;
    if (rel < -(1 << 23) || rel >= (1 << 23)) { b->failed = true; return; }
    a32_emit(b, ((uint32_t)cc << 28) | 0x0B000000u | ((uint32_t)rel & 0x00ffffffu));
}
static inline void a32_b_abs(PbtNatvBuf *b, int cc, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = (int32_t)target_abs_ins - (int32_t)cur_abs_ins - 2;
    if (rel < -(1 << 23) || rel >= (1 << 23)) { b->failed = true; return; }
    a32_emit(b, ((uint32_t)cc << 28) | 0x0A000000u | ((uint32_t)rel & 0x00ffffffu));
}
static inline void a32_bx_cc(PbtNatvBuf *b, int cc, int rm)
{ a32_emit(b, ((uint32_t)cc << 28) | 0x012FFF10u | (uint32_t)rm); }
static inline void a32_blx(PbtNatvBuf *b, int rm) { a32_emit(b, 0xE12FFF30u | (uint32_t)rm); }

static inline void a32_patch24(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = (int32_t)target_ins - (int32_t)ins_idx - 2;
    if (rel < -(1 << 23) || rel >= (1 << 23)) { b->failed = true; return; }
    b->code[ins_idx] = (b->code[ins_idx] & 0xFF000000u) | ((uint32_t)rel & 0x00ffffffu);
}

typedef struct {
    const PbtNatvStubs *stubs;
    uint32_t func_base;
} A32Ctx;

static inline void a32_bl_stub(PbtNatvBuf *b, const A32Ctx *cx, int cc, PbtStubId id)
{ a32_bl_abs(b, cc, cx->func_base + b->count, cx->stubs->ins[id]); }

/* ---- 32-bit NaN-Boxed JSValue Helpers (LDRD/STRD + Shared Per-Image Stubs) ---- */

static void emit32_load_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_lo, int r_hi)
{
    uint32_t off = idx * 8u;
    if ((r_lo & 1) == 0 && r_hi == r_lo + 1 && off <= 255u) {
        a32_ldrd(b, r_lo, base, (int)off);
    } else if (off + 4u <= 4095u) {
        a32_ldr(b, r_lo, base, (int)off);
        a32_ldr(b, r_hi, base, (int)(off + 4u));
    } else {
        a32_mov_u32(b, A_IP, off);
        a32_add_r(b, A_IP, base, A_IP);
        a32_ldr(b, r_lo, A_IP, 0);
        a32_ldr(b, r_hi, A_IP, 4);
    }
}

static void emit32_store_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_lo, int r_hi)
{
    uint32_t off = idx * 8u;
    if ((r_lo & 1) == 0 && r_hi == r_lo + 1 && off <= 255u) {
        a32_strd(b, r_lo, base, (int)off);
    } else if (off + 4u <= 4095u) {
        a32_str(b, r_lo, base, (int)off);
        a32_str(b, r_hi, base, (int)(off + 4u));
    } else {
        a32_mov_u32(b, A_IP, off);
        a32_add_r(b, A_IP, base, A_IP);
        a32_str(b, r_lo, A_IP, 0);
        a32_str(b, r_hi, A_IP, 4);
    }
}

static void emit32_push_val(PbtNatvBuf *b, int r_lo, int r_hi)
{
    if ((r_lo & 1) == 0 && r_hi == r_lo + 1) {
        a32_strd_post8(b, r_lo, A_SP);
    } else {
        a32_str(b, r_lo, A_SP, 0);
        a32_str(b, r_hi, A_SP, 4);
        a32_add_i8(b, A_SP, A_SP, 8);
    }
}

static void emit32_pop_val(PbtNatvBuf *b, int r_lo, int r_hi)
{
    if ((r_lo & 1) == 0 && r_hi == r_lo + 1) {
        a32_ldrd_pre_m8(b, r_lo, A_SP);
    } else {
        a32_sub_i8(b, A_SP, A_SP, 8);
        a32_ldr(b, r_lo, A_SP, 0);
        a32_ldr(b, r_hi, A_SP, 4);
    }
}

/* Compact 2-ins JS_DupValue via shared per-image stub (8 B vs 24 B inline). */
static void emit32_dup_val(PbtNatvBuf *b, const A32Ctx *cx, int r_lo, int r_hi)
{
    a32_cmn_i8(b, r_hi, 9);
    if (r_lo == 0 && r_hi == 1) {
        a32_bl_stub(b, cx, A32_HS, PBT_STUB_DUP_01);
    } else if (r_lo == 2 && r_hi == 3) {
        a32_bl_stub(b, cx, A32_HS, PBT_STUB_DUP_23);
    } else {
        uint32_t skip = a32_b(b, A32_LO);
        a32_ldr(b, A_IP, r_lo, -4);
        a32_add_i8(b, A_IP, A_IP, 1);
        a32_str(b, A_IP, r_lo, -4);
        a32_patch24(b, skip, b->count);
    }
}

/* Compact 2-ins JS_FreeValue via shared per-image stub (8 B vs 56 B inline). */
static void emit32_free_val(PbtNatvBuf *b, const A32Ctx *cx, int r_lo, int r_hi)
{
    if (r_lo != 0 || r_hi != 1) {
        if (r_lo == 1 && r_hi == 0) {
            a32_mov_r(b, A_IP, 0);
            a32_mov_r(b, 0, 1);
            a32_mov_r(b, 1, A_IP);
        } else if (r_hi == 0) {
            a32_mov_r(b, 1, 0);
            if (r_lo != 0) a32_mov_r(b, 0, r_lo);
        } else {
            if (r_lo != 0) a32_mov_r(b, 0, r_lo);
            if (r_hi != 1) a32_mov_r(b, 1, r_hi);
        }
    }
    a32_cmn_i8(b, 1, 9);
    a32_bl_stub(b, cx, A32_HS, PBT_STUB_FREE_01);
}

/* Compact 5-ins ABI helper call via shared per-image stub (20 B vs 40 B inline). */
static void emit32_abi_call4(PbtNatvBuf *b, const A32Ctx *cx, uint32_t abi_off, uint32_t pc_off, uint32_t opcode)
{
    a32_mov_u32(b, 2, pc_off);
    a32_mov_u32(b, 3, opcode);
    a32_mov_u32(b, A_IP, abi_off);
    a32_bl_stub(b, cx, A32_AL, PBT_STUB_ABI_CALL);
    uint32_t exc = a32_b(b, A32_EQ);
    pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
}

static bool arm32_emit_stubs(PbtNatvBuf *b, const AsterQJSLayout *lay, PbtNatvStubs *out)
{
    if (lay->ptr_size != 4 || lay->jsvalue_size != 8 || lay->jsvalue_tag_off != 4)
        return false;

    /* 1. PBT_STUB_DUP_01: (r0, r1) refcount++ (4 ins) */
    out->ins[PBT_STUB_DUP_01] = b->count;
    a32_ldr(b, A_IP, 0, -4);
    a32_add_i8(b, A_IP, A_IP, 1);
    a32_str(b, A_IP, 0, -4);
    a32_bx_cc(b, A32_AL, 14);

    /* 2. PBT_STUB_DUP_23: (r2, r3) refcount++ (4 ins) */
    out->ins[PBT_STUB_DUP_23] = b->count;
    a32_ldr(b, A_IP, 2, -4);
    a32_add_i8(b, A_IP, A_IP, 1);
    a32_str(b, A_IP, 2, -4);
    a32_bx_cc(b, A32_AL, 14);

    /* 3. PBT_STUB_FREE_01: (r0, r1) refcount--; slow abi->free_val(ctx, ptr, tag) */
    out->ins[PBT_STUB_FREE_01] = b->count;
    a32_ldr(b, A_IP, 0, -4);
    a32_subs_i8(b, A_IP, A_IP, 1);
    a32_str(b, A_IP, 0, -4);
    a32_bx_cc(b, A32_GT, 14);
    a32_push(b, (1u << 3) | (1u << 14));
    a32_mov_r(b, 2, 1);
    a32_mov_r(b, 1, 0);
    a32_mov_r(b, 0, A_CTX);
    a32_ldr(b, A_IP, A_ABI, A32_ABI_FREE_VAL);
    a32_blx(b, A_IP);
    a32_pop(b, (1u << 3) | (1u << 15));

    /* 4. PBT_STUB_ABI_CALL: r2=pc_off, r3=op, ip=abi_off -> A_SP=r0, flags=cmp(r0,0) */
    out->ins[PBT_STUB_ABI_CALL] = b->count;
    a32_push(b, (1u << 3) | (1u << 14));
    a32_mov_r(b, 0, A_ST);
    a32_mov_r(b, 1, A_SP);
    a32_ldr_reg(b, A_IP, A_ABI, A_IP);
    a32_blx(b, A_IP);
    a32_mov_r(b, A_SP, 0);
    a32_cmp_i8(b, 0, 0);
    a32_pop(b, (1u << 3) | (1u << 15));

    /* 5. PBT_STUB_TO_BOOL: popped (r0, r1) with tag > 1 -> r0 = 0/1 or -1 (exc) */
    out->ins[PBT_STUB_TO_BOOL] = b->count;
    a32_subs_i8(b, 2, 1, 2); /* NULL(2) or UNDEF(3)? */
    a32_cmp_i8(b, 2, 1);
    uint32_t not_nu = a32_b(b, A32_HI);
    a32_mov_u32(b, 0, 0);
    a32_bx_cc(b, A32_AL, 14);
    a32_patch24(b, not_nu, b->count);
    a32_push(b, (1u << 3) | (1u << 14));
    a32_strd_post8(b, 0, A_SP); /* push back for abi->op_to_bool(st, sp) */
    a32_mov_r(b, 0, A_ST);
    a32_mov_r(b, 1, A_SP);
    a32_ldr(b, A_IP, A_ABI, A32_ABI_OP_TO_BOOL);
    a32_blx(b, A_IP);
    a32_sub_i8(b, A_SP, A_SP, 8);
    a32_pop(b, (1u << 3) | (1u << 15));

    /* 6. PBT_STUB_GET_FIELD_IC & 7. PBT_STUB_GET_FIELD2_IC: r2=pc_off, r3=slot -> Z=1 on exc */
    for (int is2 = 0; is2 < 2; ++is2) {
        out->ins[is2 ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC] = b->count;
        a32_ldrd(b, 0, A_SP, -8);      /* r0=obj, r1=tag */
        a32_cmn_i8(b, 1, 1);           /* tag == -1 (JS_TAG_OBJECT)? */
        uint32_t m1 = a32_b(b, A32_NE);
        a32_ldr(b, A_IP, A_BC, lay->bc_ic);
        a32_cmp_i8(b, A_IP, 0);
        uint32_t m2 = a32_b(b, A32_EQ);
        a32_push(b, (1u << 2) | (1u << 14)); /* save pc_off & lr (8B aligned) */
        a32_ldrh(b, 2, A_BC, lay->bc_ic_count);
        a32_cmp_r(b, 2, 3);
        uint32_t m3 = a32_b(b, A32_LS);
        a32_mov_u32(b, 2, lay->prop_ic_size);
        a32_mla(b, A_IP, 3, 2, A_IP);  /* ip = &aster_ic[slot] */
        a32_ldrb(b, 2, A_IP, lay->ic_flags);
        a32_cmp_i8(b, 2, 1);           /* flags == 1 (own data) */
        uint32_t m4 = a32_b(b, A32_NE);
        a32_ldr(b, 2, 0, lay->obj_shape);
        a32_ldr(b, 2, 2, lay->shape_id);
        a32_ldr(b, 3, A_IP, lay->ic_shape_id);
        a32_cmp_r(b, 2, 3);
        uint32_t m5 = a32_b(b, A32_NE);
        /* HIT! */
        a32_ldrh(b, 3, A_IP, lay->ic_idx);
        a32_ldr(b, 2, 0, lay->obj_prop);
        a32_add_r_lsl(b, 2, 2, 3, 3);
        a32_ldrd(b, 2, 2, 0);          /* r2=val.lo, r3=val.hi */
        a32_cmn_i8(b, 3, 9);
        a32_bl_abs(b, A32_HS, b->count, out->ins[PBT_STUB_DUP_23]);
        if (is2) {
            a32_strd_post8(b, 2, A_SP);
        } else {
            a32_strd(b, 2, A_SP, -8);
            a32_cmn_i8(b, 1, 9);
            a32_bl_abs(b, A32_HS, b->count, out->ins[PBT_STUB_FREE_01]);
        }
        a32_cmp_i8(b, A_SP, 0);        /* Z=0 (success) */
        a32_pop(b, (1u << 2) | (1u << 15));
        uint32_t miss_pop = b->count;
        a32_patch24(b, m3, miss_pop);
        a32_patch24(b, m4, miss_pop);
        a32_patch24(b, m5, miss_pop);
        a32_pop(b, (1u << 2) | (1u << 14));
        uint32_t miss = b->count;
        a32_patch24(b, m1, miss);
        a32_patch24(b, m2, miss);
        a32_mov_u32(b, 3, is2 ? OP_get_field2 : OP_get_field);
        a32_mov_u32(b, A_IP, A32_ABI_OP_FIELD);
        a32_b_abs(b, A32_AL, b->count, out->ins[PBT_STUB_ABI_CALL]);
    }

    /* 8. PBT_STUB_PUT_FIELD_IC: r2=pc_off, r3=slot -> Z=1 on exc */
    out->ins[PBT_STUB_PUT_FIELD_IC] = b->count;
    a32_ldrd(b, 0, A_SP, -16);         /* r0=obj, r1=tag */
    a32_cmn_i8(b, 1, 1);
    uint32_t pm1 = a32_b(b, A32_NE);
    a32_ldr(b, A_IP, A_BC, lay->bc_ic);
    a32_cmp_i8(b, A_IP, 0);
    uint32_t pm2 = a32_b(b, A32_EQ);
    a32_push(b, (1u << 2) | (1u << 14));
    a32_ldrh(b, 2, A_BC, lay->bc_ic_count);
    a32_cmp_r(b, 2, 3);
    uint32_t pm3 = a32_b(b, A32_LS);
    a32_mov_u32(b, 2, lay->prop_ic_size);
    a32_mla(b, A_IP, 3, 2, A_IP);
    a32_ldrb(b, 2, A_IP, lay->ic_flags);
    a32_cmp_i8(b, 2, 3);               /* flags == 3 (own writable data) */
    uint32_t pm4 = a32_b(b, A32_NE);
    a32_ldr(b, 2, 0, lay->obj_shape);
    a32_ldr(b, 2, 2, lay->shape_id);
    a32_ldr(b, 3, A_IP, lay->ic_shape_id);
    a32_cmp_r(b, 2, 3);
    uint32_t pm5 = a32_b(b, A32_NE);
    /* HIT! */
    a32_ldrh(b, 3, A_IP, lay->ic_idx);
    a32_ldr(b, 2, 0, lay->obj_prop);
    a32_add_r_lsl(b, A_IP, 2, 3, 3);   /* ip = &prop[idx] */
    a32_push(b, (1u << 0) | (1u << 1)); /* save obj (8B aligned) */
    a32_ldrd(b, 0, A_IP, 0);           /* old val */
    a32_ldrd(b, 2, A_SP, -8);          /* new val */
    a32_strd(b, 2, A_IP, 0);
    a32_sub_i8(b, A_SP, A_SP, 16);
    a32_cmn_i8(b, 1, 9);
    a32_bl_abs(b, A32_HS, b->count, out->ins[PBT_STUB_FREE_01]);
    a32_pop(b, (1u << 0) | (1u << 1));
    a32_cmn_i8(b, 1, 9);
    a32_bl_abs(b, A32_HS, b->count, out->ins[PBT_STUB_FREE_01]);
    a32_cmp_i8(b, A_SP, 0);            /* Z=0 (success) */
    a32_pop(b, (1u << 2) | (1u << 15));
    uint32_t pmiss_pop = b->count;
    a32_patch24(b, pm3, pmiss_pop);
    a32_patch24(b, pm4, pmiss_pop);
    a32_patch24(b, pm5, pmiss_pop);
    a32_pop(b, (1u << 2) | (1u << 14));
    uint32_t pmiss = b->count;
    a32_patch24(b, pm1, pmiss);
    a32_patch24(b, pm2, pmiss);
    a32_mov_u32(b, 3, OP_put_field);
    a32_mov_u32(b, A_IP, A32_ABI_OP_FIELD);
    a32_b_abs(b, A32_AL, b->count, out->ins[PBT_STUB_ABI_CALL]);

    return !b->oom && !b->failed;
}

static void emit32_osr_bailout(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t pc_off)
{
    a32_ldr(b, 0, A_BC, lay->bc_buf);
    a32_mov_u32(b, 1, pc_off);
    a32_add_r(b, 0, 0, 1);
    a32_str(b, 0, A_ST, lay->st_bailout_pc);
    a32_str(b, A_SP, A_ST, lay->st_sp);
    a32_mov_u32(b, 0, 2);
    a32_str(b, 0, A_ST, lay->st_status);
    uint32_t br = a32_b(b, A32_AL);
    pbt_nb_add_fixup(b, br, UINT32_MAX, 0, 2);
}

static void emit32_interrupt_check(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t cur_pc_off, uint32_t op_size)
{
    a32_ldr(b, 0, A_CTX, lay->ctx_interrupt_counter);
    a32_subs_i8(b, 0, 0, 1);
    a32_str(b, 0, A_CTX, lay->ctx_interrupt_counter);
    uint32_t ok = a32_b(b, A32_GT);
    a32_ldr(b, 0, A_BC, lay->bc_buf);
    a32_mov_u32(b, 1, cur_pc_off + op_size);
    a32_add_r(b, 0, 0, 1);
    a32_ldr(b, 1, A_ST, lay->st_sf);
    a32_str(b, 0, 1, lay->sf_cur_pc);
    a32_str(b, A_SP, A_ST, lay->st_sp);
    a32_mov_r(b, 0, A_CTX);
    a32_ldr(b, A_IP, A_ABI, A32_ABI_POLL_INTERRUPTS);
    a32_blx(b, A_IP);
    a32_cmp_i8(b, 0, 0);
    uint32_t exc = a32_b(b, A32_NE);
    pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
    a32_patch24(b, ok, b->count);
}

static void emit32_get_slot(PbtNatvBuf *b, const A32Ctx *cx, int base, uint32_t idx)
{
    emit32_load_slot(b, base, idx, 0, 1);
    emit32_dup_val(b, cx, 0, 1);
    emit32_push_val(b, 0, 1);
}

static void emit32_put_slot(PbtNatvBuf *b, const A32Ctx *cx, int base, uint32_t idx)
{
    emit32_load_slot(b, base, idx, 0, 1); /* old */
    emit32_pop_val(b, 2, 3);              /* new */
    emit32_store_slot(b, base, idx, 2, 3);
    emit32_free_val(b, cx, 0, 1);
}

static void emit32_set_slot(PbtNatvBuf *b, const A32Ctx *cx, int base, uint32_t idx)
{
    a32_ldrd(b, 2, A_SP, -8);
    emit32_dup_val(b, cx, 2, 3);
    emit32_load_slot(b, base, idx, 0, 1);
    emit32_store_slot(b, base, idx, 2, 3);
    emit32_free_val(b, cx, 0, 1);
}

static void emit32_load_var_ref_ptr(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t idx, int r_pv)
{
    a32_ldr(b, r_pv, A_ST, lay->st_var_refs);
    uint32_t off = idx * 4u;
    if (off <= 4095u) {
        a32_ldr(b, r_pv, r_pv, (int)off);
    } else if (r_pv == A_IP) {
        b->failed = true;
        return;
    } else {
        a32_mov_u32(b, A_IP, off);
        a32_add_r(b, r_pv, r_pv, A_IP);
        a32_ldr(b, r_pv, r_pv, 0);
    }
    a32_ldr(b, r_pv, r_pv, lay->var_ref_pvalue);
}

static bool arm32_emit_func(PbtNatvBuf *b, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                            const PbtNatvStubs *stubs, uint32_t func_base_ins)
{
    if (lay->ptr_size != 4 || lay->jsvalue_size != 8 || lay->jsvalue_tag_off != 4)
        return false;
    A32Ctx cx = { .stubs = stubs, .func_base = func_base_ins };

    /* ---- Prologue: push 10 registers (40B = 8-byte AAPCS stack alignment!) ---- */
    a32_push(b, (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) |
                (1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 14));

    a32_mov_r(b, A_ST, 0);
    a32_ldr(b, A_CTX,   A_ST, lay->st_ctx);
    a32_ldr(b, 1,       A_ST, lay->st_sf);
    a32_ldr(b, A_SP,    A_ST, lay->st_sp);
    a32_ldr(b, A_BC,    A_ST, lay->st_b);
    a32_ldr(b, A_ABI,   A_ST, lay->st_abi);
    a32_ldr(b, A_VAR,   1,    lay->sf_var_buf);
    a32_ldr(b, A_ARG,   1,    lay->sf_arg_buf);
    a32_ldr(b, A_CPOOL, A_BC, lay->bc_cpool);

    const uint8_t *buf = fn->bc_buf;
    uint32_t bc_len = fn->bc_len;
    uint32_t pos = 0;
    uint32_t ic_slot = 0;

    while (pos < bc_len && !b->oom && !b->failed) {
        b->bc_to_ins[pos] = b->count;
        uint8_t op = buf[pos];
        int sz = pbt_qjs_opcode_size(op);
        if (sz <= 0 || pos + (uint32_t)sz > bc_len) {
            b->failed = true;
            return false;
        }
        const uint8_t *pc = buf + pos + 1;

        switch (op) {
        case OP_nop:
            break;

        /* ---- Constants ---- */
        case OP_push_minus1:
        case OP_push_0: case OP_push_1: case OP_push_2: case OP_push_3:
        case OP_push_4: case OP_push_5: case OP_push_6: case OP_push_7:
            a32_mov_u32(b, 0, (uint32_t)((int32_t)op - (int32_t)OP_push_0));
            a32_mov_u32(b, 1, JS_TAG_INT);
            emit32_push_val(b, 0, 1);
            break;
        case OP_push_i8:
            a32_mov_u32(b, 0, (uint32_t)(int32_t)(int8_t)pc[0]);
            a32_mov_u32(b, 1, JS_TAG_INT);
            emit32_push_val(b, 0, 1);
            break;
        case OP_push_i16:
            a32_mov_u32(b, 0, (uint32_t)(int32_t)rd_i16(pc));
            a32_mov_u32(b, 1, JS_TAG_INT);
            emit32_push_val(b, 0, 1);
            break;
        case OP_push_i32:
            a32_mov_u32(b, 0, rd_u32(pc));
            a32_mov_u32(b, 1, JS_TAG_INT);
            emit32_push_val(b, 0, 1);
            break;
        case OP_undefined:
            a32_mov_u32(b, 0, 0);
            a32_mov_u32(b, 1, JS_TAG_UNDEFINED);
            emit32_push_val(b, 0, 1);
            break;
        case OP_null:
            a32_mov_u32(b, 0, 0);
            a32_mov_u32(b, 1, JS_TAG_NULL);
            emit32_push_val(b, 0, 1);
            break;
        case OP_push_false:
            a32_mov_u32(b, 0, 0);
            a32_mov_u32(b, 1, JS_TAG_BOOL);
            emit32_push_val(b, 0, 1);
            break;
        case OP_push_true:
            a32_mov_u32(b, 0, 1);
            a32_mov_u32(b, 1, JS_TAG_BOOL);
            emit32_push_val(b, 0, 1);
            break;
        case OP_push_const8:
        case OP_push_const: {
            uint32_t idx = (op == OP_push_const8) ? pc[0] : rd_u32(pc);
            emit32_load_slot(b, A_CPOOL, idx, 0, 1);
            emit32_dup_val(b, &cx, 0, 1);
            emit32_push_val(b, 0, 1);
            break;
        }

        /* ---- Stack Manipulation (LDRD/STRD + Shared Stubs) ---- */
        case OP_drop:
            emit32_pop_val(b, 0, 1);
            emit32_free_val(b, &cx, 0, 1);
            break;
        case OP_nip:
            a32_ldrd(b, 0, A_SP, -16);
            a32_ldrd(b, 2, A_SP, -8);
            a32_strd(b, 2, A_SP, -16);
            a32_sub_i8(b, A_SP, A_SP, 8);
            emit32_free_val(b, &cx, 0, 1);
            break;
        case OP_nip1:
            a32_ldrd(b, 0, A_SP, -24);
            a32_ldrd(b, 2, A_SP, -16);
            a32_strd(b, 2, A_SP, -24);
            a32_ldrd(b, 2, A_SP, -8);
            a32_strd(b, 2, A_SP, -16);
            a32_sub_i8(b, A_SP, A_SP, 8);
            emit32_free_val(b, &cx, 0, 1);
            break;
        case OP_dup:
            a32_ldrd(b, 0, A_SP, -8);
            emit32_dup_val(b, &cx, 0, 1);
            emit32_push_val(b, 0, 1);
            break;
        case OP_dup1:
            a32_ldrd(b, 0, A_SP, -8);
            a32_strd(b, 0, A_SP, 0);
            a32_ldrd(b, 0, A_SP, -16);
            emit32_dup_val(b, &cx, 0, 1);
            a32_strd(b, 0, A_SP, -8);
            a32_add_i8(b, A_SP, A_SP, 8);
            break;
        case OP_dup2:
            a32_ldrd(b, 0, A_SP, -16);
            emit32_dup_val(b, &cx, 0, 1);
            a32_strd(b, 0, A_SP, 0);
            a32_ldrd(b, 0, A_SP, -8);
            emit32_dup_val(b, &cx, 0, 1);
            a32_strd(b, 0, A_SP, 8);
            a32_add_i8(b, A_SP, A_SP, 16);
            break;
        case OP_swap:
            a32_ldrd(b, 0, A_SP, -16);
            a32_ldrd(b, 2, A_SP, -8);
            a32_strd(b, 2, A_SP, -16);
            a32_strd(b, 0, A_SP, -8);
            break;
        case OP_insert2:
            a32_ldrd(b, 0, A_SP, -8);
            a32_ldrd(b, 2, A_SP, -16);
            a32_strd(b, 0, A_SP, 0);
            a32_strd(b, 2, A_SP, -8);
            emit32_dup_val(b, &cx, 0, 1);
            a32_strd(b, 0, A_SP, -16);
            a32_add_i8(b, A_SP, A_SP, 8);
            break;
        case OP_insert3:
            a32_ldrd(b, 0, A_SP, -8);
            a32_strd(b, 0, A_SP, 0);
            a32_ldrd(b, 2, A_SP, -16);
            a32_strd(b, 2, A_SP, -8);
            a32_ldrd(b, 2, A_SP, -24);
            a32_strd(b, 2, A_SP, -16);
            emit32_dup_val(b, &cx, 0, 1);
            a32_strd(b, 0, A_SP, -24);
            a32_add_i8(b, A_SP, A_SP, 8);
            break;
        case OP_perm3:
            a32_ldrd(b, 0, A_SP, -24);
            a32_ldrd(b, 2, A_SP, -16);
            a32_strd(b, 2, A_SP, -24);
            a32_strd(b, 0, A_SP, -16);
            break;
        case OP_rot3l:
            a32_ldrd(b, 0, A_SP, -24);
            a32_ldrd(b, 2, A_SP, -16);
            a32_strd(b, 2, A_SP, -24);
            a32_ldrd(b, 2, A_SP, -8);
            a32_strd(b, 2, A_SP, -16);
            a32_strd(b, 0, A_SP, -8);
            break;
        case OP_rot3r:
            a32_ldrd(b, 0, A_SP, -8);
            a32_ldrd(b, 2, A_SP, -16);
            a32_strd(b, 2, A_SP, -8);
            a32_ldrd(b, 2, A_SP, -24);
            a32_strd(b, 2, A_SP, -16);
            a32_strd(b, 0, A_SP, -24);
            break;

        /* ---- Locals, Args & Closure VarRefs ---- */
        case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
            emit32_get_slot(b, &cx, A_VAR, (uint32_t)(op - OP_get_loc0));
            break;
        case OP_get_loc8:
            emit32_get_slot(b, &cx, A_VAR, pc[0]);
            break;
        case OP_get_loc:
            emit32_get_slot(b, &cx, A_VAR, rd_u16(pc));
            break;
        case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
            emit32_put_slot(b, &cx, A_VAR, (uint32_t)(op - OP_put_loc0));
            break;
        case OP_put_loc8:
            emit32_put_slot(b, &cx, A_VAR, pc[0]);
            break;
        case OP_put_loc:
            emit32_put_slot(b, &cx, A_VAR, rd_u16(pc));
            break;
        case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
            emit32_set_slot(b, &cx, A_VAR, (uint32_t)(op - OP_set_loc0));
            break;
        case OP_set_loc8:
            emit32_set_slot(b, &cx, A_VAR, pc[0]);
            break;
        case OP_set_loc:
            emit32_set_slot(b, &cx, A_VAR, rd_u16(pc));
            break;

        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
            emit32_get_slot(b, &cx, A_ARG, (uint32_t)(op - OP_get_arg0));
            break;
        case OP_get_arg:
            emit32_get_slot(b, &cx, A_ARG, rd_u16(pc));
            break;
        case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3:
            emit32_put_slot(b, &cx, A_ARG, (uint32_t)(op - OP_put_arg0));
            break;
        case OP_put_arg:
            emit32_put_slot(b, &cx, A_ARG, rd_u16(pc));
            break;
        case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3:
            emit32_set_slot(b, &cx, A_ARG, (uint32_t)(op - OP_set_arg0));
            break;
        case OP_set_arg:
            emit32_set_slot(b, &cx, A_ARG, rd_u16(pc));
            break;

        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
        case OP_get_var_ref: {
            uint32_t idx = (op == OP_get_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_get_var_ref0);
            emit32_load_var_ref_ptr(b, lay, idx, 2);
            a32_ldrd(b, 0, 2, 0);
            emit32_dup_val(b, &cx, 0, 1);
            emit32_push_val(b, 0, 1);
            break;
        }
        case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3:
        case OP_put_var_ref: {
            uint32_t idx = (op == OP_put_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_put_var_ref0);
            emit32_load_var_ref_ptr(b, lay, idx, A_IP);
            a32_ldrd(b, 0, A_IP, 0);
            emit32_pop_val(b, 2, 3);
            a32_strd(b, 2, A_IP, 0);
            emit32_free_val(b, &cx, 0, 1);
            break;
        }
        case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3:
        case OP_set_var_ref: {
            uint32_t idx = (op == OP_set_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_set_var_ref0);
            a32_ldrd(b, 2, A_SP, -8);
            emit32_dup_val(b, &cx, 2, 3);
            emit32_load_var_ref_ptr(b, lay, idx, A_IP);
            a32_ldrd(b, 0, A_IP, 0);
            a32_strd(b, 2, A_IP, 0);
            emit32_free_val(b, &cx, 0, 1);
            break;
        }
        case OP_set_loc_uninitialized: {
            uint32_t idx = rd_u16(pc);
            emit32_load_slot(b, A_VAR, idx, 0, 1);
            a32_mov_u32(b, 2, 0);
            a32_mov_u32(b, 3, JS_TAG_UNINITIALIZED);
            emit32_store_slot(b, A_VAR, idx, 2, 3);
            emit32_free_val(b, &cx, 0, 1);
            break;
        }
        case OP_get_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit32_load_slot(b, A_VAR, idx, 0, 1);
            a32_cmp_i8(b, 1, JS_TAG_UNINITIALIZED);
            uint32_t ok = a32_b(b, A32_NE);
            a32_mov_r(b, 0, A_ST);
            a32_mov_r(b, 1, A_SP);
            a32_mov_u32(b, 2, pos);
            a32_ldr(b, A_IP, A_ABI, A32_ABI_OP_TDZ_ERROR);
            a32_blx(b, A_IP);
            uint32_t exc = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            a32_patch24(b, ok, b->count);
            emit32_dup_val(b, &cx, 0, 1);
            emit32_push_val(b, 0, 1);
            break;
        }
        case OP_put_loc_check:
        case OP_set_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit32_load_slot(b, A_VAR, idx, 0, 1);
            a32_cmp_i8(b, 1, JS_TAG_UNINITIALIZED);
            uint32_t ok = a32_b(b, A32_NE);
            a32_mov_r(b, 0, A_ST);
            a32_mov_r(b, 1, A_SP);
            a32_mov_u32(b, 2, pos);
            a32_ldr(b, A_IP, A_ABI, A32_ABI_OP_TDZ_ERROR);
            a32_blx(b, A_IP);
            uint32_t exc = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            a32_patch24(b, ok, b->count);
            if (op == OP_put_loc_check) {
                emit32_pop_val(b, 2, 3);
            } else {
                a32_ldrd(b, 2, A_SP, -8);
                emit32_dup_val(b, &cx, 2, 3);
            }
            emit32_store_slot(b, A_VAR, idx, 2, 3);
            emit32_free_val(b, &cx, 0, 1);
            break;
        }
        case OP_get_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit32_load_var_ref_ptr(b, lay, idx, 2);
            a32_ldrd(b, 0, 2, 0);
            a32_cmp_i8(b, 1, JS_TAG_UNINITIALIZED);
            uint32_t ok = a32_b(b, A32_NE);
            a32_mov_r(b, 0, A_ST);
            a32_mov_r(b, 1, A_SP);
            a32_mov_u32(b, 2, pos);
            a32_ldr(b, A_IP, A_ABI, A32_ABI_OP_TDZ_ERROR);
            a32_blx(b, A_IP);
            uint32_t exc = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            a32_patch24(b, ok, b->count);
            emit32_dup_val(b, &cx, 0, 1);
            emit32_push_val(b, 0, 1);
            break;
        }
        case OP_put_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit32_load_var_ref_ptr(b, lay, idx, A_IP);
            a32_ldrd(b, 0, A_IP, 0);
            a32_cmp_i8(b, 1, JS_TAG_UNINITIALIZED);
            uint32_t ok = a32_b(b, A32_NE);
            a32_mov_r(b, 0, A_ST);
            a32_mov_r(b, 1, A_SP);
            a32_mov_u32(b, 2, pos);
            a32_ldr(b, A_IP, A_ABI, A32_ABI_OP_TDZ_ERROR);
            a32_blx(b, A_IP);
            uint32_t exc = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            a32_patch24(b, ok, b->count);
            emit32_pop_val(b, 2, 3);
            a32_strd(b, 2, A_IP, 0);
            emit32_free_val(b, &cx, 0, 1);
            break;
        }

        /* ---- Branches & Control Flow ---- */
        case OP_goto8:
        case OP_goto16:
        case OP_goto: {
            int32_t diff = (op == OP_goto8) ? (int8_t)pc[0] : (op == OP_goto16) ? rd_i16(pc) : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos)
                emit32_interrupt_check(b, lay, pos, (uint32_t)sz);
            uint32_t br = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, br, (uint32_t)target, 0, 0);
            break;
        }
        case OP_if_false8: case OP_if_false:
        case OP_if_true8:  case OP_if_true: {
            bool is_true = (op == OP_if_true8 || op == OP_if_true);
            int32_t diff = (op == OP_if_false8 || op == OP_if_true8) ? (int8_t)pc[0] : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos)
                emit32_interrupt_check(b, lay, pos, (uint32_t)sz);
            emit32_pop_val(b, 0, 1);
            a32_cmp_i8(b, 1, 1);     /* INT(0) or BOOL(1)? */
            uint32_t slow = a32_b(b, A32_HI);
            a32_cmp_i8(b, 0, 0);
            uint32_t br_ib = a32_b(b, is_true ? A32_NE : A32_EQ);
            pbt_nb_add_fixup(b, br_ib, (uint32_t)target, 0, 0);
            uint32_t done = a32_b(b, A32_AL);

            a32_patch24(b, slow, b->count);
            a32_bl_stub(b, &cx, A32_AL, PBT_STUB_TO_BOOL);
            a32_cmp_i8(b, 0, 0);
            uint32_t exc = a32_b(b, A32_LT);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            uint32_t br_slow = a32_b(b, is_true ? A32_NE : A32_EQ);
            pbt_nb_add_fixup(b, br_slow, (uint32_t)target, 0, 0);
            a32_patch24(b, done, b->count);
            break;
        }

        /* ---- Try / Catch Stack Marker ---- */
        case OP_catch: {
            int32_t diff = rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            a32_mov_u32(b, 0, (uint32_t)target);
            a32_mov_u32(b, 1, JS_TAG_CATCH_OFFSET);
            emit32_push_val(b, 0, 1);
            break;
        }
        case OP_nip_catch: {
            emit32_pop_val(b, 2, 3);
            a32_push(b, (1u << 2) | (1u << 3)); /* 8-byte aligned save of top */
            uint32_t loop = b->count;
            emit32_pop_val(b, 0, 1);
            a32_cmp_i8(b, 1, JS_TAG_CATCH_OFFSET);
            uint32_t found = a32_b(b, A32_EQ);
            emit32_free_val(b, &cx, 0, 1);
            uint32_t back = a32_b(b, A32_AL);
            a32_patch24(b, back, loop);
            a32_patch24(b, found, b->count);
            a32_pop(b, (1u << 2) | (1u << 3));
            emit32_push_val(b, 2, 3);
            break;
        }

        /* ---- Returns ---- */
        case OP_return: {
            emit32_pop_val(b, 0, 1);
            a32_str(b, 0, A_ST, lay->st_ret_val);
            a32_str(b, 1, A_ST, lay->st_ret_val + 4);
            a32_str(b, A_SP, A_ST, lay->st_sp);
            a32_mov_u32(b, 0, 0);
            a32_str(b, 0, A_ST, lay->st_status);
            uint32_t br = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, br, UINT32_MAX, 0, 2);
            break;
        }
        case OP_return_undef: {
            a32_mov_u32(b, 0, 0);
            a32_mov_u32(b, 1, JS_TAG_UNDEFINED);
            a32_str(b, 0, A_ST, lay->st_ret_val);
            a32_str(b, 1, A_ST, lay->st_ret_val + 4);
            a32_str(b, A_SP, A_ST, lay->st_sp);
            a32_str(b, 0, A_ST, lay->st_status);
            uint32_t br = a32_b(b, A32_AL);
            pbt_nb_add_fixup(b, br, UINT32_MAX, 0, 2);
            break;
        }

        /* ---- Int32 Fast Arithmetic & Bitwise ---- */
        case OP_add:
        case OP_sub: {
            a32_ldr(b, 1, A_SP, -12); /* tag1 */
            a32_ldr(b, 3, A_SP, -4);  /* tag2 */
            a32_orrs_r(b, A_IP, 1, 3);
            uint32_t slow1 = a32_b(b, A32_NE);
            a32_ldr(b, 0, A_SP, -16);
            a32_ldr(b, 2, A_SP, -8);
            if (op == OP_add) a32_adds_r(b, 0, 0, 2);
            else              a32_subs_r(b, 0, 0, 2);
            uint32_t slow2 = a32_b(b, A32_VS);
            a32_str(b, 0, A_SP, -16);
            a32_str(b, A_IP, A_SP, -12); /* A_IP == 0 == JS_TAG_INT */
            a32_sub_i8(b, A_SP, A_SP, 8);
            uint32_t done = a32_b(b, A32_AL);
            uint32_t slow = b->count;
            a32_patch24(b, slow1, slow);
            a32_patch24(b, slow2, slow);
            emit32_abi_call4(b, &cx, A32_ABI_OP_BINOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_mul: {
            a32_ldrd(b, 0, A_SP, -16);
            a32_ldrd(b, 2, A_SP, -8);
            a32_orrs_r(b, A_IP, 1, 3);
            uint32_t slow1 = a32_b(b, A32_NE);
            a32_smull(b, 1, 3, 0, 2);  /* r1=lo, r3=hi */
            a32_cmp_r_asr31(b, 3, 1);  /* hi == (lo >> 31)? */
            uint32_t slow2 = a32_b(b, A32_NE);
            a32_cmp_i8(b, 1, 0);
            uint32_t nz = a32_b(b, A32_NE);
            a32_orrs_r(b, 3, 0, 2);    /* negative zero check */
            uint32_t slow3 = a32_b(b, A32_MI);
            a32_patch24(b, nz, b->count);
            a32_str(b, 1, A_SP, -16);
            a32_str(b, A_IP, A_SP, -12);
            a32_sub_i8(b, A_SP, A_SP, 8);
            uint32_t done = a32_b(b, A32_AL);
            uint32_t slow = b->count;
            a32_patch24(b, slow1, slow);
            a32_patch24(b, slow2, slow);
            a32_patch24(b, slow3, slow);
            emit32_abi_call4(b, &cx, A32_ABI_OP_BINOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_and: case OP_or: case OP_xor:
        case OP_shl: case OP_sar: {
            a32_ldrd(b, 0, A_SP, -16);
            a32_ldrd(b, 2, A_SP, -8);
            a32_orrs_r(b, A_IP, 1, 3);
            uint32_t slow1 = a32_b(b, A32_NE);
            if      (op == OP_and) a32_and_r(b, 0, 0, 2);
            else if (op == OP_or)  a32_orr_r(b, 0, 0, 2);
            else if (op == OP_xor) a32_eor_r(b, 0, 0, 2);
            else {
                /* ARM32 shift by reg uses bits [7:0]; JS masks shift count to & 31! */
                a32_and_i8(b, 2, 2, 31);
                if (op == OP_shl) a32_lsl_r(b, 0, 0, 2);
                else              a32_asr_r(b, 0, 0, 2);
            }
            a32_str(b, 0, A_SP, -16);
            a32_str(b, A_IP, A_SP, -12);
            a32_sub_i8(b, A_SP, A_SP, 8);
            uint32_t done = a32_b(b, A32_AL);
            a32_patch24(b, slow1, b->count);
            emit32_abi_call4(b, &cx, A32_ABI_OP_BINOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_shr: {
            a32_ldrd(b, 0, A_SP, -16);
            a32_ldrd(b, 2, A_SP, -8);
            a32_orrs_r(b, A_IP, 1, 3);
            uint32_t slow1 = a32_b(b, A32_NE);
            a32_and_i8(b, 2, 2, 31);
            a32_lsr_r(b, 0, 0, 2);
            a32_cmp_i8(b, 0, 0);
            uint32_t slow2 = a32_b(b, A32_LT);
            a32_str(b, 0, A_SP, -16);
            a32_str(b, A_IP, A_SP, -12);
            a32_sub_i8(b, A_SP, A_SP, 8);
            uint32_t done = a32_b(b, A32_AL);
            uint32_t slow = b->count;
            a32_patch24(b, slow1, slow);
            a32_patch24(b, slow2, slow);
            emit32_abi_call4(b, &cx, A32_ABI_OP_BINOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_div: case OP_mod: case OP_pow:
        case OP_in: case OP_instanceof:
            emit32_abi_call4(b, &cx, A32_ABI_OP_BINOP, pos, op);
            break;

        /* ---- Comparisons ---- */
        case OP_lt: case OP_lte: case OP_gt: case OP_gte:
        case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq: {
            a32_ldrd(b, 0, A_SP, -16);
            a32_ldrd(b, 2, A_SP, -8);
            a32_orrs_r(b, A_IP, 1, 3);
            uint32_t slow1 = a32_b(b, A32_NE);
            a32_cmp_r(b, 0, 2);
            int cc = (op == OP_lt) ? A32_LT : (op == OP_lte) ? A32_LE :
                     (op == OP_gt) ? A32_GT : (op == OP_gte) ? A32_GE :
                     (op == OP_eq || op == OP_strict_eq) ? A32_EQ : A32_NE;
            a32_mov_u32(b, 0, 0);
            a32_mov_cc_i8(b, cc, 0, 1);
            a32_mov_u32(b, 1, JS_TAG_BOOL);
            a32_strd(b, 0, A_SP, -16);
            a32_sub_i8(b, A_SP, A_SP, 8);
            uint32_t done = a32_b(b, A32_AL);
            a32_patch24(b, slow1, b->count);
            emit32_abi_call4(b, &cx, A32_ABI_OP_BINOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }

        /* ---- Unary & Local Arith ---- */
        case OP_inc:
        case OP_dec: {
            a32_ldrd(b, 0, A_SP, -8);
            a32_cmp_i8(b, 1, 0);
            uint32_t slow1 = a32_b(b, A32_NE);
            if (op == OP_inc) a32_adds_i8(b, 0, 0, 1);
            else              a32_subs_i8(b, 0, 0, 1);
            uint32_t slow2 = a32_b(b, A32_VS);
            a32_str(b, 0, A_SP, -8);
            uint32_t done = a32_b(b, A32_AL);
            uint32_t slow = b->count;
            a32_patch24(b, slow1, slow);
            a32_patch24(b, slow2, slow);
            emit32_abi_call4(b, &cx, A32_ABI_OP_UNOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_not: {
            a32_ldrd(b, 0, A_SP, -8);
            a32_cmp_i8(b, 1, 0);
            uint32_t slow1 = a32_b(b, A32_NE);
            a32_mvn_r(b, 0, 0);
            a32_str(b, 0, A_SP, -8);
            uint32_t done = a32_b(b, A32_AL);
            a32_patch24(b, slow1, b->count);
            emit32_abi_call4(b, &cx, A32_ABI_OP_UNOP, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_neg: case OP_plus: case OP_post_inc: case OP_post_dec:
        case OP_lnot: case OP_typeof: case OP_typeof_is_undefined: case OP_typeof_is_function:
            emit32_abi_call4(b, &cx, A32_ABI_OP_UNOP, pos, op);
            break;

        case OP_inc_loc:
        case OP_dec_loc: {
            uint32_t idx = pc[0];
            emit32_load_slot(b, A_VAR, idx, 0, 1);
            a32_cmp_i8(b, 1, 0);
            uint32_t slow1 = a32_b(b, A32_NE);
            if (op == OP_inc_loc) a32_adds_i8(b, 0, 0, 1);
            else                  a32_subs_i8(b, 0, 0, 1);
            uint32_t slow2 = a32_b(b, A32_VS);
            emit32_store_slot(b, A_VAR, idx, 0, 1);
            uint32_t done = a32_b(b, A32_AL);
            uint32_t slow = b->count;
            a32_patch24(b, slow1, slow);
            a32_patch24(b, slow2, slow);
            emit32_abi_call4(b, &cx, A32_ABI_OP_LOC_ARITH, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }
        case OP_add_loc: {
            uint32_t idx = pc[0];
            emit32_load_slot(b, A_VAR, idx, 0, 1);
            a32_ldrd(b, 2, A_SP, -8);
            a32_orrs_r(b, A_IP, 1, 3);
            uint32_t slow1 = a32_b(b, A32_NE);
            a32_adds_r(b, 0, 0, 2);
            uint32_t slow2 = a32_b(b, A32_VS);
            emit32_store_slot(b, A_VAR, idx, 0, 1);
            a32_sub_i8(b, A_SP, A_SP, 8);
            uint32_t done = a32_b(b, A32_AL);
            uint32_t slow = b->count;
            a32_patch24(b, slow1, slow);
            a32_patch24(b, slow2, slow);
            emit32_abi_call4(b, &cx, A32_ABI_OP_LOC_ARITH, pos, op);
            a32_patch24(b, done, b->count);
            break;
        }

        case OP_is_undefined:
        case OP_is_null:
        case OP_is_undefined_or_null: {
            a32_ldrd(b, 0, A_SP, -8);
            a32_mov_u32(b, 2, 0);
            if (op == OP_is_undefined) {
                a32_cmp_i8(b, 1, JS_TAG_UNDEFINED);
                a32_mov_cc_i8(b, A32_EQ, 2, 1);
            } else if (op == OP_is_null) {
                a32_cmp_i8(b, 1, JS_TAG_NULL);
                a32_mov_cc_i8(b, A32_EQ, 2, 1);
            } else {
                a32_subs_i8(b, 3, 1, JS_TAG_NULL);
                a32_cmp_i8(b, 3, 1);
                a32_mov_cc_i8(b, A32_LS, 2, 1);
            }
            a32_mov_u32(b, 3, JS_TAG_BOOL);
            a32_strd(b, 2, A_SP, -8);
            emit32_free_val(b, &cx, 0, 1);
            break;
        }

        /* ---- Property Access via Compact Shared JSPropIC Stub (4 ins vs 45 ins!) ---- */
        case OP_get_field:
        case OP_get_field2: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                a32_mov_u32(b, 2, pos);
                a32_mov_u32(b, 3, my_slot);
                a32_bl_stub(b, &cx, A32_AL, (op == OP_get_field2) ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC);
                uint32_t exc = a32_b(b, A32_EQ);
                pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            } else {
                emit32_abi_call4(b, &cx, A32_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_put_field: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                a32_mov_u32(b, 2, pos);
                a32_mov_u32(b, 3, my_slot);
                a32_bl_stub(b, &cx, A32_AL, PBT_STUB_PUT_FIELD_IC);
                uint32_t exc = a32_b(b, A32_EQ);
                pbt_nb_add_fixup(b, exc, UINT32_MAX, 0, 1);
            } else {
                emit32_abi_call4(b, &cx, A32_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_define_field: {
            uint32_t atom = rd_u32(pc);
            if (!(atom & 0x80000000u) && ic_slot < 1023u) ic_slot++;
            emit32_abi_call4(b, &cx, A32_ABI_OP_FIELD, pos, op);
            break;
        }

        /* ---- Array & Length Helpers ---- */
        case OP_get_length:
        case OP_get_array_el:
        case OP_get_array_el2:
        case OP_put_array_el:
        case OP_define_array_el:
            emit32_abi_call4(b, &cx, A32_ABI_OP_ARRAY, pos, op);
            break;

        /* ---- Function Calls ---- */
        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
        case OP_call: case OP_call_method: case OP_call_constructor: case OP_apply:
            emit32_abi_call4(b, &cx, A32_ABI_OP_CALL, pos, op);
            break;

        /* ---- Object / Closure / Global Var / Misc Helpers ---- */
        case OP_object:
        case OP_array_from:
        case OP_fclosure: case OP_fclosure8:
        case OP_push_empty_string:
        case OP_push_atom_value:
        case OP_push_this:
        case OP_get_var: case OP_get_var_undef:
        case OP_put_var: case OP_put_var_init:
        case OP_set_name: case OP_set_name_computed:
        case OP_set_proto:
        case OP_close_loc:
        case OP_delete:
        case OP_to_object: case OP_to_propkey:
        case OP_special_object:
        case OP_rest:
        case OP_throw: case OP_throw_error:
        case OP_check_ctor: case OP_check_ctor_return:
        case OP_push_bigint_i32:
            emit32_abi_call4(b, &cx, A32_ABI_OP_MISC, pos, op);
            break;

        /* ---- Any Remaining Rare Opcode: Instant OSR Bailout to QuickJS Interpreter ---- */
        default:
            emit32_osr_bailout(b, lay, pos);
            break;
        }

        pos += (uint32_t)sz;
    }

    if (b->oom || b->failed) return false;

    /* ---- Shared Exception Epilogue (epilogue_id == 1) ---- */
    uint32_t ep_exc = b->count;
    a32_mov_u32(b, 0, 1);
    a32_str(b, 0, A_ST, lay->st_status);

    /* ---- Shared Return / Exit Epilogue (epilogue_id == 2) ---- */
    uint32_t ep_ret = b->count;
    a32_pop(b, (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) |
               (1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 15));

    /* ---- Resolve All Branch Fixups ---- */
    for (uint32_t i = 0; i < b->fixup_count; ++i) {
        const PbtFixup *f = &b->fixups[i];
        uint32_t target_ins;
        if (f->epilogue_id == 1) target_ins = ep_exc;
        else if (f->epilogue_id == 2) target_ins = ep_ret;
        else {
            if (f->target_bc >= bc_len || b->bc_to_ins[f->target_bc] == UINT32_MAX) {
                b->failed = true;
                return false;
            }
            target_ins = b->bc_to_ins[f->target_bc];
        }
        a32_patch24(b, f->ins_idx, target_ins);
    }
    return !b->oom && !b->failed;
}

const PbtNatvBackend pbt_backend_arm32 = {
    .arch = PBT_ARCH_ARM32,
    .name = "arm32",
    .emit_stubs = arm32_emit_stubs,
    .emit_func = arm32_emit_func
};
