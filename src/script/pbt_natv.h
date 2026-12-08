/* Aster | PBT Multi-Arch NATV Execution Engine Interface (ARM64, ARM32, x86_64, RV64, RV32) | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PBT_NATV_H
#define ASTER_PBT_NATV_H

#include "aster/pbt.h"
#include "qjs_modules.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t ins_idx;      /* Word index (fixed-width RISC) or byte offset (byte_addressed) to patch */
    uint32_t target_bc;    /* Target bytecode offset (or UINT32_MAX for shared epilogue) */
    uint8_t  kind;         /* Backend-specific branch fixup kind */
    uint8_t  epilogue_id;  /* 0=normal bc target, 1=exc_exit, 2=ret_exit */
} PbtFixup;

typedef struct {
    uint32_t *code;        /* Fixed 32-bit instruction buffer (ARM64/ARM32/RV64/RV32) */
    uint32_t count;        /* Instruction word count */
    uint32_t cap;
    uint8_t  *bytes;       /* Variable-length byte buffer (x86_64) */
    uint32_t byte_len;     /* Emitted byte length */
    uint32_t byte_cap;
    PbtFixup *fixups;
    uint32_t fixup_count;
    uint32_t fixup_cap;
    uint32_t *bc_to_ins;   /* Maps bc_off -> word index or byte offset (UINT32_MAX if unmapped) */
    uint32_t bc_len;
    bool     oom;
    bool     failed;
} PbtNatvBuf;

typedef enum {
    PBT_STUB_DUP_01 = 0,
    PBT_STUB_DUP_23,
    PBT_STUB_FREE_01,
    PBT_STUB_ABI_CALL,
    PBT_STUB_TO_BOOL,
    PBT_STUB_GET_FIELD_IC,
    PBT_STUB_GET_FIELD2_IC,
    PBT_STUB_PUT_FIELD_IC,
    PBT_STUB_COUNT
} PbtStubId;

typedef struct {
    uint32_t ins[PBT_STUB_COUNT]; /* Word index (RISC) or byte offset (byte_addressed) from NATV base */
} PbtNatvStubs;

typedef struct {
    PbtArch arch;
    const char *name;
    bool byte_addressed;   /* false: uint32_t fixed-width words; true: uint8_t variable-length bytes */
    bool (*emit_stubs)(PbtNatvBuf *buf, const AsterQJSLayout *lay, PbtNatvStubs *out_stubs);
    bool (*emit_func)(PbtNatvBuf *buf, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                      const PbtNatvStubs *stubs, uint32_t func_base_ins);
} PbtNatvBackend;

/* Shared emitter buffer helpers (implemented in pbt_natv_rt.c). */
void pbt_nb_init(PbtNatvBuf *b, uint32_t bc_len);
void pbt_nb_free(PbtNatvBuf *b);
void pbt_nb_emit(PbtNatvBuf *b, uint32_t ins);
void pbt_nb_emit8(PbtNatvBuf *b, uint8_t v);
void pbt_nb_emit16(PbtNatvBuf *b, uint16_t v);
void pbt_nb_emit32_le(PbtNatvBuf *b, uint32_t v);
void pbt_nb_emit64_le(PbtNatvBuf *b, uint64_t v);
void pbt_nb_patch_i32_le(PbtNatvBuf *b, uint32_t byte_off, int32_t val);
void pbt_nb_add_fixup(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_bc, uint8_t kind, uint8_t epilogue_id);

/* Shared QuickJS bytecode size decoder (SHORT_OPCODES=1). */
int pbt_qjs_opcode_size(uint8_t op);

/* Pluggable multi-arch NATV backend registry. */
const PbtNatvBackend *pbt_natv_backend(PbtArch arch);
extern const PbtNatvBackend pbt_backend_arm64;
extern const PbtNatvBackend pbt_backend_arm32;
extern const PbtNatvBackend pbt_backend_x86_64;
extern const PbtNatvBackend pbt_backend_riscv64;
extern const PbtNatvBackend pbt_backend_riscv32;

/* Resolve target QuickJS layout (returns host layout on matching pointer width, or
 * canonical LP64/ILP32 layout for cross-arch compilation). */
bool pbt_natv_layout_for_arch(PbtArch target_arch, AsterQJSLayout *out);

/* Compile every eligible function in a compiled QuickJS object/module tree into
 * a single zero-relocation PIC NATV code blob + PbtJsFuncEntry directory. */
bool pbt_natv_compile_tree(JSContext *ctx, JSValueConst obj,
                           PbtArch target_arch, const AsterQJSLayout *lay,
                           uint8_t **out_code, size_t *out_code_len,
                           PbtJsFuncEntry **out_fdir, uint32_t *out_fcount);

/* Build a complete validated 1-to-1 JSB image (SEC_JS_BC + optional SEC_JS_FUNC_DIR +
 * 4KB-aligned SEC_JS_NATV.<target_arch>) from JS source text. Caller frees *out_jsb with free(). */
bool pbt_script_build_jsb(JSContext *ctx, const char *source, size_t source_len,
                          const char *filename, bool is_module,
                          PbtArch target_arch, bool force_jit,
                          uint8_t **out_jsb, size_t *out_jsb_len);

/* Map a validated NATV.<host_arch> code blob into executable memory and bind
 * every native function entry onto the matching JSFunctionBytecode in DFS order.
 * If fd >= 0 and file_offset is 4KB-aligned on Linux, maps directly via PROT_READ|PROT_EXEC
 * demand-paged mmap without copying. */
bool pbt_natv_bind_image_fd(JSContext *ctx, JSValueConst obj,
                            const uint8_t *natv_code, size_t natv_len,
                            int fd, size_t file_offset,
                            const PbtJsFuncEntry *fdir, uint32_t fdir_count,
                            uint32_t total_fcount);

bool pbt_natv_bind_image(JSContext *ctx, JSValueConst obj,
                         const uint8_t *natv_code, size_t natv_len,
                         const PbtJsFuncEntry *fdir, uint32_t fcount);

/* Compile & bind on-device for the current host arch (used for tests/Playgrounds). */
bool pbt_natv_compile_and_bind_host(JSContext *ctx, JSValueConst obj);

/* Load a validated 1-to-1 JSB image (SEC_JS_BC + optional SEC_JS_NATV.<host_arch>),
 * verify source_sha256 & layout abi_hash, and return the compiled JSValue ready for JS_EvalFunction. */
JSValue pbt_script_load_jsb_fd(JSContext *ctx, const uint8_t *jsb, size_t jsb_len,
                               int fd, size_t base_file_offset, bool rom_data_ok,
                               const uint8_t *expected_sha256, bool *out_natv_bound);

JSValue pbt_script_load_jsb(JSContext *ctx, const uint8_t *jsb, size_t jsb_len,
                            const uint8_t *expected_sha256, bool *out_natv_bound);

/* Load a script from a validated PBTB bundle (app.pbt) matching exact source_sha256. */
JSValue pbt_script_load_from_bundle_fd(JSContext *ctx, const uint8_t *bundle, size_t bundle_len,
                                       int fd, bool rom_data_ok,
                                       const uint8_t *source_sha256, bool *out_natv_bound);

JSValue pbt_script_load_from_bundle(JSContext *ctx, const uint8_t *bundle, size_t bundle_len,
                                    const uint8_t *source_sha256, bool *out_natv_bound);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_PBT_NATV_H */
