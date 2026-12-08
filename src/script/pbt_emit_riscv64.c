/* Aster | PBT NATV RISC-V 64-bit (RV64IM/GC, LP64) Zero-Relocation PIC Emitter | 2026-12-08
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
    RV64_OP_COUNT
};

/* RISC-V registers:
 * x0=zero, x1=ra, x2=sp, x5..x7=t0..t2, x8..x9=s0..s1, x10..x17=a0..a7,
 * x18..x27=s2..s11, x28..x31=t3..t6.
 * Pinned callee-saved registers (LP64):
 * s0(x8)=st, s1(x9)=ctx, s2(x18)=sp, s3(x19)=var_buf, s4(x20)=arg_buf,
 * s5(x21)=abi, s6(x22)=b, s7(x23)=cpool, s8(x24)=var_refs, s9(x25)=sf. */
enum {
    RV_ZR    = 0,
    RV_RA    = 1,
    RV_SP_HW = 2,
    RV_T0    = 5,
    RV_T1    = 6,
    RV_T2    = 7,
    RV_ST    = 8,   /* s0 */
    RV_CTX   = 9,   /* s1 */
    RV_A0    = 10,
    RV_A1    = 11,
    RV_A2    = 12,
    RV_A3    = 13,
    RV_A4    = 14,
    RV_A5    = 15,
    RV_A6    = 16,
    RV_A7    = 17,
    RV_SP    = 18,  /* s2 */
    RV_VAR   = 19,  /* s3 */
    RV_ARG   = 20,  /* s4 */
    RV_ABI   = 21,  /* s5 */
    RV_BC    = 22,  /* s6 */
    RV_CPOOL = 23,  /* s7 */
    RV_VREFS = 24,  /* s8 */
    RV_SF    = 25,  /* s9 */
    RV_T3    = 28,
    RV_T4    = 29,
    RV_T5    = 30,
    RV_T6    = 31
};

enum {
    RV_F3_BEQ  = 0,
    RV_F3_BNE  = 1,
    RV_F3_BLT  = 4,
    RV_F3_BGE  = 5,
    RV_F3_BLTU = 6,
    RV_F3_BGEU = 7
};

enum {
    RV_FIX_J21 = 1
};

/* 64-bit ABI table slot byte offsets (8 bytes each). */
enum {
    RV64_ABI_FREE_VAL        = 0 * 8,
    RV64_ABI_POLL_INTERRUPTS = 1 * 8,
    RV64_ABI_OP_TO_BOOL      = 2 * 8,
    RV64_ABI_OP_BINOP        = 3 * 8,
    RV64_ABI_OP_UNOP         = 4 * 8,
    RV64_ABI_OP_LOC_ARITH    = 5 * 8,
    RV64_ABI_OP_FIELD        = 6 * 8,
    RV64_ABI_OP_ARRAY        = 7 * 8,
    RV64_ABI_OP_CALL         = 8 * 8,
    RV64_ABI_OP_MISC         = 9 * 8,
    RV64_ABI_OP_TDZ_ERROR    = 10 * 8
};

static inline uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int16_t  rd_i16(const uint8_t *p) { return (int16_t)rd_u16(p); }
static inline uint32_t rd_u32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline int32_t  rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }

static inline void rv_emit(PbtNatvBuf *b, uint32_t ins) { pbt_nb_emit(b, ins); }

/* ---- RV64IM Core Encoders ---- */
static inline uint32_t rv_enc_r(uint32_t f7, int rs2, int rs1, uint32_t f3, int rd, uint32_t op)
{ return (f7 << 25) | ((uint32_t)rs2 << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) | ((uint32_t)rd << 7) | op; }

static inline uint32_t rv_enc_i(int32_t imm12, int rs1, uint32_t f3, int rd, uint32_t op)
{ return (((uint32_t)imm12 & 0xfffu) << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) | ((uint32_t)rd << 7) | op; }

static inline uint32_t rv_enc_s(int32_t imm12, int rs2, int rs1, uint32_t f3)
{
    uint32_t u = (uint32_t)imm12 & 0xfffu;
    return ((u >> 5) << 25) | ((uint32_t)rs2 << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) | ((u & 0x1fu) << 7) | 0x23u;
}

static inline uint32_t rv_enc_b(int32_t rel_bytes, int rs2, int rs1, uint32_t f3)
{
    uint32_t u = (uint32_t)rel_bytes;
    return (((u >> 12) & 1u) << 31) | (((u >> 5) & 0x3fu) << 25) |
           ((uint32_t)rs2 << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) |
           (((u >> 1) & 0xfu) << 8) | (((u >> 11) & 1u) << 7) | 0x63u;
}

static inline uint32_t rv_enc_j(int32_t rel_bytes, int rd)
{
    uint32_t u = (uint32_t)rel_bytes;
    return (((u >> 20) & 1u) << 31) | (((u >> 1) & 0x3ffu) << 21) |
           (((u >> 11) & 1u) << 20) | (((u >> 12) & 0xffu) << 12) |
           ((uint32_t)rd << 7) | 0x6fu;
}

static inline void rv_lui(PbtNatvBuf *b, int rd, uint32_t imm_hi20)
{ rv_emit(b, (imm_hi20 & 0xfffff000u) | ((uint32_t)rd << 7) | 0x37u); }

static inline void rv_addi(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ rv_emit(b, rv_enc_i(imm12, rs1, 0, rd, 0x13u)); }
static inline void rv_addiw(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ rv_emit(b, rv_enc_i(imm12, rs1, 0, rd, 0x1bu)); }
static inline void rv_sltiu(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ rv_emit(b, rv_enc_i(imm12, rs1, 3, rd, 0x13u)); }
static inline void rv_xori(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ rv_emit(b, rv_enc_i(imm12, rs1, 4, rd, 0x13u)); }
static inline void rv_slli(PbtNatvBuf *b, int rd, int rs1, uint32_t sh)
{ rv_emit(b, rv_enc_i((int32_t)(sh & 63u), rs1, 1, rd, 0x13u)); }

static inline void rv_mov(PbtNatvBuf *b, int rd, int rs1) { rv_addi(b, rd, rs1, 0); }
static inline void rv_add(PbtNatvBuf *b, int rd, int rs1, int rs2) { rv_emit(b, rv_enc_r(0x00, rs2, rs1, 0, rd, 0x33u)); }
static inline void rv_sub(PbtNatvBuf *b, int rd, int rs1, int rs2) { rv_emit(b, rv_enc_r(0x20, rs2, rs1, 0, rd, 0x33u)); }
static inline void rv_slt(PbtNatvBuf *b, int rd, int rs1, int rs2) { rv_emit(b, rv_enc_r(0x00, rs2, rs1, 2, rd, 0x33u)); }
static inline void rv_xor(PbtNatvBuf *b, int rd, int rs1, int rs2) { rv_emit(b, rv_enc_r(0x00, rs2, rs1, 4, rd, 0x33u)); }
static inline void rv_or(PbtNatvBuf *b, int rd, int rs1, int rs2)  { rv_emit(b, rv_enc_r(0x00, rs2, rs1, 6, rd, 0x33u)); }
static inline void rv_and(PbtNatvBuf *b, int rd, int rs1, int rs2) { rv_emit(b, rv_enc_r(0x00, rs2, rs1, 7, rd, 0x33u)); }
static inline void rv_mul(PbtNatvBuf *b, int rd, int rs1, int rs2) { rv_emit(b, rv_enc_r(0x01, rs2, rs1, 0, rd, 0x33u)); }
static inline void rv_sllw(PbtNatvBuf *b, int rd, int rs1, int rs2){ rv_emit(b, rv_enc_r(0x00, rs2, rs1, 1, rd, 0x3bu)); }
static inline void rv_srlw(PbtNatvBuf *b, int rd, int rs1, int rs2){ rv_emit(b, rv_enc_r(0x00, rs2, rs1, 5, rd, 0x3bu)); }
static inline void rv_sraw(PbtNatvBuf *b, int rd, int rs1, int rs2){ rv_emit(b, rv_enc_r(0x20, rs2, rs1, 5, rd, 0x3bu)); }

static inline void rv_ld(PbtNatvBuf *b, int rd, int rs1, int32_t off)  { rv_emit(b, rv_enc_i(off, rs1, 3, rd, 0x03u)); }
static inline void rv_lw(PbtNatvBuf *b, int rd, int rs1, int32_t off)  { rv_emit(b, rv_enc_i(off, rs1, 2, rd, 0x03u)); }
static inline void rv_lhu(PbtNatvBuf *b, int rd, int rs1, int32_t off) { rv_emit(b, rv_enc_i(off, rs1, 5, rd, 0x03u)); }
static inline void rv_lbu(PbtNatvBuf *b, int rd, int rs1, int32_t off) { rv_emit(b, rv_enc_i(off, rs1, 4, rd, 0x03u)); }
static inline void rv_sd(PbtNatvBuf *b, int rs2, int rs1, int32_t off) { rv_emit(b, rv_enc_s(off, rs2, rs1, 3)); }
static inline void rv_sw(PbtNatvBuf *b, int rs2, int rs1, int32_t off) { rv_emit(b, rv_enc_s(off, rs2, rs1, 2)); }

static inline void rv_jalr(PbtNatvBuf *b, int rd, int rs1, int32_t imm) { rv_emit(b, rv_enc_i(imm, rs1, 0, rd, 0x67u)); }
static inline void rv_ret(PbtNatvBuf *b) { rv_jalr(b, RV_ZR, RV_RA, 0); }

static void rv_li32(PbtNatvBuf *b, int rd, int32_t val)
{
    if (val >= -2048 && val <= 2047) {
        rv_addi(b, rd, RV_ZR, val);
        return;
    }
    uint32_t hi = (uint32_t)(val + 0x800) & ~0xfffu;
    int32_t lo = val - (int32_t)hi;
    rv_lui(b, rd, hi);
    if (lo != 0) rv_addiw(b, rd, rd, lo);
}

static inline uint32_t rv_bcc(PbtNatvBuf *b, uint32_t f3, int rs1, int rs2, int32_t rel_bytes)
{ uint32_t idx = b->count; rv_emit(b, rv_enc_b(rel_bytes, rs2, rs1, f3)); return idx; }

static inline uint32_t rv_jal(PbtNatvBuf *b, int rd, int32_t rel_bytes)
{ uint32_t idx = b->count; rv_emit(b, rv_enc_j(rel_bytes, rd)); return idx; }

static inline void rv_patch_b(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = ((int32_t)target_ins - (int32_t)ins_idx) * 4;
    if (rel < -4096 || rel > 4094) { b->failed = true; return; }
    uint32_t orig = b->code[ins_idx];
    uint32_t f3 = (orig >> 12) & 7u;
    int rs1 = (int)((orig >> 15) & 31u);
    int rs2 = (int)((orig >> 20) & 31u);
    b->code[ins_idx] = rv_enc_b(rel, rs2, rs1, f3);
}

static inline void rv_patch_j(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = ((int32_t)target_ins - (int32_t)ins_idx) * 4;
    if (rel < -(1 << 20) || rel >= (1 << 20)) { b->failed = true; return; }
    int rd = (int)((b->code[ins_idx] >> 7) & 31u);
    b->code[ins_idx] = rv_enc_j(rel, rd);
}

static inline void rv_call_abs(PbtNatvBuf *b, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = ((int32_t)target_abs_ins - (int32_t)cur_abs_ins) * 4;
    if (rel < -(1 << 20) || rel >= (1 << 20)) { b->failed = true; return; }
    rv_jal(b, RV_RA, rel);
}

static inline void rv_j_abs(PbtNatvBuf *b, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = ((int32_t)target_abs_ins - (int32_t)cur_abs_ins) * 4;
    if (rel < -(1 << 20) || rel >= (1 << 20)) { b->failed = true; return; }
    rv_jal(b, RV_ZR, rel);
}

/* Long conditional branch via inverted B-type +8 over JAL x0, target (±1 MiB range). */
static inline void rv_long_bcc_fixup(PbtNatvBuf *b, uint32_t inv_f3, int rs1, int rs2,
                                     uint32_t target_bc, uint8_t epilogue_id)
{
    rv_bcc(b, inv_f3, rs1, rs2, 8);
    uint32_t j = rv_jal(b, RV_ZR, 0);
    pbt_nb_add_fixup(b, j, target_bc, RV_FIX_J21, epilogue_id);
}

/* ---- High-Level QuickJS Value Helpers (LP64 JSValue: u at +0, tag at +8) ---- */

static void emit_load_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    uint32_t off = idx * 16u;
    if (off + 8u <= 2047u) {
        rv_ld(b, r_u, base, (int32_t)off);
        rv_ld(b, r_tag, base, (int32_t)(off + 8u));
    } else {
        rv_li32(b, RV_T6, (int32_t)off);
        rv_add(b, RV_T6, base, RV_T6);
        rv_ld(b, r_u, RV_T6, 0);
        rv_ld(b, r_tag, RV_T6, 8);
    }
}

static void emit_store_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    uint32_t off = idx * 16u;
    if (off + 8u <= 2047u) {
        rv_sd(b, r_u, base, (int32_t)off);
        rv_sd(b, r_tag, base, (int32_t)(off + 8u));
    } else {
        rv_li32(b, RV_T6, (int32_t)off);
        rv_add(b, RV_T6, base, RV_T6);
        rv_sd(b, r_u, RV_T6, 0);
        rv_sd(b, r_tag, RV_T6, 8);
    }
}

static inline void emit_push_pair(PbtNatvBuf *b, int r_u, int r_tag)
{
    rv_sd(b, r_u, RV_SP, 0);
    rv_sd(b, r_tag, RV_SP, 8);
    rv_addi(b, RV_SP, RV_SP, 16);
}

static inline void emit_pop_pair(PbtNatvBuf *b, int r_u, int r_tag)
{
    rv_addi(b, RV_SP, RV_SP, -16);
    rv_ld(b, r_u, RV_SP, 0);
    rv_ld(b, r_tag, RV_SP, 8);
}

typedef struct {
    const PbtNatvStubs *stubs;
    uint32_t func_base;
} Rv64Ctx;

static inline void rv_call_stub(PbtNatvBuf *b, const Rv64Ctx *cx, PbtStubId id)
{ rv_call_abs(b, cx->func_base + b->count, cx->stubs->ins[id]); }

/* Refcounted iff tag in [-9..-1], i.e. (uint64_t)(tag + 9) < 9. Clobbers t4, t5. */
static inline uint32_t emit_skip_if_not_refcounted(PbtNatvBuf *b, int r_tag)
{
    rv_addi(b, RV_T4, r_tag, 9);
    rv_addi(b, RV_T5, RV_ZR, 9);
    return rv_bcc(b, RV_F3_BGEU, RV_T4, RV_T5, 0);
}

static void emit_dup_val(PbtNatvBuf *b, const Rv64Ctx *cx, int r_u, int r_tag)
{
    uint32_t skip = emit_skip_if_not_refcounted(b, r_tag);
    if (r_u == RV_A0 && r_tag == RV_A1) {
        rv_call_stub(b, cx, PBT_STUB_DUP_01);
    } else if (r_u == RV_T2 && r_tag == RV_T3) {
        rv_call_stub(b, cx, PBT_STUB_DUP_23);
    } else {
        rv_lw(b, RV_T4, r_u, -4);
        rv_addiw(b, RV_T4, RV_T4, 1);
        rv_sw(b, RV_T4, r_u, -4);
    }
    rv_patch_b(b, skip, b->count);
}

static void emit_free_val(PbtNatvBuf *b, const Rv64Ctx *cx, int r_u, int r_tag)
{
    uint32_t skip = emit_skip_if_not_refcounted(b, r_tag);
    if (r_u != RV_A0) rv_mov(b, RV_A0, r_u);
    if (r_tag != RV_A1) rv_mov(b, RV_A1, r_tag);
    rv_call_stub(b, cx, PBT_STUB_FREE_01);
    rv_patch_b(b, skip, b->count);
}

static void emit_abi_call4(PbtNatvBuf *b, const Rv64Ctx *cx, uint32_t abi_off, uint32_t pc_off, uint32_t opcode)
{
    rv_li32(b, RV_A2, (int32_t)pc_off);
    rv_li32(b, RV_A3, (int32_t)opcode);
    rv_li32(b, RV_A7, (int32_t)abi_off);
    rv_call_stub(b, cx, PBT_STUB_ABI_CALL);
    rv_long_bcc_fixup(b, RV_F3_BNE, RV_A0, RV_ZR, UINT32_MAX, 1);
}

static bool riscv64_emit_stubs(PbtNatvBuf *b, const AsterQJSLayout *lay, PbtNatvStubs *out)
{
    if (lay->ptr_size != 8 || lay->jsvalue_size != 16 || lay->jsvalue_tag_off != 8)
        return false;

    /* 1. PBT_STUB_DUP_01: (a0, a1) refcount++ */
    out->ins[PBT_STUB_DUP_01] = b->count;
    rv_lw(b, RV_T4, RV_A0, -4);
    rv_addiw(b, RV_T4, RV_T4, 1);
    rv_sw(b, RV_T4, RV_A0, -4);
    rv_ret(b);

    /* 2. PBT_STUB_DUP_23: (t2, t3) refcount++ */
    out->ins[PBT_STUB_DUP_23] = b->count;
    rv_lw(b, RV_T4, RV_T2, -4);
    rv_addiw(b, RV_T4, RV_T4, 1);
    rv_sw(b, RV_T4, RV_T2, -4);
    rv_ret(b);

    /* 3. PBT_STUB_FREE_01: (a0=ptr, a1=tag) refcount--; slow abi->free_val(ctx, ptr, tag) */
    out->ins[PBT_STUB_FREE_01] = b->count;
    rv_lw(b, RV_T4, RV_A0, -4);
    rv_addiw(b, RV_T4, RV_T4, -1);
    rv_sw(b, RV_T4, RV_A0, -4);
    uint32_t slow_free = rv_bcc(b, RV_F3_BGE, RV_ZR, RV_T4, 0); /* 0 >= rc => rc <= 0 */
    rv_ret(b);
    rv_patch_b(b, slow_free, b->count);
    rv_addi(b, RV_SP_HW, RV_SP_HW, -16);
    rv_sd(b, RV_RA, RV_SP_HW, 0);
    rv_mov(b, RV_A2, RV_A1);
    rv_mov(b, RV_A1, RV_A0);
    rv_mov(b, RV_A0, RV_CTX);
    rv_ld(b, RV_T4, RV_ABI, RV64_ABI_FREE_VAL);
    rv_jalr(b, RV_RA, RV_T4, 0);
    rv_ld(b, RV_RA, RV_SP_HW, 0);
    rv_addi(b, RV_SP_HW, RV_SP_HW, 16);
    rv_ret(b);

    /* 4. PBT_STUB_ABI_CALL: a7=abi_off, a2=pc_off, a3=op -> RV_SP=a0, returns a0 */
    out->ins[PBT_STUB_ABI_CALL] = b->count;
    rv_addi(b, RV_SP_HW, RV_SP_HW, -16);
    rv_sd(b, RV_RA, RV_SP_HW, 0);
    rv_mov(b, RV_A0, RV_ST);
    rv_mov(b, RV_A1, RV_SP);
    rv_add(b, RV_T4, RV_ABI, RV_A7);
    rv_ld(b, RV_T4, RV_T4, 0);
    rv_jalr(b, RV_RA, RV_T4, 0);
    rv_mov(b, RV_SP, RV_A0);
    rv_ld(b, RV_RA, RV_SP_HW, 0);
    rv_addi(b, RV_SP_HW, RV_SP_HW, 16);
    rv_ret(b);

    /* 5. PBT_STUB_TO_BOOL: popped (t0=u, t1=tag) with tag > 1 -> a0 = 0/1 or -1 (exc) */
    out->ins[PBT_STUB_TO_BOOL] = b->count;
    rv_addi(b, RV_T2, RV_T1, -2);
    rv_addi(b, RV_T3, RV_ZR, 2);
    uint32_t not_nu = rv_bcc(b, RV_F3_BGEU, RV_T2, RV_T3, 0);
    rv_mov(b, RV_A0, RV_ZR);
    rv_ret(b);
    rv_patch_b(b, not_nu, b->count);
    rv_addi(b, RV_SP_HW, RV_SP_HW, -16);
    rv_sd(b, RV_RA, RV_SP_HW, 0);
    emit_push_pair(b, RV_T0, RV_T1);
    rv_mov(b, RV_A0, RV_ST);
    rv_mov(b, RV_A1, RV_SP);
    rv_ld(b, RV_T4, RV_ABI, RV64_ABI_OP_TO_BOOL);
    rv_jalr(b, RV_RA, RV_T4, 0);
    rv_addi(b, RV_SP, RV_SP, -16);
    rv_ld(b, RV_RA, RV_SP_HW, 0);
    rv_addi(b, RV_SP_HW, RV_SP_HW, 16);
    rv_ret(b);

    /* 6 & 7. PBT_STUB_GET_FIELD_IC / PBT_STUB_GET_FIELD2_IC: a2=pc_off, a3=slot -> a0!=0 on ok */
    for (int is2 = 0; is2 < 2; ++is2) {
        out->ins[is2 ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC] = b->count;
        rv_ld(b, RV_T0, RV_SP, -16); /* obj_u */
        rv_ld(b, RV_T1, RV_SP, -8);  /* obj_tag */
        rv_addi(b, RV_T4, RV_ZR, -1); /* JS_TAG_OBJECT = -1 */
        uint32_t m1 = rv_bcc(b, RV_F3_BNE, RV_T1, RV_T4, 0);
        rv_ld(b, RV_T2, RV_BC, lay->bc_ic);
        uint32_t m2 = rv_bcc(b, RV_F3_BEQ, RV_T2, RV_ZR, 0);
        rv_lhu(b, RV_T3, RV_BC, lay->bc_ic_count);
        uint32_t m3 = rv_bcc(b, RV_F3_BGEU, RV_A3, RV_T3, 0); /* slot >= ic_count */
        rv_li32(b, RV_T3, lay->prop_ic_size);
        rv_mul(b, RV_T3, RV_A3, RV_T3);
        rv_add(b, RV_T2, RV_T2, RV_T3); /* t2 = &aster_ic[slot] */
        rv_lbu(b, RV_T3, RV_T2, lay->ic_flags);
        rv_addi(b, RV_T4, RV_ZR, 1);
        uint32_t m4 = rv_bcc(b, RV_F3_BNE, RV_T3, RV_T4, 0);
        rv_ld(b, RV_T3, RV_T0, lay->obj_shape);
        rv_lw(b, RV_T3, RV_T3, lay->shape_id);
        rv_lw(b, RV_T4, RV_T2, lay->ic_shape_id);
        uint32_t m5 = rv_bcc(b, RV_F3_BNE, RV_T3, RV_T4, 0);
        /* HIT! */
        rv_lhu(b, RV_T3, RV_T2, lay->ic_idx);
        rv_ld(b, RV_T4, RV_T0, lay->obj_prop);
        rv_slli(b, RV_T3, RV_T3, 4);
        rv_add(b, RV_T4, RV_T4, RV_T3);
        rv_ld(b, RV_T2, RV_T4, 0); /* prop_u */
        rv_ld(b, RV_T3, RV_T4, 8); /* prop_tag */
        uint32_t ndup = emit_skip_if_not_refcounted(b, RV_T3);
        rv_lw(b, RV_T4, RV_T2, -4);
        rv_addiw(b, RV_T4, RV_T4, 1);
        rv_sw(b, RV_T4, RV_T2, -4);
        rv_patch_b(b, ndup, b->count);
        if (is2) {
            emit_push_pair(b, RV_T2, RV_T3);
            rv_mov(b, RV_A0, RV_SP);
            rv_ret(b);
        } else {
            rv_sd(b, RV_T2, RV_SP, -16);
            rv_sd(b, RV_T3, RV_SP, -8);
            uint32_t nfree = emit_skip_if_not_refcounted(b, RV_T1);
            rv_addi(b, RV_SP_HW, RV_SP_HW, -16);
            rv_sd(b, RV_RA, RV_SP_HW, 0);
            rv_mov(b, RV_A0, RV_T0);
            rv_mov(b, RV_A1, RV_T1);
            rv_call_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
            rv_ld(b, RV_RA, RV_SP_HW, 0);
            rv_addi(b, RV_SP_HW, RV_SP_HW, 16);
            rv_patch_b(b, nfree, b->count);
            rv_mov(b, RV_A0, RV_SP);
            rv_ret(b);
        }
        uint32_t miss = b->count;
        rv_patch_b(b, m1, miss);
        rv_patch_b(b, m2, miss);
        rv_patch_b(b, m3, miss);
        rv_patch_b(b, m4, miss);
        rv_patch_b(b, m5, miss);
        rv_li32(b, RV_A3, is2 ? OP_get_field2 : OP_get_field);
        rv_li32(b, RV_A7, RV64_ABI_OP_FIELD);
        rv_j_abs(b, b->count, out->ins[PBT_STUB_ABI_CALL]);
    }

    /* 8. PBT_STUB_PUT_FIELD_IC: a2=pc_off, a3=slot -> a0!=0 on ok */
    out->ins[PBT_STUB_PUT_FIELD_IC] = b->count;
    rv_ld(b, RV_T0, RV_SP, -32); /* obj_u */
    rv_ld(b, RV_T1, RV_SP, -24); /* obj_tag */
    rv_addi(b, RV_T4, RV_ZR, -1);
    uint32_t pm1 = rv_bcc(b, RV_F3_BNE, RV_T1, RV_T4, 0);
    rv_ld(b, RV_T2, RV_BC, lay->bc_ic);
    uint32_t pm2 = rv_bcc(b, RV_F3_BEQ, RV_T2, RV_ZR, 0);
    rv_lhu(b, RV_T3, RV_BC, lay->bc_ic_count);
    uint32_t pm3 = rv_bcc(b, RV_F3_BGEU, RV_A3, RV_T3, 0);
    rv_li32(b, RV_T3, lay->prop_ic_size);
    rv_mul(b, RV_T3, RV_A3, RV_T3);
    rv_add(b, RV_T2, RV_T2, RV_T3);
    rv_lbu(b, RV_T3, RV_T2, lay->ic_flags);
    rv_addi(b, RV_T4, RV_ZR, 3);
    uint32_t pm4 = rv_bcc(b, RV_F3_BNE, RV_T3, RV_T4, 0);
    rv_ld(b, RV_T3, RV_T0, lay->obj_shape);
    rv_lw(b, RV_T3, RV_T3, lay->shape_id);
    rv_lw(b, RV_T4, RV_T2, lay->ic_shape_id);
    uint32_t pm5 = rv_bcc(b, RV_F3_BNE, RV_T3, RV_T4, 0);
    /* HIT! */
    rv_lhu(b, RV_T3, RV_T2, lay->ic_idx);
    rv_ld(b, RV_T4, RV_T0, lay->obj_prop);
    rv_slli(b, RV_T3, RV_T3, 4);
    rv_add(b, RV_T4, RV_T4, RV_T3);
    rv_ld(b, RV_T2, RV_T4, 0); /* old_u */
    rv_ld(b, RV_T3, RV_T4, 8); /* old_tag */
    rv_ld(b, RV_A4, RV_SP, -16); /* val_u */
    rv_ld(b, RV_A5, RV_SP, -8);  /* val_tag */
    rv_sd(b, RV_A4, RV_T4, 0);
    rv_sd(b, RV_A5, RV_T4, 8);
    rv_addi(b, RV_SP, RV_SP, -32);
    rv_addi(b, RV_SP_HW, RV_SP_HW, -32);
    rv_sd(b, RV_RA, RV_SP_HW, 0);
    rv_sd(b, RV_T0, RV_SP_HW, 8);
    rv_sd(b, RV_T1, RV_SP_HW, 16);
    uint32_t nf1 = emit_skip_if_not_refcounted(b, RV_T3);
    rv_mov(b, RV_A0, RV_T2);
    rv_mov(b, RV_A1, RV_T3);
    rv_call_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
    rv_patch_b(b, nf1, b->count);
    rv_ld(b, RV_A0, RV_SP_HW, 8);
    rv_ld(b, RV_A1, RV_SP_HW, 16);
    uint32_t nf2 = emit_skip_if_not_refcounted(b, RV_A1);
    rv_call_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
    rv_patch_b(b, nf2, b->count);
    rv_ld(b, RV_RA, RV_SP_HW, 0);
    rv_addi(b, RV_SP_HW, RV_SP_HW, 32);
    rv_mov(b, RV_A0, RV_SP);
    rv_ret(b);
    uint32_t pmiss = b->count;
    rv_patch_b(b, pm1, pmiss);
    rv_patch_b(b, pm2, pmiss);
    rv_patch_b(b, pm3, pmiss);
    rv_patch_b(b, pm4, pmiss);
    rv_patch_b(b, pm5, pmiss);
    rv_li32(b, RV_A3, OP_put_field);
    rv_li32(b, RV_A7, RV64_ABI_OP_FIELD);
    rv_j_abs(b, b->count, out->ins[PBT_STUB_ABI_CALL]);

    return !b->oom && !b->failed;
}

static void emit_osr_bailout(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t pc_off)
{
    rv_ld(b, RV_T0, RV_BC, lay->bc_buf);
    if (pc_off <= 2047u) {
        rv_addi(b, RV_T0, RV_T0, (int32_t)pc_off);
    } else {
        rv_li32(b, RV_T1, (int32_t)pc_off);
        rv_add(b, RV_T0, RV_T0, RV_T1);
    }
    rv_sd(b, RV_T0, RV_ST, lay->st_bailout_pc);
    rv_sd(b, RV_SP, RV_ST, lay->st_sp);
    rv_addi(b, RV_T0, RV_ZR, 2);
    rv_sw(b, RV_T0, RV_ST, lay->st_status);
    uint32_t j = rv_jal(b, RV_ZR, 0);
    pbt_nb_add_fixup(b, j, UINT32_MAX, RV_FIX_J21, 2);
}

static void emit_interrupt_check(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t cur_pc_off, uint32_t op_size)
{
    rv_lw(b, RV_T0, RV_CTX, lay->ctx_interrupt_counter);
    rv_addiw(b, RV_T0, RV_T0, -1);
    rv_sw(b, RV_T0, RV_CTX, lay->ctx_interrupt_counter);
    uint32_t ok = rv_bcc(b, RV_F3_BLT, RV_ZR, RV_T0, 0); /* 0 < counter => counter > 0 */
    rv_ld(b, RV_T0, RV_BC, lay->bc_buf);
    uint32_t next_off = cur_pc_off + op_size;
    if (next_off <= 2047u) rv_addi(b, RV_T0, RV_T0, (int32_t)next_off);
    else { rv_li32(b, RV_T1, (int32_t)next_off); rv_add(b, RV_T0, RV_T0, RV_T1); }
    rv_sd(b, RV_T0, RV_SF, lay->sf_cur_pc);
    rv_sd(b, RV_SP, RV_ST, lay->st_sp);
    rv_mov(b, RV_A0, RV_CTX);
    rv_ld(b, RV_T4, RV_ABI, RV64_ABI_POLL_INTERRUPTS);
    rv_jalr(b, RV_RA, RV_T4, 0);
    rv_long_bcc_fixup(b, RV_F3_BEQ, RV_A0, RV_ZR, UINT32_MAX, 1);
    rv_patch_b(b, ok, b->count);
}

static void emit_push_i32(PbtNatvBuf *b, int32_t v)
{
    rv_li32(b, RV_A0, v);
    rv_sd(b, RV_A0, RV_SP, 0);
    rv_sd(b, RV_ZR, RV_SP, 8); /* JS_TAG_INT == 0 */
    rv_addi(b, RV_SP, RV_SP, 16);
}

static void emit_push_special(PbtNatvBuf *b, int32_t tag, uint32_t val)
{
    rv_li32(b, RV_A0, (int32_t)val);
    rv_li32(b, RV_A1, tag);
    emit_push_pair(b, RV_A0, RV_A1);
}

static void emit_get_slot(PbtNatvBuf *b, const Rv64Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, RV_A0, RV_A1);
    emit_dup_val(b, cx, RV_A0, RV_A1);
    emit_push_pair(b, RV_A0, RV_A1);
}

static void emit_put_slot(PbtNatvBuf *b, const Rv64Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, RV_T0, RV_T1);
    emit_pop_pair(b, RV_T2, RV_T3);
    emit_store_slot(b, base, idx, RV_T2, RV_T3);
    emit_free_val(b, cx, RV_T0, RV_T1);
}

static void emit_set_slot(PbtNatvBuf *b, const Rv64Ctx *cx, int base, uint32_t idx)
{
    rv_ld(b, RV_T2, RV_SP, -16);
    rv_ld(b, RV_T3, RV_SP, -8);
    emit_dup_val(b, cx, RV_T2, RV_T3);
    emit_load_slot(b, base, idx, RV_T0, RV_T1);
    emit_store_slot(b, base, idx, RV_T2, RV_T3);
    emit_free_val(b, cx, RV_T0, RV_T1);
}

static void emit_load_var_ref_ptr(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t idx, int r_pv)
{
    uint32_t off = idx * 8u;
    if (off <= 2047u) {
        rv_ld(b, r_pv, RV_VREFS, (int32_t)off);
    } else {
        rv_li32(b, RV_T6, (int32_t)off);
        rv_add(b, RV_T6, RV_VREFS, RV_T6);
        rv_ld(b, r_pv, RV_T6, 0);
    }
    rv_ld(b, r_pv, r_pv, lay->var_ref_pvalue);
}

static void emit_tdz_call(PbtNatvBuf *b, uint32_t pos)
{
    rv_mov(b, RV_A0, RV_ST);
    rv_mov(b, RV_A1, RV_SP);
    rv_li32(b, RV_A2, (int32_t)pos);
    rv_ld(b, RV_T4, RV_ABI, RV64_ABI_OP_TDZ_ERROR);
    rv_jalr(b, RV_RA, RV_T4, 0);
    uint32_t j = rv_jal(b, RV_ZR, 0);
    pbt_nb_add_fixup(b, j, UINT32_MAX, RV_FIX_J21, 1);
}

static bool riscv64_emit_func(PbtNatvBuf *b, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                              const PbtNatvStubs *stubs, uint32_t func_base_ins)
{
    if (lay->ptr_size != 8 || lay->jsvalue_size != 16 || lay->jsvalue_tag_off != 8)
        return false;
    Rv64Ctx cx = { .stubs = stubs, .func_base = func_base_ins };

    /* ---- Prologue (96 bytes, 16-byte aligned) ---- */
    rv_addi(b, RV_SP_HW, RV_SP_HW, -96);
    rv_sd(b, RV_RA,    RV_SP_HW, 0);
    rv_sd(b, RV_ST,    RV_SP_HW, 8);
    rv_sd(b, RV_CTX,   RV_SP_HW, 16);
    rv_sd(b, RV_SP,    RV_SP_HW, 24);
    rv_sd(b, RV_VAR,   RV_SP_HW, 32);
    rv_sd(b, RV_ARG,   RV_SP_HW, 40);
    rv_sd(b, RV_ABI,   RV_SP_HW, 48);
    rv_sd(b, RV_BC,    RV_SP_HW, 56);
    rv_sd(b, RV_CPOOL, RV_SP_HW, 64);
    rv_sd(b, RV_VREFS, RV_SP_HW, 72);
    rv_sd(b, RV_SF,    RV_SP_HW, 80);

    rv_mov(b, RV_ST, RV_A0);
    rv_ld(b, RV_CTX,   RV_ST, lay->st_ctx);
    rv_ld(b, RV_SF,    RV_ST, lay->st_sf);
    rv_ld(b, RV_SP,    RV_ST, lay->st_sp);
    rv_ld(b, RV_BC,    RV_ST, lay->st_b);
    rv_ld(b, RV_ABI,   RV_ST, lay->st_abi);
    rv_ld(b, RV_VREFS, RV_ST, lay->st_var_refs);
    rv_ld(b, RV_VAR,   RV_SF, lay->sf_var_buf);
    rv_ld(b, RV_ARG,   RV_SF, lay->sf_arg_buf);
    rv_ld(b, RV_CPOOL, RV_BC, lay->bc_cpool);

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
        case OP_push_i8:  emit_push_i32(b, (int8_t)pc[0]); break;
        case OP_push_i16: emit_push_i32(b, rd_i16(pc)); break;
        case OP_push_i32: emit_push_i32(b, rd_i32(pc)); break;
        case OP_undefined:  emit_push_special(b, JS_TAG_UNDEFINED, 0); break;
        case OP_null:       emit_push_special(b, JS_TAG_NULL, 0); break;
        case OP_push_false: emit_push_special(b, JS_TAG_BOOL, 0); break;
        case OP_push_true:  emit_push_special(b, JS_TAG_BOOL, 1); break;
        case OP_push_const8:
        case OP_push_const: {
            uint32_t idx = (op == OP_push_const8) ? pc[0] : rd_u32(pc);
            emit_load_slot(b, RV_CPOOL, idx, RV_A0, RV_A1);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            emit_push_pair(b, RV_A0, RV_A1);
            break;
        }

        /* ---- Stack Manipulation ---- */
        case OP_drop:
            emit_pop_pair(b, RV_T0, RV_T1);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        case OP_nip:
            rv_ld(b, RV_T0, RV_SP, -32); rv_ld(b, RV_T1, RV_SP, -24);
            rv_ld(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_sd(b, RV_T2, RV_SP, -32); rv_sd(b, RV_T3, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        case OP_nip1:
            rv_ld(b, RV_T0, RV_SP, -48); rv_ld(b, RV_T1, RV_SP, -40);
            rv_ld(b, RV_T2, RV_SP, -32); rv_ld(b, RV_T3, RV_SP, -24);
            rv_sd(b, RV_T2, RV_SP, -48); rv_sd(b, RV_T3, RV_SP, -40);
            rv_ld(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_sd(b, RV_T2, RV_SP, -32); rv_sd(b, RV_T3, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        case OP_dup:
            rv_ld(b, RV_A0, RV_SP, -16); rv_ld(b, RV_A1, RV_SP, -8);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            emit_push_pair(b, RV_A0, RV_A1);
            break;
        case OP_dup1:
            rv_ld(b, RV_A0, RV_SP, -16); rv_ld(b, RV_A1, RV_SP, -8);
            rv_sd(b, RV_A0, RV_SP, 0);   rv_sd(b, RV_A1, RV_SP, 8);
            rv_ld(b, RV_A0, RV_SP, -32); rv_ld(b, RV_A1, RV_SP, -24);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            rv_sd(b, RV_A0, RV_SP, -16); rv_sd(b, RV_A1, RV_SP, -8);
            rv_addi(b, RV_SP, RV_SP, 16);
            break;
        case OP_dup2:
            rv_ld(b, RV_A0, RV_SP, -32); rv_ld(b, RV_A1, RV_SP, -24);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            rv_sd(b, RV_A0, RV_SP, 0);   rv_sd(b, RV_A1, RV_SP, 8);
            rv_ld(b, RV_A0, RV_SP, -16); rv_ld(b, RV_A1, RV_SP, -8);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            rv_sd(b, RV_A0, RV_SP, 16);  rv_sd(b, RV_A1, RV_SP, 24);
            rv_addi(b, RV_SP, RV_SP, 32);
            break;
        case OP_swap:
            rv_ld(b, RV_A0, RV_SP, -32); rv_ld(b, RV_A1, RV_SP, -24);
            rv_ld(b, RV_A2, RV_SP, -16); rv_ld(b, RV_A3, RV_SP, -8);
            rv_sd(b, RV_A2, RV_SP, -32); rv_sd(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A0, RV_SP, -16); rv_sd(b, RV_A1, RV_SP, -8);
            break;
        case OP_insert2:
            rv_ld(b, RV_A0, RV_SP, -16); rv_ld(b, RV_A1, RV_SP, -8);
            rv_ld(b, RV_A2, RV_SP, -32); rv_ld(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A0, RV_SP, 0);   rv_sd(b, RV_A1, RV_SP, 8);
            rv_sd(b, RV_A2, RV_SP, -16); rv_sd(b, RV_A3, RV_SP, -8);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            rv_sd(b, RV_A0, RV_SP, -32); rv_sd(b, RV_A1, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, 16);
            break;
        case OP_insert3:
            rv_ld(b, RV_A0, RV_SP, -16); rv_ld(b, RV_A1, RV_SP, -8);
            rv_sd(b, RV_A0, RV_SP, 0);   rv_sd(b, RV_A1, RV_SP, 8);
            rv_ld(b, RV_A2, RV_SP, -32); rv_ld(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A2, RV_SP, -16); rv_sd(b, RV_A3, RV_SP, -8);
            rv_ld(b, RV_A2, RV_SP, -48); rv_ld(b, RV_A3, RV_SP, -40);
            rv_sd(b, RV_A2, RV_SP, -32); rv_sd(b, RV_A3, RV_SP, -24);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            rv_sd(b, RV_A0, RV_SP, -48); rv_sd(b, RV_A1, RV_SP, -40);
            rv_addi(b, RV_SP, RV_SP, 16);
            break;
        case OP_perm3:
            rv_ld(b, RV_A0, RV_SP, -48); rv_ld(b, RV_A1, RV_SP, -40);
            rv_ld(b, RV_A2, RV_SP, -32); rv_ld(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A2, RV_SP, -48); rv_sd(b, RV_A3, RV_SP, -40);
            rv_sd(b, RV_A0, RV_SP, -32); rv_sd(b, RV_A1, RV_SP, -24);
            break;
        case OP_rot3l:
            rv_ld(b, RV_A0, RV_SP, -48); rv_ld(b, RV_A1, RV_SP, -40);
            rv_ld(b, RV_A2, RV_SP, -32); rv_ld(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A2, RV_SP, -48); rv_sd(b, RV_A3, RV_SP, -40);
            rv_ld(b, RV_A2, RV_SP, -16); rv_ld(b, RV_A3, RV_SP, -8);
            rv_sd(b, RV_A2, RV_SP, -32); rv_sd(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A0, RV_SP, -16); rv_sd(b, RV_A1, RV_SP, -8);
            break;
        case OP_rot3r:
            rv_ld(b, RV_A0, RV_SP, -16); rv_ld(b, RV_A1, RV_SP, -8);
            rv_ld(b, RV_A2, RV_SP, -32); rv_ld(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A2, RV_SP, -16); rv_sd(b, RV_A3, RV_SP, -8);
            rv_ld(b, RV_A2, RV_SP, -48); rv_ld(b, RV_A3, RV_SP, -40);
            rv_sd(b, RV_A2, RV_SP, -32); rv_sd(b, RV_A3, RV_SP, -24);
            rv_sd(b, RV_A0, RV_SP, -48); rv_sd(b, RV_A1, RV_SP, -40);
            break;

        /* ---- Locals, Args & Closure VarRefs ---- */
        case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
            emit_get_slot(b, &cx, RV_VAR, (uint32_t)(op - OP_get_loc0)); break;
        case OP_get_loc8: emit_get_slot(b, &cx, RV_VAR, pc[0]); break;
        case OP_get_loc:  emit_get_slot(b, &cx, RV_VAR, rd_u16(pc)); break;
        case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
            emit_put_slot(b, &cx, RV_VAR, (uint32_t)(op - OP_put_loc0)); break;
        case OP_put_loc8: emit_put_slot(b, &cx, RV_VAR, pc[0]); break;
        case OP_put_loc:  emit_put_slot(b, &cx, RV_VAR, rd_u16(pc)); break;
        case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
            emit_set_slot(b, &cx, RV_VAR, (uint32_t)(op - OP_set_loc0)); break;
        case OP_set_loc8: emit_set_slot(b, &cx, RV_VAR, pc[0]); break;
        case OP_set_loc:  emit_set_slot(b, &cx, RV_VAR, rd_u16(pc)); break;

        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
            emit_get_slot(b, &cx, RV_ARG, (uint32_t)(op - OP_get_arg0)); break;
        case OP_get_arg:  emit_get_slot(b, &cx, RV_ARG, rd_u16(pc)); break;
        case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3:
            emit_put_slot(b, &cx, RV_ARG, (uint32_t)(op - OP_put_arg0)); break;
        case OP_put_arg:  emit_put_slot(b, &cx, RV_ARG, rd_u16(pc)); break;
        case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3:
            emit_set_slot(b, &cx, RV_ARG, (uint32_t)(op - OP_set_arg0)); break;
        case OP_set_arg:  emit_set_slot(b, &cx, RV_ARG, rd_u16(pc)); break;

        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
        case OP_get_var_ref: {
            uint32_t idx = (op == OP_get_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_get_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, RV_A6);
            rv_ld(b, RV_A0, RV_A6, 0); rv_ld(b, RV_A1, RV_A6, 8);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            emit_push_pair(b, RV_A0, RV_A1);
            break;
        }
        case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3:
        case OP_put_var_ref: {
            uint32_t idx = (op == OP_put_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_put_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, RV_A6);
            rv_ld(b, RV_T0, RV_A6, 0); rv_ld(b, RV_T1, RV_A6, 8);
            emit_pop_pair(b, RV_T2, RV_T3);
            rv_sd(b, RV_T2, RV_A6, 0); rv_sd(b, RV_T3, RV_A6, 8);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        }
        case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3:
        case OP_set_var_ref: {
            uint32_t idx = (op == OP_set_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_set_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, RV_A6);
            rv_ld(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            emit_dup_val(b, &cx, RV_T2, RV_T3);
            rv_ld(b, RV_T0, RV_A6, 0); rv_ld(b, RV_T1, RV_A6, 8);
            rv_sd(b, RV_T2, RV_A6, 0); rv_sd(b, RV_T3, RV_A6, 8);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        }
        case OP_set_loc_uninitialized: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, RV_VAR, idx, RV_T0, RV_T1);
            rv_li32(b, RV_T3, JS_TAG_UNINITIALIZED);
            emit_store_slot(b, RV_VAR, idx, RV_ZR, RV_T3);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        }
        case OP_get_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, RV_VAR, idx, RV_A0, RV_A1);
            rv_li32(b, RV_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = rv_bcc(b, RV_F3_BNE, RV_A1, RV_T4, 0);
            emit_tdz_call(b, pos);
            rv_patch_b(b, ok, b->count);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            emit_push_pair(b, RV_A0, RV_A1);
            break;
        }
        case OP_put_loc_check:
        case OP_set_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, RV_VAR, idx, RV_T0, RV_T1);
            rv_li32(b, RV_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = rv_bcc(b, RV_F3_BNE, RV_T1, RV_T4, 0);
            emit_tdz_call(b, pos);
            rv_patch_b(b, ok, b->count);
            if (op == OP_put_loc_check) {
                emit_pop_pair(b, RV_T2, RV_T3);
            } else {
                rv_ld(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
                emit_dup_val(b, &cx, RV_T2, RV_T3);
            }
            emit_store_slot(b, RV_VAR, idx, RV_T2, RV_T3);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        }
        case OP_get_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, RV_A6);
            rv_ld(b, RV_A0, RV_A6, 0); rv_ld(b, RV_A1, RV_A6, 8);
            rv_li32(b, RV_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = rv_bcc(b, RV_F3_BNE, RV_A1, RV_T4, 0);
            emit_tdz_call(b, pos);
            rv_patch_b(b, ok, b->count);
            emit_dup_val(b, &cx, RV_A0, RV_A1);
            emit_push_pair(b, RV_A0, RV_A1);
            break;
        }
        case OP_put_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, RV_A6);
            rv_ld(b, RV_T0, RV_A6, 0); rv_ld(b, RV_T1, RV_A6, 8);
            rv_li32(b, RV_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = rv_bcc(b, RV_F3_BNE, RV_T1, RV_T4, 0);
            emit_tdz_call(b, pos);
            rv_patch_b(b, ok, b->count);
            emit_pop_pair(b, RV_T2, RV_T3);
            rv_sd(b, RV_T2, RV_A6, 0); rv_sd(b, RV_T3, RV_A6, 8);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        }

        /* ---- Branches & Control Flow ---- */
        case OP_goto8: case OP_goto16: case OP_goto: {
            int32_t diff = (op == OP_goto8) ? (int8_t)pc[0] : (op == OP_goto16) ? rd_i16(pc) : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos) emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            uint32_t j = rv_jal(b, RV_ZR, 0);
            pbt_nb_add_fixup(b, j, (uint32_t)target, RV_FIX_J21, 0);
            break;
        }
        case OP_if_false8: case OP_if_false:
        case OP_if_true8:  case OP_if_true: {
            bool is_true = (op == OP_if_true8 || op == OP_if_true);
            int32_t diff = (op == OP_if_false8 || op == OP_if_true8) ? (int8_t)pc[0] : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos) emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            emit_pop_pair(b, RV_T0, RV_T1);
            rv_addi(b, RV_T4, RV_ZR, 2);
            uint32_t slow = rv_bcc(b, RV_F3_BGEU, RV_T1, RV_T4, 0); /* tag > 1 unsigned */
            rv_addiw(b, RV_T0, RV_T0, 0); /* sign-extend int32 */
            rv_long_bcc_fixup(b, is_true ? RV_F3_BEQ : RV_F3_BNE, RV_T0, RV_ZR, (uint32_t)target, 0);
            uint32_t done = rv_jal(b, RV_ZR, 0);

            rv_patch_b(b, slow, b->count);
            rv_call_stub(b, &cx, PBT_STUB_TO_BOOL);
            rv_addiw(b, RV_A0, RV_A0, 0);
            rv_long_bcc_fixup(b, RV_F3_BGE, RV_A0, RV_ZR, UINT32_MAX, 1); /* < 0 => exc */
            rv_long_bcc_fixup(b, is_true ? RV_F3_BEQ : RV_F3_BNE, RV_A0, RV_ZR, (uint32_t)target, 0);
            rv_patch_j(b, done, b->count);
            break;
        }

        /* ---- Try / Catch ---- */
        case OP_catch: {
            int32_t diff = rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            emit_push_special(b, JS_TAG_CATCH_OFFSET, (uint32_t)target);
            break;
        }
        case OP_nip_catch: {
            emit_pop_pair(b, RV_T2, RV_T3);
            uint32_t loop = b->count;
            emit_pop_pair(b, RV_T0, RV_T1);
            rv_li32(b, RV_T4, JS_TAG_CATCH_OFFSET);
            uint32_t found = rv_bcc(b, RV_F3_BEQ, RV_T1, RV_T4, 0);
            rv_addi(b, RV_SP_HW, RV_SP_HW, -16);
            rv_sd(b, RV_T2, RV_SP_HW, 0); rv_sd(b, RV_T3, RV_SP_HW, 8);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            rv_ld(b, RV_T2, RV_SP_HW, 0); rv_ld(b, RV_T3, RV_SP_HW, 8);
            rv_addi(b, RV_SP_HW, RV_SP_HW, 16);
            uint32_t back = rv_jal(b, RV_ZR, 0);
            rv_patch_j(b, back, loop);
            rv_patch_b(b, found, b->count);
            emit_push_pair(b, RV_T2, RV_T3);
            break;
        }

        /* ---- Returns ---- */
        case OP_return: {
            emit_pop_pair(b, RV_A0, RV_A1);
            rv_sd(b, RV_A0, RV_ST, lay->st_ret_val);
            rv_sd(b, RV_A1, RV_ST, lay->st_ret_val + 8);
            rv_sd(b, RV_SP, RV_ST, lay->st_sp);
            rv_sw(b, RV_ZR, RV_ST, lay->st_status);
            uint32_t j = rv_jal(b, RV_ZR, 0);
            pbt_nb_add_fixup(b, j, UINT32_MAX, RV_FIX_J21, 2);
            break;
        }
        case OP_return_undef: {
            rv_li32(b, RV_A1, JS_TAG_UNDEFINED);
            rv_sd(b, RV_ZR, RV_ST, lay->st_ret_val);
            rv_sd(b, RV_A1, RV_ST, lay->st_ret_val + 8);
            rv_sd(b, RV_SP, RV_ST, lay->st_sp);
            rv_sw(b, RV_ZR, RV_ST, lay->st_status);
            uint32_t j = rv_jal(b, RV_ZR, 0);
            pbt_nb_add_fixup(b, j, UINT32_MAX, RV_FIX_J21, 2);
            break;
        }

        /* ---- Int32 Fast Arithmetic & Bitwise ---- */
        case OP_add:
        case OP_sub: {
            rv_lw(b, RV_T0, RV_SP, -32); rv_ld(b, RV_T1, RV_SP, -24);
            rv_lw(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_or(b, RV_T4, RV_T1, RV_T3);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_ZR, 0);
            if (op == OP_add) rv_add(b, RV_T4, RV_T0, RV_T2);
            else              rv_sub(b, RV_T4, RV_T0, RV_T2);
            rv_addiw(b, RV_T5, RV_T4, 0);
            uint32_t slow2 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_T5, 0);
            rv_sd(b, RV_T5, RV_SP, -32);
            rv_sd(b, RV_ZR, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            uint32_t slow = b->count;
            rv_patch_b(b, slow1, slow);
            rv_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV64_ABI_OP_BINOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_mul: {
            rv_lw(b, RV_T0, RV_SP, -32); rv_ld(b, RV_T1, RV_SP, -24);
            rv_lw(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_or(b, RV_T4, RV_T1, RV_T3);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_ZR, 0);
            rv_mul(b, RV_T4, RV_T0, RV_T2);
            rv_addiw(b, RV_T5, RV_T4, 0);
            uint32_t slow2 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_T5, 0);
            uint32_t nz = rv_bcc(b, RV_F3_BNE, RV_T5, RV_ZR, 0);
            rv_or(b, RV_T6, RV_T0, RV_T2);
            uint32_t slow3 = rv_bcc(b, RV_F3_BLT, RV_T6, RV_ZR, 0); /* -0.0 */
            rv_patch_b(b, nz, b->count);
            rv_sd(b, RV_T5, RV_SP, -32);
            rv_sd(b, RV_ZR, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            uint32_t slow = b->count;
            rv_patch_b(b, slow1, slow);
            rv_patch_b(b, slow2, slow);
            rv_patch_b(b, slow3, slow);
            emit_abi_call4(b, &cx, RV64_ABI_OP_BINOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_and: case OP_or: case OP_xor:
        case OP_shl: case OP_sar: {
            rv_lw(b, RV_T0, RV_SP, -32); rv_ld(b, RV_T1, RV_SP, -24);
            rv_lw(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_or(b, RV_T4, RV_T1, RV_T3);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_ZR, 0);
            if      (op == OP_and) rv_and(b, RV_T4, RV_T0, RV_T2);
            else if (op == OP_or)  rv_or(b, RV_T4, RV_T0, RV_T2);
            else if (op == OP_xor) rv_xor(b, RV_T4, RV_T0, RV_T2);
            else if (op == OP_shl) rv_sllw(b, RV_T4, RV_T0, RV_T2);
            else                   rv_sraw(b, RV_T4, RV_T0, RV_T2);
            rv_sd(b, RV_T4, RV_SP, -32);
            rv_sd(b, RV_ZR, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            rv_patch_b(b, slow1, b->count);
            emit_abi_call4(b, &cx, RV64_ABI_OP_BINOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_shr: {
            rv_lw(b, RV_T0, RV_SP, -32); rv_ld(b, RV_T1, RV_SP, -24);
            rv_lw(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_or(b, RV_T4, RV_T1, RV_T3);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_ZR, 0);
            rv_srlw(b, RV_T4, RV_T0, RV_T2);
            uint32_t slow2 = rv_bcc(b, RV_F3_BLT, RV_T4, RV_ZR, 0); /* bit 31 set */
            rv_sd(b, RV_T4, RV_SP, -32);
            rv_sd(b, RV_ZR, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            uint32_t slow = b->count;
            rv_patch_b(b, slow1, slow);
            rv_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV64_ABI_OP_BINOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_div: case OP_mod: case OP_pow:
        case OP_in: case OP_instanceof:
            emit_abi_call4(b, &cx, RV64_ABI_OP_BINOP, pos, op);
            break;

        /* ---- Comparisons ---- */
        case OP_lt: case OP_lte: case OP_gt: case OP_gte:
        case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq: {
            rv_lw(b, RV_T0, RV_SP, -32); rv_ld(b, RV_T1, RV_SP, -24);
            rv_lw(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_or(b, RV_T4, RV_T1, RV_T3);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_ZR, 0);
            if (op == OP_lt) {
                rv_slt(b, RV_T4, RV_T0, RV_T2);
            } else if (op == OP_gt) {
                rv_slt(b, RV_T4, RV_T2, RV_T0);
            } else if (op == OP_lte) {
                rv_slt(b, RV_T4, RV_T2, RV_T0);
                rv_xori(b, RV_T4, RV_T4, 1);
            } else if (op == OP_gte) {
                rv_slt(b, RV_T4, RV_T0, RV_T2);
                rv_xori(b, RV_T4, RV_T4, 1);
            } else if (op == OP_eq || op == OP_strict_eq) {
                rv_xor(b, RV_T4, RV_T0, RV_T2);
                rv_sltiu(b, RV_T4, RV_T4, 1);
            } else {
                rv_xor(b, RV_T4, RV_T0, RV_T2);
                rv_sltiu(b, RV_T4, RV_T4, 1);
                rv_xori(b, RV_T4, RV_T4, 1);
            }
            rv_li32(b, RV_T5, JS_TAG_BOOL);
            rv_sd(b, RV_T4, RV_SP, -32);
            rv_sd(b, RV_T5, RV_SP, -24);
            rv_addi(b, RV_SP, RV_SP, -16);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            rv_patch_b(b, slow1, b->count);
            emit_abi_call4(b, &cx, RV64_ABI_OP_BINOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }

        /* ---- Unary & Local Arith ---- */
        case OP_inc:
        case OP_dec: {
            rv_lw(b, RV_T0, RV_SP, -16); rv_ld(b, RV_T1, RV_SP, -8);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T1, RV_ZR, 0);
            rv_addi(b, RV_T4, RV_T0, (op == OP_inc) ? 1 : -1);
            rv_addiw(b, RV_T5, RV_T4, 0);
            uint32_t slow2 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_T5, 0);
            rv_sd(b, RV_T5, RV_SP, -16);
            rv_sd(b, RV_ZR, RV_SP, -8);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            uint32_t slow = b->count;
            rv_patch_b(b, slow1, slow);
            rv_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV64_ABI_OP_UNOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_not: {
            rv_lw(b, RV_T0, RV_SP, -16); rv_ld(b, RV_T1, RV_SP, -8);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T1, RV_ZR, 0);
            rv_xori(b, RV_T4, RV_T0, -1);
            rv_sd(b, RV_T4, RV_SP, -16);
            rv_sd(b, RV_ZR, RV_SP, -8);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            rv_patch_b(b, slow1, b->count);
            emit_abi_call4(b, &cx, RV64_ABI_OP_UNOP, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_neg: case OP_plus: case OP_post_inc: case OP_post_dec:
        case OP_lnot: case OP_typeof: case OP_typeof_is_undefined: case OP_typeof_is_function:
            emit_abi_call4(b, &cx, RV64_ABI_OP_UNOP, pos, op);
            break;

        case OP_inc_loc:
        case OP_dec_loc: {
            uint32_t idx = pc[0];
            emit_load_slot(b, RV_VAR, idx, RV_T0, RV_T1);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T1, RV_ZR, 0);
            rv_addiw(b, RV_T0, RV_T0, 0);
            rv_addi(b, RV_T4, RV_T0, (op == OP_inc_loc) ? 1 : -1);
            rv_addiw(b, RV_T5, RV_T4, 0);
            uint32_t slow2 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_T5, 0);
            emit_store_slot(b, RV_VAR, idx, RV_T5, RV_ZR);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            uint32_t slow = b->count;
            rv_patch_b(b, slow1, slow);
            rv_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV64_ABI_OP_LOC_ARITH, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }
        case OP_add_loc: {
            uint32_t idx = pc[0];
            emit_load_slot(b, RV_VAR, idx, RV_T0, RV_T1);
            rv_lw(b, RV_T2, RV_SP, -16); rv_ld(b, RV_T3, RV_SP, -8);
            rv_or(b, RV_T4, RV_T1, RV_T3);
            uint32_t slow1 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_ZR, 0);
            rv_addiw(b, RV_T0, RV_T0, 0);
            rv_add(b, RV_T4, RV_T0, RV_T2);
            rv_addiw(b, RV_T5, RV_T4, 0);
            uint32_t slow2 = rv_bcc(b, RV_F3_BNE, RV_T4, RV_T5, 0);
            emit_store_slot(b, RV_VAR, idx, RV_T5, RV_ZR);
            rv_addi(b, RV_SP, RV_SP, -16);
            uint32_t done = rv_jal(b, RV_ZR, 0);
            uint32_t slow = b->count;
            rv_patch_b(b, slow1, slow);
            rv_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV64_ABI_OP_LOC_ARITH, pos, op);
            rv_patch_j(b, done, b->count);
            break;
        }

        case OP_is_undefined:
        case OP_is_null:
        case OP_is_undefined_or_null: {
            rv_ld(b, RV_T0, RV_SP, -16); rv_ld(b, RV_T1, RV_SP, -8);
            if (op == OP_is_undefined) {
                rv_addi(b, RV_T2, RV_T1, -JS_TAG_UNDEFINED);
                rv_sltiu(b, RV_T2, RV_T2, 1);
            } else if (op == OP_is_null) {
                rv_addi(b, RV_T2, RV_T1, -JS_TAG_NULL);
                rv_sltiu(b, RV_T2, RV_T2, 1);
            } else {
                rv_addi(b, RV_T2, RV_T1, -JS_TAG_NULL);
                rv_sltiu(b, RV_T2, RV_T2, 2);
            }
            rv_li32(b, RV_T3, JS_TAG_BOOL);
            rv_sd(b, RV_T2, RV_SP, -16);
            rv_sd(b, RV_T3, RV_SP, -8);
            emit_free_val(b, &cx, RV_T0, RV_T1);
            break;
        }

        /* ---- Property Access via Shared JSPropIC Stub ---- */
        case OP_get_field:
        case OP_get_field2: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                rv_li32(b, RV_A2, (int32_t)pos);
                rv_li32(b, RV_A3, (int32_t)my_slot);
                rv_call_stub(b, &cx, (op == OP_get_field2) ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC);
                rv_long_bcc_fixup(b, RV_F3_BNE, RV_A0, RV_ZR, UINT32_MAX, 1);
            } else {
                emit_abi_call4(b, &cx, RV64_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_put_field: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                rv_li32(b, RV_A2, (int32_t)pos);
                rv_li32(b, RV_A3, (int32_t)my_slot);
                rv_call_stub(b, &cx, PBT_STUB_PUT_FIELD_IC);
                rv_long_bcc_fixup(b, RV_F3_BNE, RV_A0, RV_ZR, UINT32_MAX, 1);
            } else {
                emit_abi_call4(b, &cx, RV64_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_define_field: {
            uint32_t atom = rd_u32(pc);
            if (!(atom & 0x80000000u) && ic_slot < 1023u) ic_slot++;
            emit_abi_call4(b, &cx, RV64_ABI_OP_FIELD, pos, op);
            break;
        }

        /* ---- Array, Call & Misc Helpers ---- */
        case OP_get_length: case OP_get_array_el: case OP_get_array_el2:
        case OP_put_array_el: case OP_define_array_el:
            emit_abi_call4(b, &cx, RV64_ABI_OP_ARRAY, pos, op);
            break;
        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
        case OP_call: case OP_call_method: case OP_call_constructor: case OP_apply:
            emit_abi_call4(b, &cx, RV64_ABI_OP_CALL, pos, op);
            break;
        case OP_object: case OP_array_from: case OP_fclosure: case OP_fclosure8:
        case OP_push_empty_string: case OP_push_atom_value: case OP_push_this:
        case OP_get_var: case OP_get_var_undef: case OP_put_var: case OP_put_var_init:
        case OP_set_name: case OP_set_name_computed: case OP_set_proto:
        case OP_close_loc: case OP_delete: case OP_to_object: case OP_to_propkey:
        case OP_special_object: case OP_rest: case OP_throw: case OP_throw_error:
        case OP_check_ctor: case OP_check_ctor_return: case OP_push_bigint_i32:
            emit_abi_call4(b, &cx, RV64_ABI_OP_MISC, pos, op);
            break;

        default:
            emit_osr_bailout(b, lay, pos);
            break;
        }

        pos += (uint32_t)sz;
    }

    if (b->oom || b->failed) return false;

    /* ---- Shared Exception Epilogue (epilogue_id == 1) ---- */
    uint32_t ep_exc = b->count;
    rv_addi(b, RV_T0, RV_ZR, 1);
    rv_sw(b, RV_T0, RV_ST, lay->st_status);

    /* ---- Shared Return / Exit Epilogue (epilogue_id == 2) ---- */
    uint32_t ep_ret = b->count;
    rv_ld(b, RV_SF,    RV_SP_HW, 80);
    rv_ld(b, RV_VREFS, RV_SP_HW, 72);
    rv_ld(b, RV_CPOOL, RV_SP_HW, 64);
    rv_ld(b, RV_BC,    RV_SP_HW, 56);
    rv_ld(b, RV_ABI,   RV_SP_HW, 48);
    rv_ld(b, RV_ARG,   RV_SP_HW, 40);
    rv_ld(b, RV_VAR,   RV_SP_HW, 32);
    rv_ld(b, RV_SP,    RV_SP_HW, 24);
    rv_ld(b, RV_CTX,   RV_SP_HW, 16);
    rv_ld(b, RV_ST,    RV_SP_HW, 8);
    rv_ld(b, RV_RA,    RV_SP_HW, 0);
    rv_addi(b, RV_SP_HW, RV_SP_HW, 96);
    rv_ret(b);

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
        rv_patch_j(b, f->ins_idx, target_ins);
    }
    return !b->oom && !b->failed;
}

const PbtNatvBackend pbt_backend_riscv64 = {
    .arch = PBT_ARCH_RISCV64,
    .name = "riscv64",
    .byte_addressed = false,
    .emit_stubs = riscv64_emit_stubs,
    .emit_func = riscv64_emit_func
};
