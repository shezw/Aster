/* Aster | PBT NATV ARM64 (AArch64) Zero-Relocation PIC Emitter | 2026-11-29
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
    A64_OP_COUNT
};

/* Pinned callee-saved registers (AAPCS64):
 * x19=st, x20=ctx, x21=sp, x22=var_buf, x23=arg_buf,
 * x24=abi, x25=b, x26=cpool, x27=var_refs, x28=sf */
enum {
    R_ST       = 19,
    R_CTX      = 20,
    R_SP       = 21,
    R_VAR      = 22,
    R_ARG      = 23,
    R_ABI      = 24,
    R_BC       = 25,
    R_CPOOL    = 26,
    R_VREFS    = 27,
    R_SF       = 28,
    R_FP       = 29,
    R_LR       = 30,
    R_SP_HW    = 31,
    R_ZR       = 31
};

enum {
    CC_EQ = 0, CC_NE = 1, CC_HS = 2, CC_LO = 3,
    CC_VS = 6, CC_VC = 7, CC_HI = 8, CC_LS = 9,
    CC_GE = 10, CC_LT = 11, CC_GT = 12, CC_LE = 13
};

enum {
    FIX_B26 = 1,
    FIX_B19 = 2
};

/* QuickJS ABI table slot byte offsets (64-bit pointers: 8 bytes each). */
enum {
    ABI_FREE_VAL        = 0 * 8,
    ABI_POLL_INTERRUPTS = 1 * 8,
    ABI_OP_TO_BOOL      = 2 * 8,
    ABI_OP_BINOP        = 3 * 8,
    ABI_OP_UNOP         = 4 * 8,
    ABI_OP_LOC_ARITH    = 5 * 8,
    ABI_OP_FIELD        = 6 * 8,
    ABI_OP_ARRAY        = 7 * 8,
    ABI_OP_CALL         = 8 * 8,
    ABI_OP_MISC         = 9 * 8,
    ABI_OP_TDZ_ERROR    = 10 * 8
};

static inline uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int16_t  rd_i16(const uint8_t *p) { return (int16_t)rd_u16(p); }
static inline uint32_t rd_u32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline int32_t  rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }

static inline void a64_emit(PbtNatvBuf *b, uint32_t ins) { pbt_nb_emit(b, ins); }

/* ---- AArch64 Core Encoders ---- */
static inline void a64_mov_x(PbtNatvBuf *b, int d, int m) { a64_emit(b, 0xAA0003E0u | ((uint32_t)m << 16) | (uint32_t)d); }
static inline void a64_mov_w(PbtNatvBuf *b, int d, int m) { a64_emit(b, 0x2A0003E0u | ((uint32_t)m << 16) | (uint32_t)d); }
static inline void a64_add_xi(PbtNatvBuf *b, int d, int n, uint32_t imm12)
{ a64_emit(b, 0x91000000u | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_sub_xi(PbtNatvBuf *b, int d, int n, uint32_t imm12)
{ a64_emit(b, 0xD1000000u | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_add_wi(PbtNatvBuf *b, int d, int n, uint32_t imm12)
{ a64_emit(b, 0x11000000u | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_subs_wi(PbtNatvBuf *b, int d, int n, uint32_t imm12)
{ a64_emit(b, 0x71000000u | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_adds_wi(PbtNatvBuf *b, int d, int n, uint32_t imm12)
{ a64_emit(b, 0x31000000u | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_add_x_uxtw(PbtNatvBuf *b, int d, int n, int wm, uint32_t sh)
{ a64_emit(b, 0x8B204000u | ((uint32_t)wm << 16) | ((sh & 7u) << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_add_x_reg(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x8B000000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }

static inline void a64_adds_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x2B000000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_subs_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x6B000000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_smull(PbtNatvBuf *b, int xd, int wn, int wm)
{ a64_emit(b, 0x9B207C00u | ((uint32_t)wm << 16) | ((uint32_t)wn << 5) | (uint32_t)xd); }
static inline void a64_sxtw(PbtNatvBuf *b, int xd, int wn)
{ a64_emit(b, 0x93407C00u | ((uint32_t)wn << 5) | (uint32_t)xd); }
static inline void a64_and_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x0A000000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_orr_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x2A000000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_eor_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x4A000000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_mvn_w(PbtNatvBuf *b, int d, int m)
{ a64_emit(b, 0x2A2003E0u | ((uint32_t)m << 16) | (uint32_t)d); }
static inline void a64_lslv_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x1AC02000u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_asrv_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x1AC02800u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_lsrv_w(PbtNatvBuf *b, int d, int n, int m)
{ a64_emit(b, 0x1AC02400u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_cmp_x(PbtNatvBuf *b, int n, int m)
{ a64_emit(b, 0xEB00001Fu | ((uint32_t)m << 16) | ((uint32_t)n << 5)); }
static inline void a64_cmp_w(PbtNatvBuf *b, int n, int m)
{ a64_emit(b, 0x6B00001Fu | ((uint32_t)m << 16) | ((uint32_t)n << 5)); }
static inline void a64_cmp_wi(PbtNatvBuf *b, int n, uint32_t imm12)
{ a64_emit(b, 0x7100001Fu | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5)); }
static inline void a64_cmn_wi(PbtNatvBuf *b, int n, uint32_t imm12)
{ a64_emit(b, 0x3100001Fu | ((imm12 & 0xfffu) << 10) | ((uint32_t)n << 5)); }
static inline void a64_cset_w(PbtNatvBuf *b, int d, int cc)
{ a64_emit(b, 0x1A9F07E0u | ((uint32_t)((cc ^ 1) & 0xf) << 12) | (uint32_t)d); }

static void a64_mov_u32(PbtNatvBuf *b, int wd, uint32_t imm)
{
    a64_emit(b, 0x52800000u | ((imm & 0xffffu) << 5) | (uint32_t)wd);
    if (imm >> 16)
        a64_emit(b, 0x72A00000u | (((imm >> 16) & 0xffffu) << 5) | (uint32_t)wd);
}

static void a64_mov_i64(PbtNatvBuf *b, int xd, int64_t val)
{
    uint64_t u = (uint64_t)val;
    if (val >= 0 && u <= 0xffffu) {
        a64_emit(b, 0xD2800000u | ((uint32_t)(u & 0xffffu) << 5) | (uint32_t)xd);
        return;
    }
    if (val < 0 && (~u) <= 0xffffu) {
        a64_emit(b, 0x92800000u | ((uint32_t)((~u) & 0xffffu) << 5) | (uint32_t)xd);
        return;
    }
    a64_emit(b, 0xD2800000u | ((uint32_t)(u & 0xffffu) << 5) | (uint32_t)xd);
    if ((u >> 16) & 0xffffu) a64_emit(b, 0xF2A00000u | ((uint32_t)((u >> 16) & 0xffffu) << 5) | (uint32_t)xd);
    if ((u >> 32) & 0xffffu) a64_emit(b, 0xF2C00000u | ((uint32_t)((u >> 32) & 0xffffu) << 5) | (uint32_t)xd);
    if ((u >> 48) & 0xffffu) a64_emit(b, 0xF2E00000u | ((uint32_t)((u >> 48) & 0xffffu) << 5) | (uint32_t)xd);
}

static inline void a64_ldr_x(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a64_emit(b, 0xF9400000u | (((uoff >> 3) & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_ldr_x_reg(PbtNatvBuf *b, int t, int n, int m)
{ a64_emit(b, 0xF8606800u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_madd_x(PbtNatvBuf *b, int d, int n, int m, int a)
{ a64_emit(b, 0x9B000000u | ((uint32_t)m << 16) | ((uint32_t)a << 10) | ((uint32_t)n << 5) | (uint32_t)d); }
static inline void a64_str_x(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a64_emit(b, 0xF9000000u | (((uoff >> 3) & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_ldr_w(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a64_emit(b, 0xB9400000u | (((uoff >> 2) & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_str_w(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a64_emit(b, 0xB9000000u | (((uoff >> 2) & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_ldrh_w(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a64_emit(b, 0x79400000u | (((uoff >> 1) & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_ldrb_w(PbtNatvBuf *b, int t, int n, uint32_t uoff)
{ a64_emit(b, 0x39400000u | ((uoff & 0xfffu) << 10) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_ldur_w(PbtNatvBuf *b, int t, int n, int simm9)
{ a64_emit(b, 0xB8400000u | (((uint32_t)(simm9 & 0x1ff)) << 12) | ((uint32_t)n << 5) | (uint32_t)t); }
static inline void a64_stur_w(PbtNatvBuf *b, int t, int n, int simm9)
{ a64_emit(b, 0xB8000000u | (((uint32_t)(simm9 & 0x1ff)) << 12) | ((uint32_t)n << 5) | (uint32_t)t); }

static inline void a64_ldp_x(PbtNatvBuf *b, int t1, int t2, int n, int soff)
{ a64_emit(b, 0xA9400000u | (((uint32_t)((soff >> 3) & 0x7f)) << 15) | ((uint32_t)t2 << 10) | ((uint32_t)n << 5) | (uint32_t)t1); }
static inline void a64_stp_x(PbtNatvBuf *b, int t1, int t2, int n, int soff)
{ a64_emit(b, 0xA9000000u | (((uint32_t)((soff >> 3) & 0x7f)) << 15) | ((uint32_t)t2 << 10) | ((uint32_t)n << 5) | (uint32_t)t1); }
static inline void a64_stp_pre(PbtNatvBuf *b, int t1, int t2, int n, int soff)
{ a64_emit(b, 0xA9800000u | (((uint32_t)((soff >> 3) & 0x7f)) << 15) | ((uint32_t)t2 << 10) | ((uint32_t)n << 5) | (uint32_t)t1); }
static inline void a64_stp_post(PbtNatvBuf *b, int t1, int t2, int n, int soff)
{ a64_emit(b, 0xA8800000u | (((uint32_t)((soff >> 3) & 0x7f)) << 15) | ((uint32_t)t2 << 10) | ((uint32_t)n << 5) | (uint32_t)t1); }
static inline void a64_ldp_pre(PbtNatvBuf *b, int t1, int t2, int n, int soff)
{ a64_emit(b, 0xA9C00000u | (((uint32_t)((soff >> 3) & 0x7f)) << 15) | ((uint32_t)t2 << 10) | ((uint32_t)n << 5) | (uint32_t)t1); }
static inline void a64_ldp_post(PbtNatvBuf *b, int t1, int t2, int n, int soff)
{ a64_emit(b, 0xA8C00000u | (((uint32_t)((soff >> 3) & 0x7f)) << 15) | ((uint32_t)t2 << 10) | ((uint32_t)n << 5) | (uint32_t)t1); }

static inline uint32_t a64_b(PbtNatvBuf *b, int32_t rel_ins)
{ uint32_t idx = b->count; a64_emit(b, 0x14000000u | ((uint32_t)rel_ins & 0x03ffffffu)); return idx; }
static inline void a64_bl_abs(PbtNatvBuf *b, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = (int32_t)target_abs_ins - (int32_t)cur_abs_ins;
    if (rel < -(1 << 25) || rel >= (1 << 25)) { b->failed = true; return; }
    a64_emit(b, 0x94000000u | ((uint32_t)rel & 0x03ffffffu));
}
static inline void a64_b_abs(PbtNatvBuf *b, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = (int32_t)target_abs_ins - (int32_t)cur_abs_ins;
    if (rel < -(1 << 25) || rel >= (1 << 25)) { b->failed = true; return; }
    a64_emit(b, 0x14000000u | ((uint32_t)rel & 0x03ffffffu));
}
static inline uint32_t a64_bcc(PbtNatvBuf *b, int cc, int32_t rel_ins)
{ uint32_t idx = b->count; a64_emit(b, 0x54000000u | (((uint32_t)rel_ins & 0x7ffffu) << 5) | ((uint32_t)cc & 0xfu)); return idx; }
static inline uint32_t a64_cbz_x(PbtNatvBuf *b, int rt, int32_t rel_ins)
{ uint32_t idx = b->count; a64_emit(b, 0xB4000000u | (((uint32_t)rel_ins & 0x7ffffu) << 5) | (uint32_t)rt); return idx; }
static inline uint32_t a64_cbz_w(PbtNatvBuf *b, int rt, int32_t rel_ins)
{ uint32_t idx = b->count; a64_emit(b, 0x34000000u | (((uint32_t)rel_ins & 0x7ffffu) << 5) | (uint32_t)rt); return idx; }
static inline uint32_t a64_cbnz_w(PbtNatvBuf *b, int rt, int32_t rel_ins)
{ uint32_t idx = b->count; a64_emit(b, 0x35000000u | (((uint32_t)rel_ins & 0x7ffffu) << 5) | (uint32_t)rt); return idx; }
static inline void a64_blr(PbtNatvBuf *b, int xn) { a64_emit(b, 0xD63F0000u | ((uint32_t)xn << 5)); }
static inline void a64_ret(PbtNatvBuf *b) { a64_emit(b, 0xD65F03C0u); }

static inline void a64_patch19(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = (int32_t)target_ins - (int32_t)ins_idx;
    if (rel < -(1 << 18) || rel >= (1 << 18)) { b->failed = true; return; }
    b->code[ins_idx] = (b->code[ins_idx] & ~0x00ffffe0u) | (((uint32_t)rel & 0x7ffffu) << 5);
}

static inline void a64_patch26(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = (int32_t)target_ins - (int32_t)ins_idx;
    if (rel < -(1 << 25) || rel >= (1 << 25)) { b->failed = true; return; }
    b->code[ins_idx] = (b->code[ins_idx] & ~0x03ffffffu) | ((uint32_t)rel & 0x03ffffffu);
}

/* ---- High-Level QuickJS Value Helpers (64-bit JSValue: u at +0, tag at +8) ---- */

/* Load JSValue from [base + idx*16] into (r_u, r_tag). Clobbers x15 if idx >= 32. */
static void emit_load_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    uint32_t byte_off = idx * 16u;
    if (byte_off <= 504u) {
        a64_ldp_x(b, r_u, r_tag, base, (int)byte_off);
    } else if (byte_off <= 4095u) {
        a64_add_xi(b, 15, base, byte_off);
        a64_ldp_x(b, r_u, r_tag, 15, 0);
    } else {
        a64_mov_u32(b, 15, byte_off);
        a64_add_x_reg(b, 15, base, 15);
        a64_ldp_x(b, r_u, r_tag, 15, 0);
    }
}

static void emit_store_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    uint32_t byte_off = idx * 16u;
    if (byte_off <= 504u) {
        a64_stp_x(b, r_u, r_tag, base, (int)byte_off);
    } else if (byte_off <= 4095u) {
        a64_add_xi(b, 15, base, byte_off);
        a64_stp_x(b, r_u, r_tag, 15, 0);
    } else {
        a64_mov_u32(b, 15, byte_off);
        a64_add_x_reg(b, 15, base, 15);
        a64_stp_x(b, r_u, r_tag, 15, 0);
    }
}

typedef struct {
    const PbtNatvStubs *stubs;
    uint32_t func_base;
} A64Ctx;

static inline void a64_bl_stub(PbtNatvBuf *b, const A64Ctx *cx, PbtStubId id)
{ a64_bl_abs(b, cx->func_base + b->count, cx->stubs->ins[id]); }

/* Compact JS_DupValue on (r_u, r_tag). Clobbers w14. */
static void emit_dup_val(PbtNatvBuf *b, const A64Ctx *cx, int r_u, int r_tag)
{
    a64_cmn_wi(b, r_tag, 9);
    uint32_t skip = a64_bcc(b, CC_LO, 0);
    if (r_u == 0 && r_tag == 1) {
        a64_bl_stub(b, cx, PBT_STUB_DUP_01);
    } else if (r_u == 11 && r_tag == 12) {
        a64_bl_stub(b, cx, PBT_STUB_DUP_23);
    } else {
        a64_ldur_w(b, 14, r_u, -4);
        a64_add_wi(b, 14, 14, 1);
        a64_stur_w(b, 14, r_u, -4);
    }
    a64_patch19(b, skip, b->count);
}

/* Compact JS_FreeValue via shared per-image stub (3-5 ins vs 13 ins inline). */
static void emit_free_val(PbtNatvBuf *b, const A64Ctx *cx, int r_u, int r_tag)
{
    a64_cmn_wi(b, r_tag, 9);
    uint32_t skip = a64_bcc(b, CC_LO, 0);
    if (r_u != 0) a64_mov_x(b, 0, r_u);
    if (r_tag != 1) a64_mov_x(b, 1, r_tag);
    a64_bl_stub(b, cx, PBT_STUB_FREE_01);
    a64_patch19(b, skip, b->count);
}

/* Compact ABI helper call via shared per-image stub. */
static void emit_abi_call4(PbtNatvBuf *b, const A64Ctx *cx, uint32_t abi_off, uint32_t pc_off, uint32_t opcode)
{
    a64_mov_u32(b, 2, pc_off);
    a64_mov_u32(b, 3, opcode);
    a64_mov_u32(b, 16, abi_off);
    a64_bl_stub(b, cx, PBT_STUB_ABI_CALL);
    uint32_t exc = a64_cbz_x(b, 0, 0);
    pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B19, 1);
}

static bool arm64_emit_stubs(PbtNatvBuf *b, const AsterQJSLayout *lay, PbtNatvStubs *out)
{
    if (lay->ptr_size != 8 || lay->jsvalue_size != 16 || lay->jsvalue_tag_off != 8)
        return false;

    /* 1. PBT_STUB_DUP_01: (x0, x1) refcount++ */
    out->ins[PBT_STUB_DUP_01] = b->count;
    a64_ldur_w(b, 14, 0, -4);
    a64_add_wi(b, 14, 14, 1);
    a64_stur_w(b, 14, 0, -4);
    a64_ret(b);

    /* 2. PBT_STUB_DUP_23: (x11, x12) refcount++ */
    out->ins[PBT_STUB_DUP_23] = b->count;
    a64_ldur_w(b, 14, 11, -4);
    a64_add_wi(b, 14, 14, 1);
    a64_stur_w(b, 14, 11, -4);
    a64_ret(b);

    /* 3. PBT_STUB_FREE_01: (x0=ptr, x1=tag) refcount--; slow abi->free_val */
    out->ins[PBT_STUB_FREE_01] = b->count;
    a64_ldur_w(b, 14, 0, -4);
    a64_subs_wi(b, 14, 14, 1);
    a64_stur_w(b, 14, 0, -4);
    uint32_t slow_free = a64_bcc(b, CC_LE, 0);
    a64_ret(b);
    a64_patch19(b, slow_free, b->count);
    a64_stp_pre(b, R_FP, R_LR, R_SP_HW, -16);
    a64_mov_x(b, 2, 1);
    a64_mov_x(b, 1, 0);
    a64_mov_x(b, 0, R_CTX);
    a64_ldr_x(b, 14, R_ABI, ABI_FREE_VAL);
    a64_blr(b, 14);
    a64_ldp_post(b, R_FP, R_LR, R_SP_HW, 16);
    a64_ret(b);

    /* 4. PBT_STUB_ABI_CALL: x16=abi_off, w2=pc_off, w3=op -> R_SP=x0, returns x0 */
    out->ins[PBT_STUB_ABI_CALL] = b->count;
    a64_stp_pre(b, R_FP, R_LR, R_SP_HW, -16);
    a64_mov_x(b, 0, R_ST);
    a64_mov_x(b, 1, R_SP);
    a64_ldr_x_reg(b, 14, R_ABI, 16);
    a64_blr(b, 14);
    a64_mov_x(b, R_SP, 0);
    a64_ldp_post(b, R_FP, R_LR, R_SP_HW, 16);
    a64_ret(b);

    /* 5. PBT_STUB_TO_BOOL: popped (x9=u, x10=tag) with tag > 1 -> w0 = 0/1 or -1 (exc) */
    out->ins[PBT_STUB_TO_BOOL] = b->count;
    a64_subs_wi(b, 11, 10, 2);
    a64_cmp_wi(b, 11, 1);
    uint32_t not_nu = a64_bcc(b, CC_HI, 0);
    a64_mov_u32(b, 0, 0);
    a64_ret(b);
    a64_patch19(b, not_nu, b->count);
    a64_stp_pre(b, R_FP, R_LR, R_SP_HW, -16);
    a64_stp_post(b, 9, 10, R_SP, 16);
    a64_mov_x(b, 0, R_ST);
    a64_mov_x(b, 1, R_SP);
    a64_ldr_x(b, 14, R_ABI, ABI_OP_TO_BOOL);
    a64_blr(b, 14);
    a64_sub_xi(b, R_SP, R_SP, 16);
    a64_ldp_post(b, R_FP, R_LR, R_SP_HW, 16);
    a64_ret(b);

    /* 6. PBT_STUB_GET_FIELD_IC & 7. PBT_STUB_GET_FIELD2_IC: w2=pc_off, w3=slot -> x0!=0 on ok */
    for (int is2 = 0; is2 < 2; ++is2) {
        out->ins[is2 ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC] = b->count;
        a64_ldp_x(b, 9, 10, R_SP, -16);
        a64_cmn_wi(b, 10, 1);
        uint32_t m1 = a64_bcc(b, CC_NE, 0);
        a64_ldr_x(b, 11, R_BC, lay->bc_ic);
        uint32_t m2 = a64_cbz_x(b, 11, 0);
        a64_ldrh_w(b, 12, R_BC, lay->bc_ic_count);
        a64_cmp_w(b, 12, 3);
        uint32_t m3 = a64_bcc(b, CC_LS, 0);
        a64_mov_u32(b, 12, lay->prop_ic_size);
        a64_madd_x(b, 11, 3, 12, 11); /* x11 = &aster_ic[slot] */
        a64_ldrb_w(b, 12, 11, lay->ic_flags);
        a64_cmp_wi(b, 12, 1);
        uint32_t m4 = a64_bcc(b, CC_NE, 0);
        a64_ldr_x(b, 12, 9, lay->obj_shape);
        a64_ldr_w(b, 12, 12, lay->shape_id);
        a64_ldr_w(b, 13, 11, lay->ic_shape_id);
        a64_cmp_w(b, 12, 13);
        uint32_t m5 = a64_bcc(b, CC_NE, 0);
        /* HIT! */
        a64_ldrh_w(b, 12, 11, lay->ic_idx);
        a64_ldr_x(b, 13, 9, lay->obj_prop);
        a64_add_x_uxtw(b, 13, 13, 12, 4);
        a64_ldp_x(b, 11, 12, 13, 0);
        a64_cmn_wi(b, 12, 9);
        uint32_t ndup = a64_bcc(b, CC_LO, 0);
        a64_ldur_w(b, 14, 11, -4);
        a64_add_wi(b, 14, 14, 1);
        a64_stur_w(b, 14, 11, -4);
        a64_patch19(b, ndup, b->count);
        if (is2) {
            a64_stp_post(b, 11, 12, R_SP, 16);
            a64_mov_x(b, 0, R_SP);
            a64_ret(b);
        } else {
            a64_stp_x(b, 11, 12, R_SP, -16);
            a64_cmn_wi(b, 10, 9);
            uint32_t nfree = a64_bcc(b, CC_LO, 0);
            a64_stp_pre(b, R_FP, R_LR, R_SP_HW, -16);
            a64_mov_x(b, 0, 9);
            a64_mov_x(b, 1, 10);
            a64_bl_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
            a64_ldp_post(b, R_FP, R_LR, R_SP_HW, 16);
            a64_patch19(b, nfree, b->count);
            a64_mov_x(b, 0, R_SP);
            a64_ret(b);
        }
        uint32_t miss = b->count;
        a64_patch19(b, m1, miss);
        a64_patch19(b, m2, miss);
        a64_patch19(b, m3, miss);
        a64_patch19(b, m4, miss);
        a64_patch19(b, m5, miss);
        a64_mov_u32(b, 3, is2 ? OP_get_field2 : OP_get_field);
        a64_mov_u32(b, 16, ABI_OP_FIELD);
        a64_b_abs(b, b->count, out->ins[PBT_STUB_ABI_CALL]);
    }

    /* 8. PBT_STUB_PUT_FIELD_IC: w2=pc_off, w3=slot -> x0!=0 on ok */
    out->ins[PBT_STUB_PUT_FIELD_IC] = b->count;
    a64_ldp_x(b, 9, 10, R_SP, -32);
    a64_cmn_wi(b, 10, 1);
    uint32_t pm1 = a64_bcc(b, CC_NE, 0);
    a64_ldr_x(b, 11, R_BC, lay->bc_ic);
    uint32_t pm2 = a64_cbz_x(b, 11, 0);
    a64_ldrh_w(b, 12, R_BC, lay->bc_ic_count);
    a64_cmp_w(b, 12, 3);
    uint32_t pm3 = a64_bcc(b, CC_LS, 0);
    a64_mov_u32(b, 12, lay->prop_ic_size);
    a64_madd_x(b, 11, 3, 12, 11);
    a64_ldrb_w(b, 12, 11, lay->ic_flags);
    a64_cmp_wi(b, 12, 3);
    uint32_t pm4 = a64_bcc(b, CC_NE, 0);
    a64_ldr_x(b, 12, 9, lay->obj_shape);
    a64_ldr_w(b, 12, 12, lay->shape_id);
    a64_ldr_w(b, 13, 11, lay->ic_shape_id);
    a64_cmp_w(b, 12, 13);
    uint32_t pm5 = a64_bcc(b, CC_NE, 0);
    /* HIT! */
    a64_ldrh_w(b, 12, 11, lay->ic_idx);
    a64_ldr_x(b, 13, 9, lay->obj_prop);
    a64_add_x_uxtw(b, 13, 13, 12, 4);
    a64_ldp_x(b, 11, 12, 13, 0);
    a64_ldp_x(b, 2, 3, R_SP, -16);
    a64_stp_x(b, 2, 3, 13, 0);
    a64_sub_xi(b, R_SP, R_SP, 32);
    a64_stp_pre(b, R_FP, R_LR, R_SP_HW, -32);
    a64_stp_x(b, 9, 10, R_SP_HW, 16);
    a64_cmn_wi(b, 12, 9);
    uint32_t nf1 = a64_bcc(b, CC_LO, 0);
    a64_mov_x(b, 0, 11);
    a64_mov_x(b, 1, 12);
    a64_bl_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
    a64_patch19(b, nf1, b->count);
    a64_ldp_x(b, 0, 1, R_SP_HW, 16);
    a64_cmn_wi(b, 1, 9);
    uint32_t nf2 = a64_bcc(b, CC_LO, 0);
    a64_bl_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
    a64_patch19(b, nf2, b->count);
    a64_ldp_post(b, R_FP, R_LR, R_SP_HW, 32);
    a64_mov_x(b, 0, R_SP);
    a64_ret(b);
    uint32_t pmiss = b->count;
    a64_patch19(b, pm1, pmiss);
    a64_patch19(b, pm2, pmiss);
    a64_patch19(b, pm3, pmiss);
    a64_patch19(b, pm4, pmiss);
    a64_patch19(b, pm5, pmiss);
    a64_mov_u32(b, 3, OP_put_field);
    a64_mov_u32(b, 16, ABI_OP_FIELD);
    a64_b_abs(b, b->count, out->ins[PBT_STUB_ABI_CALL]);

    return !b->oom && !b->failed;
}

/* OSR bailout to QuickJS interpreter at exact bytecode offset pc_off. */
static void emit_osr_bailout(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t pc_off)
{
    a64_ldr_x(b, 9, R_BC, lay->bc_buf);
    if (pc_off <= 4095u) {
        a64_add_xi(b, 9, 9, pc_off);
    } else {
        a64_mov_u32(b, 10, pc_off);
        a64_add_x_reg(b, 9, 9, 10);
    }
    a64_str_x(b, 9, R_ST, lay->st_bailout_pc);
    a64_str_x(b, R_SP, R_ST, lay->st_sp);
    a64_mov_u32(b, 9, 2); /* status = 2 (bailout_to_interp) */
    a64_str_w(b, 9, R_ST, lay->st_status);
    uint32_t br = a64_b(b, 0);
    pbt_nb_add_fixup(b, br, UINT32_MAX, FIX_B26, 2); /* epilogue 2 = raw_ret */
}

/* Emit backward-edge interrupt check before jumping backwards. */
static void emit_interrupt_check(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t cur_pc_off, uint32_t op_size)
{
    a64_ldr_w(b, 9, R_CTX, lay->ctx_interrupt_counter);
    a64_subs_wi(b, 9, 9, 1);
    a64_str_w(b, 9, R_CTX, lay->ctx_interrupt_counter);
    uint32_t ok = a64_bcc(b, CC_GT, 0);
    /* Save sf->cur_pc = bc_buf + cur_pc_off + op_size and st->sp = sp before polling! */
    a64_ldr_x(b, 9, R_BC, lay->bc_buf);
    uint32_t next_off = cur_pc_off + op_size;
    if (next_off <= 4095u) a64_add_xi(b, 9, 9, next_off);
    else { a64_mov_u32(b, 10, next_off); a64_add_x_reg(b, 9, 9, 10); }
    a64_str_x(b, 9, R_SF, lay->sf_cur_pc);
    a64_str_x(b, R_SP, R_ST, lay->st_sp);
    a64_mov_x(b, 0, R_CTX);
    a64_ldr_x(b, 14, R_ABI, ABI_POLL_INTERRUPTS);
    a64_blr(b, 14);
    uint32_t exc = a64_cbnz_w(b, 0, 0);
    pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B19, 1);
    a64_patch19(b, ok, b->count);
}

static void emit_push_i32(PbtNatvBuf *b, int32_t v)
{
    a64_mov_u32(b, 0, (uint32_t)v);
    a64_mov_i64(b, 1, JS_TAG_INT);
    a64_stp_post(b, 0, 1, R_SP, 16);
}

static void emit_push_special(PbtNatvBuf *b, int64_t tag, uint32_t val)
{
    a64_mov_u32(b, 0, val);
    a64_mov_i64(b, 1, tag);
    a64_stp_post(b, 0, 1, R_SP, 16);
}

/* Emit OP_get_loc / OP_get_arg */
static void emit_get_slot(PbtNatvBuf *b, const A64Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, 0, 1);
    emit_dup_val(b, cx, 0, 1);
    a64_stp_post(b, 0, 1, R_SP, 16);
}

/* Emit OP_put_loc / OP_put_arg (pops top, frees old slot, stores new) */
static void emit_put_slot(PbtNatvBuf *b, const A64Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, 9, 10); /* old val in x9, x10 */
    a64_ldp_pre(b, 11, 12, R_SP, -16);   /* new val in x11, x12 */
    emit_store_slot(b, base, idx, 11, 12);
    emit_free_val(b, cx, 9, 10);
}

/* Emit OP_set_loc / OP_set_arg (dups top, frees old slot, stores dup) */
static void emit_set_slot(PbtNatvBuf *b, const A64Ctx *cx, int base, uint32_t idx)
{
    a64_ldp_x(b, 11, 12, R_SP, -16);
    emit_dup_val(b, cx, 11, 12);
    emit_load_slot(b, base, idx, 9, 10);
    emit_store_slot(b, base, idx, 11, 12);
    emit_free_val(b, cx, 9, 10);
}

static void emit_load_var_ref_ptr(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t idx, int r_pv)
{
    uint32_t off = idx * 8u;
    if (off <= 32760u) {
        a64_ldr_x(b, r_pv, R_VREFS, off);
    } else {
        a64_mov_u32(b, 15, off);
        a64_add_x_reg(b, 15, R_VREFS, 15);
        a64_ldr_x(b, r_pv, 15, 0);
    }
    a64_ldr_x(b, r_pv, r_pv, lay->var_ref_pvalue);
}

static bool arm64_emit_func(PbtNatvBuf *b, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                            const PbtNatvStubs *stubs, uint32_t func_base_ins)
{
    if (lay->ptr_size != 8 || lay->jsvalue_size != 16 || lay->jsvalue_tag_off != 8)
        return false;
    A64Ctx cx = { .stubs = stubs, .func_base = func_base_ins };

    /* ---- Prologue ---- */
    a64_stp_pre(b, R_FP, R_LR, R_SP_HW, -96);
    a64_stp_x(b, 19, 20, R_SP_HW, 16);
    a64_stp_x(b, 21, 22, R_SP_HW, 32);
    a64_stp_x(b, 23, 24, R_SP_HW, 48);
    a64_stp_x(b, 25, 26, R_SP_HW, 64);
    a64_stp_x(b, 27, 28, R_SP_HW, 80);

    a64_mov_x(b, R_ST, 0);
    a64_ldr_x(b, R_CTX,   R_ST, lay->st_ctx);
    a64_ldr_x(b, R_SF,    R_ST, lay->st_sf);
    a64_ldr_x(b, R_SP,    R_ST, lay->st_sp);
    a64_ldr_x(b, R_BC,    R_ST, lay->st_b);
    a64_ldr_x(b, R_ABI,   R_ST, lay->st_abi);
    a64_ldr_x(b, R_VREFS, R_ST, lay->st_var_refs);
    a64_ldr_x(b, R_VAR,   R_SF, lay->sf_var_buf);
    a64_ldr_x(b, R_ARG,   R_SF, lay->sf_arg_buf);
    a64_ldr_x(b, R_CPOOL, R_BC, lay->bc_cpool);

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
            emit_push_i32(b, (int32_t)op - (int32_t)OP_push_0);
            break;
        case OP_push_i8:
            emit_push_i32(b, (int8_t)pc[0]);
            break;
        case OP_push_i16:
            emit_push_i32(b, rd_i16(pc));
            break;
        case OP_push_i32:
            emit_push_i32(b, rd_i32(pc));
            break;
        case OP_undefined:
            emit_push_special(b, JS_TAG_UNDEFINED, 0);
            break;
        case OP_null:
            emit_push_special(b, JS_TAG_NULL, 0);
            break;
        case OP_push_false:
            emit_push_special(b, JS_TAG_BOOL, 0);
            break;
        case OP_push_true:
            emit_push_special(b, JS_TAG_BOOL, 1);
            break;
        case OP_push_const8:
        case OP_push_const: {
            uint32_t idx = (op == OP_push_const8) ? pc[0] : rd_u32(pc);
            emit_load_slot(b, R_CPOOL, idx, 0, 1);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_post(b, 0, 1, R_SP, 16);
            break;
        }

        /* ---- Stack Manipulation ---- */
        case OP_drop:
            a64_ldp_pre(b, 9, 10, R_SP, -16);
            emit_free_val(b, &cx, 9, 10);
            break;
        case OP_nip:
            a64_ldp_x(b, 9, 10, R_SP, -32);  /* a */
            a64_ldp_x(b, 11, 12, R_SP, -16); /* b */
            a64_stp_x(b, 11, 12, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            emit_free_val(b, &cx, 9, 10);
            break;
        case OP_nip1: /* a b c -> b c */
            a64_ldp_x(b, 9, 10, R_SP, -48);  /* a */
            a64_ldp_x(b, 11, 12, R_SP, -32); /* b */
            a64_stp_x(b, 11, 12, R_SP, -48);
            a64_ldp_x(b, 11, 12, R_SP, -16); /* c */
            a64_stp_x(b, 11, 12, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            emit_free_val(b, &cx, 9, 10);
            break;
        case OP_dup:
            a64_ldp_x(b, 0, 1, R_SP, -16);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_post(b, 0, 1, R_SP, 16);
            break;
        case OP_dup1: /* a b -> a a b */
            a64_ldp_x(b, 0, 1, R_SP, -16); /* b */
            a64_stp_x(b, 0, 1, R_SP, 0);
            a64_ldp_x(b, 0, 1, R_SP, -32); /* a */
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_x(b, 0, 1, R_SP, -16);
            a64_add_xi(b, R_SP, R_SP, 16);
            break;
        case OP_dup2: /* a b -> a b a b */
            a64_ldp_x(b, 0, 1, R_SP, -32);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_x(b, 0, 1, R_SP, 0);
            a64_ldp_x(b, 0, 1, R_SP, -16);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_x(b, 0, 1, R_SP, 16);
            a64_add_xi(b, R_SP, R_SP, 32);
            break;
        case OP_swap:
            a64_ldp_x(b, 0, 1, R_SP, -32);
            a64_ldp_x(b, 2, 3, R_SP, -16);
            a64_stp_x(b, 2, 3, R_SP, -32);
            a64_stp_x(b, 0, 1, R_SP, -16);
            break;
        case OP_insert2: /* obj a -> a obj a */
            a64_ldp_x(b, 0, 1, R_SP, -16); /* a */
            a64_ldp_x(b, 2, 3, R_SP, -32); /* obj */
            a64_stp_x(b, 0, 1, R_SP, 0);
            a64_stp_x(b, 2, 3, R_SP, -16);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_x(b, 0, 1, R_SP, -32);
            a64_add_xi(b, R_SP, R_SP, 16);
            break;
        case OP_insert3: /* obj prop a -> a obj prop a */
            a64_ldp_x(b, 0, 1, R_SP, -16); /* a */
            a64_stp_x(b, 0, 1, R_SP, 0);
            a64_ldp_x(b, 2, 3, R_SP, -32); /* prop */
            a64_stp_x(b, 2, 3, R_SP, -16);
            a64_ldp_x(b, 2, 3, R_SP, -48); /* obj */
            a64_stp_x(b, 2, 3, R_SP, -32);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_x(b, 0, 1, R_SP, -48);
            a64_add_xi(b, R_SP, R_SP, 16);
            break;
        case OP_perm3: /* obj a b -> a obj b */
            a64_ldp_x(b, 0, 1, R_SP, -48); /* obj */
            a64_ldp_x(b, 2, 3, R_SP, -32); /* a */
            a64_stp_x(b, 2, 3, R_SP, -48);
            a64_stp_x(b, 0, 1, R_SP, -32);
            break;
        case OP_rot3l: /* x a b -> a b x */
            a64_ldp_x(b, 0, 1, R_SP, -48); /* x */
            a64_ldp_x(b, 2, 3, R_SP, -32); /* a */
            a64_stp_x(b, 2, 3, R_SP, -48);
            a64_ldp_x(b, 2, 3, R_SP, -16); /* b */
            a64_stp_x(b, 2, 3, R_SP, -32);
            a64_stp_x(b, 0, 1, R_SP, -16);
            break;
        case OP_rot3r: /* a b x -> x a b */
            a64_ldp_x(b, 0, 1, R_SP, -16); /* x */
            a64_ldp_x(b, 2, 3, R_SP, -32); /* b */
            a64_stp_x(b, 2, 3, R_SP, -16);
            a64_ldp_x(b, 2, 3, R_SP, -48); /* a */
            a64_stp_x(b, 2, 3, R_SP, -32);
            a64_stp_x(b, 0, 1, R_SP, -48);
            break;

        /* ---- Locals, Args & Closure VarRefs ---- */
        case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
            emit_get_slot(b, &cx, R_VAR, (uint32_t)(op - OP_get_loc0));
            break;
        case OP_get_loc8:
            emit_get_slot(b, &cx, R_VAR, pc[0]);
            break;
        case OP_get_loc:
            emit_get_slot(b, &cx, R_VAR, rd_u16(pc));
            break;
        case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
            emit_put_slot(b, &cx, R_VAR, (uint32_t)(op - OP_put_loc0));
            break;
        case OP_put_loc8:
            emit_put_slot(b, &cx, R_VAR, pc[0]);
            break;
        case OP_put_loc:
            emit_put_slot(b, &cx, R_VAR, rd_u16(pc));
            break;
        case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
            emit_set_slot(b, &cx, R_VAR, (uint32_t)(op - OP_set_loc0));
            break;
        case OP_set_loc8:
            emit_set_slot(b, &cx, R_VAR, pc[0]);
            break;
        case OP_set_loc:
            emit_set_slot(b, &cx, R_VAR, rd_u16(pc));
            break;

        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
            emit_get_slot(b, &cx, R_ARG, (uint32_t)(op - OP_get_arg0));
            break;
        case OP_get_arg:
            emit_get_slot(b, &cx, R_ARG, rd_u16(pc));
            break;
        case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3:
            emit_put_slot(b, &cx, R_ARG, (uint32_t)(op - OP_put_arg0));
            break;
        case OP_put_arg:
            emit_put_slot(b, &cx, R_ARG, rd_u16(pc));
            break;
        case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3:
            emit_set_slot(b, &cx, R_ARG, (uint32_t)(op - OP_set_arg0));
            break;
        case OP_set_arg:
            emit_set_slot(b, &cx, R_ARG, rd_u16(pc));
            break;

        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
        case OP_get_var_ref: {
            uint32_t idx = (op == OP_get_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_get_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, 13);
            a64_ldp_x(b, 0, 1, 13, 0);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_post(b, 0, 1, R_SP, 16);
            break;
        }
        case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3:
        case OP_put_var_ref: {
            uint32_t idx = (op == OP_put_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_put_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, 13);
            a64_ldp_x(b, 9, 10, 13, 0);
            a64_ldp_pre(b, 11, 12, R_SP, -16);
            a64_stp_x(b, 11, 12, 13, 0);
            emit_free_val(b, &cx, 9, 10);
            break;
        }
        case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3:
        case OP_set_var_ref: {
            uint32_t idx = (op == OP_set_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_set_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, 13);
            a64_ldp_x(b, 11, 12, R_SP, -16);
            emit_dup_val(b, &cx, 11, 12);
            a64_ldp_x(b, 9, 10, 13, 0);
            a64_stp_x(b, 11, 12, 13, 0);
            emit_free_val(b, &cx, 9, 10);
            break;
        }
        case OP_set_loc_uninitialized: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, R_VAR, idx, 9, 10);
            a64_mov_u32(b, 11, 0);
            a64_mov_i64(b, 12, JS_TAG_UNINITIALIZED);
            emit_store_slot(b, R_VAR, idx, 11, 12);
            emit_free_val(b, &cx, 9, 10);
            break;
        }
        case OP_get_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, R_VAR, idx, 0, 1);
            a64_cmp_wi(b, 1, JS_TAG_UNINITIALIZED);
            uint32_t ok = a64_bcc(b, CC_NE, 0);
            a64_mov_x(b, 0, R_ST);
            a64_mov_x(b, 1, R_SP);
            a64_mov_u32(b, 2, pos);
            a64_ldr_x(b, 14, R_ABI, ABI_OP_TDZ_ERROR);
            a64_blr(b, 14);
            uint32_t exc = a64_b(b, 0);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B26, 1);
            a64_patch19(b, ok, b->count);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_post(b, 0, 1, R_SP, 16);
            break;
        }
        case OP_put_loc_check:
        case OP_set_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, R_VAR, idx, 9, 10);
            a64_cmp_wi(b, 10, JS_TAG_UNINITIALIZED);
            uint32_t ok = a64_bcc(b, CC_NE, 0);
            a64_mov_x(b, 0, R_ST);
            a64_mov_x(b, 1, R_SP);
            a64_mov_u32(b, 2, pos);
            a64_ldr_x(b, 14, R_ABI, ABI_OP_TDZ_ERROR);
            a64_blr(b, 14);
            uint32_t exc = a64_b(b, 0);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B26, 1);
            a64_patch19(b, ok, b->count);
            if (op == OP_put_loc_check) {
                a64_ldp_pre(b, 11, 12, R_SP, -16);
            } else {
                a64_ldp_x(b, 11, 12, R_SP, -16);
                emit_dup_val(b, &cx, 11, 12);
            }
            emit_store_slot(b, R_VAR, idx, 11, 12);
            emit_free_val(b, &cx, 9, 10);
            break;
        }
        case OP_get_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, 13);
            a64_ldp_x(b, 0, 1, 13, 0);
            a64_cmp_wi(b, 1, JS_TAG_UNINITIALIZED);
            uint32_t ok = a64_bcc(b, CC_NE, 0);
            a64_mov_x(b, 0, R_ST);
            a64_mov_x(b, 1, R_SP);
            a64_mov_u32(b, 2, pos);
            a64_ldr_x(b, 14, R_ABI, ABI_OP_TDZ_ERROR);
            a64_blr(b, 14);
            uint32_t exc = a64_b(b, 0);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B26, 1);
            a64_patch19(b, ok, b->count);
            emit_dup_val(b, &cx, 0, 1);
            a64_stp_post(b, 0, 1, R_SP, 16);
            break;
        }
        case OP_put_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, 13);
            a64_ldp_x(b, 9, 10, 13, 0);
            a64_cmp_wi(b, 10, JS_TAG_UNINITIALIZED);
            uint32_t ok = a64_bcc(b, CC_NE, 0);
            a64_mov_x(b, 0, R_ST);
            a64_mov_x(b, 1, R_SP);
            a64_mov_u32(b, 2, pos);
            a64_ldr_x(b, 14, R_ABI, ABI_OP_TDZ_ERROR);
            a64_blr(b, 14);
            uint32_t exc = a64_b(b, 0);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B26, 1);
            a64_patch19(b, ok, b->count);
            a64_ldp_pre(b, 11, 12, R_SP, -16);
            a64_stp_x(b, 11, 12, 13, 0);
            emit_free_val(b, &cx, 9, 10);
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
                emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            uint32_t br = a64_b(b, 0);
            pbt_nb_add_fixup(b, br, (uint32_t)target, FIX_B26, 0);
            break;
        }
        case OP_if_false8: case OP_if_false:
        case OP_if_true8:  case OP_if_true: {
            bool is_true = (op == OP_if_true8 || op == OP_if_true);
            int32_t diff = (op == OP_if_false8 || op == OP_if_true8) ? (int8_t)pc[0] : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos)
                emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            a64_ldp_pre(b, 9, 10, R_SP, -16); /* pop (x9=u, x10=tag) */
            a64_cmp_wi(b, 10, 1);
            uint32_t slow = a64_bcc(b, CC_HI, 0);
            uint32_t br_ib = is_true ? a64_cbnz_w(b, 9, 0) : a64_cbz_w(b, 9, 0);
            pbt_nb_add_fixup(b, br_ib, (uint32_t)target, FIX_B19, 0);
            uint32_t done = a64_b(b, 0);

            a64_patch19(b, slow, b->count);
            a64_bl_stub(b, &cx, PBT_STUB_TO_BOOL);
            a64_cmp_wi(b, 0, 0);
            uint32_t exc = a64_bcc(b, CC_LT, 0);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B19, 1);
            uint32_t br_slow = is_true ? a64_cbnz_w(b, 0, 0) : a64_cbz_w(b, 0, 0);
            pbt_nb_add_fixup(b, br_slow, (uint32_t)target, FIX_B19, 0);
            a64_patch26(b, done, b->count);
            break;
        }

        /* ---- Try / Catch Stack Marker ---- */
        case OP_catch: {
            int32_t diff = rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            emit_push_special(b, JS_TAG_CATCH_OFFSET, (uint32_t)target);
            break;
        }
        case OP_nip_catch: {
            a64_ldp_pre(b, 11, 12, R_SP, -16); /* saved top = (x11, x12) */
            uint32_t loop = b->count;
            a64_ldp_pre(b, 9, 10, R_SP, -16);
            a64_cmp_wi(b, 10, JS_TAG_CATCH_OFFSET);
            uint32_t found = a64_bcc(b, CC_EQ, 0);
            a64_stp_pre(b, 11, 12, R_SP_HW, -16);
            emit_free_val(b, &cx, 9, 10);
            a64_ldp_post(b, 11, 12, R_SP_HW, 16);
            uint32_t back = a64_b(b, 0);
            a64_patch26(b, back, loop);
            a64_patch19(b, found, b->count);
            a64_stp_post(b, 11, 12, R_SP, 16);
            break;
        }

        /* ---- Returns ---- */
        case OP_return: {
            a64_ldp_pre(b, 0, 1, R_SP, -16);
            a64_stp_x(b, 0, 1, R_ST, lay->st_ret_val);
            a64_str_x(b, R_SP, R_ST, lay->st_sp);
            a64_str_w(b, R_ZR, R_ST, lay->st_status);
            uint32_t br = a64_b(b, 0);
            pbt_nb_add_fixup(b, br, UINT32_MAX, FIX_B26, 2);
            break;
        }
        case OP_return_undef: {
            a64_mov_u32(b, 0, 0);
            a64_mov_i64(b, 1, JS_TAG_UNDEFINED);
            a64_stp_x(b, 0, 1, R_ST, lay->st_ret_val);
            a64_str_x(b, R_SP, R_ST, lay->st_sp);
            a64_str_w(b, R_ZR, R_ST, lay->st_status);
            uint32_t br = a64_b(b, 0);
            pbt_nb_add_fixup(b, br, UINT32_MAX, FIX_B26, 2);
            break;
        }

        /* ---- Int32 Fast Arithmetic & Bitwise ---- */
        case OP_add:
        case OP_sub: {
            a64_ldp_x(b, 9, 10, R_SP, -32);  /* op1 */
            a64_ldp_x(b, 11, 12, R_SP, -16); /* op2 */
            a64_orr_w(b, 13, 10, 12);
            uint32_t slow1 = a64_cbnz_w(b, 13, 0);
            if (op == OP_add) a64_adds_w(b, 9, 9, 11);
            else              a64_subs_w(b, 9, 9, 11);
            uint32_t slow2 = a64_bcc(b, CC_VS, 0); /* signed overflow -> float64 slow path */
            a64_mov_w(b, 9, 9); /* zero-extend upper 32 bits of x9 */
            a64_stp_x(b, 9, R_ZR, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            uint32_t done = a64_b(b, 0);
            uint32_t slow = b->count;
            a64_patch19(b, slow1, slow);
            a64_patch19(b, slow2, slow);
            emit_abi_call4(b, &cx, ABI_OP_BINOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_mul: {
            a64_ldp_x(b, 9, 10, R_SP, -32);
            a64_ldp_x(b, 11, 12, R_SP, -16);
            a64_orr_w(b, 13, 10, 12);
            uint32_t slow1 = a64_cbnz_w(b, 13, 0);
            a64_smull(b, 13, 9, 11);
            a64_sxtw(b, 14, 13);
            a64_cmp_x(b, 13, 14);
            uint32_t slow2 = a64_bcc(b, CC_NE, 0);
            uint32_t nz = a64_cbnz_w(b, 13, 0);
            a64_orr_w(b, 14, 9, 11);
            a64_cmp_wi(b, 14, 0);
            uint32_t slow3 = a64_bcc(b, CC_LT, 0);
            a64_patch19(b, nz, b->count);
            a64_mov_w(b, 13, 13);
            a64_stp_x(b, 13, R_ZR, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            uint32_t done = a64_b(b, 0);
            uint32_t slow = b->count;
            a64_patch19(b, slow1, slow);
            a64_patch19(b, slow2, slow);
            a64_patch19(b, slow3, slow);
            emit_abi_call4(b, &cx, ABI_OP_BINOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_and: case OP_or: case OP_xor:
        case OP_shl: case OP_sar: {
            a64_ldp_x(b, 9, 10, R_SP, -32);
            a64_ldp_x(b, 11, 12, R_SP, -16);
            a64_orr_w(b, 13, 10, 12);
            uint32_t slow1 = a64_cbnz_w(b, 13, 0);
            if      (op == OP_and) a64_and_w(b, 9, 9, 11);
            else if (op == OP_or)  a64_orr_w(b, 9, 9, 11);
            else if (op == OP_xor) a64_eor_w(b, 9, 9, 11);
            else if (op == OP_shl) a64_lslv_w(b, 9, 9, 11);
            else                   a64_asrv_w(b, 9, 9, 11);
            a64_stp_x(b, 9, R_ZR, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            uint32_t done = a64_b(b, 0);
            a64_patch19(b, slow1, b->count);
            emit_abi_call4(b, &cx, ABI_OP_BINOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_shr: {
            a64_ldp_x(b, 9, 10, R_SP, -32);
            a64_ldp_x(b, 11, 12, R_SP, -16);
            a64_orr_w(b, 13, 10, 12);
            uint32_t slow1 = a64_cbnz_w(b, 13, 0);
            a64_lsrv_w(b, 9, 9, 11);
            a64_cmp_wi(b, 9, 0);
            uint32_t slow2 = a64_bcc(b, CC_LT, 0);
            a64_stp_x(b, 9, R_ZR, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            uint32_t done = a64_b(b, 0);
            uint32_t slow = b->count;
            a64_patch19(b, slow1, slow);
            a64_patch19(b, slow2, slow);
            emit_abi_call4(b, &cx, ABI_OP_BINOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_div: case OP_mod: case OP_pow:
        case OP_in: case OP_instanceof:
            emit_abi_call4(b, &cx, ABI_OP_BINOP, pos, op);
            break;

        /* ---- Comparisons (Int32 Fast Path + Strict Eq/Neq) ---- */
        case OP_lt: case OP_lte: case OP_gt: case OP_gte:
        case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq: {
            a64_ldp_x(b, 9, 10, R_SP, -32);
            a64_ldp_x(b, 11, 12, R_SP, -16);
            a64_orr_w(b, 13, 10, 12);
            uint32_t slow1 = a64_cbnz_w(b, 13, 0);
            a64_cmp_w(b, 9, 11);
            int cc = (op == OP_lt) ? CC_LT : (op == OP_lte) ? CC_LE :
                     (op == OP_gt) ? CC_GT : (op == OP_gte) ? CC_GE :
                     (op == OP_eq || op == OP_strict_eq) ? CC_EQ : CC_NE;
            a64_cset_w(b, 9, cc);
            a64_mov_i64(b, 10, JS_TAG_BOOL);
            a64_stp_x(b, 9, 10, R_SP, -32);
            a64_sub_xi(b, R_SP, R_SP, 16);
            uint32_t done = a64_b(b, 0);
            a64_patch19(b, slow1, b->count);
            emit_abi_call4(b, &cx, ABI_OP_BINOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }

        /* ---- Unary & Local Arith ---- */
        case OP_inc:
        case OP_dec: {
            a64_ldp_x(b, 9, 10, R_SP, -16);
            uint32_t slow1 = a64_cbnz_w(b, 10, 0);
            if (op == OP_inc) a64_adds_wi(b, 9, 9, 1);
            else              a64_subs_wi(b, 9, 9, 1);
            uint32_t slow2 = a64_bcc(b, CC_VS, 0);
            a64_mov_w(b, 9, 9);
            a64_stp_x(b, 9, R_ZR, R_SP, -16);
            uint32_t done = a64_b(b, 0);
            uint32_t slow = b->count;
            a64_patch19(b, slow1, slow);
            a64_patch19(b, slow2, slow);
            emit_abi_call4(b, &cx, ABI_OP_UNOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_not: {
            a64_ldp_x(b, 9, 10, R_SP, -16);
            uint32_t slow1 = a64_cbnz_w(b, 10, 0);
            a64_mvn_w(b, 9, 9);
            a64_stp_x(b, 9, R_ZR, R_SP, -16);
            uint32_t done = a64_b(b, 0);
            a64_patch19(b, slow1, b->count);
            emit_abi_call4(b, &cx, ABI_OP_UNOP, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_neg: case OP_plus: case OP_post_inc: case OP_post_dec:
        case OP_lnot: case OP_typeof: case OP_typeof_is_undefined: case OP_typeof_is_function:
            emit_abi_call4(b, &cx, ABI_OP_UNOP, pos, op);
            break;

        case OP_inc_loc:
        case OP_dec_loc: {
            uint32_t idx = pc[0];
            emit_load_slot(b, R_VAR, idx, 9, 10);
            uint32_t slow1 = a64_cbnz_w(b, 10, 0);
            if (op == OP_inc_loc) a64_adds_wi(b, 9, 9, 1);
            else                  a64_subs_wi(b, 9, 9, 1);
            uint32_t slow2 = a64_bcc(b, CC_VS, 0);
            a64_mov_w(b, 9, 9);
            emit_store_slot(b, R_VAR, idx, 9, R_ZR);
            uint32_t done = a64_b(b, 0);
            uint32_t slow = b->count;
            a64_patch19(b, slow1, slow);
            a64_patch19(b, slow2, slow);
            emit_abi_call4(b, &cx, ABI_OP_LOC_ARITH, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }
        case OP_add_loc: {
            uint32_t idx = pc[0];
            emit_load_slot(b, R_VAR, idx, 9, 10);
            a64_ldp_x(b, 11, 12, R_SP, -16);
            a64_orr_w(b, 13, 10, 12);
            uint32_t slow1 = a64_cbnz_w(b, 13, 0);
            a64_adds_w(b, 9, 9, 11);
            uint32_t slow2 = a64_bcc(b, CC_VS, 0);
            a64_mov_w(b, 9, 9);
            emit_store_slot(b, R_VAR, idx, 9, R_ZR);
            a64_sub_xi(b, R_SP, R_SP, 16);
            uint32_t done = a64_b(b, 0);
            uint32_t slow = b->count;
            a64_patch19(b, slow1, slow);
            a64_patch19(b, slow2, slow);
            emit_abi_call4(b, &cx, ABI_OP_LOC_ARITH, pos, op);
            a64_patch26(b, done, b->count);
            break;
        }

        case OP_is_undefined:
        case OP_is_null:
        case OP_is_undefined_or_null: {
            a64_ldp_x(b, 9, 10, R_SP, -16);
            if (op == OP_is_undefined) {
                a64_cmp_wi(b, 10, JS_TAG_UNDEFINED);
                a64_cset_w(b, 11, CC_EQ);
            } else if (op == OP_is_null) {
                a64_cmp_wi(b, 10, JS_TAG_NULL);
                a64_cset_w(b, 11, CC_EQ);
            } else {
                a64_subs_wi(b, 12, 10, JS_TAG_NULL);
                a64_cmp_wi(b, 12, 1);
                a64_cset_w(b, 11, CC_LS);
            }
            a64_mov_i64(b, 12, JS_TAG_BOOL);
            a64_stp_x(b, 11, 12, R_SP, -16);
            emit_free_val(b, &cx, 9, 10);
            break;
        }

        /* ---- Property Access via Compact Shared JSPropIC Stub (4 ins vs 38 ins!) ---- */
        case OP_get_field:
        case OP_get_field2: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                a64_mov_u32(b, 2, pos);
                a64_mov_u32(b, 3, my_slot);
                a64_bl_stub(b, &cx, (op == OP_get_field2) ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC);
                uint32_t exc = a64_cbz_x(b, 0, 0);
                pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B19, 1);
            } else {
                emit_abi_call4(b, &cx, ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_put_field: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                a64_mov_u32(b, 2, pos);
                a64_mov_u32(b, 3, my_slot);
                a64_bl_stub(b, &cx, PBT_STUB_PUT_FIELD_IC);
                uint32_t exc = a64_cbz_x(b, 0, 0);
                pbt_nb_add_fixup(b, exc, UINT32_MAX, FIX_B19, 1);
            } else {
                emit_abi_call4(b, &cx, ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_define_field: {
            uint32_t atom = rd_u32(pc);
            if (!(atom & 0x80000000u) && ic_slot < 1023u) ic_slot++;
            emit_abi_call4(b, &cx, ABI_OP_FIELD, pos, op);
            break;
        }

        /* ---- Array & Length Helpers ---- */
        case OP_get_length:
        case OP_get_array_el:
        case OP_get_array_el2:
        case OP_put_array_el:
        case OP_define_array_el:
            emit_abi_call4(b, &cx, ABI_OP_ARRAY, pos, op);
            break;

        /* ---- Function Calls ---- */
        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
        case OP_call: case OP_call_method: case OP_call_constructor: case OP_apply:
            emit_abi_call4(b, &cx, ABI_OP_CALL, pos, op);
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
            emit_abi_call4(b, &cx, ABI_OP_MISC, pos, op);
            break;

        /* ---- Any Remaining Rare Opcode: Instant OSR Bailout to QuickJS Interpreter ---- */
        default:
            emit_osr_bailout(b, lay, pos);
            break;
        }

        pos += (uint32_t)sz;
    }

    if (b->oom || b->failed) return false;

    /* ---- Shared Exception Epilogue (epilogue_id == 1) ---- */
    /* ABI helper already wrote exact st->sp and sf->cur_pc before returning NULL. */
    uint32_t ep_exc = b->count;
    a64_mov_u32(b, 9, 1); /* status = 1 (exception) */
    a64_str_w(b, 9, R_ST, lay->st_status);

    /* ---- Shared Return / Exit Epilogue (epilogue_id == 2) ---- */
    uint32_t ep_ret = b->count;
    a64_ldp_x(b, 27, 28, R_SP_HW, 80);
    a64_ldp_x(b, 25, 26, R_SP_HW, 64);
    a64_ldp_x(b, 23, 24, R_SP_HW, 48);
    a64_ldp_x(b, 21, 22, R_SP_HW, 32);
    a64_ldp_x(b, 19, 20, R_SP_HW, 16);
    a64_ldp_post(b, R_FP, R_LR, R_SP_HW, 96);
    a64_ret(b);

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
        if (f->kind == FIX_B26) a64_patch26(b, f->ins_idx, target_ins);
        else                    a64_patch19(b, f->ins_idx, target_ins);
    }
    return !b->oom && !b->failed;
}

const PbtNatvBackend pbt_backend_arm64 = {
    .arch = PBT_ARCH_ARM64,
    .name = "arm64",
    .emit_stubs = arm64_emit_stubs,
    .emit_func = arm64_emit_func
};
