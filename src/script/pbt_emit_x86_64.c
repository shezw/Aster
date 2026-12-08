/* Aster | PBT NATV x86_64 (System V AMD64, LP64) Zero-Relocation PIC Emitter | 2026-12-08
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
    X64_OP_COUNT
};

/* x86_64 registers (System V AMD64):
 * Callee-saved pinned: rbx=b, rbp=ctx, r12=st, r13=sp, r14=var_buf, r15=abi.
 * Stack slots (rsp % 16 == 0 in func): [rsp+0]=sf, [rsp+8]=arg_buf, [rsp+16]=cpool. */
enum {
    X_RAX = 0, X_RCX = 1, X_RDX = 2, X_RBX = 3,
    X_RSP = 4, X_RBP = 5, X_RSI = 6, X_RDI = 7,
    X_R8  = 8, X_R9  = 9, X_R10 = 10, X_R11 = 11,
    X_R12 = 12, X_R13 = 13, X_R14 = 14, X_R15 = 15,

    X_BC  = X_RBX,
    X_CTX = X_RBP,
    X_ST  = X_R12,
    X_SP  = X_R13,
    X_VAR = X_R14,
    X_ABI = X_R15
};

enum {
    X_SLOT_SF    = 0,
    X_SLOT_ARG   = 8,
    X_SLOT_CPOOL = 16
};

/* x86 condition codes (0x80+cc for Jcc rel32, 0x90+cc for SETcc). */
enum {
    X_CC_O  = 0x0, X_CC_NO = 0x1,
    X_CC_B  = 0x2, X_CC_AE = 0x3,
    X_CC_E  = 0x4, X_CC_NE = 0x5,
    X_CC_BE = 0x6, X_CC_A  = 0x7,
    X_CC_S  = 0x8, X_CC_NS = 0x9,
    X_CC_L  = 0xC, X_CC_GE = 0xD,
    X_CC_LE = 0xE, X_CC_G  = 0xF
};

enum { X_FIX_REL32 = 1 };

enum {
    X64_ABI_FREE_VAL        = 0 * 8,
    X64_ABI_POLL_INTERRUPTS = 1 * 8,
    X64_ABI_OP_TO_BOOL      = 2 * 8,
    X64_ABI_OP_BINOP        = 3 * 8,
    X64_ABI_OP_UNOP         = 4 * 8,
    X64_ABI_OP_LOC_ARITH    = 5 * 8,
    X64_ABI_OP_FIELD        = 6 * 8,
    X64_ABI_OP_ARRAY        = 7 * 8,
    X64_ABI_OP_CALL         = 8 * 8,
    X64_ABI_OP_MISC         = 9 * 8,
    X64_ABI_OP_TDZ_ERROR    = 10 * 8
};

static inline uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int16_t  rd_i16(const uint8_t *p) { return (int16_t)rd_u16(p); }
static inline uint32_t rd_u32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline int32_t  rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }

static inline void x_e8(PbtNatvBuf *b, uint8_t v)   { pbt_nb_emit8(b, v); }
static inline void x_e32(PbtNatvBuf *b, uint32_t v) { pbt_nb_emit32_le(b, v); }

static inline void x_rex(PbtNatvBuf *b, int w, int r, int x, int rm)
{
    uint8_t v = (uint8_t)(0x40u | ((w & 1) << 3) | (((r >> 3) & 1) << 2) | (((x >> 3) & 1) << 1) | ((rm >> 3) & 1));
    if (v != 0x40u) x_e8(b, v);
}

static inline void x_modrm_rr(PbtNatvBuf *b, int reg, int rm)
{ x_e8(b, (uint8_t)(0xC0u | ((reg & 7) << 3) | (rm & 7))); }

static inline void x_modrm_mem(PbtNatvBuf *b, int reg, int base, int32_t disp)
{
    int bl = base & 7;
    if (disp == 0 && bl != 5) {
        x_e8(b, (uint8_t)(((reg & 7) << 3) | bl));
        if (bl == 4) x_e8(b, 0x24u);
    } else if (disp >= -128 && disp <= 127) {
        x_e8(b, (uint8_t)(0x40u | ((reg & 7) << 3) | bl));
        if (bl == 4) x_e8(b, 0x24u);
        x_e8(b, (uint8_t)(int8_t)disp);
    } else {
        x_e8(b, (uint8_t)(0x80u | ((reg & 7) << 3) | bl));
        if (bl == 4) x_e8(b, 0x24u);
        x_e32(b, (uint32_t)disp);
    }
}

static inline void x_modrm_sib(PbtNatvBuf *b, int reg, int base, int idx, int scale_log2, int32_t disp)
{
    int bl = base & 7;
    uint8_t sib = (uint8_t)(((scale_log2 & 3) << 6) | ((idx & 7) << 3) | bl);
    if (disp == 0 && bl != 5) {
        x_e8(b, (uint8_t)(((reg & 7) << 3) | 4));
        x_e8(b, sib);
    } else if (disp >= -128 && disp <= 127) {
        x_e8(b, (uint8_t)(0x40u | ((reg & 7) << 3) | 4));
        x_e8(b, sib);
        x_e8(b, (uint8_t)(int8_t)disp);
    } else {
        x_e8(b, (uint8_t)(0x80u | ((reg & 7) << 3) | 4));
        x_e8(b, sib);
        x_e32(b, (uint32_t)disp);
    }
}

/* ---- x86_64 Core Encoders ---- */
static inline void x_push(PbtNatvBuf *b, int r) { x_rex(b, 0, 0, 0, r); x_e8(b, (uint8_t)(0x50u + (r & 7))); }
static inline void x_pop(PbtNatvBuf *b, int r)  { x_rex(b, 0, 0, 0, r); x_e8(b, (uint8_t)(0x58u + (r & 7))); }
static inline void x_ret(PbtNatvBuf *b)         { x_e8(b, 0xC3u); }

static inline void x_mov_rr64(PbtNatvBuf *b, int dst, int src)
{ if (dst == src) return; x_rex(b, 1, src, 0, dst); x_e8(b, 0x89u); x_modrm_rr(b, src, dst); }
static inline void x_mov_rr32(PbtNatvBuf *b, int dst, int src)
{ x_rex(b, 0, src, 0, dst); x_e8(b, 0x89u); x_modrm_rr(b, src, dst); }

static inline void x_mov_ri32(PbtNatvBuf *b, int dst, uint32_t imm)
{
    if (imm == 0) { x_rex(b, 0, dst, 0, dst); x_e8(b, 0x31u); x_modrm_rr(b, dst, dst); return; }
    x_rex(b, 0, 0, 0, dst); x_e8(b, (uint8_t)(0xB8u + (dst & 7))); x_e32(b, imm);
}

static inline void x_ld64(PbtNatvBuf *b, int dst, int base, int32_t disp)
{ x_rex(b, 1, dst, 0, base); x_e8(b, 0x8Bu); x_modrm_mem(b, dst, base, disp); }
static inline void x_st64(PbtNatvBuf *b, int base, int32_t disp, int src)
{ x_rex(b, 1, src, 0, base); x_e8(b, 0x89u); x_modrm_mem(b, src, base, disp); }
static inline void x_st64_i32(PbtNatvBuf *b, int base, int32_t disp, int32_t imm)
{ x_rex(b, 1, 0, 0, base); x_e8(b, 0xC7u); x_modrm_mem(b, 0, base, disp); x_e32(b, (uint32_t)imm); }

static inline void x_ld32(PbtNatvBuf *b, int dst, int base, int32_t disp)
{ x_rex(b, 0, dst, 0, base); x_e8(b, 0x8Bu); x_modrm_mem(b, dst, base, disp); }
static inline void x_st32_i32(PbtNatvBuf *b, int base, int32_t disp, int32_t imm)
{ x_rex(b, 0, 0, 0, base); x_e8(b, 0xC7u); x_modrm_mem(b, 0, base, disp); x_e32(b, (uint32_t)imm); }

static inline void x_ld16u(PbtNatvBuf *b, int dst, int base, int32_t disp)
{ x_rex(b, 0, dst, 0, base); x_e8(b, 0x0Fu); x_e8(b, 0xB7u); x_modrm_mem(b, dst, base, disp); }
static inline void x_ld8u(PbtNatvBuf *b, int dst, int base, int32_t disp)
{ x_rex(b, 0, dst, 0, base); x_e8(b, 0x0Fu); x_e8(b, 0xB6u); x_modrm_mem(b, dst, base, disp); }

static inline void x_lea_disp32(PbtNatvBuf *b, int dst, int base, int32_t disp)
{ x_rex(b, 0, dst, 0, base); x_e8(b, 0x8Du); x_modrm_mem(b, dst, base, disp); }

static inline void x_inc_m32(PbtNatvBuf *b, int base, int32_t disp)
{ x_rex(b, 0, 0, 0, base); x_e8(b, 0xFFu); x_modrm_mem(b, 0, base, disp); }
static inline void x_dec_m32(PbtNatvBuf *b, int base, int32_t disp)
{ x_rex(b, 0, 0, 0, base); x_e8(b, 0xFFu); x_modrm_mem(b, 1, base, disp); }

static inline void x_alu_ri64(PbtNatvBuf *b, int op_ext, int rm, int32_t imm)
{
    x_rex(b, 1, 0, 0, rm);
    if (imm >= -128 && imm <= 127) { x_e8(b, 0x83u); x_modrm_rr(b, op_ext, rm); x_e8(b, (uint8_t)(int8_t)imm); }
    else { x_e8(b, 0x81u); x_modrm_rr(b, op_ext, rm); x_e32(b, (uint32_t)imm); }
}
static inline void x_alu_ri32(PbtNatvBuf *b, int op_ext, int rm, int32_t imm)
{
    x_rex(b, 0, 0, 0, rm);
    if (imm >= -128 && imm <= 127) { x_e8(b, 0x83u); x_modrm_rr(b, op_ext, rm); x_e8(b, (uint8_t)(int8_t)imm); }
    else { x_e8(b, 0x81u); x_modrm_rr(b, op_ext, rm); x_e32(b, (uint32_t)imm); }
}
static inline void x_add_ri64(PbtNatvBuf *b, int r, int32_t imm) { if (imm) x_alu_ri64(b, 0, r, imm); }
static inline void x_sub_ri64(PbtNatvBuf *b, int r, int32_t imm) { if (imm) x_alu_ri64(b, 5, r, imm); }
static inline void x_add_ri32(PbtNatvBuf *b, int r, int32_t imm) { x_alu_ri32(b, 0, r, imm); }
static inline void x_sub_ri32(PbtNatvBuf *b, int r, int32_t imm) { x_alu_ri32(b, 5, r, imm); }
static inline void x_cmp_ri32(PbtNatvBuf *b, int r, int32_t imm) { x_alu_ri32(b, 7, r, imm); }
static inline void x_cmp_ri64(PbtNatvBuf *b, int r, int32_t imm) { x_alu_ri64(b, 7, r, imm); }

static inline void x_add_rr64(PbtNatvBuf *b, int dst, int src) { x_rex(b, 1, src, 0, dst); x_e8(b, 0x01u); x_modrm_rr(b, src, dst); }
static inline void x_add_rr32(PbtNatvBuf *b, int dst, int src) { x_rex(b, 0, src, 0, dst); x_e8(b, 0x01u); x_modrm_rr(b, src, dst); }
static inline void x_sub_rr32(PbtNatvBuf *b, int dst, int src) { x_rex(b, 0, src, 0, dst); x_e8(b, 0x29u); x_modrm_rr(b, src, dst); }
static inline void x_and_rr32(PbtNatvBuf *b, int dst, int src) { x_rex(b, 0, src, 0, dst); x_e8(b, 0x21u); x_modrm_rr(b, src, dst); }
static inline void x_or_rr32(PbtNatvBuf *b, int dst, int src)  { x_rex(b, 0, src, 0, dst); x_e8(b, 0x09u); x_modrm_rr(b, src, dst); }
static inline void x_xor_rr32(PbtNatvBuf *b, int dst, int src) { x_rex(b, 0, src, 0, dst); x_e8(b, 0x31u); x_modrm_rr(b, src, dst); }
static inline void x_cmp_rr32(PbtNatvBuf *b, int a, int c)     { x_rex(b, 0, c, 0, a); x_e8(b, 0x39u); x_modrm_rr(b, c, a); }
static inline void x_test_rr64(PbtNatvBuf *b, int a, int c)    { x_rex(b, 1, c, 0, a); x_e8(b, 0x85u); x_modrm_rr(b, c, a); }
static inline void x_test_rr32(PbtNatvBuf *b, int a, int c)    { x_rex(b, 0, c, 0, a); x_e8(b, 0x85u); x_modrm_rr(b, c, a); }
static inline void x_imul_rr32(PbtNatvBuf *b, int dst, int src)
{ x_rex(b, 0, dst, 0, src); x_e8(b, 0x0Fu); x_e8(b, 0xAFu); x_modrm_rr(b, dst, src); }
static inline void x_imul_rri32(PbtNatvBuf *b, int dst, int src, int32_t imm)
{ x_rex(b, 0, dst, 0, src); x_e8(b, 0x69u); x_modrm_rr(b, dst, src); x_e32(b, (uint32_t)imm); }
static inline void x_not32(PbtNatvBuf *b, int r) { x_rex(b, 0, 0, 0, r); x_e8(b, 0xF7u); x_modrm_rr(b, 2, r); }
static inline void x_sh_cl32(PbtNatvBuf *b, int op_ext, int r) { x_rex(b, 0, 0, 0, r); x_e8(b, 0xD3u); x_modrm_rr(b, op_ext, r); }
static inline void x_shl_i64(PbtNatvBuf *b, int r, uint8_t sh) { x_rex(b, 1, 0, 0, r); x_e8(b, 0xC1u); x_modrm_rr(b, 4, r); x_e8(b, sh); }
static inline void x_setcc_al(PbtNatvBuf *b, int cc) { x_e8(b, 0x0Fu); x_e8(b, (uint8_t)(0x90u + (cc & 0xf))); x_e8(b, 0xC0u); }
static inline void x_movzx_eax_al(PbtNatvBuf *b) { x_e8(b, 0x0Fu); x_e8(b, 0xB6u); x_e8(b, 0xC0u); }

static inline void x_call_mem(PbtNatvBuf *b, int base, int32_t disp)
{ x_rex(b, 0, 0, 0, base); x_e8(b, 0xFFu); x_modrm_mem(b, 2, base, disp); }
static inline void x_call_sib(PbtNatvBuf *b, int base, int idx)
{ x_rex(b, 0, 0, idx, base); x_e8(b, 0xFFu); x_modrm_sib(b, 2, base, idx, 0, 0); }

static inline uint32_t x_jmp32(PbtNatvBuf *b) { x_e8(b, 0xE9u); uint32_t off = b->byte_len; x_e32(b, 0); return off; }
static inline uint32_t x_jcc32(PbtNatvBuf *b, int cc)
{ x_e8(b, 0x0Fu); x_e8(b, (uint8_t)(0x80u + (cc & 0xf))); uint32_t off = b->byte_len; x_e32(b, 0); return off; }

static inline void x_patch_rel32(PbtNatvBuf *b, uint32_t patch_off, uint32_t target_off)
{ pbt_nb_patch_i32_le(b, patch_off, (int32_t)target_off - (int32_t)(patch_off + 4u)); }

static inline void x_call_abs(PbtNatvBuf *b, uint32_t cur_abs_off, uint32_t target_abs_off)
{ x_e8(b, 0xE8u); x_e32(b, (uint32_t)((int32_t)target_abs_off - (int32_t)(cur_abs_off + 5u))); }
static inline void x_jmp_abs(PbtNatvBuf *b, uint32_t cur_abs_off, uint32_t target_abs_off)
{ x_e8(b, 0xE9u); x_e32(b, (uint32_t)((int32_t)target_abs_off - (int32_t)(cur_abs_off + 5u))); }

/* ---- High-Level QuickJS Value Helpers (LP64 JSValue: u at +0, tag at +8) ---- */

typedef struct {
    const PbtNatvStubs *stubs;
    uint32_t func_base;
} X64Ctx;

static inline void x_call_stub(PbtNatvBuf *b, const X64Ctx *cx, PbtStubId id)
{ x_call_abs(b, cx->func_base + b->byte_len, cx->stubs->ins[id]); }

static inline void emit_load_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    int32_t off = (int32_t)(idx * 16u);
    x_ld64(b, r_u, base, off);
    x_ld64(b, r_tag, base, off + 8);
}

static inline void emit_store_slot(PbtNatvBuf *b, int base, uint32_t idx, int r_u, int r_tag)
{
    int32_t off = (int32_t)(idx * 16u);
    x_st64(b, base, off, r_u);
    x_st64(b, base, off + 8, r_tag);
}

static inline void emit_push_pair(PbtNatvBuf *b, int r_u, int r_tag)
{
    x_st64(b, X_SP, 0, r_u);
    x_st64(b, X_SP, 8, r_tag);
    x_add_ri64(b, X_SP, 16);
}

static inline void emit_pop_pair(PbtNatvBuf *b, int r_u, int r_tag)
{
    x_sub_ri64(b, X_SP, 16);
    x_ld64(b, r_u, X_SP, 0);
    x_ld64(b, r_tag, X_SP, 8);
}

/* Refcounted iff tag in [-9..-1], i.e. (uint32_t)(tag + 9) < 9. Clobbers ecx. */
static inline uint32_t emit_skip_if_not_refcounted(PbtNatvBuf *b, int r_tag)
{
    x_lea_disp32(b, X_RCX, r_tag, 9);
    x_cmp_ri32(b, X_RCX, 9);
    return x_jcc32(b, X_CC_AE);
}

static void emit_dup_val(PbtNatvBuf *b, const X64Ctx *cx, int r_u, int r_tag)
{
    uint32_t skip = emit_skip_if_not_refcounted(b, r_tag);
    if (r_u == X_RAX && r_tag == X_RDX) {
        x_call_stub(b, cx, PBT_STUB_DUP_01);
    } else if (r_u == X_R10 && r_tag == X_R11) {
        x_call_stub(b, cx, PBT_STUB_DUP_23);
    } else {
        x_inc_m32(b, r_u, -4);
    }
    x_patch_rel32(b, skip, b->byte_len);
}

static void emit_free_val(PbtNatvBuf *b, const X64Ctx *cx, int r_u, int r_tag)
{
    uint32_t skip = emit_skip_if_not_refcounted(b, r_tag);
    if (r_u != X_RAX) x_mov_rr64(b, X_RAX, r_u);
    if (r_tag != X_RDX) x_mov_rr64(b, X_RDX, r_tag);
    x_call_stub(b, cx, PBT_STUB_FREE_01);
    x_patch_rel32(b, skip, b->byte_len);
}

static void emit_abi_call4(PbtNatvBuf *b, const X64Ctx *cx, uint32_t abi_off, uint32_t pc_off, uint32_t opcode)
{
    x_mov_ri32(b, X_RDX, pc_off);
    x_mov_ri32(b, X_RCX, opcode);
    x_mov_ri32(b, X_R11, abi_off);
    x_call_stub(b, cx, PBT_STUB_ABI_CALL);
    x_test_rr64(b, X_RAX, X_RAX);
    uint32_t exc = x_jcc32(b, X_CC_E);
    pbt_nb_add_fixup(b, exc, UINT32_MAX, X_FIX_REL32, 1);
}

static bool x86_64_emit_stubs(PbtNatvBuf *b, const AsterQJSLayout *lay, PbtNatvStubs *out)
{
    if (lay->ptr_size != 8 || lay->jsvalue_size != 16 || lay->jsvalue_tag_off != 8)
        return false;

    /* 1. PBT_STUB_DUP_01: (rax, rdx) refcount++ */
    out->ins[PBT_STUB_DUP_01] = b->byte_len;
    x_inc_m32(b, X_RAX, -4);
    x_ret(b);

    /* 2. PBT_STUB_DUP_23: (r10, r11) refcount++ */
    out->ins[PBT_STUB_DUP_23] = b->byte_len;
    x_inc_m32(b, X_R10, -4);
    x_ret(b);

    /* 3. PBT_STUB_FREE_01: (rax=ptr, rdx=tag) refcount--; slow abi->free_val(ctx, ptr, tag) */
    out->ins[PBT_STUB_FREE_01] = b->byte_len;
    x_dec_m32(b, X_RAX, -4);
    uint32_t slow_free = x_jcc32(b, X_CC_LE);
    x_ret(b);
    x_patch_rel32(b, slow_free, b->byte_len);
    x_sub_ri64(b, X_RSP, 8); /* align rsp to 16B */
    x_mov_rr64(b, X_RDI, X_CTX);
    x_mov_rr64(b, X_RSI, X_RAX);
    /* edx already holds tag */
    x_call_mem(b, X_ABI, X64_ABI_FREE_VAL);
    x_add_ri64(b, X_RSP, 8);
    x_ret(b);

    /* 4. PBT_STUB_ABI_CALL: r11d=abi_off, edx=pc_off, ecx=op -> X_SP=rax, returns rax */
    out->ins[PBT_STUB_ABI_CALL] = b->byte_len;
    x_sub_ri64(b, X_RSP, 8);
    x_mov_rr64(b, X_RDI, X_ST);
    x_mov_rr64(b, X_RSI, X_SP);
    x_call_sib(b, X_ABI, X_R11);
    x_mov_rr64(b, X_SP, X_RAX);
    x_add_ri64(b, X_RSP, 8);
    x_ret(b);

    /* 5. PBT_STUB_TO_BOOL: popped (r8=u, r9=tag) with tag > 1 -> eax = 0/1 or -1 (exc) */
    out->ins[PBT_STUB_TO_BOOL] = b->byte_len;
    x_lea_disp32(b, X_RCX, X_R9, -2);
    x_cmp_ri32(b, X_RCX, 1);
    uint32_t not_nu = x_jcc32(b, X_CC_A);
    x_mov_ri32(b, X_RAX, 0);
    x_ret(b);
    x_patch_rel32(b, not_nu, b->byte_len);
    x_sub_ri64(b, X_RSP, 8);
    emit_push_pair(b, X_R8, X_R9);
    x_mov_rr64(b, X_RDI, X_ST);
    x_mov_rr64(b, X_RSI, X_SP);
    x_call_mem(b, X_ABI, X64_ABI_OP_TO_BOOL);
    x_sub_ri64(b, X_SP, 16);
    x_add_ri64(b, X_RSP, 8);
    x_ret(b);

    /* 6 & 7. PBT_STUB_GET_FIELD_IC / GET_FIELD2_IC: edx=pc_off, ecx=slot -> rax!=0 on ok */
    for (int is2 = 0; is2 < 2; ++is2) {
        out->ins[is2 ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC] = b->byte_len;
        x_ld64(b, X_R8, X_SP, -16); /* obj_u */
        x_ld64(b, X_R9, X_SP, -8);  /* obj_tag */
        x_cmp_ri64(b, X_R9, -1);    /* JS_TAG_OBJECT */
        uint32_t m1 = x_jcc32(b, X_CC_NE);
        x_ld64(b, X_R10, X_BC, lay->bc_ic);
        x_test_rr64(b, X_R10, X_R10);
        uint32_t m2 = x_jcc32(b, X_CC_E);
        x_ld16u(b, X_R11, X_BC, lay->bc_ic_count);
        x_cmp_rr32(b, X_RCX, X_R11); /* slot >= ic_count */
        uint32_t m3 = x_jcc32(b, X_CC_AE);
        x_imul_rri32(b, X_RAX, X_RCX, lay->prop_ic_size);
        x_add_rr64(b, X_R10, X_RAX); /* r10 = &aster_ic[slot] */
        x_ld8u(b, X_RAX, X_R10, lay->ic_flags);
        x_cmp_ri32(b, X_RAX, 1);
        uint32_t m4 = x_jcc32(b, X_CC_NE);
        x_ld64(b, X_RAX, X_R8, lay->obj_shape);
        x_ld32(b, X_RAX, X_RAX, lay->shape_id);
        x_ld32(b, X_R11, X_R10, lay->ic_shape_id);
        x_cmp_rr32(b, X_RAX, X_R11);
        uint32_t m5 = x_jcc32(b, X_CC_NE);
        /* HIT! */
        x_ld16u(b, X_RAX, X_R10, lay->ic_idx);
        x_ld64(b, X_R11, X_R8, lay->obj_prop);
        x_shl_i64(b, X_RAX, 4);
        x_add_rr64(b, X_R11, X_RAX);
        x_ld64(b, X_R10, X_R11, 0); /* prop_u */
        x_ld64(b, X_R11, X_R11, 8); /* prop_tag */
        uint32_t ndup = emit_skip_if_not_refcounted(b, X_R11);
        x_inc_m32(b, X_R10, -4);
        x_patch_rel32(b, ndup, b->byte_len);
        if (is2) {
            emit_push_pair(b, X_R10, X_R11);
            x_mov_rr64(b, X_RAX, X_SP);
            x_ret(b);
        } else {
            x_st64(b, X_SP, -16, X_R10);
            x_st64(b, X_SP, -8, X_R11);
            uint32_t nfree = emit_skip_if_not_refcounted(b, X_R9);
            x_sub_ri64(b, X_RSP, 8);
            x_mov_rr64(b, X_RAX, X_R8);
            x_mov_rr64(b, X_RDX, X_R9);
            x_call_abs(b, b->byte_len, out->ins[PBT_STUB_FREE_01]);
            x_add_ri64(b, X_RSP, 8);
            x_patch_rel32(b, nfree, b->byte_len);
            x_mov_rr64(b, X_RAX, X_SP);
            x_ret(b);
        }
        uint32_t miss = b->byte_len;
        x_patch_rel32(b, m1, miss); x_patch_rel32(b, m2, miss); x_patch_rel32(b, m3, miss);
        x_patch_rel32(b, m4, miss); x_patch_rel32(b, m5, miss);
        x_mov_ri32(b, X_RCX, is2 ? OP_get_field2 : OP_get_field);
        x_mov_ri32(b, X_R11, X64_ABI_OP_FIELD);
        x_jmp_abs(b, b->byte_len, out->ins[PBT_STUB_ABI_CALL]);
    }

    /* 8. PBT_STUB_PUT_FIELD_IC: edx=pc_off, ecx=slot -> rax!=0 on ok */
    out->ins[PBT_STUB_PUT_FIELD_IC] = b->byte_len;
    x_ld64(b, X_R8, X_SP, -32); /* obj_u */
    x_ld64(b, X_R9, X_SP, -24); /* obj_tag */
    x_cmp_ri64(b, X_R9, -1);
    uint32_t pm1 = x_jcc32(b, X_CC_NE);
    x_ld64(b, X_R10, X_BC, lay->bc_ic);
    x_test_rr64(b, X_R10, X_R10);
    uint32_t pm2 = x_jcc32(b, X_CC_E);
    x_ld16u(b, X_R11, X_BC, lay->bc_ic_count);
    x_cmp_rr32(b, X_RCX, X_R11);
    uint32_t pm3 = x_jcc32(b, X_CC_AE);
    x_imul_rri32(b, X_RAX, X_RCX, lay->prop_ic_size);
    x_add_rr64(b, X_R10, X_RAX);
    x_ld8u(b, X_RAX, X_R10, lay->ic_flags);
    x_cmp_ri32(b, X_RAX, 3);
    uint32_t pm4 = x_jcc32(b, X_CC_NE);
    x_ld64(b, X_RAX, X_R8, lay->obj_shape);
    x_ld32(b, X_RAX, X_RAX, lay->shape_id);
    x_ld32(b, X_R11, X_R10, lay->ic_shape_id);
    x_cmp_rr32(b, X_RAX, X_R11);
    uint32_t pm5 = x_jcc32(b, X_CC_NE);
    /* HIT! */
    x_ld16u(b, X_RAX, X_R10, lay->ic_idx);
    x_ld64(b, X_R11, X_R8, lay->obj_prop);
    x_shl_i64(b, X_RAX, 4);
    x_add_rr64(b, X_R11, X_RAX);
    x_ld64(b, X_RAX, X_R11, 0); /* old_u */
    x_ld64(b, X_RDX, X_R11, 8); /* old_tag */
    x_ld64(b, X_RDI, X_SP, -16); /* val_u */
    x_ld64(b, X_RSI, X_SP, -8);  /* val_tag */
    x_st64(b, X_R11, 0, X_RDI);
    x_st64(b, X_R11, 8, X_RSI);
    x_sub_ri64(b, X_SP, 32);
    x_sub_ri64(b, X_RSP, 24); /* 16-byte aligned; saves obj */
    x_st64(b, X_RSP, 0, X_R8);
    x_st64(b, X_RSP, 8, X_R9);
    uint32_t nf1 = emit_skip_if_not_refcounted(b, X_RDX);
    x_call_abs(b, b->byte_len, out->ins[PBT_STUB_FREE_01]);
    x_patch_rel32(b, nf1, b->byte_len);
    x_ld64(b, X_RAX, X_RSP, 0);
    x_ld64(b, X_RDX, X_RSP, 8);
    uint32_t nf2 = emit_skip_if_not_refcounted(b, X_RDX);
    x_call_abs(b, b->byte_len, out->ins[PBT_STUB_FREE_01]);
    x_patch_rel32(b, nf2, b->byte_len);
    x_add_ri64(b, X_RSP, 24);
    x_mov_rr64(b, X_RAX, X_SP);
    x_ret(b);
    uint32_t pmiss = b->byte_len;
    x_patch_rel32(b, pm1, pmiss); x_patch_rel32(b, pm2, pmiss); x_patch_rel32(b, pm3, pmiss);
    x_patch_rel32(b, pm4, pmiss); x_patch_rel32(b, pm5, pmiss);
    x_mov_ri32(b, X_RCX, OP_put_field);
    x_mov_ri32(b, X_R11, X64_ABI_OP_FIELD);
    x_jmp_abs(b, b->byte_len, out->ins[PBT_STUB_ABI_CALL]);

    return !b->oom && !b->failed;
}

static void emit_osr_bailout(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t pc_off)
{
    x_ld64(b, X_RAX, X_BC, lay->bc_buf);
    x_add_ri64(b, X_RAX, (int32_t)pc_off);
    x_st64(b, X_ST, lay->st_bailout_pc, X_RAX);
    x_st64(b, X_ST, lay->st_sp, X_SP);
    x_st32_i32(b, X_ST, lay->st_status, 2);
    uint32_t j = x_jmp32(b);
    pbt_nb_add_fixup(b, j, UINT32_MAX, X_FIX_REL32, 2);
}

static void emit_interrupt_check(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t cur_pc_off, uint32_t op_size)
{
    x_dec_m32(b, X_CTX, lay->ctx_interrupt_counter);
    uint32_t ok = x_jcc32(b, X_CC_G);
    x_ld64(b, X_RAX, X_BC, lay->bc_buf);
    x_add_ri64(b, X_RAX, (int32_t)(cur_pc_off + op_size));
    x_ld64(b, X_RCX, X_RSP, X_SLOT_SF);
    x_st64(b, X_RCX, lay->sf_cur_pc, X_RAX);
    x_st64(b, X_ST, lay->st_sp, X_SP);
    x_mov_rr64(b, X_RDI, X_CTX);
    x_call_mem(b, X_ABI, X64_ABI_POLL_INTERRUPTS);
    x_test_rr32(b, X_RAX, X_RAX);
    uint32_t exc = x_jcc32(b, X_CC_NE);
    pbt_nb_add_fixup(b, exc, UINT32_MAX, X_FIX_REL32, 1);
    x_patch_rel32(b, ok, b->byte_len);
}

static void emit_push_i32(PbtNatvBuf *b, int32_t v)
{
    x_mov_ri32(b, X_RAX, (uint32_t)v);
    x_st64(b, X_SP, 0, X_RAX);
    x_st64_i32(b, X_SP, 8, JS_TAG_INT);
    x_add_ri64(b, X_SP, 16);
}

static void emit_push_special(PbtNatvBuf *b, int32_t tag, uint32_t val)
{
    x_mov_ri32(b, X_RAX, val);
    x_st64(b, X_SP, 0, X_RAX);
    x_st64_i32(b, X_SP, 8, tag);
    x_add_ri64(b, X_SP, 16);
}

static void emit_get_slot(PbtNatvBuf *b, const X64Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, X_RAX, X_RDX);
    emit_dup_val(b, cx, X_RAX, X_RDX);
    emit_push_pair(b, X_RAX, X_RDX);
}

static void emit_put_slot(PbtNatvBuf *b, const X64Ctx *cx, int base, uint32_t idx)
{
    emit_load_slot(b, base, idx, X_R8, X_R9);
    emit_pop_pair(b, X_R10, X_R11);
    emit_store_slot(b, base, idx, X_R10, X_R11);
    emit_free_val(b, cx, X_R8, X_R9);
}

static void emit_set_slot(PbtNatvBuf *b, const X64Ctx *cx, int base, uint32_t idx)
{
    x_ld64(b, X_R10, X_SP, -16);
    x_ld64(b, X_R11, X_SP, -8);
    emit_dup_val(b, cx, X_R10, X_R11);
    emit_load_slot(b, base, idx, X_R8, X_R9);
    emit_store_slot(b, base, idx, X_R10, X_R11);
    emit_free_val(b, cx, X_R8, X_R9);
}

static void emit_load_var_ref_ptr(PbtNatvBuf *b, const AsterQJSLayout *lay, uint32_t idx, int r_pv)
{
    x_ld64(b, r_pv, X_ST, lay->st_var_refs);
    x_ld64(b, r_pv, r_pv, (int32_t)(idx * 8u));
    x_ld64(b, r_pv, r_pv, lay->var_ref_pvalue);
}

static void emit_tdz_call(PbtNatvBuf *b, uint32_t pos)
{
    x_mov_rr64(b, X_RDI, X_ST);
    x_mov_rr64(b, X_RSI, X_SP);
    x_mov_ri32(b, X_RDX, pos);
    x_call_mem(b, X_ABI, X64_ABI_OP_TDZ_ERROR);
    uint32_t j = x_jmp32(b);
    pbt_nb_add_fixup(b, j, UINT32_MAX, X_FIX_REL32, 1);
}

static bool x86_64_emit_func(PbtNatvBuf *b, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                             const PbtNatvStubs *stubs, uint32_t func_base_off)
{
    if (lay->ptr_size != 8 || lay->jsvalue_size != 16 || lay->jsvalue_tag_off != 8)
        return false;
    X64Ctx cx = { .stubs = stubs, .func_base = func_base_off };

    /* ---- Prologue: save 6 callee-saved regs + 24B local frame (rsp % 16 == 0) ---- */
    x_push(b, X_RBX);
    x_push(b, X_RBP);
    x_push(b, X_R12);
    x_push(b, X_R13);
    x_push(b, X_R14);
    x_push(b, X_R15);
    x_sub_ri64(b, X_RSP, 24);

    x_mov_rr64(b, X_ST, X_RDI);
    x_ld64(b, X_CTX, X_ST, lay->st_ctx);
    x_ld64(b, X_RAX, X_ST, lay->st_sf);
    x_st64(b, X_RSP, X_SLOT_SF, X_RAX);
    x_ld64(b, X_SP,  X_ST, lay->st_sp);
    x_ld64(b, X_BC,  X_ST, lay->st_b);
    x_ld64(b, X_ABI, X_ST, lay->st_abi);
    x_ld64(b, X_VAR, X_RAX, lay->sf_var_buf);
    x_ld64(b, X_RDX, X_RAX, lay->sf_arg_buf);
    x_st64(b, X_RSP, X_SLOT_ARG, X_RDX);
    x_ld64(b, X_RDX, X_BC, lay->bc_cpool);
    x_st64(b, X_RSP, X_SLOT_CPOOL, X_RDX);

    const uint8_t *buf = fn->bc_buf;
    uint32_t bc_len = fn->bc_len;
    uint32_t pos = 0;
    uint32_t ic_slot = 0;

    while (pos < bc_len && !b->oom && !b->failed) {
        b->bc_to_ins[pos] = b->byte_len;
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
            x_ld64(b, X_RSI, X_RSP, X_SLOT_CPOOL);
            emit_load_slot(b, X_RSI, idx, X_RAX, X_RDX);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            emit_push_pair(b, X_RAX, X_RDX);
            break;
        }

        /* ---- Stack Manipulation ---- */
        case OP_drop:
            emit_pop_pair(b, X_RAX, X_RDX);
            emit_free_val(b, &cx, X_RAX, X_RDX);
            break;
        case OP_nip:
            x_ld64(b, X_R8, X_SP, -32);  x_ld64(b, X_R9, X_SP, -24);
            x_ld64(b, X_R10, X_SP, -16); x_ld64(b, X_R11, X_SP, -8);
            x_st64(b, X_SP, -32, X_R10); x_st64(b, X_SP, -24, X_R11);
            x_sub_ri64(b, X_SP, 16);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        case OP_nip1:
            x_ld64(b, X_R8, X_SP, -48);  x_ld64(b, X_R9, X_SP, -40);
            x_ld64(b, X_R10, X_SP, -32); x_ld64(b, X_R11, X_SP, -24);
            x_st64(b, X_SP, -48, X_R10); x_st64(b, X_SP, -40, X_R11);
            x_ld64(b, X_R10, X_SP, -16); x_ld64(b, X_R11, X_SP, -8);
            x_st64(b, X_SP, -32, X_R10); x_st64(b, X_SP, -24, X_R11);
            x_sub_ri64(b, X_SP, 16);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        case OP_dup:
            x_ld64(b, X_RAX, X_SP, -16); x_ld64(b, X_RDX, X_SP, -8);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            emit_push_pair(b, X_RAX, X_RDX);
            break;
        case OP_dup1:
            x_ld64(b, X_RAX, X_SP, -16); x_ld64(b, X_RDX, X_SP, -8);
            x_st64(b, X_SP, 0, X_RAX);   x_st64(b, X_SP, 8, X_RDX);
            x_ld64(b, X_RAX, X_SP, -32); x_ld64(b, X_RDX, X_SP, -24);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            x_st64(b, X_SP, -16, X_RAX); x_st64(b, X_SP, -8, X_RDX);
            x_add_ri64(b, X_SP, 16);
            break;
        case OP_dup2:
            x_ld64(b, X_RAX, X_SP, -32); x_ld64(b, X_RDX, X_SP, -24);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            x_st64(b, X_SP, 0, X_RAX);   x_st64(b, X_SP, 8, X_RDX);
            x_ld64(b, X_RAX, X_SP, -16); x_ld64(b, X_RDX, X_SP, -8);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            x_st64(b, X_SP, 16, X_RAX);  x_st64(b, X_SP, 24, X_RDX);
            x_add_ri64(b, X_SP, 32);
            break;
        case OP_swap:
            x_ld64(b, X_RAX, X_SP, -32); x_ld64(b, X_RDX, X_SP, -24);
            x_ld64(b, X_R8, X_SP, -16);  x_ld64(b, X_R9, X_SP, -8);
            x_st64(b, X_SP, -32, X_R8);  x_st64(b, X_SP, -24, X_R9);
            x_st64(b, X_SP, -16, X_RAX); x_st64(b, X_SP, -8, X_RDX);
            break;
        case OP_insert2:
            x_ld64(b, X_RAX, X_SP, -16); x_ld64(b, X_RDX, X_SP, -8);
            x_ld64(b, X_R8, X_SP, -32);  x_ld64(b, X_R9, X_SP, -24);
            x_st64(b, X_SP, 0, X_RAX);   x_st64(b, X_SP, 8, X_RDX);
            x_st64(b, X_SP, -16, X_R8);  x_st64(b, X_SP, -8, X_R9);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            x_st64(b, X_SP, -32, X_RAX); x_st64(b, X_SP, -24, X_RDX);
            x_add_ri64(b, X_SP, 16);
            break;
        case OP_insert3:
            x_ld64(b, X_RAX, X_SP, -16); x_ld64(b, X_RDX, X_SP, -8);
            x_st64(b, X_SP, 0, X_RAX);   x_st64(b, X_SP, 8, X_RDX);
            x_ld64(b, X_R8, X_SP, -32);  x_ld64(b, X_R9, X_SP, -24);
            x_st64(b, X_SP, -16, X_R8);  x_st64(b, X_SP, -8, X_R9);
            x_ld64(b, X_R8, X_SP, -48);  x_ld64(b, X_R9, X_SP, -40);
            x_st64(b, X_SP, -32, X_R8);  x_st64(b, X_SP, -24, X_R9);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            x_st64(b, X_SP, -48, X_RAX); x_st64(b, X_SP, -40, X_RDX);
            x_add_ri64(b, X_SP, 16);
            break;
        case OP_perm3:
            x_ld64(b, X_RAX, X_SP, -48); x_ld64(b, X_RDX, X_SP, -40);
            x_ld64(b, X_R8, X_SP, -32);  x_ld64(b, X_R9, X_SP, -24);
            x_st64(b, X_SP, -48, X_R8);  x_st64(b, X_SP, -40, X_R9);
            x_st64(b, X_SP, -32, X_RAX); x_st64(b, X_SP, -24, X_RDX);
            break;
        case OP_rot3l:
            x_ld64(b, X_RAX, X_SP, -48); x_ld64(b, X_RDX, X_SP, -40);
            x_ld64(b, X_R8, X_SP, -32);  x_ld64(b, X_R9, X_SP, -24);
            x_st64(b, X_SP, -48, X_R8);  x_st64(b, X_SP, -40, X_R9);
            x_ld64(b, X_R8, X_SP, -16);  x_ld64(b, X_R9, X_SP, -8);
            x_st64(b, X_SP, -32, X_R8);  x_st64(b, X_SP, -24, X_R9);
            x_st64(b, X_SP, -16, X_RAX); x_st64(b, X_SP, -8, X_RDX);
            break;
        case OP_rot3r:
            x_ld64(b, X_RAX, X_SP, -16); x_ld64(b, X_RDX, X_SP, -8);
            x_ld64(b, X_R8, X_SP, -32);  x_ld64(b, X_R9, X_SP, -24);
            x_st64(b, X_SP, -16, X_R8);  x_st64(b, X_SP, -8, X_R9);
            x_ld64(b, X_R8, X_SP, -48);  x_ld64(b, X_R9, X_SP, -40);
            x_st64(b, X_SP, -32, X_R8);  x_st64(b, X_SP, -24, X_R9);
            x_st64(b, X_SP, -48, X_RAX); x_st64(b, X_SP, -40, X_RDX);
            break;

        /* ---- Locals, Args & Closure VarRefs ---- */
        case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
            emit_get_slot(b, &cx, X_VAR, (uint32_t)(op - OP_get_loc0)); break;
        case OP_get_loc8: emit_get_slot(b, &cx, X_VAR, pc[0]); break;
        case OP_get_loc:  emit_get_slot(b, &cx, X_VAR, rd_u16(pc)); break;
        case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3:
            emit_put_slot(b, &cx, X_VAR, (uint32_t)(op - OP_put_loc0)); break;
        case OP_put_loc8: emit_put_slot(b, &cx, X_VAR, pc[0]); break;
        case OP_put_loc:  emit_put_slot(b, &cx, X_VAR, rd_u16(pc)); break;
        case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3:
            emit_set_slot(b, &cx, X_VAR, (uint32_t)(op - OP_set_loc0)); break;
        case OP_set_loc8: emit_set_slot(b, &cx, X_VAR, pc[0]); break;
        case OP_set_loc:  emit_set_slot(b, &cx, X_VAR, rd_u16(pc)); break;

        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
        case OP_get_arg: {
            uint32_t idx = (op == OP_get_arg) ? rd_u16(pc) : (uint32_t)(op - OP_get_arg0);
            x_ld64(b, X_RSI, X_RSP, X_SLOT_ARG);
            emit_get_slot(b, &cx, X_RSI, idx);
            break;
        }
        case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3:
        case OP_put_arg: {
            uint32_t idx = (op == OP_put_arg) ? rd_u16(pc) : (uint32_t)(op - OP_put_arg0);
            x_ld64(b, X_RSI, X_RSP, X_SLOT_ARG);
            emit_put_slot(b, &cx, X_RSI, idx);
            break;
        }
        case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3:
        case OP_set_arg: {
            uint32_t idx = (op == OP_set_arg) ? rd_u16(pc) : (uint32_t)(op - OP_set_arg0);
            x_ld64(b, X_RSI, X_RSP, X_SLOT_ARG);
            emit_set_slot(b, &cx, X_RSI, idx);
            break;
        }

        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
        case OP_get_var_ref: {
            uint32_t idx = (op == OP_get_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_get_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, X_RSI);
            x_ld64(b, X_RAX, X_RSI, 0); x_ld64(b, X_RDX, X_RSI, 8);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            emit_push_pair(b, X_RAX, X_RDX);
            break;
        }
        case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3:
        case OP_put_var_ref: {
            uint32_t idx = (op == OP_put_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_put_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, X_RSI);
            x_ld64(b, X_R8, X_RSI, 0); x_ld64(b, X_R9, X_RSI, 8);
            emit_pop_pair(b, X_R10, X_R11);
            x_st64(b, X_RSI, 0, X_R10); x_st64(b, X_RSI, 8, X_R11);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        }
        case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3:
        case OP_set_var_ref: {
            uint32_t idx = (op == OP_set_var_ref) ? rd_u16(pc) : (uint32_t)(op - OP_set_var_ref0);
            emit_load_var_ref_ptr(b, lay, idx, X_RSI);
            x_ld64(b, X_R10, X_SP, -16); x_ld64(b, X_R11, X_SP, -8);
            emit_dup_val(b, &cx, X_R10, X_R11);
            x_ld64(b, X_R8, X_RSI, 0); x_ld64(b, X_R9, X_RSI, 8);
            x_st64(b, X_RSI, 0, X_R10); x_st64(b, X_RSI, 8, X_R11);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        }
        case OP_set_loc_uninitialized: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, X_VAR, idx, X_R8, X_R9);
            x_st64_i32(b, X_VAR, (int32_t)(idx * 16u), 0);
            x_st64_i32(b, X_VAR, (int32_t)(idx * 16u + 8u), JS_TAG_UNINITIALIZED);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        }
        case OP_get_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, X_VAR, idx, X_RAX, X_RDX);
            x_cmp_ri64(b, X_RDX, JS_TAG_UNINITIALIZED);
            uint32_t ok = x_jcc32(b, X_CC_NE);
            emit_tdz_call(b, pos);
            x_patch_rel32(b, ok, b->byte_len);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            emit_push_pair(b, X_RAX, X_RDX);
            break;
        }
        case OP_put_loc_check:
        case OP_set_loc_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_slot(b, X_VAR, idx, X_R8, X_R9);
            x_cmp_ri64(b, X_R9, JS_TAG_UNINITIALIZED);
            uint32_t ok = x_jcc32(b, X_CC_NE);
            emit_tdz_call(b, pos);
            x_patch_rel32(b, ok, b->byte_len);
            if (op == OP_put_loc_check) emit_pop_pair(b, X_R10, X_R11);
            else { x_ld64(b, X_R10, X_SP, -16); x_ld64(b, X_R11, X_SP, -8); emit_dup_val(b, &cx, X_R10, X_R11); }
            emit_store_slot(b, X_VAR, idx, X_R10, X_R11);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        }
        case OP_get_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, X_RSI);
            x_ld64(b, X_RAX, X_RSI, 0); x_ld64(b, X_RDX, X_RSI, 8);
            x_cmp_ri64(b, X_RDX, JS_TAG_UNINITIALIZED);
            uint32_t ok = x_jcc32(b, X_CC_NE);
            emit_tdz_call(b, pos);
            x_patch_rel32(b, ok, b->byte_len);
            emit_dup_val(b, &cx, X_RAX, X_RDX);
            emit_push_pair(b, X_RAX, X_RDX);
            break;
        }
        case OP_put_var_ref_check: {
            uint32_t idx = rd_u16(pc);
            emit_load_var_ref_ptr(b, lay, idx, X_RSI);
            x_ld64(b, X_R8, X_RSI, 0); x_ld64(b, X_R9, X_RSI, 8);
            x_cmp_ri64(b, X_R9, JS_TAG_UNINITIALIZED);
            uint32_t ok = x_jcc32(b, X_CC_NE);
            emit_tdz_call(b, pos);
            x_patch_rel32(b, ok, b->byte_len);
            emit_pop_pair(b, X_R10, X_R11);
            x_st64(b, X_RSI, 0, X_R10); x_st64(b, X_RSI, 8, X_R11);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        }

        /* ---- Branches & Control Flow ---- */
        case OP_goto8: case OP_goto16: case OP_goto: {
            int32_t diff = (op == OP_goto8) ? (int8_t)pc[0] : (op == OP_goto16) ? rd_i16(pc) : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos) emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            uint32_t j = x_jmp32(b);
            pbt_nb_add_fixup(b, j, (uint32_t)target, X_FIX_REL32, 0);
            break;
        }
        case OP_if_false8: case OP_if_false:
        case OP_if_true8:  case OP_if_true: {
            bool is_true = (op == OP_if_true8 || op == OP_if_true);
            int32_t diff = (op == OP_if_false8 || op == OP_if_true8) ? (int8_t)pc[0] : rd_i32(pc);
            int32_t target = (int32_t)pos + 1 + diff;
            if (target < 0 || (uint32_t)target >= bc_len) { b->failed = true; return false; }
            if ((uint32_t)target <= pos) emit_interrupt_check(b, lay, pos, (uint32_t)sz);
            emit_pop_pair(b, X_R8, X_R9);
            x_cmp_ri64(b, X_R9, 1);
            uint32_t slow = x_jcc32(b, X_CC_A);
            x_test_rr32(b, X_R8, X_R8);
            uint32_t br_ib = x_jcc32(b, is_true ? X_CC_NE : X_CC_E);
            pbt_nb_add_fixup(b, br_ib, (uint32_t)target, X_FIX_REL32, 0);
            uint32_t done = x_jmp32(b);

            x_patch_rel32(b, slow, b->byte_len);
            x_call_stub(b, &cx, PBT_STUB_TO_BOOL);
            x_test_rr32(b, X_RAX, X_RAX);
            uint32_t exc = x_jcc32(b, X_CC_S);
            pbt_nb_add_fixup(b, exc, UINT32_MAX, X_FIX_REL32, 1);
            uint32_t br_slow = x_jcc32(b, is_true ? X_CC_NE : X_CC_E);
            pbt_nb_add_fixup(b, br_slow, (uint32_t)target, X_FIX_REL32, 0);
            x_patch_rel32(b, done, b->byte_len);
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
            emit_pop_pair(b, X_R8, X_R9);
            uint32_t loop = b->byte_len;
            emit_pop_pair(b, X_RAX, X_RDX);
            x_cmp_ri64(b, X_RDX, JS_TAG_CATCH_OFFSET);
            uint32_t found = x_jcc32(b, X_CC_E);
            x_push(b, X_R8); x_push(b, X_R9); /* keeps rsp 16B aligned */
            emit_free_val(b, &cx, X_RAX, X_RDX);
            x_pop(b, X_R9); x_pop(b, X_R8);
            uint32_t back = x_jmp32(b);
            x_patch_rel32(b, back, loop);
            x_patch_rel32(b, found, b->byte_len);
            emit_push_pair(b, X_R8, X_R9);
            break;
        }
        case OP_return: {
            emit_pop_pair(b, X_RAX, X_RDX);
            x_st64(b, X_ST, lay->st_ret_val, X_RAX);
            x_st64(b, X_ST, lay->st_ret_val + 8, X_RDX);
            x_st64(b, X_ST, lay->st_sp, X_SP);
            x_st32_i32(b, X_ST, lay->st_status, 0);
            uint32_t j = x_jmp32(b);
            pbt_nb_add_fixup(b, j, UINT32_MAX, X_FIX_REL32, 2);
            break;
        }
        case OP_return_undef: {
            x_st64_i32(b, X_ST, lay->st_ret_val, 0);
            x_st64_i32(b, X_ST, lay->st_ret_val + 8, JS_TAG_UNDEFINED);
            x_st64(b, X_ST, lay->st_sp, X_SP);
            x_st32_i32(b, X_ST, lay->st_status, 0);
            uint32_t j = x_jmp32(b);
            pbt_nb_add_fixup(b, j, UINT32_MAX, X_FIX_REL32, 2);
            break;
        }

        /* ---- Int32 Fast Arithmetic & Bitwise ---- */
        case OP_add:
        case OP_sub: {
            x_ld32(b, X_RAX, X_SP, -32); x_ld32(b, X_R9,  X_SP, -24);
            x_ld32(b, X_R10, X_SP, -16); x_ld32(b, X_R11, X_SP, -8);
            x_or_rr32(b, X_R9, X_R11);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            if (op == OP_add) x_add_rr32(b, X_RAX, X_R10);
            else              x_sub_rr32(b, X_RAX, X_R10);
            uint32_t slow2 = x_jcc32(b, X_CC_O);
            x_st64(b, X_SP, -32, X_RAX);
            x_st64_i32(b, X_SP, -24, JS_TAG_INT);
            x_sub_ri64(b, X_SP, 16);
            uint32_t done = x_jmp32(b);
            uint32_t slow = b->byte_len;
            x_patch_rel32(b, slow1, slow); x_patch_rel32(b, slow2, slow);
            emit_abi_call4(b, &cx, X64_ABI_OP_BINOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_mul: {
            x_ld32(b, X_RAX, X_SP, -32); x_ld32(b, X_R9,  X_SP, -24);
            x_ld32(b, X_R10, X_SP, -16); x_ld32(b, X_R11, X_SP, -8);
            x_or_rr32(b, X_R9, X_R11);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            x_mov_rr32(b, X_R8, X_RAX);
            x_imul_rr32(b, X_RAX, X_R10);
            uint32_t slow2 = x_jcc32(b, X_CC_O);
            x_test_rr32(b, X_RAX, X_RAX);
            uint32_t nz = x_jcc32(b, X_CC_NE);
            x_or_rr32(b, X_R8, X_R10);
            uint32_t slow3 = x_jcc32(b, X_CC_S);
            x_patch_rel32(b, nz, b->byte_len);
            x_st64(b, X_SP, -32, X_RAX);
            x_st64_i32(b, X_SP, -24, JS_TAG_INT);
            x_sub_ri64(b, X_SP, 16);
            uint32_t done = x_jmp32(b);
            uint32_t slow = b->byte_len;
            x_patch_rel32(b, slow1, slow); x_patch_rel32(b, slow2, slow); x_patch_rel32(b, slow3, slow);
            emit_abi_call4(b, &cx, X64_ABI_OP_BINOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_and: case OP_or: case OP_xor:
        case OP_shl: case OP_sar: {
            x_ld32(b, X_RAX, X_SP, -32); x_ld32(b, X_R9,  X_SP, -24);
            x_ld32(b, X_RCX, X_SP, -16); x_ld32(b, X_R11, X_SP, -8);
            x_or_rr32(b, X_R9, X_R11);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            if      (op == OP_and) x_and_rr32(b, X_RAX, X_RCX);
            else if (op == OP_or)  x_or_rr32(b, X_RAX, X_RCX);
            else if (op == OP_xor) x_xor_rr32(b, X_RAX, X_RCX);
            else if (op == OP_shl) x_sh_cl32(b, 4, X_RAX);
            else                   x_sh_cl32(b, 7, X_RAX);
            x_st64(b, X_SP, -32, X_RAX);
            x_st64_i32(b, X_SP, -24, JS_TAG_INT);
            x_sub_ri64(b, X_SP, 16);
            uint32_t done = x_jmp32(b);
            x_patch_rel32(b, slow1, b->byte_len);
            emit_abi_call4(b, &cx, X64_ABI_OP_BINOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_shr: {
            x_ld32(b, X_RAX, X_SP, -32); x_ld32(b, X_R9,  X_SP, -24);
            x_ld32(b, X_RCX, X_SP, -16); x_ld32(b, X_R11, X_SP, -8);
            x_or_rr32(b, X_R9, X_R11);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            x_sh_cl32(b, 5, X_RAX);
            x_test_rr32(b, X_RAX, X_RAX);
            uint32_t slow2 = x_jcc32(b, X_CC_S);
            x_st64(b, X_SP, -32, X_RAX);
            x_st64_i32(b, X_SP, -24, JS_TAG_INT);
            x_sub_ri64(b, X_SP, 16);
            uint32_t done = x_jmp32(b);
            uint32_t slow = b->byte_len;
            x_patch_rel32(b, slow1, slow); x_patch_rel32(b, slow2, slow);
            emit_abi_call4(b, &cx, X64_ABI_OP_BINOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_div: case OP_mod: case OP_pow:
        case OP_in: case OP_instanceof:
            emit_abi_call4(b, &cx, X64_ABI_OP_BINOP, pos, op);
            break;

        /* ---- Comparisons ---- */
        case OP_lt: case OP_lte: case OP_gt: case OP_gte:
        case OP_eq: case OP_neq: case OP_strict_eq: case OP_strict_neq: {
            x_ld32(b, X_R8,  X_SP, -32); x_ld32(b, X_R9,  X_SP, -24);
            x_ld32(b, X_R10, X_SP, -16); x_ld32(b, X_R11, X_SP, -8);
            x_or_rr32(b, X_R9, X_R11);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            x_cmp_rr32(b, X_R8, X_R10);
            int cc = (op == OP_lt) ? X_CC_L : (op == OP_lte) ? X_CC_LE :
                     (op == OP_gt) ? X_CC_G : (op == OP_gte) ? X_CC_GE :
                     (op == OP_eq || op == OP_strict_eq) ? X_CC_E : X_CC_NE;
            x_setcc_al(b, cc);
            x_movzx_eax_al(b);
            x_st64(b, X_SP, -32, X_RAX);
            x_st64_i32(b, X_SP, -24, JS_TAG_BOOL);
            x_sub_ri64(b, X_SP, 16);
            uint32_t done = x_jmp32(b);
            x_patch_rel32(b, slow1, b->byte_len);
            emit_abi_call4(b, &cx, X64_ABI_OP_BINOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }

        /* ---- Unary & Local Arith ---- */
        case OP_inc:
        case OP_dec: {
            x_ld32(b, X_RAX, X_SP, -16); x_ld32(b, X_R9, X_SP, -8);
            x_test_rr32(b, X_R9, X_R9);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            if (op == OP_inc) x_add_ri32(b, X_RAX, 1);
            else              x_sub_ri32(b, X_RAX, 1);
            uint32_t slow2 = x_jcc32(b, X_CC_O);
            x_st64(b, X_SP, -16, X_RAX);
            x_st64_i32(b, X_SP, -8, JS_TAG_INT);
            uint32_t done = x_jmp32(b);
            uint32_t slow = b->byte_len;
            x_patch_rel32(b, slow1, slow); x_patch_rel32(b, slow2, slow);
            emit_abi_call4(b, &cx, X64_ABI_OP_UNOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_not: {
            x_ld32(b, X_RAX, X_SP, -16); x_ld32(b, X_R9, X_SP, -8);
            x_test_rr32(b, X_R9, X_R9);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            x_not32(b, X_RAX);
            x_st64(b, X_SP, -16, X_RAX);
            x_st64_i32(b, X_SP, -8, JS_TAG_INT);
            uint32_t done = x_jmp32(b);
            x_patch_rel32(b, slow1, b->byte_len);
            emit_abi_call4(b, &cx, X64_ABI_OP_UNOP, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_neg: case OP_plus: case OP_post_inc: case OP_post_dec:
        case OP_lnot: case OP_typeof: case OP_typeof_is_undefined: case OP_typeof_is_function:
            emit_abi_call4(b, &cx, X64_ABI_OP_UNOP, pos, op);
            break;

        case OP_inc_loc:
        case OP_dec_loc: {
            uint32_t idx = pc[0];
            int32_t off = (int32_t)(idx * 16u);
            x_ld32(b, X_RAX, X_VAR, off);
            x_ld32(b, X_R9,  X_VAR, off + 8);
            x_test_rr32(b, X_R9, X_R9);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            if (op == OP_inc_loc) x_add_ri32(b, X_RAX, 1);
            else                  x_sub_ri32(b, X_RAX, 1);
            uint32_t slow2 = x_jcc32(b, X_CC_O);
            x_st64(b, X_VAR, off, X_RAX);
            x_st64_i32(b, X_VAR, off + 8, JS_TAG_INT);
            uint32_t done = x_jmp32(b);
            uint32_t slow = b->byte_len;
            x_patch_rel32(b, slow1, slow); x_patch_rel32(b, slow2, slow);
            emit_abi_call4(b, &cx, X64_ABI_OP_LOC_ARITH, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }
        case OP_add_loc: {
            uint32_t idx = pc[0];
            int32_t off = (int32_t)(idx * 16u);
            x_ld32(b, X_RAX, X_VAR, off);     x_ld32(b, X_R9,  X_VAR, off + 8);
            x_ld32(b, X_R10, X_SP, -16);      x_ld32(b, X_R11, X_SP, -8);
            x_or_rr32(b, X_R9, X_R11);
            uint32_t slow1 = x_jcc32(b, X_CC_NE);
            x_add_rr32(b, X_RAX, X_R10);
            uint32_t slow2 = x_jcc32(b, X_CC_O);
            x_st64(b, X_VAR, off, X_RAX);
            x_st64_i32(b, X_VAR, off + 8, JS_TAG_INT);
            x_sub_ri64(b, X_SP, 16);
            uint32_t done = x_jmp32(b);
            uint32_t slow = b->byte_len;
            x_patch_rel32(b, slow1, slow); x_patch_rel32(b, slow2, slow);
            emit_abi_call4(b, &cx, X64_ABI_OP_LOC_ARITH, pos, op);
            x_patch_rel32(b, done, b->byte_len);
            break;
        }

        case OP_is_undefined:
        case OP_is_null:
        case OP_is_undefined_or_null: {
            x_ld64(b, X_R8, X_SP, -16); x_ld64(b, X_R9, X_SP, -8);
            if (op == OP_is_undefined) {
                x_cmp_ri64(b, X_R9, JS_TAG_UNDEFINED);
                x_setcc_al(b, X_CC_E);
            } else if (op == OP_is_null) {
                x_cmp_ri64(b, X_R9, JS_TAG_NULL);
                x_setcc_al(b, X_CC_E);
            } else {
                x_lea_disp32(b, X_RCX, X_R9, -JS_TAG_NULL);
                x_cmp_ri32(b, X_RCX, 1);
                x_setcc_al(b, X_CC_BE);
            }
            x_movzx_eax_al(b);
            x_st64(b, X_SP, -16, X_RAX);
            x_st64_i32(b, X_SP, -8, JS_TAG_BOOL);
            emit_free_val(b, &cx, X_R8, X_R9);
            break;
        }

        /* ---- Property Access via Shared JSPropIC Stub ---- */
        case OP_get_field:
        case OP_get_field2: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                x_mov_ri32(b, X_RDX, pos);
                x_mov_ri32(b, X_RCX, my_slot);
                x_call_stub(b, &cx, (op == OP_get_field2) ? PBT_STUB_GET_FIELD2_IC : PBT_STUB_GET_FIELD_IC);
                x_test_rr64(b, X_RAX, X_RAX);
                uint32_t exc = x_jcc32(b, X_CC_E);
                pbt_nb_add_fixup(b, exc, UINT32_MAX, X_FIX_REL32, 1);
            } else {
                emit_abi_call4(b, &cx, X64_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_put_field: {
            uint32_t atom = rd_u32(pc);
            bool eligible = !(atom & 0x80000000u) && ic_slot < 1023u;
            uint32_t my_slot = eligible ? ic_slot++ : UINT32_MAX;
            if (eligible) {
                x_mov_ri32(b, X_RDX, pos);
                x_mov_ri32(b, X_RCX, my_slot);
                x_call_stub(b, &cx, PBT_STUB_PUT_FIELD_IC);
                x_test_rr64(b, X_RAX, X_RAX);
                uint32_t exc = x_jcc32(b, X_CC_E);
                pbt_nb_add_fixup(b, exc, UINT32_MAX, X_FIX_REL32, 1);
            } else {
                emit_abi_call4(b, &cx, X64_ABI_OP_FIELD, pos, op);
            }
            break;
        }
        case OP_define_field: {
            uint32_t atom = rd_u32(pc);
            if (!(atom & 0x80000000u) && ic_slot < 1023u) ic_slot++;
            emit_abi_call4(b, &cx, X64_ABI_OP_FIELD, pos, op);
            break;
        }

        /* ---- Array, Call & Misc Helpers ---- */
        case OP_get_length: case OP_get_array_el: case OP_get_array_el2:
        case OP_put_array_el: case OP_define_array_el:
            emit_abi_call4(b, &cx, X64_ABI_OP_ARRAY, pos, op); break;
        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
        case OP_call: case OP_call_method: case OP_call_constructor: case OP_apply:
            emit_abi_call4(b, &cx, X64_ABI_OP_CALL, pos, op); break;
        case OP_object: case OP_array_from: case OP_fclosure: case OP_fclosure8:
        case OP_push_empty_string: case OP_push_atom_value: case OP_push_this:
        case OP_get_var: case OP_get_var_undef: case OP_put_var: case OP_put_var_init:
        case OP_set_name: case OP_set_name_computed: case OP_set_proto:
        case OP_close_loc: case OP_delete: case OP_to_object: case OP_to_propkey:
        case OP_special_object: case OP_rest: case OP_throw: case OP_throw_error:
        case OP_check_ctor: case OP_check_ctor_return: case OP_push_bigint_i32:
            emit_abi_call4(b, &cx, X64_ABI_OP_MISC, pos, op); break;

        default:
            emit_osr_bailout(b, lay, pos); break;
        }
        pos += (uint32_t)sz;
    }

    if (b->oom || b->failed) return false;

    /* ---- Shared Exception Epilogue (epilogue_id == 1) ---- */
    uint32_t ep_exc = b->byte_len;
    x_st32_i32(b, X_ST, lay->st_status, 1);

    /* ---- Shared Return / Exit Epilogue (epilogue_id == 2) ---- */
    uint32_t ep_ret = b->byte_len;
    x_add_ri64(b, X_RSP, 24);
    x_pop(b, X_R15);
    x_pop(b, X_R14);
    x_pop(b, X_R13);
    x_pop(b, X_R12);
    x_pop(b, X_RBP);
    x_pop(b, X_RBX);
    x_ret(b);

    /* ---- Resolve All rel32 Fixups ---- */
    for (uint32_t i = 0; i < b->fixup_count; ++i) {
        const PbtFixup *f = &b->fixups[i];
        uint32_t target_off;
        if (f->epilogue_id == 1) target_off = ep_exc;
        else if (f->epilogue_id == 2) target_off = ep_ret;
        else {
            if (f->target_bc >= bc_len || b->bc_to_ins[f->target_bc] == UINT32_MAX) {
                b->failed = true;
                return false;
            }
            target_off = b->bc_to_ins[f->target_bc];
        }
        x_patch_rel32(b, f->ins_idx, target_off);
    }
    return !b->oom && !b->failed;
}

const PbtNatvBackend pbt_backend_x86_64 = {
    .arch = PBT_ARCH_X86_64,
    .name = "x86_64",
    .byte_addressed = true,
    .emit_stubs = x86_64_emit_stubs,
    .emit_func = x86_64_emit_func
};
