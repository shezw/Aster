/* Aster | PBT NATV RISC-V 32-bit (RV32IM/IMAC, ILP32 NaN-Boxed) Zero-Relocation PIC Emitter | 2026-12-08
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
    RV32_OP_COUNT
};

/* Pinned callee-saved registers (RV32 ILP32):
 * s0(x8)=st, s1(x9)=ctx, s2(x18)=sp, s3(x19)=var_buf, s4(x20)=arg_buf,
 * s5(x21)=abi, s6(x22)=b, s7(x23)=cpool, s8(x24)=var_refs, s9(x25)=sf. */
enum {
    R3_ZR    = 0,
    R3_RA    = 1,
    R3_SP_HW = 2,
    R3_T0    = 5,
    R3_T1    = 6,
    R3_T2    = 7,
    R3_ST    = 8,
    R3_CTX   = 9,
    R3_A0    = 10,
    R3_A1    = 11,
    R3_A2    = 12,
    R3_A3    = 13,
    R3_A4    = 14,
    R3_A5    = 15,
    R3_A6    = 16,
    R3_A7    = 17,
    R3_SP    = 18,
    R3_VAR   = 19,
    R3_ARG   = 20,
    R3_ABI   = 21,
    R3_BC    = 22,
    R3_CPOOL = 23,
    R3_VREFS = 24,
    R3_SF    = 25,
    R3_T3    = 28,
    R3_T4    = 29,
    R3_T5    = 30,
    R3_T6    = 31
};

enum {
    R3_F3_BEQ  = 0,
    R3_F3_BNE  = 1,
    R3_F3_BLT  = 4,
    R3_F3_BGE  = 5,
    R3_F3_BLTU = 6,
    R3_F3_BGEU = 7
};

enum { R3_FIX_J21 = 1 };

/* 32-bit ABI table slot byte offsets (4 bytes each). */
enum {
    RV32_ABI_FREE_VAL        = 0 * 4,
    RV32_ABI_POLL_INTERRUPTS = 1 * 4,
    RV32_ABI_OP_TO_BOOL      = 2 * 4,
    RV32_ABI_OP_BINOP        = 3 * 4,
    RV32_ABI_OP_UNOP         = 4 * 4,
    RV32_ABI_OP_LOC_ARITH    = 5 * 4,
    RV32_ABI_OP_FIELD        = 6 * 4,
    RV32_ABI_OP_ARRAY        = 7 * 4,
    RV32_ABI_OP_CALL         = 8 * 4,
    RV32_ABI_OP_MISC         = 9 * 4,
    RV32_ABI_OP_TDZ_ERROR    = 10 * 4
};

static inline uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int16_t  rd_i16(const uint8_t *p) { return (int16_t)rd_u16(p); }
static inline uint32_t rd_u32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline int32_t  rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }

static inline void r3_emit(PbtNatvBuf *b, uint32_t ins) { pbt_nb_emit(b, ins); }

static inline uint32_t r3_enc_r(uint32_t f7, int rs2, int rs1, uint32_t f3, int rd, uint32_t op)
{ return (f7 << 25) | ((uint32_t)rs2 << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) | ((uint32_t)rd << 7) | op; }

static inline uint32_t r3_enc_i(int32_t imm12, int rs1, uint32_t f3, int rd, uint32_t op)
{ return (((uint32_t)imm12 & 0xfffu) << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) | ((uint32_t)rd << 7) | op; }

static inline uint32_t r3_enc_s(int32_t imm12, int rs2, int rs1, uint32_t f3)
{
    uint32_t u = (uint32_t)imm12 & 0xfffu;
    return ((u >> 5) << 25) | ((uint32_t)rs2 << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) | ((u & 0x1fu) << 7) | 0x23u;
}

static inline uint32_t r3_enc_b(int32_t rel_bytes, int rs2, int rs1, uint32_t f3)
{
    uint32_t u = (uint32_t)rel_bytes;
    return (((u >> 12) & 1u) << 31) | (((u >> 5) & 0x3fu) << 25) |
           ((uint32_t)rs2 << 20) | ((uint32_t)rs1 << 15) | (f3 << 12) |
           (((u >> 1) & 0xfu) << 8) | (((u >> 11) & 1u) << 7) | 0x63u;
}

static inline uint32_t r3_enc_j(int32_t rel_bytes, int rd)
{
    uint32_t u = (uint32_t)rel_bytes;
    return (((u >> 20) & 1u) << 31) | (((u >> 1) & 0x3ffu) << 21) |
           (((u >> 11) & 1u) << 20) | (((u >> 12) & 0xffu) << 12) |
           ((uint32_t)rd << 7) | 0x6fu;
}

static inline void r3_lui(PbtNatvBuf *b, int rd, uint32_t imm_hi20)
{ r3_emit(b, (imm_hi20 & 0xfffff000u) | ((uint32_t)rd << 7) | 0x37u); }
static inline void r3_addi(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ r3_emit(b, r3_enc_i(imm12, rs1, 0, rd, 0x13u)); }
static inline void r3_sltiu(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ r3_emit(b, r3_enc_i(imm12, rs1, 3, rd, 0x13u)); }
static inline void r3_xori(PbtNatvBuf *b, int rd, int rs1, int32_t imm12)
{ r3_emit(b, r3_enc_i(imm12, rs1, 4, rd, 0x13u)); }
static inline void r3_slli(PbtNatvBuf *b, int rd, int rs1, uint32_t sh)
{ r3_emit(b, r3_enc_i((int32_t)(sh & 31u), rs1, 1, rd, 0x13u)); }
static inline void r3_srai(PbtNatvBuf *b, int rd, int rs1, uint32_t sh)
{ r3_emit(b, r3_enc_i((int32_t)(0x400u | (sh & 31u)), rs1, 5, rd, 0x13u)); }

static inline void r3_mov(PbtNatvBuf *b, int rd, int rs1) { r3_addi(b, rd, rs1, 0); }
static inline void r3_add(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 0, rd, 0x33u)); }
static inline void r3_sub(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x20, rs2, rs1, 0, rd, 0x33u)); }
static inline void r3_sll(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 1, rd, 0x33u)); }
static inline void r3_slt(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 2, rd, 0x33u)); }
static inline void r3_xor(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 4, rd, 0x33u)); }
static inline void r3_srl(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 5, rd, 0x33u)); }
static inline void r3_sra(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x20, rs2, rs1, 5, rd, 0x33u)); }
static inline void r3_or(PbtNatvBuf *b, int rd, int rs1, int rs2)   { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 6, rd, 0x33u)); }
static inline void r3_and(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x00, rs2, rs1, 7, rd, 0x33u)); }
static inline void r3_mul(PbtNatvBuf *b, int rd, int rs1, int rs2)  { r3_emit(b, r3_enc_r(0x01, rs2, rs1, 0, rd, 0x33u)); }
static inline void r3_mulh(PbtNatvBuf *b, int rd, int rs1, int rs2) { r3_emit(b, r3_enc_r(0x01, rs2, rs1, 1, rd, 0x33u)); }

static inline void r3_lw(PbtNatvBuf *b, int rd, int rs1, int32_t off)  { r3_emit(b, r3_enc_i(off, rs1, 2, rd, 0x03u)); }
static inline void r3_lhu(PbtNatvBuf *b, int rd, int rs1, int32_t off) { r3_emit(b, r3_enc_i(off, rs1, 5, rd, 0x03u)); }
static inline void r3_lbu(PbtNatvBuf *b, int rd, int rs1, int32_t off) { r3_emit(b, r3_enc_i(off, rs1, 4, rd, 0x03u)); }
static inline void r3_sw(PbtNatvBuf *b, int rs2, int rs1, int32_t off) { r3_emit(b, r3_enc_s(off, rs2, rs1, 2)); }

static inline void r3_jalr(PbtNatvBuf *b, int rd, int rs1, int32_t imm) { r3_emit(b, r3_enc_i(imm, rs1, 0, rd, 0x67u)); }
static inline void r3_ret(PbtNatvBuf *b) { r3_jalr(b, R3_ZR, R3_RA, 0); }

static void r3_li32(PbtNatvBuf *b, int rd, int32_t val)
{
    if (val >= -2048 && val <= 2047) {
        r3_addi(b, rd, R3_ZR, val);
        return;
    }
    uint32_t hi = (uint32_t)(val + 0x800) & ~0xfffu;
    int32_t lo = val - (int32_t)hi;
    r3_lui(b, rd, hi);
    if (lo != 0) r3_addi(b, rd, rd, lo);
}

static inline uint32_t r3_bcc(PbtNatvBuf *b, uint32_t f3, int rs1, int rs2, int32_t rel_bytes)
{ uint32_t idx = b->count; r3_emit(b, r3_enc_b(rel_bytes, rs2, rs1, f3)); return idx; }
static inline uint32_t r3_jal(PbtNatvBuf *b, int rd, int32_t rel_bytes)
{ uint32_t idx = b->count; r3_emit(b, r3_enc_j(rel_bytes, rd)); return idx; }

static inline void r3_patch_b(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = ((int32_t)target_ins - (int32_t)ins_idx) * 4;
    if (rel < -4096 || rel > 4094) { b->failed = true; return; }
    uint32_t orig = b->code[ins_idx];
    b->code[ins_idx] = r3_enc_b(rel, (int)((orig >> 20) & 31u), (int)((orig >> 15) & 31u), (orig >> 12) & 7u);
}

static inline void r3_patch_j(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_ins)
{
    int32_t rel = ((int32_t)target_ins - (int32_t)ins_idx) * 4;
    if (rel < -(1 << 20) || rel >= (1 << 20)) { b->failed = true; return; }
    b->code[ins_idx] = r3_enc_j(rel, (int)((b->code[ins_idx] >> 7) & 31u));
}

static inline void r3_call_abs(PbtNatvBuf *b, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = ((int32_t)target_abs_ins - (int32_t)cur_abs_ins) * 4;
    if (rel < -(1 << 20) || rel >= (1 << 20)) { b->failed = true; return; }
    r3_jal(b, R3_RA, rel);
}

static inline void r3_j_abs(PbtNatvBuf *b, uint32_t cur_abs_ins, uint32_t target_abs_ins)
{
    int32_t rel = ((int32_t)target_abs_ins - (int32_t)cur_abs_ins) * 4;
    if (rel < -(1 << 20) || rel >= (1 << 20)) { b->failed = true; return; }
    r3_jal(b, R3_ZR, rel);
}

static inline void r3_long_bcc_fixup(PbtNatvBuf *b, uint32_t inv_f3, int rs1, int rs2,
                                     uint32_t target_bc, uint8_t epilogue_id)
{
    r3_bcc(b, inv_f3, rs1, rs2, 8);
    uint32_t j = r3_jal(b, R3_ZR, 0);
    pbt_nb_add_fixup(b, j, target_bc, R3_FIX_J21, epilogue_id);
}

/* ---- 32-bit NaN-Boxed QuickJS Value Helpers (u at +0, tag at +4) ---- */

static void emit_load_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    uint32_t off = idx * 8u;
    if (off + 4u <= 2047u) {
        r3_lw(b, r_u, base, (int32_t)off);
        r3_lw(b, r_tag, base, (int32_t)(off + 4u));
    } else {
        r3_li32(b, R3_T6, (int32_t)off);
        r3_add(b, R3_T6, base, R3_T6);
        r3_lw(b, r_u, R3_T6, 0);
        r3_lw(b, r_tag, R3_T6, 4);
    }
}

static void emit_store_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    uint32_t off = idx * 8u;
    if (off + 4u <= 2047u) {
        r3_sw(b, r_u, base, (int32_t)off);
        r3_sw(b, r_tag, base, (int32_t)(off + 4u));
    } else {
        r3_li32(b, R3_T6, (int32_t)off);
        r3_add(b, R3_T6, base, R3_T6);
        r3_sw(b, r_u, R3_T6, 0);
        r3_sw(b, r_tag, R3_T6, 4);
    }
}

static inline void emit_push_pair(PbtNatvBuf *b, int r_u, int r_tag)
{
    r3_sw(b, r_u, R3_SP, 0);
    r3_sw(b, r_tag, R3_SP, 4);
    r3_addi(b, R3_SP, R3_SP, 8);
}

static inline void emit_pop_pair(PbtNatvBuf *b, int r_u, int r_tag)
{
    r3_addi(b, R3_SP, R3_SP, -8);
    r3_lw(b, r_u, R3_SP, 0);
    r3_lw(b, r_tag, R3_SP, 4);
}

typedef struct {
    const PbtNatvStubs *stubs;
    uint32_t func_base;
} Rv32Ctx;

static inline void r3_call_stub(PbtNatvBuf *b, const Rv32Ctx *cx, PbtStubId id)
{ r3_call_abs(b, cx->func_base + b->count, cx->stubs->ins[id]); }

static inline uint32_t emit_skip_if_not_refcounted(PbtNatvBuf *b, int r_tag)
{
    r3_addi(b, R3_T4, r_tag, 9);
    r3_addi(b, R3_T5, R3_ZR, 9);
    return r3_bcc(b, R3_F3_BGEU, R3_T4, R3_T5, 0);
}

static void emit_dup_val(PbtNatvBuf *b, const Rv32Ctx *cx, int r_u, int r_tag)
{
    uint32_t skip = emit_skip_if_not_refcounted(b, r_tag);
    if (r_u == R3_A0 && r_tag == R3_A1) {
        r3_call_stub(b, cx, PBT_STUB_DUP_01);
    } else if (r_u == R3_T2 && r_tag == R3_T3) {
        r3_call_stub(b, cx, PBT_STUB_DUP_23);
    } else {
        r3_lw(b, R3_T4, r_u, -4);
        r3_addi(b, R3_T4, R3_T4, 1);
        r3_sw(b, R3_T4, r_u, -4);
    }
    r3_patch_b(b, skip, b->count);
}

static void emit_free_val(PbtNatvBuf *b, const Rv32Ctx *cx, int r_u, int r_tag)
{
    uint32_t skip = emit_skip_if_not_refcounted(b, r_tag);
    if (r_u != R3_A0) r3_mov(b, R3_A0, r_u);
    if (r_tag != R3_A1) r3_mov(b, R3_A1, r_tag);
    r3_call_stub(b, cx, PBT_STUB_FREE_01);
    r3_patch_b(b, skip, b->count);
}

static void emit_abi_call4(PbtNatvBuf *b, const Rv32Ctx *cx, uint32_t abi_off, uint32_t pc_off, uint32_t opcode)
{
    r3_li32(b, R3_A2, (int32_t)pc_off);
    r3_li32(b, R3_A3, (int32_t)opcode);
    r3_li32(b, R3_A7, (int32_t)abi_off);
    r3_call_stub(b, cx, PBT_STUB_ABI_CALL);
    r3_long_bcc_fixup(b, R3_F3_BNE, R3_A0, R3_ZR, UINT32_MAX, 1);
}

static bool riscv32_emit_stubs(PbtNatvBuf *b, const AsterQJSLayout *lay, PbtNatvStubs *out)
{
    if (lay->ptr_size != 4 || lay->jsvalue_size != 8 || lay->jsvalue_tag_off != 4)
        return false;

    /* 1. PBT_STUB_DUP_01 */
    out->ins[PBT_STUB_DUP_01] = b->count;
    r3_lw(b, R3_T4, R3_A0, -4);
    r3_addi(b, R3_T4, R3_T4, 1);
    r3_sw(b, R3_T4, R3_A0, -4);
    r3_ret(b);

    /* 2. PBT_STUB_DUP_23 */
    out->ins[PBT_STUB_DUP_23] = b->count;
    r3_lw(b, R3_T4, R3_T2, -4);
    r3_addi(b, R3_T4, R3_T4, 1);
    r3_sw(b, R3_T4, R3_T2, -4);
    r3_ret(b);

    /* 3. PBT_STUB_FREE_01 */
    out->ins[PBT_STUB_FREE_01] = b->count;
    r3_lw(b, R3_T4, R3_A0, -4);
    r3_addi(b, R3_T4, R3_T4, -1);
    r3_sw(b, R3_T4, R3_A0, -4);
    uint32_t slow_free = r3_bcc(b, R3_F3_BGE, R3_ZR, R3_T4, 0);
    r3_ret(b);
    r3_patch_b(b, slow_free, b->count);
    r3_addi(b, R3_SP_HW, R3_SP_HW, -16);
    r3_sw(b, R3_RA, R3_SP_HW, 0);
    r3_mov(b, R3_A2, R3_A1);
    r3_mov(b, R3_A1, R3_A0);
    r3_mov(b, R3_A0, R3_CTX);
    r3_lw(b, R3_T4, R3_ABI, RV32_ABI_FREE_VAL);
    r3_jalr(b, R3_RA, R3_T4, 0);
    r3_lw(b, R3_RA, R3_SP_HW, 0);
    r3_addi(b, R3_SP_HW, R3_SP_HW, 16);
    r3_ret(b);

    /* 4. PBT_STUB_ABI_CALL */
    out->ins[PBT_STUB_ABI_CALL] = b->count;
    r3_addi(b, R3_SP_HW, R3_SP_HW, -16);
    r3_sw(b, R3_RA, R3_SP_HW, 0);
    r3_mov(b, R3_A0, R3_ST);
    r3_mov(b, R3_A1, R3_SP);
    r3_add(b, R3_T4, R3_ABI, R3_A7);
    r3_lw(b, R3_T4, R3_T4, 0);
    r3_jalr(b, R3_RA, R3_T4, 0);
    r3_mov(b, R3_SP, R3_A0);
    r3_lw(b, R3_RA, R3_SP_HW, 0);
    r3_addi(b, R3_SP_HW, R3_SP_HW, 16);
    r3_ret(b);

    /* 5. PBT_STUB_TO_BOOL */
    out->ins[PBT_STUB_TO_BOOL] = b->count;
    r3_addi(b, R3_T2, R3_T1, -2);
    r3_addi(b, R3_T3, R3_ZR, 2);
    uint32_t not_nu = r3_bcc(b, R3_F3_BGEU, R3_T2, R3_T3, 0);
    r3_mov(b, R3_A0, R3_ZR);
    r3_ret(b);
    r3_patch_b(b, not_nu, b->count);
    r3_addi(b, R3_SP_HW, R3_SP_HW, -16);
    r3_sw(b, R3_RA, R3_SP_HW, 0);
    emit_push_pair(b, R3_T0, R3_T1);
    r3_mov(b, R3_A0, R3_ST);
    r3_mov(b, R3_A1, R3_SP);
    r3_lw(b, R3_T4, R3_ABI, RV32_ABI_OP_TO_BOOL);
    r3_jalr(b, R3_RA, R3_T4, 0);
    r3_addi(b, R3_SP, R3_SP, -8);
    r3_lw(b, R3_RA, R3_SP_HW, 0);
    r3_addi(b, R3_SP_HW, R3_SP_HW, 16);
    r3_ret(b);

    /* 6 & 7. PBT_STUB_GET_FIELD_IC / GET_FIELD2_IC */
    for (int is2 = 0; is2 < 2; ++is2) {
        out->ins[is2 ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC] = b->count;
        r3_lw(b, R3_T0, R3_SP, -8);
        r3_lw(b, R3_T1, R3_SP, -4);
        r3_addi(b, R3_T4, R3_ZR, -1);
        uint32_t m1 = r3_bcc(b, R3_F3_BNE, R3_T1, R3_T4, 0);
        r3_lw(b, R3_T2, R3_BC, lay->bc_ic);
        uint32_t m2 = r3_bcc(b, R3_F3_BEQ, R3_T2, R3_ZR, 0);
        r3_lhu(b, R3_T3, R3_BC, lay->bc_ic_count);
        uint32_t m3 = r3_bcc(b, R3_F3_BGEU, R3_A3, R3_T3, 0);
        r3_li32(b, R3_T3, lay->prop_ic_size);
        r3_mul(b, R3_T3, R3_A3, R3_T3);
        r3_add(b, R3_T2, R3_T2, R3_T3);
        r3_lbu(b, R3_T3, R3_T2, lay->ic_flags);
        r3_addi(b, R3_T4, R3_ZR, 1);
        uint32_t m4 = r3_bcc(b, R3_F3_BNE, R3_T3, R3_T4, 0);
        r3_lw(b, R3_T3, R3_T0, lay->obj_shape);
        r3_lw(b, R3_T3, R3_T3, lay->shape_id);
        r3_lw(b, R3_T4, R3_T2, lay->ic_shape_id);
        uint32_t m5 = r3_bcc(b, R3_F3_BNE, R3_T3, R3_T4, 0);
        /* HIT! */
        r3_lhu(b, R3_T3, R3_T2, lay->ic_idx);
        r3_lw(b, R3_T4, R3_T0, lay->obj_prop);
        r3_slli(b, R3_T3, R3_T3, 3); /* 8-byte JSProperty on 32-bit */
        r3_add(b, R3_T4, R3_T4, R3_T3);
        r3_lw(b, R3_T2, R3_T4, 0);
        r3_lw(b, R3_T3, R3_T4, 4);
        uint32_t ndup = emit_skip_if_not_refcounted(b, R3_T3);
        r3_lw(b, R3_T4, R3_T2, -4);
        r3_addi(b, R3_T4, R3_T4, 1);
        r3_sw(b, R3_T4, R3_T2, -4);
        r3_patch_b(b, ndup, b->count);
        if (is2) {
            emit_push_pair(b, R3_T2, R3_T3);
            r3_mov(b, R3_A0, R3_SP);
            r3_ret(b);
        } else {
            r3_sw(b, R3_T2, R3_SP, -8);
            r3_sw(b, R3_T3, R3_SP, -4);
            uint32_t nfree = emit_skip_if_not_refcounted(b, R3_T1);
            r3_addi(b, R3_SP_HW, R3_SP_HW, -16);
            r3_sw(b, R3_RA, R3_SP_HW, 0);
            r3_mov(b, R3_A0, R3_T0);
            r3_mov(b, R3_A1, R3_T1);
            r3_call_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
            r3_lw(b, R3_RA, R3_SP_HW, 0);
            r3_addi(b, R3_SP_HW, R3_SP_HW, 16);
            r3_patch_b(b, nfree, b->count);
            r3_mov(b, R3_A0, R3_SP);
            r3_ret(b);
        }
        uint32_t miss = b->count;
        r3_patch_b(b, m1, miss); r3_patch_b(b, m2, miss); r3_patch_b(b, m3, miss);
        r3_patch_b(b, m4, miss); r3_patch_b(b, m5, miss);
        r3_li32(b, R3_A3, is2 ? OP_get_field2 : OP_get_field);
        r3_li32(b, R3_A7, RV32_ABI_OP_FIELD);
        r3_j_abs(b, b->count, out->ins[PBT_STUB_ABI_CALL]);
    }

    /* 8. PBT_STUB_PUT_FIELD_IC */
    out->ins[PBT_STUB_PUT_FIELD_IC] = b->count;
    r3_lw(b, R3_T0, R3_SP, -16);
    r3_lw(b, R3_T1, R3_SP, -12);
    r3_addi(b, R3_T4, R3_ZR, -1);
    uint32_t pm1 = r3_bcc(b, R3_F3_BNE, R3_T1, R3_T4, 0);
    r3_lw(b, R3_T2, R3_BC, lay->bc_ic);
    uint32_t pm2 = r3_bcc(b, R3_F3_BEQ, R3_T2, R3_ZR, 0);
    r3_lhu(b, R3_T3, R3_BC, lay->bc_ic_count);
    uint32_t pm3 = r3_bcc(b, R3_F3_BGEU, R3_A3, R3_T3, 0);
    r3_li32(b, R3_T3, lay->prop_ic_size);
    r3_mul(b, R3_T3, R3_A3, R3_T3);
    r3_add(b, R3_T2, R3_T2, R3_T3);
    r3_lbu(b, R3_T3, R3_T2, lay->ic_flags);
    r3_addi(b, R3_T4, R3_ZR, 3);
    uint32_t pm4 = r3_bcc(b, R3_F3_BNE, R3_T3, R3_T4, 0);
    r3_lw(b, R3_T3, R3_T0, lay->obj_shape);
    r3_lw(b, R3_T3, R3_T3, lay->shape_id);
    r3_lw(b, R3_T4, R3_T2, lay->ic_shape_id);
    uint32_t pm5 = r3_bcc(b, R3_F3_BNE, R3_T3, R3_T4, 0);
    /* HIT! */
    r3_lhu(b, R3_T3, R3_T2, lay->ic_idx);
    r3_lw(b, R3_T4, R3_T0, lay->obj_prop);
    r3_slli(b, R3_T3, R3_T3, 3);
    r3_add(b, R3_T4, R3_T4, R3_T3);
    r3_lw(b, R3_T2, R3_T4, 0);
    r3_lw(b, R3_T3, R3_T4, 4);
    r3_lw(b, R3_A4, R3_SP, -8);
    r3_lw(b, R3_A5, R3_SP, -4);
    r3_sw(b, R3_A4, R3_T4, 0);
    r3_sw(b, R3_A5, R3_T4, 4);
    r3_addi(b, R3_SP, R3_SP, -16);
    r3_addi(b, R3_SP_HW, R3_SP_HW, -16);
    r3_sw(b, R3_RA, R3_SP_HW, 0);
    r3_sw(b, R3_T0, R3_SP_HW, 4);
    r3_sw(b, R3_T1, R3_SP_HW, 8);
    uint32_t nf1 = emit_skip_if_not_refcounted(b, R3_T3);
    r3_mov(b, R3_A0, R3_T2);
    r3_mov(b, R3_A1, R3_T3);
    r3_call_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
    r3_patch_b(b, nf1, b->count);
    r3_lw(b, R3_A0, R3_SP_HW, 4);
    r3_lw(b, R3_A1, R3_SP_HW, 8);
    uint32_t nf2 = emit_skip_if_not_refcounted(b, R3_A1);
    r3_call_abs(b, b->count, out->ins[PBT_STUB_FREE_01]);
    r3_patch_b(b, nf2, b->count);
    r3_lw(b, R3_RA, R3_SP_HW, 0);
    r3_addi(b, R3_SP_HW, R3_SP_HW, 16);
    r3_mov(b, R3_A0, R3_SP);
    r3_ret(b);
    uint32_t pmiss = b->count;
    r3_patch_b(b, pm1, pmiss); r3_patch_b(b, pm2, pmiss); r3_patch_b(b, pm3, pmiss);
    r3_patch_b(b, pm4, pmiss); r3_patch_b(b, pm5, pmiss);
    r3_li32(b, R3_A3, OP_put_field);
    r3_li32(b, R3_A7, RV32_ABI_OP_FIELD);
    r3_j_abs(b, b->count, out->ins[PBT_STUB_ABI_CALL]);

    return !b->oom && !b->failed;
}

static void emit_osr_bailout(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t pc_off)
{
    r3_lw(b, R3_T0, R3_BC, lay->bc_buf);
    if (pc_off <= 2047u) r3_addi(b, R3_T0, R3_T0, (int32_t)pc_off);
    else { r3_li32(b, R3_T1, (int32_t)pc_off); r3_add(b, R3_T0, R3_T0, R3_T1); }
    r3_sw(b, R3_T0, R3_ST, lay->st_bailout_pc);
    r3_sw(b, R3_SP, R3_ST, lay->st_sp);
    r3_addi(b, R3_T0, R3_ZR, 2);
    r3_sw(b, R3_T0, R3_ST, lay->st_status);
    uint32_t j = r3_jal(b, R3_ZR, 0);
    pbt_nb_add_fixup(b, j, UINT32_MAX, R3_FIX_J21, 2);
}

static void emit_interrupt_check(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t cur_pc_off, uint32_t op_size)
{
    r3_lw(b, R3_T0, R3_CTX, lay->ctx_interrupt_counter);
    r3_addi(b, R3_T0, R3_T0, -1);
    r3_sw(b, R3_T0, R3_CTX, lay->ctx_interrupt_counter);
    uint32_t ok = r3_bcc(b, R3_F3_BLT, R3_ZR, R3_T0, 0);
    r3_lw(b, R3_T0, R3_BC, lay->bc_buf);
    uint32_t next_off = cur_pc_off + op_size;
    if (next_off <= 2047u) r3_addi(b, R3_T0, R3_T0, (int32_t)next_off);
    else { r3_li32(b, R3_T1, (int32_t)next_off); r3_add(b, R3_T0, R3_T0, R3_T1); }
    r3_sw(b, R3_T0, R3_SF, lay->sf_cur_pc);
    r3_sw(b, R3_SP, R3_ST, lay->st_sp);
    r3_mov(b, R3_A0, R3_CTX);
    r3_lw(b, R3_T4, R3_ABI, RV32_ABI_POLL_INTERRUPTS);
    r3_jalr(b, R3_RA, R3_T4, 0);
    r3_long_bcc_fixup(b, R3_F3_BEQ, R3_A0, R3_ZR, UINT32_MAX, 1);
    r3_patch_b(b, ok, b->count);
}

static void emit_push_i32(PbtNatvBuf *b, int32_t v)
{
    r3_li32(b, R3_A0, v);
    emit_push_pair(b, R3_A0, R3_ZR);
}

static void emit_push_special(PbtNatvBuf *b, int32_t tag, uint32_t val)
{
    r3_li32(b, R3_A0, (int32_t)val);
    r3_li32(b, R3_A1, tag);
    emit_push_pair(b, R3_A0, R3_A1);
}

static void emit_get_slot(PbtNatvBuf *b, const Rv32Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, R3_A0, R3_A1);
    emit_dup_val(b, cx, R3_A0, R3_A1);
    emit_push_pair(b, R3_A0, R3_A1);
}

static void emit_put_slot(PbtNatvBuf *b, const Rv32Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, R3_T0, R3_T1);
    emit_pop_pair(b, R3_T2, R3_T3);
    emit_store_slot(b, base, idx, R3_T2, R3_T3);
    emit_free_val(b, cx, R3_T0, R3_T1);
}

static void emit_set_slot(PbtNatvBuf *b, const Rv32Ctx *cx, int base, uint32_t idx)
{
    r3_lw(b, R3_T2, R3_SP, -8); r3_lw(b, R3_T3, R3_SP, -4);
    emit_dup_val(b, cx, R3_T2, R3_T3);
    emit_load_slot(b, base, idx, R3_T0, R3_T1);
    emit_store_slot(b, base, idx, R3_T2, R3_T3);
    emit_free_val(b, cx, R3_T0, R3_T1);
}

static void emit_load_var_ref_ptr(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t idx, int r_pv)
{
    uint32_t off = idx * 4u;
    if (off <= 2047u) r3_lw(b, r_pv, R3_VREFS, (int32_t)off);
    else { r3_li32(b, R3_T6, (int32_t)off); r3_add(b, R3_T6, R3_VREFS, R3_T6); r3_lw(b, r_pv, R3_T6, 0); }
    r3_lw(b, r_pv, r_pv, lay->var_ref_pvalue);
}

static void emit_tdz_call(PbtNatvBuf *b, uint32_t pos)
{
    r3_mov(b, R3_A0, R3_ST);
    r3_mov(b, R3_A1, R3_SP);
    r3_li32(b, R3_A2, (int32_t)pos);
    r3_lw(b, R3_T4, R3_ABI, RV32_ABI_OP_TDZ_ERROR);
    r3_jalr(b, R3_RA, R3_T4, 0);
    uint32_t j = r3_jal(b, R3_ZR, 0);
    pbt_nb_add_fixup(b, j, UINT32_MAX, R3_FIX_J21, 1);
}

static bool riscv32_emit_func(PbtNatvBuf *b, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                              const PbtNatvStubs *stubs, uint32_t func_base_ins)
{
    if (lay->ptr_size != 4 || lay->jsvalue_size != 8 || lay->jsvalue_tag_off != 4)
        return false;
    Rv32Ctx cx = { .stubs = stubs, .func_base = func_base_ins };

    /* ---- Prologue (48 bytes, 16-byte aligned) ---- */
    r3_addi(b, R3_SP_HW, R3_SP_HW, -48);
    r3_sw(b, R3_RA,    R3_SP_HW, 0);
    r3_sw(b, R3_ST,    R3_SP_HW, 4);
    r3_sw(b, R3_CTX,   R3_SP_HW, 8);
    r3_sw(b, R3_SP,    R3_SP_HW, 12);
    r3_sw(b, R3_VAR,   R3_SP_HW, 16);
    r3_sw(b, R3_ARG,   R3_SP_HW, 20);
    r3_sw(b, R3_ABI,   R3_SP_HW, 24);
    r3_sw(b, R3_BC,    R3_SP_HW, 28);
    r3_sw(b, R3_CPOOL, R3_SP_HW, 32);
    r3_sw(b, R3_VREFS, R3_SP_HW, 36);
    r3_sw(b, R3_SF,    R3_SP_HW, 40);

    r3_mov(b, R3_ST, R3_A0);
    r3_lw(b, R3_CTX,   R3_ST, lay->st_ctx);
    r3_lw(b, R3_SF,    R3_ST, lay->st_sf);
    r3_lw(b, R3_SP,    R3_ST, lay->st_sp);
    r3_lw(b, R3_BC,    R3_ST, lay->st_b);
    r3_lw(b, R3_ABI,   R3_ST, lay->st_abi);
    r3_lw(b, R3_VREFS, R3_ST, lay->st_var_refs);
    r3_lw(b, R3_VAR,   R3_SF, lay->sf_var_buf);
    r3_lw(b, R3_ARG,   R3_SF, lay->sf_arg_buf);
    r3_lw(b, R3_CPOOL, R3_BC, lay->bc_cpool);

    const uint8_t *buf = fn->bc_buf;
    uint32_t bc_len = fn->bc_len;
    uint32_t pos = 0;
    uint32_t ic_slot = 0;

    while (pos < bc_len && !b->oom && !b->failed) {
        b->bc_to_ins[pos] = b->count;
        uint8_t op = buf[pos];
        int sz = pbt_qjs_opcode_size(op);
        if (sz <= 0 || pos + (uint32_t)sz > bc_len) { b->failed = true; return false; }
        const uint8_t *pc = buf + pos + 1;

        switch (op) {
        case OP_nop: break;
        case OP_push_minus1:
        case OP_push_0: case OP_push_1: case OP_push_2: case OP_push_3:
        case OP_push_4: case OP_push_5: case OP_push_6: case OP_push_7:
            emit_push_i32(b, (int32_t)op - (int32_t)OP_push_0); break;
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
            emit_load_slot(b, R3_CPOOL, idx, R3_A0, R3_A1);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            emit_push_pair(b, R3_A0, R3_A1);
            break;
        }
        case OP_drop:
            emit_pop_pair(b, R3_T0, R3_T1);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        case OP_nip:
            r3_lw(b, R3_T0, R3_SP, -16); r3_lw(b, R3_T1, R3_SP, -12);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_sw(b, R3_T2, R3_SP, -16); r3_sw(b, R3_T3, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        case OP_nip1:
            r3_lw(b, R3_T0, R3_SP, -24); r3_lw(b, R3_T1, R3_SP, -20);
            r3_lw(b, R3_T2, R3_SP, -16); r3_lw(b, R3_T3, R3_SP, -12);
            r3_sw(b, R3_T2, R3_SP, -24); r3_sw(b, R3_T3, R3_SP, -20);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_sw(b, R3_T2, R3_SP, -16); r3_sw(b, R3_T3, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        case OP_dup:
            r3_lw(b, R3_A0, R3_SP, -8); r3_lw(b, R3_A1, R3_SP, -4);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            emit_push_pair(b, R3_A0, R3_A1);
            break;
        case OP_dup1:
            r3_lw(b, R3_A0, R3_SP, -8);  r3_lw(b, R3_A1, R3_SP, -4);
            r3_sw(b, R3_A0, R3_SP, 0);   r3_sw(b, R3_A1, R3_SP, 4);
            r3_lw(b, R3_A0, R3_SP, -16); r3_lw(b, R3_A1, R3_SP, -12);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            r3_sw(b, R3_A0, R3_SP, -8);  r3_sw(b, R3_A1, R3_SP, -4);
            r3_addi(b, R3_SP, R3_SP, 8);
            break;
        case OP_dup2:
            r3_lw(b, R3_A0, R3_SP, -16); r3_lw(b, R3_A1, R3_SP, -12);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            r3_sw(b, R3_A0, R3_SP, 0);   r3_sw(b, R3_A1, R3_SP, 4);
            r3_lw(b, R3_A0, R3_SP, -8);  r3_lw(b, R3_A1, R3_SP, -4);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            r3_sw(b, R3_A0, R3_SP, 8);   r3_sw(b, R3_A1, R3_SP, 12);
            r3_addi(b, R3_SP, R3_SP, 16);
            break;
        case OP_swap:
            r3_lw(b, R3_A0, R3_SP, -16); r3_lw(b, R3_A1, R3_SP, -12);
            r3_lw(b, R3_A2, R3_SP, -8);  r3_lw(b, R3_A3, R3_SP, -4);
            r3_sw(b, R3_A2, R3_SP, -16); r3_sw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A0, R3_SP, -8);  r3_sw(b, R3_A1, R3_SP, -4);
            break;
        case OP_insert2:
            r3_lw(b, R3_A0, R3_SP, -8);  r3_lw(b, R3_A1, R3_SP, -4);
            r3_lw(b, R3_A2, R3_SP, -16); r3_lw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A0, R3_SP, 0);   r3_sw(b, R3_A1, R3_SP, 4);
            r3_sw(b, R3_A2, R3_SP, -8);  r3_sw(b, R3_A3, R3_SP, -4);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            r3_sw(b, R3_A0, R3_SP, -16); r3_sw(b, R3_A1, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, 8);
            break;
        case OP_insert3:
            r3_lw(b, R3_A0, R3_SP, -8);  r3_lw(b, R3_A1, R3_SP, -4);
            r3_sw(b, R3_A0, R3_SP, 0);   r3_sw(b, R3_A1, R3_SP, 4);
            r3_lw(b, R3_A2, R3_SP, -16); r3_lw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A2, R3_SP, -8);  r3_sw(b, R3_A3, R3_SP, -4);
            r3_lw(b, R3_A2, R3_SP, -24); r3_lw(b, R3_A3, R3_SP, -20);
            r3_sw(b, R3_A2, R3_SP, -16); r3_sw(b, R3_A3, R3_SP, -12);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            r3_sw(b, R3_A0, R3_SP, -24); r3_sw(b, R3_A1, R3_SP, -20);
            r3_addi(b, R3_SP, R3_SP, 8);
            break;
        case OP_perm3:
            r3_lw(b, R3_A0, R3_SP, -24); r3_lw(b, R3_A1, R3_SP, -20);
            r3_lw(b, R3_A2, R3_SP, -16); r3_lw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A2, R3_SP, -24); r3_sw(b, R3_A3, R3_SP, -20);
            r3_sw(b, R3_A0, R3_SP, -16); r3_sw(b, R3_A1, R3_SP, -12);
            break;
        case OP_rot3l:
            r3_lw(b, R3_A0, R3_SP, -24); r3_lw(b, R3_A1, R3_SP, -20);
            r3_lw(b, R3_A2, R3_SP, -16); r3_lw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A2, R3_SP, -24); r3_sw(b, R3_A3, R3_SP, -20);
            r3_lw(b, R3_A2, R3_SP, -8);  r3_lw(b, R3_A3, R3_SP, -4);
            r3_sw(b, R3_A2, R3_SP, -16); r3_sw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A0, R3_SP, -8);  r3_sw(b, R3_A1, R3_SP, -4);
            break;
        case OP_rot3r:
            r3_lw(b, R3_A0, R3_SP, -8);  r3_lw(b, R3_A1, R3_SP, -4);
            r3_lw(b, R3_A2, R3_SP, -16); r3_lw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A2, R3_SP, -8);  r3_sw(b, R3_A3, R3_SP, -4);
            r3_lw(b, R3_A2, R3_SP, -24); r3_lw(b, R3_A3, R3_SP, -20);
            r3_sw(b, R3_A2, R3_SP, -16); r3_sw(b, R3_A3, R3_SP, -12);
            r3_sw(b, R3_A0, R3_SP, -24); r3_sw(b, R3_A1, R3_SP, -20);
            break;

        case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
            emit_get_slot(b, &cx, R3_VAR, (uint32_t)(op - OP_get_loc0)); break;
        case OP_get_loc8: emit_get_slot(b, &cx, R3_VAR, pc[0]); break;
        case OP_get_loc:  emit_get_slot(b, &cx, R3_VAR, rd_u16(pc)); break;
        case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
            emit_put_slot(b, &cx, R3_VAR, (uint32_t)(op - OP_put_loc0)); break;
        case OP_put_loc8: emit_put_slot(b, &cx, R3_VAR, pc[0]); break;
        case OP_put_loc:  emit_put_slot(b, &cx, R3_VAR, rd_u16(pc)); break;
        case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
            emit_set_slot(b, &cx, R3_VAR, (uint32_t)(op - OP_set_loc0)); break;
        case OP_set_loc8: emit_set_slot(b, &cx, R3_VAR, pc[0]); break;
        case OP_set_loc:  emit_set_slot(b, &cx, R3_VAR, rd_u16(pc)); break;

        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
            emit_get_slot(b, &cx, R3_ARG, (uint32_t)(op - OP_get_arg0)); break;
        case OP_get_arg:  emit_get_slot(b, &cx, R3_ARG, rd_u16(pc)); break;
        case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3:
            emit_put_slot(b, &cx, R3_ARG, (uint32_t)(op - OP_put_arg0)); break;
        case OP_put_arg:  emit_put_slot(b, &cx, R3_ARG, rd_u16(pc)); break;
        case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3:
            emit_set_slot(b, &cx, R3_ARG, (uint32_t)(op - OP_set_arg0)); break;
        case OP_set_arg:  emit_set_slot(b, &cx, R3_ARG, rd_u16(pc)); break;

        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
        case OP_get_var_ref: {
            uint32_t idx = (op == OP_get_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_get_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, R3_A6);
            r3_lw(b, R3_A0, R3_A6, 0); r3_lw(b, R3_A1, R3_A6, 4);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            emit_push_pair(b, R3_A0, R3_A1);
            break;
        }
        case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3:
        case OP_put_var_ref: {
            uint32_t idx = (op == OP_put_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_put_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, R3_A6);
            r3_lw(b, R3_T0, R3_A6, 0); r3_lw(b, R3_T1, R3_A6, 4);
            emit_pop_pair(b, R3_T2, R3_T3);
            r3_sw(b, R3_T2, R3_A6, 0); r3_sw(b, R3_T3, R3_A6, 4);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        }
        case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3:
        case OP_set_var_ref: {
            uint32_t idx = (op == OP_set_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_set_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, R3_A6);
            r3_lw(b, R3_T2, R3_SP, -8); r3_lw(b, R3_T3, R3_SP, -4);
            emit_dup_val(b, &cx, R3_T2, R3_T3);
            r3_lw(b, R3_T0, R3_A6, 0); r3_lw(b, R3_T1, R3_A6, 4);
            r3_sw(b, R3_T2, R3_A6, 0); r3_sw(b, R3_T3, R3_A6, 4);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        }
        case OP_set_loc_uninitialized: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, R3_VAR, idx, R3_T0, R3_T1);
            r3_li32(b, R3_T3, JS_TAG_UNINITIALIZED);
            emit_store_slot(b, R3_VAR, idx, R3_ZR, R3_T3);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        }
        case OP_get_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, R3_VAR, idx, R3_A0, R3_A1);
            r3_li32(b, R3_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = r3_bcc(b, R3_F3_BNE, R3_A1, R3_T4, 0);
            emit_tdz_call(b, pos);
            r3_patch_b(b, ok, b->count);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            emit_push_pair(b, R3_A0, R3_A1);
            break;
        }
        case OP_put_loc_check:
        case OP_set_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, R3_VAR, idx, R3_T0, R3_T1);
            r3_li32(b, R3_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = r3_bcc(b, R3_F3_BNE, R3_T1, R3_T4, 0);
            emit_tdz_call(b, pos);
            r3_patch_b(b, ok, b->count);
            if (op == OP_put_loc_check) emit_pop_pair(b, R3_T2, R3_T3);
            else { r3_lw(b, R3_T2, R3_SP, -8); r3_lw(b, R3_T3, R3_SP, -4); emit_dup_val(b, &cx, R3_T2, R3_T3); }
            emit_store_slot(b, R3_VAR, idx, R3_T2, R3_T3);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        }
        case OP_get_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, R3_A6);
            r3_lw(b, R3_A0, R3_A6, 0); r3_lw(b, R3_A1, R3_A6, 4);
            r3_li32(b, R3_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = r3_bcc(b, R3_F3_BNE, R3_A1, R3_T4, 0);
            emit_tdz_call(b, pos);
            r3_patch_b(b, ok, b->count);
            emit_dup_val(b, &cx, R3_A0, R3_A1);
            emit_push_pair(b, R3_A0, R3_A1);
            break;
        }
        case OP_put_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, R3_A6);
            r3_lw(b, R3_T0, R3_A6, 0); r3_lw(b, R3_T1, R3_A6, 4);
            r3_li32(b, R3_T4, JS_TAG_UNINITIALIZED);
            uint32_t ok = r3_bcc(b, R3_F3_BNE, R3_T1, R3_T4, 0);
            emit_tdz_call(b, pos);
            r3_patch_b(b, ok, b->count);
            emit_pop_pair(b, R3_T2, R3_T3);
            r3_sw(b, R3_T2, R3_A6, 0); r3_sw(b, R3_T3, R3_A6, 4);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        }

        case OP_goto8: case OP_goto16: case OP_goto: {
            int32_t diff = (op == OP_goto8) ? (int8_t)pc[0] : (op == OP_goto16) ? rd_i16(pc) : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos) emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            uint32_t j = r3_jal(b, R3_ZR, 0);
            pbt_nb_add_fixup(b, j, (uint32_t)target, R3_FIX_J21, 0);
            break;
        }
        case OP_if_false8: case OP_if_false:
        case OP_if_true8:  case OP_if_true: {
            bool is_true = (op == OP_if_true8 || op == OP_if_true);
            int32_t diff = (op == OP_if_false8 || op == OP_if_true8) ? (int8_t)pc[0] : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos) emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            emit_pop_pair(b, R3_T0, R3_T1);
            r3_addi(b, R3_T4, R3_ZR, 2);
            uint32_t slow = r3_bcc(b, R3_F3_BGEU, R3_T1, R3_T4, 0);
            r3_long_bcc_fixup(b, is_true ? R3_F3_BEQ : R3_F3_BNE, R3_T0, R3_ZR, (uint32_t)target, 0);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            r3_patch_b(b, slow, b->count);
            r3_call_stub(b, &cx, PBT_STUB_TO_BOOL);
            r3_long_bcc_fixup(b, R3_F3_BGE, R3_A0, R3_ZR, UINT32_MAX, 1);
            r3_long_bcc_fixup(b, is_true ? R3_F3_BEQ : R3_F3_BNE, R3_A0, R3_ZR, (uint32_t)target, 0);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_catch: {
            int32_t diff = rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            emit_push_special(b, JS_TAG_CATCH_OFFSET, (uint32_t)target);
            break;
        }
        case OP_nip_catch: {
            emit_pop_pair(b, R3_T2, R3_T3);
            uint32_t loop = b->count;
            emit_pop_pair(b, R3_T0, R3_T1);
            r3_li32(b, R3_T4, JS_TAG_CATCH_OFFSET);
            uint32_t found = r3_bcc(b, R3_F3_BEQ, R3_T1, R3_T4, 0);
            r3_addi(b, R3_SP_HW, R3_SP_HW, -16);
            r3_sw(b, R3_T2, R3_SP_HW, 0); r3_sw(b, R3_T3, R3_SP_HW, 4);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            r3_lw(b, R3_T2, R3_SP_HW, 0); r3_lw(b, R3_T3, R3_SP_HW, 4);
            r3_addi(b, R3_SP_HW, R3_SP_HW, 16);
            uint32_t back = r3_jal(b, R3_ZR, 0);
            r3_patch_j(b, back, loop);
            r3_patch_b(b, found, b->count);
            emit_push_pair(b, R3_T2, R3_T3);
            break;
        }
        case OP_return: {
            emit_pop_pair(b, R3_A0, R3_A1);
            r3_sw(b, R3_A0, R3_ST, lay->st_ret_val);
            r3_sw(b, R3_A1, R3_ST, lay->st_ret_val + 4);
            r3_sw(b, R3_SP, R3_ST, lay->st_sp);
            r3_sw(b, R3_ZR, R3_ST, lay->st_status);
            uint32_t j = r3_jal(b, R3_ZR, 0);
            pbt_nb_add_fixup(b, j, UINT32_MAX, R3_FIX_J21, 2);
            break;
        }
        case OP_return_undef: {
            r3_li32(b, R3_A1, JS_TAG_UNDEFINED);
            r3_sw(b, R3_ZR, R3_ST, lay->st_ret_val);
            r3_sw(b, R3_A1, R3_ST, lay->st_ret_val + 4);
            r3_sw(b, R3_SP, R3_ST, lay->st_sp);
            r3_sw(b, R3_ZR, R3_ST, lay->st_status);
            uint32_t j = r3_jal(b, R3_ZR, 0);
            pbt_nb_add_fixup(b, j, UINT32_MAX, R3_FIX_J21, 2);
            break;
        }

        /* ---- RV32 Int32 Fast Arithmetic & Bitwise ---- */
        case OP_add:
        case OP_sub: {
            r3_lw(b, R3_T0, R3_SP, -16); r3_lw(b, R3_T1, R3_SP, -12);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_or(b, R3_T4, R3_T1, R3_T3);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            if (op == OP_add) {
                r3_add(b, R3_T4, R3_T0, R3_T2);
                r3_xor(b, R3_T5, R3_T4, R3_T0);
                r3_xor(b, R3_T6, R3_T4, R3_T2);
            } else {
                r3_sub(b, R3_T4, R3_T0, R3_T2);
                r3_xor(b, R3_T5, R3_T0, R3_T2);
                r3_xor(b, R3_T6, R3_T0, R3_T4);
            }
            r3_and(b, R3_T5, R3_T5, R3_T6);
            uint32_t slow2 = r3_bcc(b, R3_F3_BLT, R3_T5, R3_ZR, 0);
            r3_sw(b, R3_T4, R3_SP, -16);
            r3_sw(b, R3_ZR, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            uint32_t slow = b->count;
            r3_patch_b(b, slow1, slow); r3_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV32_ABI_OP_BINOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_mul: {
            r3_lw(b, R3_T0, R3_SP, -16); r3_lw(b, R3_T1, R3_SP, -12);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_or(b, R3_T4, R3_T1, R3_T3);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            r3_mul(b, R3_T4, R3_T0, R3_T2);
            r3_mulh(b, R3_T5, R3_T0, R3_T2);
            r3_srai(b, R3_T6, R3_T4, 31);
            uint32_t slow2 = r3_bcc(b, R3_F3_BNE, R3_T5, R3_T6, 0);
            uint32_t nz = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            r3_or(b, R3_T6, R3_T0, R3_T2);
            uint32_t slow3 = r3_bcc(b, R3_F3_BLT, R3_T6, R3_ZR, 0);
            r3_patch_b(b, nz, b->count);
            r3_sw(b, R3_T4, R3_SP, -16);
            r3_sw(b, R3_ZR, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            uint32_t slow = b->count;
            r3_patch_b(b, slow1, slow); r3_patch_b(b, slow2, slow); r3_patch_b(b, slow3, slow);
            emit_abi_call4(b, &cx, RV32_ABI_OP_BINOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_and: case OP_or: case OP_xor:
        case OP_shl: case OP_sar: {
            r3_lw(b, R3_T0, R3_SP, -16); r3_lw(b, R3_T1, R3_SP, -12);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_or(b, R3_T4, R3_T1, R3_T3);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            if      (op == OP_and) r3_and(b, R3_T4, R3_T0, R3_T2);
            else if (op == OP_or)  r3_or(b, R3_T4, R3_T0, R3_T2);
            else if (op == OP_xor) r3_xor(b, R3_T4, R3_T0, R3_T2);
            else if (op == OP_shl) r3_sll(b, R3_T4, R3_T0, R3_T2);
            else                   r3_sra(b, R3_T4, R3_T0, R3_T2);
            r3_sw(b, R3_T4, R3_SP, -16);
            r3_sw(b, R3_ZR, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            r3_patch_b(b, slow1, b->count);
            emit_abi_call4(b, &cx, RV32_ABI_OP_BINOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_shr: {
            r3_lw(b, R3_T0, R3_SP, -16); r3_lw(b, R3_T1, R3_SP, -12);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_or(b, R3_T4, R3_T1, R3_T3);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            r3_srl(b, R3_T4, R3_T0, R3_T2);
            uint32_t slow2 = r3_bcc(b, R3_F3_BLT, R3_T4, R3_ZR, 0);
            r3_sw(b, R3_T4, R3_SP, -16);
            r3_sw(b, R3_ZR, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            uint32_t slow = b->count;
            r3_patch_b(b, slow1, slow); r3_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV32_ABI_OP_BINOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_div: case OP_mod: case OP_pow:
        case OP_in: case OP_instanceof:
            emit_abi_call4(b, &cx, RV32_ABI_OP_BINOP, pos, op);
            break;

        case OP_lt: case OP_lte: case OP_gt: case OP_gte:
        case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq: {
            r3_lw(b, R3_T0, R3_SP, -16); r3_lw(b, R3_T1, R3_SP, -12);
            r3_lw(b, R3_T2, R3_SP, -8);  r3_lw(b, R3_T3, R3_SP, -4);
            r3_or(b, R3_T4, R3_T1, R3_T3);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            if (op == OP_lt) { r3_slt(b, R3_T4, R3_T0, R3_T2); }
            else if (op == OP_gt) { r3_slt(b, R3_T4, R3_T2, R3_T0); }
            else if (op == OP_lte) { r3_slt(b, R3_T4, R3_T2, R3_T0); r3_xori(b, R3_T4, R3_T4, 1); }
            else if (op == OP_gte) { r3_slt(b, R3_T4, R3_T0, R3_T2); r3_xori(b, R3_T4, R3_T4, 1); }
            else if (op == OP_eq || op == OP_strict_eq) { r3_xor(b, R3_T4, R3_T0, R3_T2); r3_sltiu(b, R3_T4, R3_T4, 1); }
            else { r3_xor(b, R3_T4, R3_T0, R3_T2); r3_sltiu(b, R3_T4, R3_T4, 1); r3_xori(b, R3_T4, R3_T4, 1); }
            r3_li32(b, R3_T5, JS_TAG_BOOL);
            r3_sw(b, R3_T4, R3_SP, -16);
            r3_sw(b, R3_T5, R3_SP, -12);
            r3_addi(b, R3_SP, R3_SP, -8);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            r3_patch_b(b, slow1, b->count);
            emit_abi_call4(b, &cx, RV32_ABI_OP_BINOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_inc:
        case OP_dec: {
            r3_lw(b, R3_T0, R3_SP, -8); r3_lw(b, R3_T1, R3_SP, -4);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T1, R3_ZR, 0);
            r3_addi(b, R3_T4, R3_T0, (op == OP_inc) ? 1 : -1);
            uint32_t slow2 = (op == OP_inc) ? r3_bcc(b, R3_F3_BLT, R3_T4, R3_T0, 0)
                                            : r3_bcc(b, R3_F3_BLT, R3_T0, R3_T4, 0);
            r3_sw(b, R3_T4, R3_SP, -8);
            r3_sw(b, R3_ZR, R3_SP, -4);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            uint32_t slow = b->count;
            r3_patch_b(b, slow1, slow); r3_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV32_ABI_OP_UNOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_not: {
            r3_lw(b, R3_T0, R3_SP, -8); r3_lw(b, R3_T1, R3_SP, -4);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T1, R3_ZR, 0);
            r3_xori(b, R3_T4, R3_T0, -1);
            r3_sw(b, R3_T4, R3_SP, -8);
            r3_sw(b, R3_ZR, R3_SP, -4);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            r3_patch_b(b, slow1, b->count);
            emit_abi_call4(b, &cx, RV32_ABI_OP_UNOP, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_neg: case OP_plus: case OP_post_inc: case OP_post_dec:
        case OP_lnot: case OP_typeof: case OP_typeof_is_undefined: case OP_typeof_is_function:
            emit_abi_call4(b, &cx, RV32_ABI_OP_UNOP, pos, op);
            break;

        case OP_inc_loc:
        case OP_dec_loc: {
            uint32_t idx = pc[0];
            emit_load_slot(b, R3_VAR, idx, R3_T0, R3_T1);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T1, R3_ZR, 0);
            r3_addi(b, R3_T4, R3_T0, (op == OP_inc_loc) ? 1 : -1);
            uint32_t slow2 = (op == OP_inc_loc) ? r3_bcc(b, R3_F3_BLT, R3_T4, R3_T0, 0)
                                                : r3_bcc(b, R3_F3_BLT, R3_T0, R3_T4, 0);
            emit_store_slot(b, R3_VAR, idx, R3_T4, R3_ZR);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            uint32_t slow = b->count;
            r3_patch_b(b, slow1, slow); r3_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV32_ABI_OP_LOC_ARITH, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_add_loc: {
            uint32_t idx = pc[0];
            emit_load_slot(b, R3_VAR, idx, R3_T0, R3_T1);
            r3_lw(b, R3_T2, R3_SP, -8); r3_lw(b, R3_T3, R3_SP, -4);
            r3_or(b, R3_T4, R3_T1, R3_T3);
            uint32_t slow1 = r3_bcc(b, R3_F3_BNE, R3_T4, R3_ZR, 0);
            r3_add(b, R3_T4, R3_T0, R3_T2);
            r3_xor(b, R3_T5, R3_T4, R3_T0);
            r3_xor(b, R3_T6, R3_T4, R3_T2);
            r3_and(b, R3_T5, R3_T5, R3_T6);
            uint32_t slow2 = r3_bcc(b, R3_F3_BLT, R3_T5, R3_ZR, 0);
            emit_store_slot(b, R3_VAR, idx, R3_T4, R3_ZR);
            r3_addi(b, R3_SP, R3_SP, -8);
            uint32_t done = r3_jal(b, R3_ZR, 0);
            uint32_t slow = b->count;
            r3_patch_b(b, slow1, slow); r3_patch_b(b, slow2, slow);
            emit_abi_call4(b, &cx, RV32_ABI_OP_LOC_ARITH, pos, op);
            r3_patch_j(b, done, b->count);
            break;
        }
        case OP_is_undefined:
        case OP_is_null:
        case OP_is_undefined_or_null: {
            r3_lw(b, R3_T0, R3_SP, -8); r3_lw(b, R3_T1, R3_SP, -4);
            if (op == OP_is_undefined) { r3_addi(b, R3_T2, R3_T1, -JS_TAG_UNDEFINED); r3_sltiu(b, R3_T2, R3_T2, 1); }
            else if (op == OP_is_null) { r3_addi(b, R3_T2, R3_T1, -JS_TAG_NULL); r3_sltiu(b, R3_T2, R3_T2, 1); }
            else { r3_addi(b, R3_T2, R3_T1, -JS_TAG_NULL); r3_sltiu(b, R3_T2, R3_T2, 2); }
            r3_li32(b, R3_T3, JS_TAG_BOOL);
            r3_sw(b, R3_T2, R3_SP, -8); r3_sw(b, R3_T3, R3_SP, -4);
            emit_free_val(b, &cx, R3_T0, R3_T1);
            break;
        }
        case OP_get_field:
        case OP_get_field2: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                r3_li32(b, R3_A2, (int32_t)pos);
                r3_li32(b, R3_A3, (int32_t)my_slot);
                r3_call_stub(b, &cx, (op == OP_get_field2) ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC);
                r3_long_bcc_fixup(b, R3_F3_BNE, R3_A0, R3_ZR, UINT32_MAX, 1);
            } else {
                emit_abi_call4(b, &cx, RV32_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_put_field: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                r3_li32(b, R3_A2, (int32_t)pos);
                r3_li32(b, R3_A3, (int32_t)my_slot);
                r3_call_stub(b, &cx, PBT_STUB_PUT_FIELD_IC);
                r3_long_bcc_fixup(b, R3_F3_BNE, R3_A0, R3_ZR, UINT32_MAX, 1);
            } else {
                emit_abi_call4(b, &cx, RV32_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_define_field: {
            uint32_t atom = rd_u32(pc);
            if (!(atom & 0x80000000u) && ic_slot < 1023u) ic_slot++;
            emit_abi_call4(b, &cx, RV32_ABI_OP_FIELD, pos, op);
            break;
        }
        case OP_get_length: case OP_get_array_el: case OP_get_array_el2:
        case OP_put_array_el: case OP_define_array_el:
            emit_abi_call4(b, &cx, RV32_ABI_OP_ARRAY, pos, op); break;
        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
        case OP_call: case OP_call_method: case OP_call_constructor: case OP_apply:
            emit_abi_call4(b, &cx, RV32_ABI_OP_CALL, pos, op); break;
        case OP_object: case OP_array_from: case OP_fclosure: case OP_fclosure8:
        case OP_push_empty_string: case OP_push_atom_value: case OP_push_this:
        case OP_get_var: case OP_get_var_undef: case OP_put_var: case OP_put_var_init:
        case OP_set_name: case OP_set_name_computed: case OP_set_proto:
        case OP_close_loc: case OP_delete: case OP_to_object: case OP_to_propkey:
        case OP_special_object: case OP_rest: case OP_throw: case OP_throw_error:
        case OP_check_ctor: case OP_check_ctor_return: case OP_push_bigint_i32:
            emit_abi_call4(b, &cx, RV32_ABI_OP_MISC, pos, op); break;
        default:
            emit_osr_bailout(b, lay, pos); break;
        }
        pos += (uint32_t)sz;
    }

    if (b->oom || b->failed) return false;

    uint32_t ep_exc = b->count;
    r3_addi(b, R3_T0, R3_ZR, 1);
    r3_sw(b, R3_T0, R3_ST, lay->st_status);

    uint32_t ep_ret = b->count;
    r3_lw(b, R3_SF,    R3_SP_HW, 40);
    r3_lw(b, R3_VREFS, R3_SP_HW, 36);
    r3_lw(b, R3_CPOOL, R3_SP_HW, 32);
    r3_lw(b, R3_BC,    R3_SP_HW, 28);
    r3_lw(b, R3_ABI,   R3_SP_HW, 24);
    r3_lw(b, R3_ARG,   R3_SP_HW, 20);
    r3_lw(b, R3_VAR,   R3_SP_HW, 16);
    r3_lw(b, R3_SP,    R3_SP_HW, 12);
    r3_lw(b, R3_CTX,   R3_SP_HW, 8);
    r3_lw(b, R3_ST,    R3_SP_HW, 4);
    r3_lw(b, R3_RA,    R3_SP_HW, 0);
    r3_addi(b, R3_SP_HW, R3_SP_HW, 48);
    r3_ret(b);

    for (uint32_t i = 0; i < b->fixup_count; ++i) {
        const PbtFixup *f = &b->fixups[i];
        uint32_t target_ins;
        if (f->epilogue_id == 1) target_ins = ep_exc;
        else if (f->epilogue_id == 2) target_ins = ep_ret;
        else {
            if (f->target_bc >= bc_len || b->bc_to_ins[f->target_bc] == UINT32_MAX) {
                b->failed = true; return false;
            }
            target_ins = b->bc_to_ins[f->target_bc];
        }
        r3_patch_j(b, f->ins_idx, target_ins);
    }
    return !b->oom && !b->failed;
}

const PbtNatvBackend pbt_backend_riscv32 = {
    .arch = PBT_ARCH_RISCV32,
    .name = "riscv32",
    .byte_addressed = false,
    .emit_stubs = riscv32_emit_stubs,
    .emit_func = riscv32_emit_func
};
