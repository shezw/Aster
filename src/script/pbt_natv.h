/* Aster | PBT Multi-Arch NATV Execution Engine Interface | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PBT_NATV_H
#define ASTER_PBT_NATV_H

#include "../core/pbt_format.h"
#include "qjs_modules.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t ins_idx;      /* Index in code[] of branch instruction to patch */
    uint32_t target_bc;    /* Target bytecode offset (or UINT32_MAX for shared epilogue) */
    uint8_t  kind;         /* Backend-specific branch fixup kind */
    uint8_t  epilogue_id;  /* 0=normal bc target, 1=exc_exit, 2=ret_exit */
} PbtFixup;

typedef struct {
    uint32_t *code;
    uint32_t count;
    uint32_t cap;
    PbtFixup *fixups;
    uint32_t fixup_count;
    uint32_t fixup_cap;
    uint32_t *bc_to_ins;   /* Maps bc_off -> instruction index (UINT32_MAX if unmapped) */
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
    uint32_t ins[PBT_STUB_COUNT]; /* Instruction index from start of NATV image */
} PbtNatvStubs;

typedef struct {
    PbtArch arch;
    const char *name;
    bool (*emit_stubs)(PbtNatvBuf *buf, const AsterQJSLayout *lay, PbtNatvStubs *out_stubs);
    bool (*emit_func)(PbtNatvBuf *buf, const AsterQJSTreeFunc *fn, const AsterQJSLayout *lay,
                      const PbtNatvStubs *stubs, uint32_t func_base_ins);
} PbtNatvBackend;

/* Shared emitter buffer helpers (implemented in pbt_natv_rt.c). */
void pbt_nb_init(PbtNatvBuf *b, uint32_t bc_len);
void pbt_nb_free(PbtNatvBuf *b);
void pbt_nb_emit(PbtNatvBuf *b, uint32_t ins);
void pbt_nb_add_fixup(PbtNatvBuf *b, uint32_t ins_idx, uint32_t target_bc, uint8_t kind, uint8_t epilogue_id);

/* Shared QuickJS bytecode size decoder (SHORT_OPCODES=1). */
int pbt_qjs_opcode_size(uint8_t op);

/* Pluggable multi-arch NATV backend registry. */
const PbtNatvBackend *pbt_natv_backend(PbtArch arch);
extern const PbtNatvBackend pbt_backend_arm64;
extern const PbtNatvBackend pbt_backend_arm32;

/* Compile every eligible function in a compiled QuickJS object/module tree into
 * a single zero-relocation PIC NATV code blob + PbtJsFuncEntry directory. */
bool pbt_natv_compile_tree(JSContext *ctx, JSValueConst obj,
                           PbtArch target_arch, const AsterQJSLayout *lay,
                           uint8_t **out_code, size_t *out_code_len,
                           PbtJsFuncEntry **out_fdir, uint32_t *out_fcount);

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
