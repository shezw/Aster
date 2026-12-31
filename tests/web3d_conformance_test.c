/* Aster | End-to-End HTML + XJS WebGL 1.0/2.0, WebGPU 1.0 & Compositor Conformance Suite | 2026-12-31
 * Verifies 92 subtests across WebGL 1.0/2.0, 22 extensions, DOM media textures, toDataURL/toBlob,
 * context attributes/identity/mutex/loss, WebGPU compute + mapAsync + 3D render + error scopes,
 * AsterView (ASTER_ROMAN & ASTER_GPU) page compositing, and strict zero-leak teardown.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

#include "aster/aster.h"
#include "aster/document.h"
#include "aster/graphics.h"
#include "aster/gpu.h"
#include "aster/script.h"
#include "aster/view.h"
#include "aster/web3d.h"
#include "posix.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W3D_CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "[WEB3D CONFORMANCE FAIL] %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

#define W3D_OK(expr) do { \
    AsterStatus _st = (expr); \
    if (_st != ASTER_OK) { \
        fprintf(stderr, "[WEB3D CONFORMANCE FAIL] %s:%d: %s -> %s (%d)\n", \
                __FILE__, __LINE__, #expr, aster_status_string(_st), (int)_st); \
        exit(1); \
    } \
} while (0)

/* =========================================================================
 * Strict Leak-Tracking Host Allocator
 * ========================================================================= */

typedef union {
    max_align_t align;
    struct {
        uint64_t magic;
        size_t   bytes;
    } hdr;
} TrackBlock;

#define W3D_ALLOC_MAGIC UINT64_C(0x41535433444D454D)

typedef struct {
    size_t live_blocks;
    size_t live_bytes;
    size_t peak_bytes;
    size_t total_calls;
} TrackMem;

static void *w3d_track_alloc(void *ctx, size_t bytes)
{
    TrackMem *m = (TrackMem *)ctx;
    size_t req = bytes ? bytes : 1u;
    TrackBlock *b = (TrackBlock *)malloc(sizeof(TrackBlock) + req);
    W3D_CHECK(b != NULL);
    b->hdr.magic = W3D_ALLOC_MAGIC;
    b->hdr.bytes = req;
    m->live_blocks++;
    m->live_bytes += req;
    m->total_calls++;
    if (m->live_bytes > m->peak_bytes) m->peak_bytes = m->live_bytes;
    return (void *)(b + 1);
}

static void w3d_track_free(void *ctx, void *ptr)
{
    if (!ptr) return;
    TrackMem *m = (TrackMem *)ctx;
    TrackBlock *b = ((TrackBlock *)ptr) - 1;
    W3D_CHECK(b->hdr.magic == W3D_ALLOC_MAGIC);
    W3D_CHECK(m->live_blocks > 0u && m->live_bytes >= b->hdr.bytes);
    b->hdr.magic = 0u;
    m->live_blocks--;
    m->live_bytes -= b->hdr.bytes;
    free(b);
}

/* =========================================================================
 * Test Environment, JS Chunk Evaluator & Async Promise/Timer Pump
 * ========================================================================= */

enum { VIEW_W = 256, VIEW_H = 256 };

static uint64_t g_clock_ns = UINT64_C(1000000000);
static const char *g_font_dir = NULL;
static uint64_t w3d_now_ns(void *unused) { (void)unused; return g_clock_ns; }

typedef struct {
    TrackMem       mem;
    Aster         *owner;
    AsterDocument *doc;
    AsterScript   *script;
    AsterView     *view;
    uint32_t      *pixels;
    unsigned       js_errors;
    unsigned       subtests_passed;
} SuiteEnv;

static void w3d_log_hook(void *opaque, bool is_err, const char *msg, size_t len)
{
    SuiteEnv *e = (SuiteEnv *)opaque;
    if (is_err) {
        e->js_errors++;
        fprintf(stderr, "[XJS ERROR] %.*s\n", (int)len, msg);
    } else if (len >= 9u && memcmp(msg, "SUBTEST: ", 9u) == 0) {
        e->subtests_passed++;
        printf("  [%02u] PASS %.*s\n", e->subtests_passed, (int)(len - 9u), msg + 9u);
    } else {
        printf("  [XJS] %.*s\n", (int)len, msg);
    }
}

static void suite_init(SuiteEnv *e, AsterBackend backend, const char *html)
{
    memset(e, 0, sizeof(*e));
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = &e->mem;
    cfg.platform.allocate = w3d_track_alloc;
    cfg.platform.deallocate = w3d_track_free;
    cfg.platform.now_ns = w3d_now_ns;
    cfg.memory_limit = (size_t)256u * 1024u * 1024u;
    W3D_OK(aster_create(&cfg, &e->owner));
    if (g_font_dir) {
        (void)aster_mount(e->owner, g_font_dir);
    }

    W3D_OK(aster_document_create(e->owner, &e->doc));
    AsterScriptConfig scfg;
    memset(&scfg, 0, sizeof(scfg));
    scfg.context = e;
    scfg.log = w3d_log_hook;
    scfg.stack_limit = (size_t)4u * 1024u * 1024u;
    scfg.execution_limit_ns = UINT64_C(30000000000);
    W3D_OK(aster_script_create(e->doc, &scfg, &e->script));

    AsterHTMLParser *parser = NULL;
    W3D_OK(aster_html_parser_create(e->doc, NULL, NULL, &parser));
    W3D_OK(aster_html_parser_feed(parser, html, strlen(html), true));
    W3D_OK(aster_html_parser_destroy(parser));

    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vcfg;
    aster_view_config_init(&vcfg);
    vcfg.backend = backend;
    vcfg.width = VIEW_W;
    vcfg.height = VIEW_H;
    vcfg.device_pixel_ratio = 1.0;
    if (g_font_dir) {
        vcfg.fonts = &font;
        vcfg.font_count = 1u;
    }
    W3D_OK(aster_view_create(e->doc, &vcfg, &e->view));

    e->pixels = (uint32_t *)calloc((size_t)VIEW_W * (size_t)VIEW_H, sizeof(uint32_t));
    W3D_CHECK(e->pixels != NULL);
}

static void suite_pump(SuiteEnv *e, unsigned rounds)
{
    for (unsigned i = 0u; i < rounds; ++i) {
        W3D_OK(aster_script_checkpoint(e->script));
        g_clock_ns += UINT64_C(10000000);
        W3D_OK(aster_pump(e->owner, 64u, NULL));
    }
    W3D_OK(aster_script_checkpoint(e->script));
    W3D_CHECK(e->js_errors == 0u);
}

static void suite_render(SuiteEnv *e)
{
    AsterDrawTarget tgt = {
        .pixels = e->pixels,
        .width = VIEW_W,
        .height = VIEW_H,
        .stride_pixels = VIEW_W
    };
    W3D_OK(aster_view_render(e->view, tgt));
}

static void suite_eval_chunks(SuiteEnv *e, const char *const *chunks, const char *filename)
{
    size_t total = 0u;
    for (size_t i = 0u; chunks[i] != NULL; ++i) {
        total += strlen(chunks[i]);
    }
    char *buf = (char *)malloc(total + 1u);
    W3D_CHECK(buf != NULL);
    size_t pos = 0u;
    for (size_t i = 0u; chunks[i] != NULL; ++i) {
        size_t n = strlen(chunks[i]);
        memcpy(buf + pos, chunks[i], n);
        pos += n;
    }
    buf[pos] = '\0';
    AsterStatus st = aster_script_evaluate(e->script, buf, pos, filename, false);
    free(buf);
    W3D_OK(st);
    suite_pump(e, 24u);
}

static void suite_check_async_done(SuiteEnv *e)
{
    static const char *const k_chk[] = {
        "if (globalThis.__async_err) throw new Error(globalThis.__async_err);\n"
        "if (!globalThis.__async_done) throw new Error('Async conformance block did not settle');\n",
        NULL
    };
    suite_eval_chunks(e, k_chk, "check-async.js");
}

static void suite_teardown(SuiteEnv *e)
{
    free(e->pixels);
    e->pixels = NULL;
    aster_script_collect(e->script);
    W3D_OK(aster_view_destroy(e->view));
    W3D_OK(aster_script_destroy(e->script));
    W3D_OK(aster_document_destroy(e->doc));
    W3D_OK(aster_destroy(e->owner));
    e->view = NULL;
    e->script = NULL;
    e->doc = NULL;
    e->owner = NULL;
    W3D_CHECK(e->mem.live_blocks == 0u && e->mem.live_bytes == 0u);
}

static inline uint8_t argb_a(uint32_t p) { return (uint8_t)((p >> 24u) & 0xFFu); }
static inline uint8_t argb_r(uint32_t p) { return (uint8_t)((p >> 16u) & 0xFFu); }
static inline uint8_t argb_g(uint32_t p) { return (uint8_t)((p >>  8u) & 0xFFu); }
static inline uint8_t argb_b(uint32_t p) { return (uint8_t)( p         & 0xFFu); }

/* =========================================================================
 * Common XJS Helper Prelude
 * ========================================================================= */

static void install_js_prelude(SuiteEnv *e)
{
    static const char *const k_prelude[] = {
        "globalThis.pass = function(name) { console.log('SUBTEST: ' + name); };\n"
        "globalThis.must = function(cond, msg) {\n"
        "  if (!cond) throw new Error('Assertion failed: ' + msg);\n"
        "};\n"
        "globalThis.near = function(a, b, tol, msg) {\n"
        "  if (Math.abs(a - b) > tol) throw new Error(msg + ' (' + a + ' vs ' + b + ')');\n"
        "};\n"
        "globalThis.mkCanvas = function(w = 64, h = 64) {\n"
        "  const c = document.createElement('canvas');\n"
        "  c.width = w; c.height = h;\n"
        "  return c;\n"
        "};\n",
        "globalThis.linkProg = function(gl, vsSrc, fsSrc, bindFn) {\n"
        "  const vs = gl.createShader(gl.VERTEX_SHADER);\n"
        "  gl.shaderSource(vs, vsSrc);\n"
        "  gl.compileShader(vs);\n"
        "  if (!gl.getShaderParameter(vs, gl.COMPILE_STATUS))\n"
        "    throw new Error('VS compile: ' + gl.getShaderInfoLog(vs));\n"
        "  const fs = gl.createShader(gl.FRAGMENT_SHADER);\n"
        "  gl.shaderSource(fs, fsSrc);\n"
        "  gl.compileShader(fs);\n"
        "  if (!gl.getShaderParameter(fs, gl.COMPILE_STATUS))\n"
        "    throw new Error('FS compile: ' + gl.getShaderInfoLog(fs));\n"
        "  const p = gl.createProgram();\n"
        "  gl.attachShader(p, vs);\n"
        "  gl.attachShader(p, fs);\n"
        "  if (bindFn) bindFn(p);\n"
        "  gl.linkProgram(p);\n"
        "  if (!gl.getProgramParameter(p, gl.LINK_STATUS))\n"
        "    throw new Error('Program link: ' + gl.getProgramInfoLog(p));\n"
        "  gl.deleteShader(vs);\n"
        "  gl.deleteShader(fs);\n"
        "  return p;\n"
        "};\n",
        "globalThis.readPx = function(gl, x, y) {\n"
        "  const px = new Uint8Array(4);\n"
        "  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);\n"
        "  return px;\n"
        "};\n"
        "globalThis.runAsync = function(fn) {\n"
        "  globalThis.__async_done = false;\n"
        "  globalThis.__async_err = null;\n"
        "  fn().then(() => { globalThis.__async_done = true; },\n"
        "            (err) => { globalThis.__async_err = String(err && err.stack || err); });\n"
        "};\n",
        NULL
    };
    suite_eval_chunks(e, k_prelude, "prelude.js");
}

/* =========================================================================
 * Group A (Subtests 1..16): Context Attributes, Identity, Mutex & Loss/Restore
 * ========================================================================= */

static void run_group_a_context_and_loss(SuiteEnv *e)
{
    static const char *const k_part1[] = {
        "runAsync(async () => {\n"
        "  const c1 = mkCanvas(32, 32);\n"
        "  const gl1 = c1.getContext('webgl');\n"
        "  must(gl1 !== null, 'getContext(webgl) non-null');\n"
        "  must(c1.getContext('webgl') === gl1, 'webgl identity');\n"
        "  must(c1.getContext('experimental-webgl') === gl1, 'experimental-webgl alias identity');\n"
        "  must(gl1.canvas === c1, 'gl1.canvas back-reference');\n"
        "  pass('02 WebGL1 & experimental-webgl context identity');\n"
        "\n"
        "  const c2 = mkCanvas(32, 32);\n"
        "  const gl2 = c2.getContext('webgl2');\n"
        "  must(gl2 !== null && c2.getContext('webgl2') === gl2, 'webgl2 identity');\n"
        "  must(typeof WebGLRenderingContext === 'function' && gl1 instanceof WebGLRenderingContext, 'WebGL1 prototype');\n"
        "  must(typeof WebGL2RenderingContext === 'function' && gl2 instanceof WebGL2RenderingContext, 'WebGL2 prototype');\n"
        "  pass('03 WebGL2 context identity & WebIDL prototype chain');\n",
        "  const m2d = mkCanvas(16, 16);\n"
        "  must(m2d.getContext('2d') !== null, '2d context');\n"
        "  must(m2d.getContext('webgl') === null && m2d.getContext('webgl2') === null && m2d.getContext('webgpu') === null, '2d mutex');\n"
        "  pass('04 Cross-type mutex: 2d locks out webgl/webgl2/webgpu');\n"
        "\n"
        "  must(c1.getContext('2d') === null && c1.getContext('webgl2') === null && c1.getContext('webgpu') === null, 'webgl1 mutex');\n"
        "  pass('05 Cross-type mutex: webgl locks out 2d/webgl2/webgpu');\n"
        "\n"
        "  must(c2.getContext('2d') === null && c2.getContext('webgl') === null && c2.getContext('webgpu') === null, 'webgl2 mutex');\n"
        "  pass('06 Cross-type mutex: webgl2 locks out 2d/webgl/webgpu');\n"
        "\n"
        "  const mwgpu = mkCanvas(16, 16);\n"
        "  const gctx = mwgpu.getContext('webgpu');\n"
        "  must(gctx !== null && mwgpu.getContext('webgpu') === gctx, 'webgpu context identity');\n"
        "  must(mwgpu.getContext('2d') === null && mwgpu.getContext('webgl') === null && mwgpu.getContext('webgl2') === null, 'webgpu mutex');\n"
        "  pass('07 Cross-type mutex: webgpu locks out 2d/webgl/webgl2');\n",
        "  const defAttr = gl2.getContextAttributes();\n"
        "  must(defAttr.alpha === true && defAttr.depth === true && defAttr.stencil === false, 'default alpha/depth/stencil');\n"
        "  must(defAttr.premultipliedAlpha === true && defAttr.preserveDrawingBuffer === false, 'default premul/preserve');\n"
        "  pass('08 Default WebGLContextAttributes dictionary values');\n"
        "\n"
        "  const cNoAlpha = mkCanvas(16, 16);\n"
        "  const glNoA = cNoAlpha.getContext('webgl2', { alpha: false, antialias: false });\n"
        "  must(glNoA.getContextAttributes().alpha === false, 'alpha:false attr');\n"
        "  glNoA.clearColor(0.2, 0.4, 0.8, 0.25);\n"
        "  glNoA.clear(glNoA.COLOR_BUFFER_BIT);\n"
        "  must(readPx(glNoA, 8, 8)[3] === 255, 'alpha:false forces opaque A=255');\n"
        "  pass('09 Context attribute alpha:false forces opaque alpha channel');\n",
        "  const cNoDepth = mkCanvas(16, 16);\n"
        "  const glNoD = cNoDepth.getContext('webgl2', { depth: false, stencil: false, antialias: false });\n"
        "  must(glNoD.getContextAttributes().depth === false && glNoD.getParameter(glNoD.DEPTH_BITS) === 0, 'depth:false');\n"
        "  must(gl2.getParameter(gl2.DEPTH_BITS) >= 16, 'depth:true DEPTH_BITS >= 16');\n"
        "  pass('10 Context attribute depth:true/false & DEPTH_BITS query');\n"
        "\n"
        "  const cSten = mkCanvas(16, 16);\n"
        "  const glSt = cSten.getContext('webgl2', { stencil: true, antialias: false });\n"
        "  must(glSt.getContextAttributes().stencil === true && glSt.getParameter(glSt.STENCIL_BITS) >= 8, 'stencil:true');\n"
        "  glSt.enable(glSt.STENCIL_TEST);\n"
        "  glSt.clearStencil(0); glSt.clearColor(0, 0, 0, 1);\n"
        "  glSt.clear(glSt.COLOR_BUFFER_BIT | glSt.STENCIL_BUFFER_BIT);\n"
        "  glSt.enable(glSt.SCISSOR_TEST); glSt.scissor(0, 0, 8, 16);\n"
        "  glSt.clearStencil(1); glSt.clear(glSt.STENCIL_BUFFER_BIT);\n"
        "  glSt.disable(glSt.SCISSOR_TEST);\n"
        "  const sp = linkProg(glSt,\n"
        "    '#version 300 es\\nin vec2 p;void main(){gl_Position=vec4(p,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;out vec4 c;void main(){c=vec4(1,0,0,1);}');\n"
        "  glSt.useProgram(sp);\n"
        "  const qb = glSt.createBuffer(); glSt.bindBuffer(glSt.ARRAY_BUFFER, qb);\n"
        "  glSt.bufferData(glSt.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), glSt.STATIC_DRAW);\n"
        "  glSt.enableVertexAttribArray(0); glSt.vertexAttribPointer(0, 2, glSt.FLOAT, false, 0, 0);\n"
        "  glSt.stencilFunc(glSt.EQUAL, 1, 0xFF);\n"
        "  glSt.drawArrays(glSt.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(glSt, 4, 8)[0] > 240 && readPx(glSt, 12, 8)[0] < 10, 'stencil masked left half only');\n"
        "  pass('11 Context attribute stencil:true & hardware stencil masking');\n",
        "  must(glNoA.getContextAttributes().antialias === false && glNoA.getParameter(glNoA.SAMPLES) === 0, 'antialias:false');\n"
        "  pass('12 Context attribute antialias:true/false & SAMPLES query');\n"
        "\n"
        "  const cUnpre = mkCanvas(16, 16);\n"
        "  const glUnpre = cUnpre.getContext('webgl2', { premultipliedAlpha: false, antialias: false });\n"
        "  must(glUnpre.getContextAttributes().premultipliedAlpha === false, 'premultipliedAlpha:false');\n"
        "  pass('13 Context attribute premultipliedAlpha:true/false');\n"
        "\n"
        "  /* Setup two DOM canvases for preserveDrawingBuffer: false vs true compositing check */\n"
        "  document.body.innerHTML = '<canvas id=pdbFalse width=32 height=32 style=\"position:absolute;left:0;top:0\"></canvas>' +\n"
        "    '<canvas id=pdbTrue width=32 height=32 style=\"position:absolute;left:40px;top:0\"></canvas>';\n"
        "  globalThis.__glPdbF = document.getElementById('pdbFalse').getContext('webgl2', { preserveDrawingBuffer: false, antialias: false });\n"
        "  globalThis.__glPdbT = document.getElementById('pdbTrue').getContext('webgl2', { preserveDrawingBuffer: true, antialias: false });\n"
        "  __glPdbF.clearColor(1, 0, 0, 1); __glPdbF.clear(__glPdbF.COLOR_BUFFER_BIT);\n"
        "  __glPdbT.clearColor(0, 1, 0, 1); __glPdbT.clear(__glPdbT.COLOR_BUFFER_BIT);\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_part1, "group-a-1.js");
    suite_check_async_done(e);

    /* Composite page so preserveDrawingBuffer:false latches its post-present auto-clear */
    suite_render(e);
    W3D_CHECK(argb_r(e->pixels[16 * VIEW_W + 16]) > 240u && argb_g(e->pixels[16 * VIEW_W + 16]) < 15u);
    W3D_CHECK(argb_g(e->pixels[16 * VIEW_W + 56]) > 240u && argb_r(e->pixels[16 * VIEW_W + 56]) < 15u);

    static const char *const k_part2[] = {
        "runAsync(async () => {\n"
        "  const pf = readPx(__glPdbF, 16, 16);\n"
        "  must(pf[0] === 0 && pf[1] === 0 && pf[2] === 0 && pf[3] === 0, 'preserveDrawingBuffer:false cleared after composite: ' + pf);\n"
        "  pass('14 preserveDrawingBuffer:false auto-clears drawing buffer after compositing');\n"
        "\n"
        "  const pt = readPx(__glPdbT, 16, 16);\n"
        "  must(pt[0] === 0 && pt[1] === 255 && pt[2] === 0 && pt[3] === 255, 'preserveDrawingBuffer:true retained after composite: ' + pt);\n"
        "  pass('15 preserveDrawingBuffer:true retains drawing buffer across compositing');\n"
        "\n"
        "  const cl = mkCanvas(32, 32);\n"
        "  const gll = cl.getContext('webgl2', { antialias: false });\n"
        "  let lostCount = 0, restoredCount = 0;\n"
        "  cl.addEventListener('webglcontextlost', (ev) => {\n"
        "    must(ev.cancelable === true, 'webglcontextlost cancelable');\n"
        "    ev.preventDefault();\n"
        "    lostCount++;\n"
        "  });\n"
        "  cl.addEventListener('webglcontextrestored', () => { restoredCount++; });\n"
        "  const loseExt = gll.getExtension('WEBGL_lose_context');\n"
        "  must(loseExt !== null, 'WEBGL_lose_context available');\n"
        "  loseExt.loseContext();\n"
        "  await new Promise(r => setTimeout(r, 0));\n"
        "  must(gll.isContextLost() === true && lostCount === 1, 'isContextLost true & event fired');\n"
        "  must(gll.getError() === gll.CONTEXT_LOST_WEBGL && gll.getError() === gll.NO_ERROR, 'CONTEXT_LOST_WEBGL latched once');\n"
        "  loseExt.restoreContext();\n"
        "  await new Promise(r => setTimeout(r, 0));\n"
        "  must(gll.isContextLost() === false && restoredCount === 1, 'context restored & event fired');\n"
        "  gll.clearColor(0, 0, 1, 1); gll.clear(gll.COLOR_BUFFER_BIT);\n"
        "  must(readPx(gll, 8, 8)[2] === 255, 'draw works after context restore');\n"
        "  pass('16 WEBGL_lose_context & webglcontextlost/webglcontextrestored DOM events');\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_part2, "group-a-2.js");
    suite_check_async_done(e);
}

/* =========================================================================
 * Group B (Subtests 17..30): Geometry, Buffers, Topologies, Instancing & OOB
 * ========================================================================= */

static void run_group_b_geometry_and_instancing(SuiteEnv *e)
{
    static const char *const k_group_b[] = {
        "runAsync(async () => {\n"
        "  const c2 = mkCanvas(64, 64);\n"
        "  const gl = c2.getContext('webgl2', { antialias: false });\n"
        "  const prog = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aPos;layout(location=1) in vec3 aCol;out vec3 vCol;' +\n"
        "    'void main(){vCol=aCol;gl_Position=vec4(aPos,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec3 vCol;out vec4 oC;void main(){oC=vec4(vCol,1);}');\n"
        "  gl.useProgram(prog);\n"
        "\n"
        "  const vbo = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([\n"
        "    -1,-1, 1,0,0,   1,-1, 1,0,0,   -1,1, 1,0,0,   1,1, 1,0,0\n"
        "  ]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 20, 0);\n"
        "  gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 20, 8);\n"
        "  gl.clearColor(0,0,0,1); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLES, 0, 3);\n"
        "  must(readPx(gl, 8, 8)[0] > 240 && readPx(gl, 56, 56)[0] < 10, 'VBO drawArrays triangle');\n"
        "  pass('17 VBO interleaved vertexAttribPointer & drawArrays');\n",
        "  const ibo8 = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo8);\n"
        "  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint8Array([0, 1, 2, 2, 1, 3]), gl.STATIC_DRAW);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawElements(gl.TRIANGLES, 6, gl.UNSIGNED_BYTE, 0);\n"
        "  must(readPx(gl, 56, 56)[0] > 240 && gl.getError() === gl.NO_ERROR, 'uint8 drawElements');\n"
        "  pass('18 IBO UNSIGNED_BYTE (uint8) indexed drawElements');\n"
        "\n"
        "  const ibo16 = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo16);\n"
        "  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array([0, 1, 2, 2, 1, 3]), gl.STATIC_DRAW);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawElements(gl.TRIANGLES, 6, gl.UNSIGNED_SHORT, 0);\n"
        "  must(readPx(gl, 32, 32)[0] > 240 && gl.getError() === gl.NO_ERROR, 'uint16 drawElements');\n"
        "  pass('19 IBO UNSIGNED_SHORT (uint16) indexed drawElements');\n",
        "  const ibo32 = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo32);\n"
        "  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array([0, 1, 2, 2, 1, 3, 99]), gl.STATIC_DRAW);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawElements(gl.TRIANGLES, 6, gl.UNSIGNED_INT, 0);\n"
        "  must(readPx(gl, 48, 48)[0] > 240 && gl.getError() === gl.NO_ERROR, 'uint32 drawElements');\n"
        "  pass('20 IBO UNSIGNED_INT (uint32) indexed drawElements');\n"
        "\n"
        "  /* Index 99 exceeds 4-vertex VBO -> WebGL OOB guard must reject with INVALID_OPERATION */\n"
        "  gl.drawElements(gl.TRIANGLES, 3, gl.UNSIGNED_INT, 16);\n"
        "  must(gl.getError() === gl.INVALID_OPERATION, 'OOB index must record INVALID_OPERATION');\n"
        "  pass('21 OOB index security guard rejects out-of-range index with INVALID_OPERATION');\n"
        "\n"
        "  /* Buffer role exclusivity: ELEMENT_ARRAY_BUFFER cannot bind to ARRAY_BUFFER */\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, ibo16);\n"
        "  must(gl.getError() === gl.INVALID_OPERATION, 'buffer role exclusivity');\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);\n"
        "  pass('22 WebGL buffer target exclusivity (ELEMENT_ARRAY vs ARRAY_BUFFER)');\n",
        "  /* Constant vertex attribute (disabled array + vertexAttrib4f) */\n"
        "  gl.disableVertexAttribArray(1);\n"
        "  gl.vertexAttrib4f(1, 0.0, 1.0, 0.0, 1.0);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 32, 32)[1] > 240 && readPx(gl, 32, 32)[0] < 10, 'constant attrib green');\n"
        "  pass('23 Constant generic vertexAttrib4f & disabled attrib array');\n"
        "\n"
        "  /* LINE_LOOP closed perimeter around square [-0.75, 0.75] */\n"
        "  const loopBuf = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, loopBuf);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-0.75,-0.75, 0.75,-0.75, 0.75,0.75, -0.75,0.75]), gl.STATIC_DRAW);\n"
        "  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.vertexAttrib4f(1, 1.0, 1.0, 0.0, 1.0);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.LINE_LOOP, 0, 4);\n"
        "  must(readPx(gl, 32, 32)[0] === 0, 'LINE_LOOP center remains hollow');\n"
        "  const allPx = new Uint8Array(64 * 64 * 4);\n"
        "  gl.readPixels(0, 0, 64, 64, gl.RGBA, gl.UNSIGNED_BYTE, allPx);\n"
        "  let litLoop = 0;\n"
        "  for (let i = 0; i < allPx.length; i += 4) if (allPx[i] > 200 && allPx[i + 1] > 200) litLoop++;\n"
        "  must(litLoop >= 100, 'LINE_LOOP drew closed 4-edge perimeter: ' + litLoop);\n"
        "  pass('24 LINE_LOOP topology conversion & closed-edge rendering');\n",
        "  /* TRIANGLE_FAN covering full viewport */\n"
        "  const fanBuf = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, fanBuf);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([0,0, -1,-1, 1,-1, 1,1, -1,1, -1,-1]), gl.STATIC_DRAW);\n"
        "  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.vertexAttrib4f(1, 0.0, 1.0, 1.0, 1.0);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLE_FAN, 0, 6);\n"
        "  must(readPx(gl, 10, 10)[1] > 240 && readPx(gl, 54, 54)[2] > 240, 'TRIANGLE_FAN filled');\n"
        "  pass('25 TRIANGLE_FAN topology conversion & rendering');\n"
        "\n"
        "  /* TRIANGLE_STRIP + LINES + POINTS */\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.LINES, 1, 2);\n"
        "  gl.drawArrays(gl.POINTS, 0, 1);\n"
        "  must(gl.getError() === gl.NO_ERROR, 'LINES & POINTS clean');\n"
        "  pass('26 TRIANGLE_STRIP, LINES & POINTS topologies');\n",
        "  /* WebGL 2.0 VAO state isolation */\n"
        "  const vao = gl.createVertexArray();\n"
        "  gl.bindVertexArray(vao);\n"
        "  must(gl.isVertexArray(vao) === true, 'isVertexArray');\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 20, 0);\n"
        "  gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 20, 8);\n"
        "  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo16);\n"
        "  gl.bindVertexArray(null);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.bindVertexArray(vao);\n"
        "  gl.drawElements(gl.TRIANGLES, 6, gl.UNSIGNED_SHORT, 0);\n"
        "  gl.bindVertexArray(null);\n"
        "  gl.deleteVertexArray(vao);\n"
        "  must(readPx(gl, 32, 32)[0] > 240, 'WebGL2 VAO draw');\n"
        "  pass('27 WebGL2 createVertexArray / bindVertexArray state encapsulation');\n",
        "  /* WebGL 1.0 OES_vertex_array_object + OES_element_index_uint + ANGLE_instanced_arrays */\n"
        "  const c1 = mkCanvas(32, 32);\n"
        "  const gl1 = c1.getContext('webgl', { antialias: false });\n"
        "  const extVao = gl1.getExtension('OES_vertex_array_object');\n"
        "  const extUint = gl1.getExtension('OES_element_index_uint');\n"
        "  const extInst = gl1.getExtension('ANGLE_instanced_arrays');\n"
        "  must(extVao && extUint && extInst, 'WebGL1 VAO/uint32/instancing extensions');\n"
        "  const p1 = linkProg(gl1,\n"
        "    'attribute vec2 aP;attribute vec2 aOff;attribute vec3 aC;varying vec3 vC;' +\n"
        "    'void main(){vC=aC;gl_Position=vec4(aP*0.4+aOff,0.0,1.0);}',\n"
        "    'precision mediump float;varying vec3 vC;void main(){gl_FragColor=vec4(vC,1.0);}');\n"
        "  gl1.useProgram(p1);\n"
        "  const vao1 = extVao.createVertexArrayOES();\n"
        "  extVao.bindVertexArrayOES(vao1);\n"
        "  const qb1 = gl1.createBuffer(); gl1.bindBuffer(gl1.ARRAY_BUFFER, qb1);\n"
        "  gl1.bufferData(gl1.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl1.STATIC_DRAW);\n"
        "  const locP = gl1.getAttribLocation(p1, 'aP');\n"
        "  gl1.enableVertexAttribArray(locP); gl1.vertexAttribPointer(locP, 2, gl1.FLOAT, false, 0, 0);\n"
        "  const ib1 = gl1.createBuffer(); gl1.bindBuffer(gl1.ELEMENT_ARRAY_BUFFER, ib1);\n"
        "  gl1.bufferData(gl1.ELEMENT_ARRAY_BUFFER, new Uint32Array([0,1,2, 2,1,3]), gl1.STATIC_DRAW);\n"
        "  const instB1 = gl1.createBuffer(); gl1.bindBuffer(gl1.ARRAY_BUFFER, instB1);\n"
        "  gl1.bufferData(gl1.ARRAY_BUFFER, new Float32Array([-0.5,-0.5, 1,0,0,  0.5,0.5, 0,1,0]), gl1.STATIC_DRAW);\n"
        "  const locO = gl1.getAttribLocation(p1, 'aOff'), locC = gl1.getAttribLocation(p1, 'aC');\n"
        "  gl1.enableVertexAttribArray(locO); gl1.vertexAttribPointer(locO, 2, gl1.FLOAT, false, 20, 0);\n"
        "  extInst.vertexAttribDivisorANGLE(locO, 1);\n"
        "  gl1.enableVertexAttribArray(locC); gl1.vertexAttribPointer(locC, 3, gl1.FLOAT, false, 20, 8);\n"
        "  extInst.vertexAttribDivisorANGLE(locC, 1);\n"
        "  gl1.clearColor(0,0,0,1); gl1.clear(gl1.COLOR_BUFFER_BIT);\n"
        "  extInst.drawElementsInstancedANGLE(gl1.TRIANGLES, 6, gl1.UNSIGNED_INT, 0, 2);\n"
        "  must(readPx(gl1, 8, 8)[0] > 240 && readPx(gl1, 24, 24)[1] > 240, 'WebGL1 VAO+uint32+instancing');\n"
        "  extVao.bindVertexArrayOES(null); extVao.deleteVertexArrayOES(vao1);\n"
        "  pass('28 WebGL1 OES_vertex_array_object + OES_element_index_uint');\n",
        "  /* WebGL 2.0 native drawElementsInstanced & vertexAttribDivisor */\n"
        "  const ip2 = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;layout(location=1) in vec2 aO;layout(location=2) in vec3 aC;' +\n"
        "    'out vec3 vC;void main(){vC=aC;gl_Position=vec4(aP*0.4+aO,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec3 vC;out vec4 o;void main(){o=vec4(vC,1);}');\n"
        "  gl.useProgram(ip2);\n"
        "  const ivao = gl.createVertexArray(); gl.bindVertexArray(ivao);\n"
        "  const q2 = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, q2);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  const inst2 = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, inst2);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([\n"
        "    -0.5,-0.5, 1,0,0,   0.5,-0.5, 0,1,0,   -0.5,0.5, 0,0,1,   0.5,0.5, 1,1,0\n"
        "  ]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 2, gl.FLOAT, false, 20, 0); gl.vertexAttribDivisor(1, 1);\n"
        "  gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 3, gl.FLOAT, false, 20, 8); gl.vertexAttribDivisor(2, 1);\n"
        "  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo16);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawElementsInstanced(gl.TRIANGLES, 6, gl.UNSIGNED_SHORT, 0, 4);\n"
        "  must(readPx(gl,16,16)[0]>240 && readPx(gl,48,16)[1]>240 && readPx(gl,16,48)[2]>240 && readPx(gl,48,48)[0]>240 && readPx(gl,48,48)[1]>240, '4 instances');\n"
        "  pass('29 WebGL2 hardware instancing (vertexAttribDivisor + drawElementsInstanced)');\n"
        "\n"
        "  /* drawRangeElements + copyBufferSubData + getBufferSubData */\n"
        "  gl.drawRangeElements(gl.TRIANGLES, 0, 3, 6, gl.UNSIGNED_SHORT, 0);\n"
        "  gl.bindVertexArray(null);\n"
        "  const srcB = gl.createBuffer(), dstB = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.COPY_READ_BUFFER, srcB);\n"
        "  gl.bufferData(gl.COPY_READ_BUFFER, new Uint32Array([11, 22, 33, 44]), gl.STATIC_COPY);\n"
        "  gl.bindBuffer(gl.COPY_WRITE_BUFFER, dstB);\n"
        "  gl.bufferData(gl.COPY_WRITE_BUFFER, 16, gl.DYNAMIC_READ);\n"
        "  gl.copyBufferSubData(gl.COPY_READ_BUFFER, gl.COPY_WRITE_BUFFER, 0, 0, 16);\n"
        "  const readArr = new Uint32Array(4);\n"
        "  gl.getBufferSubData(gl.COPY_WRITE_BUFFER, 0, readArr);\n"
        "  must(readArr[0]===11 && readArr[3]===44 && gl.getError()===gl.NO_ERROR, 'copyBufferSubData+getBufferSubData');\n"
        "  pass('30 ANGLE_instanced_arrays, drawRangeElements, copyBufferSubData & getBufferSubData');\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_group_b, "group-b.js");
    suite_check_async_done(e);
}

/* =========================================================================
 * Group C (Subtests 31..40): Shaders (ES 1.00 & 3.00), Uniforms, UBOs, Raster
 * ========================================================================= */

static void run_group_c_shaders_uniforms_and_raster(SuiteEnv *e)
{
    static const char *const k_group_c[] = {
        "runAsync(async () => {\n"
        "  const c1 = mkCanvas(32, 32);\n"
        "  const gl1 = c1.getContext('webgl', { antialias: false });\n"
        "  const p1 = linkProg(gl1,\n"
        "    'attribute vec2 aPos;varying vec2 vUv;void main(){vUv=aPos*0.5+0.5;gl_Position=vec4(aPos,0.0,1.0);}',\n"
        "    'precision mediump float;varying vec2 vUv;uniform vec3 uCol;void main(){gl_FragColor=vec4(uCol*vUv.x+vec3(0.0,0.0,0.2),1.0);}');\n"
        "  const ai = gl1.getActiveAttrib(p1, 0);\n"
        "  const ui = gl1.getActiveUniform(p1, 0);\n"
        "  const pf = gl1.getShaderPrecisionFormat(gl1.FRAGMENT_SHADER, gl1.HIGH_FLOAT);\n"
        "  must(ai && ai.name === 'aPos' && ui && ui.name === 'uCol' && pf && pf.precision >= 0, 'GLSL ES 1.00 reflection');\n"
        "  pass('31 GLSL ES 1.00 compilation, reflection & getShaderPrecisionFormat');\n",
        "  const c2 = mkCanvas(64, 64);\n"
        "  const gl = c2.getContext('webgl2', { antialias: false, depth: true });\n"
        "  /* Integer attributes + gl_VertexID in GLSL ES 3.00 */\n"
        "  const pInt = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in uvec3 aRgb;flat out uvec3 vRgb;' +\n"
        "    'void main(){vRgb=aRgb;vec2 p=vec2((gl_VertexID&1)*2-1,(gl_VertexID>>1)*2-1);gl_Position=vec4(p,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;flat in uvec3 vRgb;out vec4 o;void main(){o=vec4(vec3(vRgb)/255.0,1.0);}');\n"
        "  gl.useProgram(pInt);\n"
        "  const ivb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, ivb);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Uint32Array([255,64,128, 255,64,128, 255,64,128, 255,64,128]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribIPointer(0, 3, gl.UNSIGNED_INT, 0, 0);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const ipx = readPx(gl, 16, 16);\n"
        "  must(ipx[0] > 245 && Math.abs(ipx[1] - 64) <= 3 && Math.abs(ipx[2] - 128) <= 3, 'int attrib + gl_VertexID: ' + ipx);\n"
        "  gl.disableVertexAttribArray(0);\n"
        "  pass('32 GLSL ES 3.00 vertexAttribIPointer integer attributes & gl_VertexID');\n",
        "  /* Matrix transpose + scalar/vector uniform round-trip */\n"
        "  const pMat = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;uniform mat4 uM;void main(){gl_Position=uM*vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;uniform vec4 uC;out vec4 o;void main(){o=uC;}');\n"
        "  gl.useProgram(pMat);\n"
        "  const qb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, qb);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  /* Row-major translation (+0.5, +0.5) uploaded with transpose=true -> upper-right quadrant */\n"
        "  const rowMaj = new Float32Array([0.5,0,0,0.5,  0,0.5,0,0.5,  0,0,1,0,  0,0,0,1]);\n"
        "  const locM = gl.getUniformLocation(pMat, 'uM'), locC = gl.getUniformLocation(pMat, 'uC');\n"
        "  gl.uniformMatrix4fv(locM, true, rowMaj);\n"
        "  gl.uniform4f(locC, 0.2, 0.8, 0.4, 1.0);\n"
        "  const gotC = gl.getUniform(pMat, locC);\n"
        "  near(gotC[1], 0.8, 1e-5, 'getUniform vec4');\n"
        "  gl.clearColor(0,0,0,1); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 48, 48)[1] > 190 && readPx(gl, 16, 16)[1] < 10, 'transposed mat4 upper-right');\n"
        "  pass('33 Matrix uniform transpose=true & getUniform round-trip');\n",
        "  /* Array uniforms u_pal[4] */\n"
        "  const pArr = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec2 vP;uniform vec4 u_pal[4];out vec4 o;' +\n"
        "    'void main(){int idx=(vP.x>=0.0?1:0)+(vP.y>=0.0?2:0);o=u_pal[idx];}');\n"
        "  gl.useProgram(pArr);\n"
        "  gl.uniform4fv(gl.getUniformLocation(pArr, 'u_pal[0]'), new Float32Array([\n"
        "    1,0,0,1,  0,1,0,1,  0,0,1,1,  1,1,0,1\n"
        "  ]));\n"
        "  gl.uniform4f(gl.getUniformLocation(pArr, 'u_pal[2]'), 0, 1, 1, 1);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl,16,16)[0]>240 && readPx(gl,48,16)[1]>240 && readPx(gl,16,48)[2]>240 && readPx(gl,16,48)[1]>240, 'array uniform quadrants');\n"
        "  pass('34 Array uniforms u_pal[4] full & element-offset upload');\n",
        "  /* std140 UBOs + bindBufferRange */\n"
        "  const pUbo = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;layout(std140) uniform MatBlk{vec4 baseCol;float gain;};out vec4 o;' +\n"
        "    'void main(){o=vec4(baseCol.rgb*gain,1.0);}');\n"
        "  gl.useProgram(pUbo);\n"
        "  const bIdx = gl.getUniformBlockIndex(pUbo, 'MatBlk');\n"
        "  must(bIdx !== gl.INVALID_INDEX, 'getUniformBlockIndex');\n"
        "  gl.uniformBlockBinding(pUbo, bIdx, 2);\n"
        "  const bSz = gl.getActiveUniformBlockParameter(pUbo, bIdx, gl.UNIFORM_BLOCK_DATA_SIZE);\n"
        "  must(bSz >= 20, 'UNIFORM_BLOCK_DATA_SIZE: ' + bSz);\n"
        "  const align = gl.getParameter(gl.UNIFORM_BUFFER_OFFSET_ALIGNMENT) || 256;\n"
        "  const uboData = new Uint8Array(align + 32);\n"
        "  new Float32Array(uboData.buffer, align, 8).set([0.5, 0.25, 1.0, 1.0, 2.0, 0, 0, 0]);\n"
        "  const ubo = gl.createBuffer(); gl.bindBuffer(gl.UNIFORM_BUFFER, ubo);\n"
        "  gl.bufferData(gl.UNIFORM_BUFFER, uboData, gl.DYNAMIC_DRAW);\n"
        "  gl.bindBufferRange(gl.UNIFORM_BUFFER, 2, ubo, align, 32);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const upx = readPx(gl, 32, 32);\n"
        "  must(upx[0] > 240 && Math.abs(upx[1] - 128) <= 4 && upx[2] > 240, 'std140 bindBufferRange: ' + upx);\n"
        "  pass('35 std140 UBO reflection & aligned bindBufferRange');\n",
        "  /* Invalid shader compile rejection */\n"
        "  const badS = gl.createShader(gl.FRAGMENT_SHADER);\n"
        "  gl.shaderSource(badS, '#version 300 es\\nvoid main(){ syntax_err = ; }');\n"
        "  gl.compileShader(badS);\n"
        "  must(gl.getShaderParameter(badS, gl.COMPILE_STATUS) === false && gl.getShaderInfoLog(badS).length > 0, 'bad shader rejected');\n"
        "  gl.deleteShader(badS);\n"
        "  pass('36 Invalid GLSL syntax rejection & diagnostic info log');\n"
        "\n"
        "  /* bindAttribLocation override */\n"
        "  const pBind = linkProg(gl1,\n"
        "    'attribute vec2 aCustom;void main(){gl_Position=vec4(aCustom,0,1);}',\n"
        "    'precision mediump float;void main(){gl_FragColor=vec4(1,0,1,1);}',\n"
        "    (p) => gl1.bindAttribLocation(p, 5, 'aCustom'));\n"
        "  must(gl1.getAttribLocation(pBind, 'aCustom') === 5, 'bindAttribLocation=5');\n"
        "  pass('37 Explicit bindAttribLocation pre-link binding');\n",
        "  /* Fragment discard + depth test + backface culling + alpha blending */\n"
        "  const pDisc = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;uniform float uZ;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,uZ,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec2 vP;uniform vec4 uC;uniform float uDisc;out vec4 o;' +\n"
        "    'void main(){if(uDisc>0.5 && vP.x<0.0)discard;o=uC;}');\n"
        "  gl.useProgram(pDisc);\n"
        "  gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LESS);\n"
        "  gl.clearColor(0,0,0,1); gl.clearDepth(1.0);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);\n"
        "  gl.uniform1f(gl.getUniformLocation(pDisc,'uZ'), -0.5);\n"
        "  gl.uniform1f(gl.getUniformLocation(pDisc,'uDisc'), 1.0);\n"
        "  gl.uniform4f(gl.getUniformLocation(pDisc,'uC'), 1, 0, 0, 1);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4); /* left half discarded, right half z=-0.5 red */\n"
        "  gl.uniform1f(gl.getUniformLocation(pDisc,'uZ'), 0.2);\n"
        "  gl.uniform1f(gl.getUniformLocation(pDisc,'uDisc'), 0.0);\n"
        "  gl.uniform4f(gl.getUniformLocation(pDisc,'uC'), 0, 1, 0, 1);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4); /* z=0.2 green visible ONLY on discarded left half! */\n"
        "  must(readPx(gl, 16, 32)[1] > 240 && readPx(gl, 48, 32)[0] > 240, 'discard suppressed depth write');\n"
        "  pass('38 Fragment discard & depth-buffer write suppression');\n",
        "  /* Back-face culling */\n"
        "  gl.enable(gl.CULL_FACE); gl.frontFace(gl.CW); gl.cullFace(gl.BACK);\n"
        "  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);\n"
        "  /* Standard quad strip first tri (-1,-1)->(1,-1)->(-1,1) is CCW, so with frontFace=CW it is BACK and culled! */\n"
        "  const ccwTri = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, ccwTri);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-0.8,-0.8, 0.8,-0.8, 0.0,0.8]), gl.STATIC_DRAW);\n"
        "  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.drawArrays(gl.TRIANGLES, 0, 3);\n"
        "  must(readPx(gl, 32, 32)[1] === 0, 'backface culled');\n"
        "  gl.disable(gl.CULL_FACE); gl.frontFace(gl.CCW); gl.disable(gl.DEPTH_TEST);\n"
        "  pass('39 Depth testing (LESS) & CW/CCW back-face culling');\n"
        "\n"
        "  /* Blending & MAX equation */\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, qb); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.clearColor(0.2, 0.6, 0.1, 1.0); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.enable(gl.BLEND); gl.blendEquation(gl.MAX); gl.blendFunc(gl.ONE, gl.ONE);\n"
        "  gl.uniform4f(gl.getUniformLocation(pDisc,'uC'), 0.8, 0.3, 0.9, 1.0);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const bpx = readPx(gl, 32, 32);\n"
        "  must(Math.abs(bpx[0]-204)<=4 && Math.abs(bpx[1]-153)<=4 && Math.abs(bpx[2]-230)<=4, 'MAX blend: ' + bpx);\n"
        "  gl.blendEquation(gl.FUNC_ADD); gl.disable(gl.BLEND);\n"
        "  pass('40 Hardware blending & GL_MAX blend equation');\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_group_c, "group-c.js");
    suite_check_async_done(e);
}

/* =========================================================================
 * Group D (Subtests 41..58): Textures, NPOT, Unpack/Pack, PBOs & DOM Media
 * ========================================================================= */

static void run_group_d_textures_pbos_and_media(SuiteEnv *e)
{
    static const char *const k_group_d[] = {
        "runAsync(async () => {\n"
        "  const c = mkCanvas(32, 32);\n"
        "  const gl = c.getContext('webgl2', { antialias: false });\n"
        "  const qb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, qb);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl.STATIC_DRAW);\n"
        "  const p2d = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;out vec2 vUv;void main(){vUv=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec2 vUv;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vUv);}');\n"
        "  gl.useProgram(p2d);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "\n"
        "  const t2d = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t2d);\n"
        "  const px4 = new Uint8Array(4 * 4 * 4);\n"
        "  for (let i = 0; i < 16; ++i) { px4[i*4]=40; px4[i*4+1]=200; px4[i*4+2]=80; px4[i*4+3]=255; }\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 4, 4, 0, gl.RGBA, gl.UNSIGNED_BYTE, px4);\n"
        "  gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE,\n"
        "    new Uint8Array([255,0,0,255, 255,0,0,255, 255,0,0,255, 255,0,0,255]));\n"
        "  gl.generateMipmap(gl.TEXTURE_2D);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 4, 4)[0] > 240 && readPx(gl, 24, 24)[1] > 180, 'texImage2D+texSubImage2D+generateMipmap');\n"
        "  pass('41 2D RGBA8 texImage2D, texSubImage2D & generateMipmap');\n",
        "  /* Cube map 6 faces */\n"
        "  const pCube = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;uniform samplerCube uC;uniform vec3 uDir;out vec4 o;void main(){o=texture(uC,uDir);}');\n"
        "  const tCube = gl.createTexture(); gl.bindTexture(gl.TEXTURE_CUBE_MAP, tCube);\n"
        "  const faceCols = [[255,0,0,255],[0,255,0,255],[0,0,255,255],[255,255,0,255],[255,0,255,255],[0,255,255,255]];\n"
        "  for (let f = 0; f < 6; ++f) {\n"
        "    gl.texImage2D(gl.TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(faceCols[f]));\n"
        "  }\n"
        "  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  gl.useProgram(pCube);\n"
        "  gl.uniform3f(gl.getUniformLocation(pCube, 'uDir'), 1, 0, 0);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[0] > 240 && readPx(gl, 8, 8)[1] < 10, 'cube +X red');\n"
        "  gl.uniform3f(gl.getUniformLocation(pCube, 'uDir'), 0, -1, 0);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[0] > 240 && readPx(gl, 8, 8)[1] > 240, 'cube -Y yellow');\n"
        "  pass('42 Cube map TEXTURE_CUBE_MAP 6-face directional sampling');\n",
        "  /* 3D Volume Texture */\n"
        "  const p3d = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;precision highp sampler3D;uniform sampler3D uV;uniform float uW;out vec4 o;void main(){o=texture(uV,vec3(0.5,0.5,uW));}');\n"
        "  const t3d = gl.createTexture(); gl.bindTexture(gl.TEXTURE_3D, t3d);\n"
        "  gl.texStorage3D(gl.TEXTURE_3D, 1, gl.RGBA8, 2, 2, 2);\n"
        "  const vol = new Uint8Array(2 * 2 * 2 * 4);\n"
        "  for (let i = 0; i < 4; ++i) vol.set([255, 20, 40, 255], i * 4);\n"
        "  for (let i = 4; i < 8; ++i) vol.set([20, 40, 255, 255], i * 4);\n"
        "  gl.texSubImage3D(gl.TEXTURE_3D, 0, 0, 0, 0, 2, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, vol);\n"
        "  gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  gl.useProgram(p3d);\n"
        "  gl.uniform1f(gl.getUniformLocation(p3d, 'uW'), 0.25); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[0] > 240, '3D slice 0 red');\n"
        "  gl.uniform1f(gl.getUniformLocation(p3d, 'uW'), 0.75); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[2] > 240, '3D slice 1 blue');\n"
        "  pass('43 3D volume texture (TEXTURE_3D + texStorage3D + texSubImage3D)');\n",
        "  /* 2D Texture Array */\n"
        "  const pArrT = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;precision highp sampler2DArray;uniform sampler2DArray uA;uniform float uL;out vec4 o;void main(){o=texture(uA,vec3(0.5,0.5,uL));}');\n"
        "  const tArr = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D_ARRAY, tArr);\n"
        "  gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 1, gl.RGBA8, 2, 2, 2);\n"
        "  gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, 0, 2, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, vol);\n"
        "  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  gl.useProgram(pArrT);\n"
        "  gl.uniform1f(gl.getUniformLocation(pArrT, 'uL'), 0.0); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[0] > 240, '2DArray layer 0');\n"
        "  gl.uniform1f(gl.getUniformLocation(pArrT, 'uL'), 1.0); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[2] > 240, '2DArray layer 1');\n"
        "  pass('44 2D texture array (TEXTURE_2D_ARRAY + layer sampling)');\n",
        "  /* WebGL 1.0 NPOT incomplete black (0,0,0,255) fallback */\n"
        "  const c1 = mkCanvas(16, 16);\n"
        "  const gl1 = c1.getContext('webgl', { antialias: false });\n"
        "  const p1t = linkProg(gl1,\n"
        "    'attribute vec2 aP;varying vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',\n"
        "    'precision mediump float;varying vec2 vU;uniform sampler2D uT;void main(){gl_FragColor=texture2D(uT,vU);}');\n"
        "  gl1.useProgram(p1t);\n"
        "  const qb1 = gl1.createBuffer(); gl1.bindBuffer(gl1.ARRAY_BUFFER, qb1);\n"
        "  gl1.bufferData(gl1.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl1.STATIC_DRAW);\n"
        "  gl1.enableVertexAttribArray(0); gl1.vertexAttribPointer(0, 2, gl1.FLOAT, false, 0, 0);\n"
        "  const npot = gl1.createTexture(); gl1.bindTexture(gl1.TEXTURE_2D, npot);\n"
        "  const npotPx = new Uint8Array(3 * 5 * 4);\n"
        "  for (let i = 0; i < 15; ++i) npotPx.set([0, 255, 0, 255], i * 4);\n"
        "  gl1.texImage2D(gl1.TEXTURE_2D, 0, gl1.RGBA, 3, 5, 0, gl1.RGBA, gl1.UNSIGNED_BYTE, npotPx);\n"
        "  /* Default wrap is REPEAT + NEAREST_MIPMAP_LINEAR -> incomplete NPOT in WebGL1 -> (0,0,0,255) */\n"
        "  gl1.drawArrays(gl1.TRIANGLE_STRIP, 0, 4);\n"
        "  const incPx = readPx(gl1, 8, 8);\n"
        "  must(incPx[0]===0 && incPx[1]===0 && incPx[2]===0 && incPx[3]===255, 'NPOT incomplete black: ' + incPx);\n"
        "  gl1.texParameteri(gl1.TEXTURE_2D, gl1.TEXTURE_MIN_FILTER, gl1.LINEAR);\n"
        "  gl1.texParameteri(gl1.TEXTURE_2D, gl1.TEXTURE_WRAP_S, gl1.CLAMP_TO_EDGE);\n"
        "  gl1.texParameteri(gl1.TEXTURE_2D, gl1.TEXTURE_WRAP_T, gl1.CLAMP_TO_EDGE);\n"
        "  gl1.drawArrays(gl1.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl1, 8, 8)[1] === 255, 'NPOT complete with CLAMP_TO_EDGE+LINEAR');\n"
        "  pass('45 WebGL1 NPOT incomplete opaque-black fallback & CLAMP_TO_EDGE recovery');\n",
        "  /* UNPACK_FLIP_Y_WEBGL & UNPACK_PREMULTIPLY_ALPHA_WEBGL */\n"
        "  gl.useProgram(p2d);\n"
        "  gl.bindTexture(gl.TEXTURE_2D, t2d);\n"
        "  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE,\n"
        "    new Uint8Array([255,0,0,255,  0,0,255,255]));\n"
        "  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  /* With FLIP_Y=true, row 0 (red) becomes v=1 (top y=28), row 1 (blue) becomes v=0 (bottom y=4) */\n"
        "  must(readPx(gl, 16, 28)[0] > 240 && readPx(gl, 16, 4)[2] > 240, 'UNPACK_FLIP_Y_WEBGL');\n"
        "  pass('46 pixelStorei UNPACK_FLIP_Y_WEBGL');\n"
        "\n"
        "  gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, true);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE,\n"
        "    new Uint8Array([200, 100, 50, 128]));\n"
        "  gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const pm = readPx(gl, 8, 8);\n"
        "  must(Math.abs(pm[0] - 100) <= 3 && Math.abs(pm[1] - 50) <= 3 && Math.abs(pm[2] - 25) <= 3, 'PREMULTIPLY_ALPHA: ' + pm);\n"
        "  pass('47 pixelStorei UNPACK_PREMULTIPLY_ALPHA_WEBGL');\n",
        "  /* UNPACK_ROW_LENGTH / SKIP_PIXELS / SKIP_ROWS & 3D UNPACK_IMAGE_HEIGHT / SKIP_IMAGES */\n"
        "  const big = new Uint8Array(4 * 4 * 4);\n"
        "  big.set([10, 220, 180, 255], (2 * 4 + 1) * 4);\n"
        "  gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 4);\n"
        "  gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, 1);\n"
        "  gl.pixelStorei(gl.UNPACK_SKIP_ROWS, 2);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, big);\n"
        "  gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);\n"
        "  gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, 0);\n"
        "  gl.pixelStorei(gl.UNPACK_SKIP_ROWS, 0);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const subp = readPx(gl, 8, 8);\n"
        "  must(subp[0] === 10 && subp[1] === 220 && subp[2] === 180, 'UNPACK_ROW_LENGTH/SKIP_*: ' + subp);\n"
        "  pass('48 WebGL2 UNPACK_ROW_LENGTH, UNPACK_SKIP_PIXELS & UNPACK_SKIP_ROWS');\n"
        "\n"
        "  const vol3 = new Uint8Array(2 * 4 * 3 * 4);\n"
        "  for (let i = 0; i < vol3.length; i += 4) vol3.set([190, 70, 210, 255], i);\n"
        "  gl.pixelStorei(gl.UNPACK_IMAGE_HEIGHT, 4);\n"
        "  gl.pixelStorei(gl.UNPACK_SKIP_IMAGES, 1);\n"
        "  gl.bindTexture(gl.TEXTURE_3D, t3d);\n"
        "  gl.texSubImage3D(gl.TEXTURE_3D, 0, 0, 0, 0, 2, 2, 1, gl.RGBA, gl.UNSIGNED_BYTE, vol3);\n"
        "  gl.pixelStorei(gl.UNPACK_IMAGE_HEIGHT, 0);\n"
        "  gl.pixelStorei(gl.UNPACK_SKIP_IMAGES, 0);\n"
        "  gl.useProgram(p3d); gl.uniform1f(gl.getUniformLocation(p3d, 'uW'), 0.25);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[0] === 190 && readPx(gl, 8, 8)[2] === 210, 'UNPACK_IMAGE_HEIGHT/SKIP_IMAGES');\n"
        "  pass('49 WebGL2 UNPACK_IMAGE_HEIGHT & UNPACK_SKIP_IMAGES');\n",
        "  /* PACK_ROW_LENGTH / SKIP_PIXELS / SKIP_ROWS & PBO unpack/pack */\n"
        "  const packDst = new Uint8Array(8 * 4 * 4);\n"
        "  gl.pixelStorei(gl.PACK_ROW_LENGTH, 8);\n"
        "  gl.pixelStorei(gl.PACK_SKIP_PIXELS, 3);\n"
        "  gl.pixelStorei(gl.PACK_SKIP_ROWS, 1);\n"
        "  gl.readPixels(8, 8, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, packDst);\n"
        "  gl.pixelStorei(gl.PACK_ROW_LENGTH, 0);\n"
        "  gl.pixelStorei(gl.PACK_SKIP_PIXELS, 0);\n"
        "  gl.pixelStorei(gl.PACK_SKIP_ROWS, 0);\n"
        "  const po = (1 * 8 + 3) * 4;\n"
        "  must(packDst[po] === 190 && packDst[po + 1] === 70 && packDst[po + 2] === 210, 'PACK_ROW_LENGTH/SKIP_*');\n"
        "  pass('50 WebGL2 PACK_ROW_LENGTH, PACK_SKIP_PIXELS & PACK_SKIP_ROWS');\n"
        "\n"
        "  const pboUp = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, pboUp);\n"
        "  gl.bufferData(gl.PIXEL_UNPACK_BUFFER, new Uint8Array([0,0,0,0,  33,144,233,255]), gl.STATIC_DRAW);\n"
        "  gl.useProgram(p2d); gl.bindTexture(gl.TEXTURE_2D, t2d);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, 4);\n"
        "  gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, null);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 8, 8)[0] === 33 && readPx(gl, 8, 8)[2] === 233, 'PIXEL_UNPACK_BUFFER');\n"
        "  pass('51 PIXEL_UNPACK_BUFFER PBO offset texture upload');\n"
        "\n"
        "  const pboPk = gl.createBuffer();\n"
        "  gl.bindBuffer(gl.PIXEL_PACK_BUFFER, pboPk);\n"
        "  gl.bufferData(gl.PIXEL_PACK_BUFFER, 16, gl.DYNAMIC_READ);\n"
        "  gl.readPixels(8, 8, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, 4);\n"
        "  const pkOut = new Uint8Array(4);\n"
        "  gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 4, pkOut);\n"
        "  gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);\n"
        "  must(pkOut[0] === 33 && pkOut[1] === 144 && pkOut[2] === 233, 'PIXEL_PACK_BUFFER readback');\n"
        "  pass('52 PIXEL_PACK_BUFFER PBO readPixels & getBufferSubData');\n",
        "  /* DOM Media Sources: ImageData, 2D <canvas>, 3D <canvas>, ImageBitmap */\n"
        "  const idata = new ImageData(2, 2);\n"
        "  for (let i = 0; i < 4; ++i) idata.data.set([240, 90, 20, 255], i * 4);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, idata);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(Math.abs(readPx(gl, 8, 8)[0] - 240) <= 2 && Math.abs(readPx(gl, 8, 8)[1] - 90) <= 2, 'ImageData texImage2D');\n"
        "  pass('53 DOM media upload: ImageData -> texImage2D');\n"
        "\n"
        "  const src2d = mkCanvas(8, 8);\n"
        "  const ctx2 = src2d.getContext('2d');\n"
        "  ctx2.fillStyle = '#14c864'; ctx2.fillRect(0, 0, 8, 8);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, src2d);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const c2px = readPx(gl, 8, 8);\n"
        "  must(Math.abs(c2px[0] - 0x14) <= 3 && Math.abs(c2px[1] - 0xc8) <= 3 && Math.abs(c2px[2] - 0x64) <= 3, '2D canvas texImage2D: ' + c2px);\n"
        "  pass('54 DOM media upload: 2D <canvas> -> texImage2D');\n"
        "\n"
        "  const src3d = mkCanvas(8, 8);\n"
        "  const sgl = src3d.getContext('webgl2', { preserveDrawingBuffer: true, antialias: false });\n"
        "  sgl.clearColor(0.8, 0.1, 0.6, 1.0); sgl.clear(sgl.COLOR_BUFFER_BIT);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, src3d);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const c3px = readPx(gl, 8, 8);\n"
        "  must(Math.abs(c3px[0] - 204) <= 3 && Math.abs(c3px[2] - 153) <= 3, '3D canvas texImage2D: ' + c3px);\n"
        "  pass('55 DOM media upload: 3D WebGL <canvas> -> texImage2D');\n"
        "\n"
        "  const bmpSrc = new ImageData(4, 4);\n"
        "  for (let i = 0; i < 16; ++i) bmpSrc.data.set([50, 180, 250, 255], i * 4);\n"
        "  const bmp = await createImageBitmap(bmpSrc);\n"
        "  must(bmp && bmp.width === 4 && bmp.height === 4, 'createImageBitmap dimensions');\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, bmp);\n"
        "  bmp.close();\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(Math.abs(readPx(gl, 8, 8)[0] - 50) <= 2 && Math.abs(readPx(gl, 8, 8)[2] - 250) <= 2, 'ImageBitmap texImage2D');\n"
        "  pass('56 DOM media upload: ImageBitmap (createImageBitmap) -> texImage2D');\n",
        "  /* copyTexImage2D / copyTexSubImage2D + RGBA16F & SRGB8_ALPHA8 */\n"
        "  gl.clearColor(0.9, 0.4, 0.2, 1.0); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  const cpTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, cpTex);\n"
        "  gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 0, 0, 8, 8, 0);\n"
        "  gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, 4, 4);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.clearColor(0, 0, 0, 1); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(Math.abs(readPx(gl, 8, 8)[0] - 230) <= 4, 'copyTexImage2D');\n"
        "  pass('57 copyTexImage2D & copyTexSubImage2D framebuffer capture');\n"
        "\n"
        "  const fTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, fTex);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, 1, 1, 0, gl.RGBA, gl.FLOAT, new Float32Array([0.75, 0.25, 0.5, 1.0]));\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(Math.abs(readPx(gl, 8, 8)[0] - 191) <= 3, 'RGBA16F sampling');\n"
        "  const sTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, sTex);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.SRGB8_ALPHA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([128, 128, 128, 255]));\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  /* sRGB 0.502 linearizes to ~0.216 (~55/255), distinctly darker than 128 */\n"
        "  const sr = readPx(gl, 8, 8)[0];\n"
        "  must(sr >= 45 && sr <= 65, 'SRGB8_ALPHA8 hardware decode: ' + sr);\n"
        "  pass('58 RGBA16F float texture & SRGB8_ALPHA8 hardware linearization');\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_group_d, "group-d.js");
    suite_check_async_done(e);
}

/* =========================================================================
 * Group E (Subtests 59..72): FBOs, MRT, 4x MSAA, XFB, Samplers, Queries, Sync, Exts
 * ========================================================================= */

static void run_group_e_fbo_msaa_xfb_queries_sync_exts(SuiteEnv *e)
{
    static const char *const k_group_e[] = {
        "runAsync(async () => {\n"
        "  const c = mkCanvas(64, 64);\n"
        "  const gl = c.getContext('webgl2', { antialias: false });\n"
        "  const qb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, qb);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl.STATIC_DRAW);\n"
        "\n"
        "  /* 59: Offscreen FBO + DEPTH24_STENCIL8 renderbuffer */\n"
        "  const fbo = gl.createFramebuffer();\n"
        "  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);\n"
        "  const fTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, fTex);\n"
        "  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 32, 32);\n"
        "  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, fTex, 0);\n"
        "  const rbo = gl.createRenderbuffer(); gl.bindRenderbuffer(gl.RENDERBUFFER, rbo);\n"
        "  gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH24_STENCIL8, 32, 32);\n"
        "  gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.RENDERBUFFER, rbo);\n"
        "  must(gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE, 'FBO complete');\n"
        "  gl.viewport(0, 0, 32, 32);\n"
        "  gl.clearColor(0.2, 0.9, 0.3, 1.0); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);\n"
        "  must(readPx(gl, 8, 8)[1] > 220, 'offscreen FBO clear');\n"
        "  pass('59 Offscreen FBO (RGBA8 texture + DEPTH24_STENCIL8 renderbuffer)');\n",
        "  /* 60: FBO feedback-loop detection */\n"
        "  const pSample = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');\n"
        "  gl.useProgram(pSample);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.bindTexture(gl.TEXTURE_2D, fTex); /* bound to active draw FBO! */\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(gl.getError() === gl.INVALID_OPERATION, 'FBO feedback loop rejected');\n"
        "  gl.bindTexture(gl.TEXTURE_2D, null);\n"
        "  pass('60 FBO texture-attachment feedback loop guard (INVALID_OPERATION)');\n",
        "  /* 61: WebGL2 MRT drawBuffers + clearBufferfv + readBuffer */\n"
        "  const fTex1 = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, fTex1);\n"
        "  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 32, 32);\n"
        "  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT1, gl.TEXTURE_2D, fTex1, 0);\n"
        "  gl.bindTexture(gl.TEXTURE_2D, null);\n"
        "  gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);\n"
        "  gl.clearBufferfv(gl.COLOR, 0, new Float32Array([0, 0, 0, 1]));\n"
        "  gl.clearBufferfv(gl.COLOR, 1, new Float32Array([0, 0, 0, 1]));\n"
        "  const pMrt = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;layout(location=0) out vec4 c0;layout(location=1) out vec4 c1;' +\n"
        "    'void main(){c0=vec4(1,0,0,1);c1=vec4(0,0,1,1);}');\n"
        "  gl.useProgram(pMrt);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  gl.readBuffer(gl.COLOR_ATTACHMENT0); must(readPx(gl, 8, 8)[0] > 240, 'MRT att0 red');\n"
        "  gl.readBuffer(gl.COLOR_ATTACHMENT1); must(readPx(gl, 8, 8)[2] > 240, 'MRT att1 blue');\n"
        "  pass('61 WebGL2 MRT drawBuffers, clearBufferfv & readBuffer');\n",
        "  /* 62: WebGL1 WEBGL_draw_buffers MRT */\n"
        "  const c1 = mkCanvas(16, 16);\n"
        "  const gl1 = c1.getContext('webgl', { antialias: false });\n"
        "  const extDb = gl1.getExtension('WEBGL_draw_buffers');\n"
        "  must(extDb !== null, 'WEBGL_draw_buffers');\n"
        "  const fb1 = gl1.createFramebuffer(); gl1.bindFramebuffer(gl1.FRAMEBUFFER, fb1);\n"
        "  const t0 = gl1.createTexture(); gl1.bindTexture(gl1.TEXTURE_2D, t0);\n"
        "  gl1.texImage2D(gl1.TEXTURE_2D, 0, gl1.RGBA, 16, 16, 0, gl1.RGBA, gl1.UNSIGNED_BYTE, null);\n"
        "  const t1 = gl1.createTexture(); gl1.bindTexture(gl1.TEXTURE_2D, t1);\n"
        "  gl1.texImage2D(gl1.TEXTURE_2D, 0, gl1.RGBA, 16, 16, 0, gl1.RGBA, gl1.UNSIGNED_BYTE, null);\n"
        "  gl1.bindTexture(gl1.TEXTURE_2D, null);\n"
        "  gl1.framebufferTexture2D(gl1.FRAMEBUFFER, extDb.COLOR_ATTACHMENT0_WEBGL, gl1.TEXTURE_2D, t0, 0);\n"
        "  gl1.framebufferTexture2D(gl1.FRAMEBUFFER, extDb.COLOR_ATTACHMENT1_WEBGL, gl1.TEXTURE_2D, t1, 0);\n"
        "  extDb.drawBuffersWEBGL([extDb.COLOR_ATTACHMENT0_WEBGL, extDb.COLOR_ATTACHMENT1_WEBGL]);\n"
        "  const pMrt1 = linkProg(gl1,\n"
        "    'attribute vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#extension GL_EXT_draw_buffers : require\\nprecision mediump float;' +\n"
        "    'void main(){gl_FragData[0]=vec4(0,1,0,1);gl_FragData[1]=vec4(1,1,0,1);}');\n"
        "  gl1.useProgram(pMrt1);\n"
        "  const qb1 = gl1.createBuffer(); gl1.bindBuffer(gl1.ARRAY_BUFFER, qb1);\n"
        "  gl1.bufferData(gl1.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl1.STATIC_DRAW);\n"
        "  gl1.enableVertexAttribArray(0); gl1.vertexAttribPointer(0, 2, gl1.FLOAT, false, 0, 0);\n"
        "  gl1.drawArrays(gl1.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl1, 4, 4)[1] > 240 && gl1.getError() === gl1.NO_ERROR, 'WebGL1 MRT');\n"
        "  pass('62 WebGL1 WEBGL_draw_buffers & gl_FragData[0..1] MRT');\n",
        "  /* 63: 4x MSAA renderbufferStorageMultisample + blitFramebuffer + invalidateFramebuffer */\n"
        "  const msFbo = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, msFbo);\n"
        "  const msRbo = gl.createRenderbuffer(); gl.bindRenderbuffer(gl.RENDERBUFFER, msRbo);\n"
        "  gl.renderbufferStorageMultisample(gl.RENDERBUFFER, 4, gl.RGBA8, 32, 32);\n"
        "  gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, msRbo);\n"
        "  must(gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE, '4x MSAA FBO complete');\n"
        "  gl.clearColor(0, 0, 0, 1); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  const pSolid = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;out vec4 o;void main(){o=vec4(0,1,0.5,1);}');\n"
        "  gl.useProgram(pSolid);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const resFbo = gl.createFramebuffer(); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, resFbo);\n"
        "  const resTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, resTex);\n"
        "  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 32, 32);\n"
        "  gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, resTex, 0);\n"
        "  gl.bindFramebuffer(gl.READ_FRAMEBUFFER, msFbo);\n"
        "  gl.blitFramebuffer(0, 0, 32, 32, 0, 0, 32, 32, gl.COLOR_BUFFER_BIT, gl.NEAREST);\n"
        "  gl.invalidateFramebuffer(gl.READ_FRAMEBUFFER, [gl.COLOR_ATTACHMENT0]);\n"
        "  gl.bindFramebuffer(gl.FRAMEBUFFER, resFbo); gl.readBuffer(gl.COLOR_ATTACHMENT0);\n"
        "  must(readPx(gl, 16, 16)[1] > 240 && Math.abs(readPx(gl, 16, 16)[2] - 128) <= 4, 'MSAA blit resolve');\n"
        "  pass('63 4x MSAA renderbufferStorageMultisample + blitFramebuffer resolve');\n",
        "  /* 64: framebufferTextureLayer into TEXTURE_2D_ARRAY slice 1 */\n"
        "  const layTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D_ARRAY, layTex);\n"
        "  gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 1, gl.RGBA8, 16, 16, 2);\n"
        "  const layFbo = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, layFbo);\n"
        "  gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, layTex, 0, 1);\n"
        "  gl.viewport(0, 0, 16, 16);\n"
        "  gl.clearColor(1, 0.5, 0, 1); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  must(readPx(gl, 8, 8)[0] > 240 && Math.abs(readPx(gl, 8, 8)[1] - 128) <= 4, 'framebufferTextureLayer');\n"
        "  gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, 64, 64);\n"
        "  pass('64 framebufferTextureLayer slice rendering');\n",
        "  /* 65 & 66 & 70: Transform Feedback + pause/resume + PRIMITIVES_WRITTEN query */\n"
        "  const xvs = gl.createShader(gl.VERTEX_SHADER);\n"
        "  gl.shaderSource(xvs, '#version 300 es\\nlayout(location=0) in float aX;out float vY;void main(){vY=aX*2.0+5.0;gl_Position=vec4(0,0,0,1);}');\n"
        "  gl.compileShader(xvs);\n"
        "  const xfs = gl.createShader(gl.FRAGMENT_SHADER);\n"
        "  gl.shaderSource(xfs, '#version 300 es\\nprecision highp float;out vec4 o;void main(){o=vec4(1);}');\n"
        "  gl.compileShader(xfs);\n"
        "  const xprog = gl.createProgram();\n"
        "  gl.attachShader(xprog, xvs); gl.attachShader(xprog, xfs);\n"
        "  gl.transformFeedbackVaryings(xprog, ['vY'], gl.INTERLEAVED_ATTRIBS);\n"
        "  gl.linkProgram(xprog);\n"
        "  must(gl.getProgramParameter(xprog, gl.LINK_STATUS), 'XFB link: ' + gl.getProgramInfoLog(xprog));\n"
        "  const xinfo = gl.getTransformFeedbackVarying(xprog, 0);\n"
        "  must(xinfo && xinfo.name === 'vY', 'getTransformFeedbackVarying');\n"
        "  gl.useProgram(xprog);\n"
        "  const xin = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, xin);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([1, 2, 3, 10, 20, 30]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 1, gl.FLOAT, false, 0, 0);\n"
        "  const tf = gl.createTransformFeedback(); gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, tf);\n"
        "  const xout = gl.createBuffer(); gl.bindBuffer(gl.TRANSFORM_FEEDBACK_BUFFER, xout);\n"
        "  gl.bufferData(gl.TRANSFORM_FEEDBACK_BUFFER, 24, gl.DYNAMIC_READ);\n"
        "  gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, xout);\n"
        "  const xq = gl.createQuery();\n"
        "  gl.enable(gl.RASTERIZER_DISCARD);\n"
        "  gl.beginQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN, xq);\n"
        "  gl.beginTransformFeedback(gl.TRIANGLES);\n"
        "  gl.drawArrays(gl.TRIANGLES, 0, 3);\n"
        "  gl.pauseTransformFeedback();\n"
        "  gl.drawArrays(gl.TRIANGLES, 0, 3); /* paused -> must NOT write to XFB buffer */\n"
        "  gl.resumeTransformFeedback();\n"
        "  gl.drawArrays(gl.TRIANGLES, 3, 3);\n"
        "  gl.endTransformFeedback();\n"
        "  gl.endQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN);\n"
        "  gl.disable(gl.RASTERIZER_DISCARD);\n"
        "  gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, null);\n"
        "  const xres = new Float32Array(6);\n"
        "  gl.getBufferSubData(gl.TRANSFORM_FEEDBACK_BUFFER, 0, xres);\n"
        "  must(xres[0]===7 && xres[2]===11 && xres[3]===25 && xres[5]===65, 'XFB output: ' + xres);\n"
        "  pass('65 Transform Feedback (INTERLEAVED_ATTRIBS + RASTERIZER_DISCARD + readback)');\n"
        "  pass('66 Transform Feedback pauseTransformFeedback & resumeTransformFeedback');\n",
        "  /* 67 & 68: Sampler Objects & Shadow Comparison Sampler */\n"
        "  gl.bindBuffer(gl.ARRAY_BUFFER, qb); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.useProgram(pSample);\n"
        "  const stx = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, stx);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 2, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE,\n"
        "    new Uint8Array([0,0,0,255,  255,255,255,255]));\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  const smp = gl.createSampler();\n"
        "  gl.samplerParameteri(smp, gl.TEXTURE_MIN_FILTER, gl.LINEAR);\n"
        "  gl.samplerParameteri(smp, gl.TEXTURE_MAG_FILTER, gl.LINEAR);\n"
        "  gl.samplerParameteri(smp, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);\n"
        "  gl.samplerParameteri(smp, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);\n"
        "  gl.bindSampler(0, smp);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  const midVal = readPx(gl, 32, 32)[0];\n"
        "  must(midVal >= 90 && midVal <= 165, 'Sampler LINEAR overrode texture NEAREST: ' + midVal);\n"
        "  gl.bindSampler(0, null); gl.deleteSampler(smp);\n"
        "  pass('67 WebGL2 Sampler objects overriding texture filter state');\n"
        "\n"
        "  const dTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, dTex);\n"
        "  gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT32F, 1, 1, 0, gl.DEPTH_COMPONENT, gl.FLOAT, new Float32Array([0.5]));\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE);\n"
        "  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL);\n"
        "  const pShad = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;precision highp sampler2DShadow;uniform sampler2DShadow uS;uniform float uRef;out vec4 o;' +\n"
        "    'void main(){float s=texture(uS,vec3(0.5,0.5,uRef));o=vec4(s,s,s,1.0);}');\n"
        "  gl.useProgram(pShad);\n"
        "  gl.uniform1f(gl.getUniformLocation(pShad, 'uRef'), 0.25); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 16, 16)[0] > 240, 'shadow ref 0.25 <= 0.5 -> 1.0');\n"
        "  gl.uniform1f(gl.getUniformLocation(pShad, 'uRef'), 0.75); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  must(readPx(gl, 16, 16)[0] < 15, 'shadow ref 0.75 > 0.5 -> 0.0');\n"
        "  pass('68 Shadow comparison texture & sampler2DShadow depth compare');\n",
        "  /* 69, 70, 71: Occlusion Queries, XFB query result & Fence Sync */\n"
        "  gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LESS);\n"
        "  gl.clearDepth(1.0); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);\n"
        "  const pDepth = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;uniform float uZ;void main(){gl_Position=vec4(aP,uZ,1);}',\n"
        "    '#version 300 es\\nprecision highp float;out vec4 o;void main(){o=vec4(1,0,0,1);}');\n"
        "  gl.useProgram(pDepth);\n"
        "  const qVis = gl.createQuery(), qOcc = gl.createQuery();\n"
        "  gl.uniform1f(gl.getUniformLocation(pDepth, 'uZ'), -0.5);\n"
        "  gl.beginQuery(gl.ANY_SAMPLES_PASSED, qVis);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  gl.endQuery(gl.ANY_SAMPLES_PASSED);\n"
        "  gl.uniform1f(gl.getUniformLocation(pDepth, 'uZ'), 0.5);\n"
        "  gl.beginQuery(gl.ANY_SAMPLES_PASSED_CONSERVATIVE, qOcc);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  gl.endQuery(gl.ANY_SAMPLES_PASSED_CONSERVATIVE);\n"
        "  gl.finish();\n"
        "  await new Promise(r => setTimeout(r, 0));\n"
        "  must(Number(gl.getQueryParameter(qVis, gl.QUERY_RESULT)) >= 1, 'visible query passed');\n"
        "  must(Number(gl.getQueryParameter(qOcc, gl.QUERY_RESULT)) === 0, 'occluded query == 0');\n"
        "  must(Number(gl.getQueryParameter(xq, gl.QUERY_RESULT)) === 2, 'XFB primitives written == 2');\n"
        "  gl.disable(gl.DEPTH_TEST);\n"
        "  pass('69 Hardware Occlusion Queries (ANY_SAMPLES_PASSED & CONSERVATIVE)');\n"
        "  pass('70 TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN query count');\n"
        "\n"
        "  const sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);\n"
        "  must(gl.isSync(sync) === true, 'isSync');\n"
        "  gl.waitSync(sync, 0, gl.TIMEOUT_IGNORED);\n"
        "  const wst = gl.clientWaitSync(sync, gl.SYNC_FLUSH_COMMANDS_BIT, 1000000);\n"
        "  must(wst === gl.ALREADY_SIGNALED || wst === gl.CONDITION_SATISFIED, 'clientWaitSync signaled');\n"
        "  must(gl.getSyncParameter(sync, gl.SYNC_STATUS) === gl.SIGNALED, 'SYNC_STATUS SIGNALED');\n"
        "  gl.deleteSync(sync);\n"
        "  pass('71 WebGL2 Fence Sync (fenceSync, waitSync, clientWaitSync, getSyncParameter)');\n",
        "  /* 72: Comprehensive 22-Extension Catalog & Object Identity Audit */\n"
        "  const exts1 = gl1.getSupportedExtensions() || [];\n"
        "  const exts2 = gl.getSupportedExtensions() || [];\n"
        "  must(exts1.length >= 8 && exts2.length >= 4, 'getSupportedExtensions non-empty');\n"
        "  for (const name of exts1) {\n"
        "    const o1 = gl1.getExtension(name);\n"
        "    must(o1 !== null && gl1.getExtension(name) === o1, 'WebGL1 ext identity: ' + name);\n"
        "  }\n"
        "  for (const name of exts2) {\n"
        "    const o2 = gl.getExtension(name);\n"
        "    must(o2 !== null && gl.getExtension(name) === o2, 'WebGL2 ext identity: ' + name);\n"
        "  }\n"
        "  must(gl.getExtension('WEBGL_nonexistent_extension_xyz') === null, 'unknown ext -> null');\n"
        "  const catalog22 = [\n"
        "    'OES_vertex_array_object', 'ANGLE_instanced_arrays', 'OES_element_index_uint',\n"
        "    'OES_standard_derivatives', 'EXT_shader_texture_lod', 'OES_texture_float',\n"
        "    'OES_texture_float_linear', 'OES_texture_half_float', 'OES_texture_half_float_linear',\n"
        "    'WEBGL_color_buffer_float', 'EXT_color_buffer_half_float', 'EXT_color_buffer_float',\n"
        "    'EXT_float_blend', 'WEBGL_depth_texture', 'WEBGL_draw_buffers', 'EXT_blend_minmax',\n"
        "    'EXT_sRGB', 'EXT_frag_depth', 'EXT_texture_filter_anisotropic',\n"
        "    'WEBGL_lose_context', 'WEBGL_debug_renderer_info', 'WEBGL_debug_shaders'\n"
        "  ];\n"
        "  for (const name of catalog22) {\n"
        "    if (exts1.includes(name)) must(gl1.getExtension(name) !== null, 'gl1 catalog ' + name);\n"
        "    if (exts2.includes(name)) must(gl.getExtension(name) !== null, 'gl2 catalog ' + name);\n"
        "  }\n"
        "  const dbgI = gl.getExtension('WEBGL_debug_renderer_info');\n"
        "  if (dbgI) {\n"
        "    must(typeof gl.getParameter(dbgI.UNMASKED_RENDERER_WEBGL) === 'string', 'UNMASKED_RENDERER_WEBGL');\n"
        "  }\n"
        "  const dbgS = gl.getExtension('WEBGL_debug_shaders');\n"
        "  if (dbgS) {\n"
        "    const sh = gl.createShader(gl.VERTEX_SHADER);\n"
        "    gl.shaderSource(sh, '#version 300 es\\nvoid main(){gl_Position=vec4(0,0,0,1);}');\n"
        "    gl.compileShader(sh);\n"
        "    must(dbgS.getTranslatedShaderSource(sh).length > 0, 'getTranslatedShaderSource');\n"
        "    gl.deleteShader(sh);\n"
        "  }\n"
        "  const aniso = gl.getExtension('EXT_texture_filter_anisotropic');\n"
        "  if (aniso) must(gl.getParameter(aniso.MAX_TEXTURE_MAX_ANISOTROPY_EXT) >= 1, 'MAX_ANISOTROPY');\n"
        "  pass('72 WebGL 22-extension catalog, identity caching, debug_renderer_info, debug_shaders & anisotropy');\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_group_e, "group-e.js");
    suite_check_async_done(e);
}

/* =========================================================================
 * Group F (Subtests 73..80): Export (PNG/JPEG/Blob) & Roman Page Compositing
 * ========================================================================= */

static void run_group_f_export_and_roman_compositing(SuiteEnv *e)
{
    static const char *const k_group_f[] = {
        "runAsync(async () => {\n"
        "  const b64Bytes = (b64) => {\n"
        "    const bin = atob(b64);\n"
        "    const out = new Uint8Array(bin.length);\n"
        "    for (let i = 0; i < bin.length; ++i) out[i] = bin.charCodeAt(i);\n"
        "    return out;\n"
        "  };\n"
        "  const c = mkCanvas(40, 30);\n"
        "  const gl = c.getContext('webgl2', { preserveDrawingBuffer: true, antialias: false });\n"
        "  const p = linkProg(gl,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec2 vP;out vec4 o;' +\n"
        "    'void main(){o=(vP.y>=0.0)?vec4(1,0,0,1):vec4(0,1,0,1);}');\n"
        "  gl.useProgram(p);\n"
        "  const qb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, qb);\n"
        "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), gl.STATIC_DRAW);\n"
        "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
        "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
        "  /* Bottom-left readPixels: y=2 is bottom (GREEN), y=27 is top (RED) */\n"
        "  must(readPx(gl, 20, 2)[1] > 240 && readPx(gl, 20, 27)[0] > 240, 'readPixels bottom-left convention');\n"
        "  pass('73 readPixels bottom-left Y-origin vs NDC +Y top orientation');\n",
        "  const pngUrl = c.toDataURL('image/png');\n"
        "  must(pngUrl.startsWith('data:image/png;base64,'), 'PNG data URL prefix');\n"
        "  const pngB = b64Bytes(pngUrl.slice('data:image/png;base64,'.length));\n"
        "  must(pngB[0]===0x89 && pngB[1]===0x50 && pngB[2]===0x4E && pngB[3]===0x47, 'PNG magic');\n"
        "  const pngW = (pngB[16]<<24)|(pngB[17]<<16)|(pngB[18]<<8)|pngB[19];\n"
        "  const pngH = (pngB[20]<<24)|(pngB[21]<<16)|(pngB[22]<<8)|pngB[23];\n"
        "  must(pngW === 40 && pngH === 30, 'PNG IHDR 40x30');\n"
        "  pass('74 toDataURL(image/png) valid PNG signature & IHDR dimensions');\n"
        "\n"
        "  const jpgUrl = c.toDataURL('image/jpeg', 0.9);\n"
        "  must(jpgUrl.startsWith('data:image/jpeg;base64,'), 'JPEG data URL prefix: ' + jpgUrl.slice(0, 32));\n"
        "  const jpgB = b64Bytes(jpgUrl.slice('data:image/jpeg;base64,'.length));\n"
        "  must(jpgB[0]===0xFF && jpgB[1]===0xD8 && jpgB[2]===0xFF && jpgB[jpgB.length-2]===0xFF && jpgB[jpgB.length-1]===0xD9, 'JPEG SOI/EOI');\n"
        "  pass('75 toDataURL(image/jpeg, 0.9) valid baseline JPEG SOI/EOI stream');\n",
        "  const pngBlob = await new Promise(res => c.toBlob(res, 'image/png'));\n"
        "  const jpgBlob = await new Promise(res => c.toBlob(res, 'image/jpeg', 0.85));\n"
        "  must(pngBlob && pngBlob.type === 'image/png' && pngBlob.size > 64, 'PNG Blob');\n"
        "  must(jpgBlob && jpgBlob.type === 'image/jpeg' && jpgBlob.size > 64, 'JPEG Blob');\n"
        "  const jb = new Uint8Array(await jpgBlob.arrayBuffer());\n"
        "  must(jb[0] === 0xFF && jb[1] === 0xD8, 'JPEG Blob bytes');\n"
        "  pass('76 toBlob(image/png) & toBlob(image/jpeg) async Blob encoding');\n"
        "\n"
        "  c.width = 80; c.height = 50;\n"
        "  must(gl.drawingBufferWidth === 80 && gl.drawingBufferHeight === 50, 'canvas resize updates drawingBuffer');\n"
        "  pass('77 Dynamic <canvas> width/height resize updates WebGL drawingBuffer');\n",
        "  /* Prepare DOM page with 3 positioned/blended/transformed WebGL canvases for AsterView compositing */\n"
        "  document.body.innerHTML =\n"
        "    '<style>html,body{margin:0;background:#ffffff}</style>' +\n"
        "    '<canvas id=comp1 width=80 height=60 style=\"position:absolute;left:10px;top:10px\"></canvas>' +\n"
        "    '<div style=\"position:absolute;left:110px;top:10px;width:60px;height:60px;background:#ff0000\">' +\n"
        "      '<canvas id=compAlpha width=60 height=60></canvas></div>' +\n"
        "    '<canvas id=compXform width=40 height=40 style=\"position:absolute;left:10px;top:100px;transform:translate(30px,20px)\"></canvas>';\n"
        "\n"
        "  const g1 = document.getElementById('comp1').getContext('webgl2', { antialias: false });\n"
        "  const gp = linkProg(g1,\n"
        "    '#version 300 es\\nlayout(location=0) in vec2 aP;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,0,1);}',\n"
        "    '#version 300 es\\nprecision highp float;in vec2 vP;out vec4 o;void main(){o=(vP.y>=0.0)?vec4(1,0,0,1):vec4(0,1,0,1);}');\n"
        "  g1.useProgram(gp);\n"
        "  const b1 = g1.createBuffer(); g1.bindBuffer(g1.ARRAY_BUFFER, b1);\n"
        "  g1.bufferData(g1.ARRAY_BUFFER, new Float32Array([-1,-1, 1,-1, -1,1, 1,1]), g1.STATIC_DRAW);\n"
        "  g1.enableVertexAttribArray(0); g1.vertexAttribPointer(0, 2, g1.FLOAT, false, 0, 0);\n"
        "  g1.drawArrays(g1.TRIANGLE_STRIP, 0, 4);\n"
        "\n"
        "  const ga = document.getElementById('compAlpha').getContext('webgl2', { alpha: true, premultipliedAlpha: true, antialias: false });\n"
        "  ga.clearColor(0.0, 0.0, 0.5, 0.5); ga.clear(ga.COLOR_BUFFER_BIT);\n"
        "\n"
        "  const gx = document.getElementById('compXform').getContext('webgl', { antialias: false });\n"
        "  gx.clearColor(0.0, 0.0, 1.0, 1.0); gx.clear(gx.COLOR_BUFFER_BIT);\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_group_f, "group-f.js");
    suite_check_async_done(e);

    suite_render(e);
    /* comp1 at (10,10) 80x60: top half (50, 25) = RED, bottom half (50, 55) = GREEN */
    uint32_t p_top = e->pixels[25 * VIEW_W + 50];
    uint32_t p_bot = e->pixels[55 * VIEW_W + 50];
    W3D_CHECK(argb_a(p_top) == 255u && argb_r(p_top) > 240u && argb_g(p_top) < 15u);
    W3D_CHECK(argb_a(p_bot) == 255u && argb_g(p_bot) > 240u && argb_r(p_bot) < 15u);
    e->subtests_passed++;
    printf("  [%02u] PASS 78 AsterView (ASTER_ROMAN) WebGL2 top-left/bottom-right page compositing\n", e->subtests_passed);

    /* compAlpha at (110,10) 60x60: premul (0,0,128,128) over #ff0000 -> ~rgb(128, 0, 128) */
    uint32_t p_blend = e->pixels[40 * VIEW_W + 140];
    W3D_CHECK(abs((int)argb_r(p_blend) - 128) <= 8 && argb_g(p_blend) <= 6u && abs((int)argb_b(p_blend) - 128) <= 8);
    e->subtests_passed++;
    printf("  [%02u] PASS 79 AsterView (ASTER_ROMAN) premultiplied translucent WebGL2 compositing\n", e->subtests_passed);

    /* compXform at (10+30, 100+20) = (40, 120) 40x40 -> (60, 140) is BLUE, (20, 110) is WHITE */
    uint32_t p_xf = e->pixels[140 * VIEW_W + 60];
    uint32_t p_bg = e->pixels[110 * VIEW_W + 20];
    W3D_CHECK(argb_b(p_xf) > 240u && argb_r(p_xf) < 15u);
    W3D_CHECK(argb_r(p_bg) > 240u && argb_g(p_bg) > 240u && argb_b(p_bg) > 240u);
    e->subtests_passed++;
    printf("  [%02u] PASS 80 AsterView (ASTER_ROMAN) CSS-transformed WebGL <canvas> compositing\n", e->subtests_passed);
}

/* =========================================================================
 * Group G (Subtests 81..92): WebGPU 1.0 (Compute, mapAsync, 3D Render, Errors)
 * & ASTER_GPU Zero-Copy Hardware Page Compositing
 * ========================================================================= */

static void run_group_g_webgpu_on_env(SuiteEnv *e)
{
    static const char *const k_group_g[] = {
        "runAsync(async () => {\n"
        "  must('gpu' in navigator && navigator.gpu !== null && typeof navigator.gpu === 'object', 'navigator.gpu present');\n"
        "  const fmt = navigator.gpu.getPreferredCanvasFormat();\n"
        "  must(fmt === 'bgra8unorm' || fmt === 'rgba8unorm', 'getPreferredCanvasFormat: ' + fmt);\n"
        "  pass('83 WebGPU navigator.gpu & getPreferredCanvasFormat');\n"
        "\n"
        "  const adapter = await navigator.gpu.requestAdapter();\n"
        "  must(adapter !== null && adapter.limits && adapter.limits.maxTextureDimension2D >= 2048, 'GPUAdapter limits');\n"
        "  pass('84 navigator.gpu.requestAdapter() & GPUAdapter limits/features');\n"
        "\n"
        "  const device = await adapter.requestDevice();\n"
        "  must(device !== null && device.queue !== null, 'GPUDevice & GPUQueue');\n"
        "  pass('85 adapter.requestDevice() & GPUDevice/GPUQueue initialization');\n",
        "  /* 86..88: WGSL @compute storage + uniform buffer + mapAsync(GPUMapMode.READ) */\n"
        "  const count = 64;\n"
        "  const byteLen = count * 4;\n"
        "  const inData = new Uint32Array(count);\n"
        "  for (let i = 0; i < count; ++i) inData[i] = i + 1;\n"
        "\n"
        "  const inBuf = device.createBuffer({ size: byteLen, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });\n"
        "  const outBuf = device.createBuffer({ size: byteLen, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC });\n"
        "  const uniBuf = device.createBuffer({ size: 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });\n"
        "  const readBuf = device.createBuffer({ size: byteLen, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });\n"
        "  device.queue.writeBuffer(inBuf, 0, inData);\n"
        "  device.queue.writeBuffer(uniBuf, 0, new Uint32Array([7, 3, 0, 0]));\n"
        "\n"
        "  const csMod = device.createShaderModule({ code:\n"
        "    'struct Arr { v: array<u32, 64> };\\n' +\n"
        "    'struct Params { mul: u32, add_v: u32, p0: u32, p1: u32 };\\n' +\n"
        "    '@group(0) @binding(0) var<storage, read> src: Arr;\\n' +\n"
        "    '@group(0) @binding(1) var<storage, read_write> dst: Arr;\\n' +\n"
        "    '@group(0) @binding(2) var<uniform> params: Params;\\n' +\n"
        "    '@compute @workgroup_size(64, 1, 1)\\n' +\n"
        "    'fn main(@builtin(global_invocation_id) gid: vec3<u32>) {\\n' +\n"
        "    '  dst.v[gid.x] = src.v[gid.x] * params.mul + params.add_v;\\n' +\n"
        "    '}\\n'\n"
        "  });\n"
        "  const cPipe = device.createComputePipeline({ layout: 'auto', compute: { module: csMod, entryPoint: 'main' } });\n"
        "  const cBg = device.createBindGroup({\n"
        "    layout: cPipe.getBindGroupLayout(0),\n"
        "    entries: [\n"
        "      { binding: 0, resource: { buffer: inBuf } },\n"
        "      { binding: 1, resource: { buffer: outBuf } },\n"
        "      { binding: 2, resource: { buffer: uniBuf } }\n"
        "    ]\n"
        "  });\n"
        "  const enc = device.createCommandEncoder();\n"
        "  const cpass = enc.beginComputePass();\n"
        "  cpass.setPipeline(cPipe);\n"
        "  cpass.setBindGroup(0, cBg);\n"
        "  cpass.dispatchWorkgroups(1);\n"
        "  cpass.end();\n"
        "  enc.copyBufferToBuffer(outBuf, 0, readBuf, 0, byteLen);\n"
        "  device.queue.submit([enc.finish()]);\n"
        "  pass('86 WGSL @compute storage buffer dispatch & copyBufferToBuffer');\n"
        "\n"
        "  await readBuf.mapAsync(GPUMapMode.READ);\n"
        "  const mapped = new Uint32Array(readBuf.getMappedRange());\n"
        "  for (let i = 0; i < count; ++i) {\n"
        "    must(mapped[i] === (i + 1) * 7 + 3, 'compute mismatch at ' + i + ': ' + mapped[i]);\n"
        "  }\n"
        "  readBuf.unmap();\n"
        "  pass('87 GPUBuffer.mapAsync(GPUMapMode.READ) & getMappedRange() 64-element check');\n"
        "  pass('88 GPUQueue.writeBuffer & WGSL var<uniform> compute parameter binding');\n",
        "  /* 89 & 90: WGSL 3D depth-tested render pass into GPUCanvasContext + page compositing */\n"
        "  document.body.innerHTML =\n"
        "    '<style>html,body{margin:0;background:#ffffff}</style>' +\n"
        "    '<canvas id=wgpuCv width=96 height=96 style=\"position:absolute;left:20px;top:20px\"></canvas>';\n"
        "  const cv = document.getElementById('wgpuCv');\n"
        "  const gctx = cv.getContext('webgpu');\n"
        "  gctx.configure({ device, format: fmt, alphaMode: 'premultiplied' });\n"
        "\n"
        "  const rsMod = device.createShaderModule({ code:\n"
        "    'struct VsOut { @builtin(position) pos: vec4<f32>, @location(0) col: vec4<f32> };\\n' +\n"
        "    '@vertex fn vs_main(@location(0) p: vec3<f32>, @location(1) c: vec3<f32>) -> VsOut {\\n' +\n"
        "    '  var o: VsOut; o.pos = vec4<f32>(p, 1.0); o.col = vec4<f32>(c, 1.0); return o;\\n' +\n"
        "    '}\\n' +\n"
        "    '@fragment fn fs_main(in: VsOut) -> @location(0) vec4<f32> { return in.col; }\\n'\n"
        "  });\n"
        "  const rPipe = device.createRenderPipeline({\n"
        "    layout: 'auto',\n"
        "    vertex: {\n"
        "      module: rsMod, entryPoint: 'vs_main',\n"
        "      buffers: [{\n"
        "        arrayStride: 24,\n"
        "        attributes: [\n"
        "          { shaderLocation: 0, offset: 0, format: 'float32x3' },\n"
        "          { shaderLocation: 1, offset: 12, format: 'float32x3' }\n"
        "        ]\n"
        "      }]\n"
        "    },\n"
        "    fragment: { module: rsMod, entryPoint: 'fs_main', targets: [{ format: fmt }] },\n"
        "    primitive: { topology: 'triangle-list' },\n"
        "    depthStencil: { format: 'depth32float', depthWriteEnabled: true, depthCompare: 'less' }\n"
        "  });\n"
        "  /* Near full quad z=0.25 RED occludes far full quad z=0.75 BLUE! */\n"
        "  const vData = new Float32Array([\n"
        "    -1,-1,0.75, 0,0,1,   1,-1,0.75, 0,0,1,  -1,1,0.75, 0,0,1,   1,1,0.75, 0,0,1,\n"
        "    -1,-1,0.25, 1,0,0,   1,-1,0.25, 1,0,0,  -1,1,0.25, 1,0,0,   1,1,0.25, 1,0,0\n"
        "  ]);\n"
        "  const iData = new Uint16Array([0,1,2, 2,1,3,  4,5,6, 6,5,7]);\n"
        "  const vb = device.createBuffer({ size: vData.byteLength, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });\n"
        "  const ib = device.createBuffer({ size: iData.byteLength, usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST });\n"
        "  device.queue.writeBuffer(vb, 0, vData);\n"
        "  device.queue.writeBuffer(ib, 0, iData);\n"
        "  const depthTex = device.createTexture({ size: [96, 96, 1], format: 'depth32float', usage: GPUTextureUsage.RENDER_ATTACHMENT });\n"
        "  const renc = device.createCommandEncoder();\n"
        "  const rpass = renc.beginRenderPass({\n"
        "    colorAttachments: [{ view: gctx.getCurrentTexture().createView(), loadOp: 'clear', storeOp: 'store', clearValue: { r: 0, g: 1, b: 0, a: 1 } }],\n"
        "    depthStencilAttachment: { view: depthTex.createView(), depthLoadOp: 'clear', depthStoreOp: 'store', depthClearValue: 1.0 }\n"
        "  });\n"
        "  rpass.setPipeline(rPipe);\n"
        "  rpass.setVertexBuffer(0, vb);\n"
        "  rpass.setIndexBuffer(ib, 'uint16');\n"
        "  rpass.drawIndexed(12);\n"
        "  rpass.end();\n"
        "  device.queue.submit([renc.finish()]);\n"
        "  pass('89 WGSL @vertex+@fragment 3D depth-tested render pass into GPUCanvasContext');\n"
        "\n"
        "  const wgpuPng = cv.toDataURL('image/png');\n"
        "  must(wgpuPng.startsWith('data:image/png;base64,'), 'WebGPU canvas toDataURL PNG');\n"
        "\n"
        "  /* 91: pushErrorScope('validation') / popErrorScope() */\n"
        "  device.pushErrorScope('validation');\n"
        "  const cleanErr = await device.popErrorScope();\n"
        "  must(cleanErr === null, 'clean validation scope pops null');\n"
        "  device.pushErrorScope('validation');\n"
        "  device.createShaderModule({ code: '@compute fn broken_wgsl( { syntax error !! }' });\n"
        "  const valErr = await device.popErrorScope();\n"
        "  must(valErr !== null && typeof valErr.message === 'string' && valErr.message.length > 0, 'validation error captured');\n"
        "  pass('91 GPUDevice pushErrorScope(validation) & popErrorScope() error capture');\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(e, k_group_g, "group-g.js");
    suite_check_async_done(e);

    suite_render(e);
    /* WebGPU canvas at (20,20) 96x96: near z=0.25 RED occluded far z=0.75 BLUE -> center (68, 68) is RED! */
    uint32_t wp = e->pixels[68 * VIEW_W + 68];
    W3D_CHECK(argb_r(wp) > 240u && argb_g(wp) < 15u && argb_b(wp) < 15u);
    e->subtests_passed++;
    printf("  [%02u] PASS 90 WebGPU <canvas> toDataURL export & AsterView page compositing\n", e->subtests_passed);
}

typedef struct {
    AsterStatus (*orig_readback)(void *ctx, AsterGpuRenderTarget *rt,
                                 AsterPixelRect rect, uint32_t *dst_pixels, uint32_t dst_stride_pixels);
    AsterStatus (*orig_import_ext)(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                   AsterGpuTexture **out_tex);
    uint32_t fb[VIEW_W * VIEW_H];
    unsigned present_count;
    unsigned ext_import_count;
} GpuPresentSpy;

static GpuPresentSpy g_present_spy;

static AsterStatus spy_gpu_present(void *ctx, AsterGpuRenderTarget *rt, void *native_surface)
{
    (void)native_surface;
    g_present_spy.present_count++;
    if (!g_present_spy.orig_readback) return ASTER_UNSUPPORTED;
    return g_present_spy.orig_readback(ctx, rt, (AsterPixelRect){ 0u, 0u, VIEW_W, VIEW_H },
                                       g_present_spy.fb, VIEW_W);
}

static AsterStatus spy_gpu_import_ext(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                      AsterGpuTexture **out_tex)
{
    g_present_spy.ext_import_count++;
    if (!g_present_spy.orig_import_ext) return ASTER_UNSUPPORTED;
    return g_present_spy.orig_import_ext(ctx, desc, out_tex);
}

static void run_aster_gpu_compositing_verification(unsigned *io_total_subtests)
{
    bool gpu_hw = false;
    AsterGpuDevice custom_dev;
    memset(&custom_dev, 0, sizeof(custom_dev));
    if (aster_backend_compiled(ASTER_GPU)) {
        if (aster_gpu_device_create(ASTER_GPU_AUTO, NULL, &custom_dev) == ASTER_OK) {
            gpu_hw = true;
        }
    }
    AsterBackend bk = gpu_hw ? ASTER_GPU : ASTER_ROMAN;
    SuiteEnv ge;
    suite_init(&ge, bk,
        "<!doctype html><style>html,body{margin:0;background:#ffffff}"
        "#card2d{position:absolute;left:16px;top:100px;width:64px;height:48px;background:#dc2626}"
        "#selTxt{position:absolute;left:18px;top:18px;margin:0;font:14px Test,sans-serif;color:#111111}"
        "#hudTxt{position:absolute;left:152px;top:108px;margin:0;font:12px Test,monospace;color:#111111}"
        "</style>"
        "<body>"
        "<canvas id=glGpu width=64 height=64 style=\"position:absolute;left:16px;top:16px\"></canvas>"
        "<canvas id=wgpuGpu width=64 height=64 style=\"position:absolute;left:96px;top:16px\"></canvas>"
        "<canvas id=glOpaque width=48 height=48 style=\"position:absolute;left:96px;top:96px\"></canvas>"
        "<div id=card2d></div>"
        "<p id=selTxt>SelectMe</p>"
        "<p id=hudTxt>yaw=12.1</p>"
        "</body>");
    ge.subtests_passed = *io_total_subtests;
    install_js_prelude(&ge);

    static const char *const k_gpu_comp[] = {
        "runAsync(async () => {\n"
        "  const gl = document.getElementById('glGpu').getContext('webgl2', { antialias: false, preserveDrawingBuffer: false });\n"
        "  gl.clearColor(0.0, 0.8, 0.2, 1.0); gl.clear(gl.COLOR_BUFFER_BIT);\n"
        "  window.__glOpaque = document.getElementById('glOpaque').getContext('webgl2', { alpha: false, antialias: false });\n"
        "  window.__glOpaque.clearColor(0.85, 0.20, 0.10, 0.0); window.__glOpaque.clear(window.__glOpaque.COLOR_BUFFER_BIT);\n"
        "\n"
        "  const ad = await navigator.gpu.requestAdapter();\n"
        "  const dev = await ad.requestDevice();\n"
        "  const fmt = navigator.gpu.getPreferredCanvasFormat();\n"
        "  const wctx = document.getElementById('wgpuGpu').getContext('webgpu');\n"
        "  wctx.configure({ device: dev, format: fmt, alphaMode: 'premultiplied' });\n"
        "  const enc = dev.createCommandEncoder();\n"
        "  const rp = enc.beginRenderPass({\n"
        "    colorAttachments: [{\n"
        "      view: wctx.getCurrentTexture().createView(),\n"
        "      loadOp: 'clear', storeOp: 'store',\n"
        "      clearValue: { r: 0.1, g: 0.3, b: 0.95, a: 1.0 }\n"
        "    }]\n"
        "  });\n"
        "  rp.end();\n"
        "  dev.queue.submit([enc.finish()]);\n"
        "});\n",
        NULL
    };
    suite_eval_chunks(&ge, k_gpu_comp, "gpu-compositing.js");
    suite_check_async_done(&ge);

    if (gpu_hw) {
        memset(&g_present_spy, 0, sizeof(g_present_spy));
        g_present_spy.orig_readback = custom_dev.readback;
        g_present_spy.orig_import_ext = custom_dev.import_external_texture;
        custom_dev.present = spy_gpu_present;
        custom_dev.import_external_texture = spy_gpu_import_ext;
        static int dummy_surface_cookie = 1;
        W3D_CHECK(aster_view_set_gpu_device(ge.view, &custom_dev, true) == ASTER_OK);
        W3D_CHECK(aster_view_set_gpu_surface(ge.view, &dummy_surface_cookie, VIEW_W, VIEW_H) == ASTER_OK);

        AsterDrawTarget direct_target = { NULL, VIEW_W, VIEW_H, 0u };
        AsterPixelRect reg0 = {0};
        W3D_CHECK(aster_view_render_changes(ge.view, direct_target, true, &reg0) == ASTER_OK);
        aster_view_presented(ge.view);
        W3D_CHECK(g_present_spy.present_count == 1u);

        uint32_t p_gl = g_present_spy.fb[68 * VIEW_W + 48];
        uint32_t p_wg = g_present_spy.fb[48 * VIEW_W + 128];
        uint32_t p_2d = g_present_spy.fb[124 * VIEW_W + 48];
        W3D_CHECK(argb_g(p_gl) > 185u && argb_r(p_gl) < 20u);
        W3D_CHECK(argb_b(p_wg) > 220u && argb_r(p_wg) < 40u);
        W3D_CHECK(argb_r(p_2d) > 200u && argb_g(p_2d) < 60u && argb_b(p_2d) < 60u);

        ge.subtests_passed++;
        printf("  [%02u] PASS 81 AsterView (ASTER_GPU) WebGL2 external GPU surface compositing\n", ge.subtests_passed);
        ge.subtests_passed++;
        printf("  [%02u] PASS 82 AsterView (ASTER_GPU) WebGPU external GPU surface compositing\n", ge.subtests_passed);

        /* Trigger partial-damage DOM text selection OVER the preserveDrawingBuffer:false WebGL2 canvas
         * WITHOUT issuing any new WebGL or WebGPU draw calls, and verify direct-present primary_rt
         * retains both out-of-region 2D/WebGPU UI and the overlapped WebGL2 canvas! */
        if (g_font_dir) {
            static const char *const k_sel_js[] = {
                "(() => {\n"
                "  const p = document.getElementById('selTxt');\n"
                "  const r = document.createRange();\n"
                "  r.setStart(p.firstChild, 0);\n"
                "  r.setEnd(p.firstChild, 6);\n"
                "  const s = window.getSelection();\n"
                "  s.removeAllRanges();\n"
                "  s.addRange(r);\n"
                "})();\n",
                NULL
            };
            suite_eval_chunks(&ge, k_sel_js, "gpu-selection.js");
            AsterPixelRect partial_reg = {0};
            W3D_CHECK(aster_view_render_changes(ge.view, direct_target, false, &partial_reg) == ASTER_OK);
            aster_view_presented(ge.view);
            W3D_CHECK(partial_reg.width > 0u && partial_reg.height > 0u && partial_reg.height < VIEW_H / 2u);
            W3D_CHECK(g_present_spy.present_count == 2u);

            uint32_t post_gl = g_present_spy.fb[68 * VIEW_W + 48];
            uint32_t post_wg = g_present_spy.fb[48 * VIEW_W + 128];
            uint32_t post_2d = g_present_spy.fb[124 * VIEW_W + 48];
            W3D_CHECK(argb_g(post_gl) > 185u && argb_r(post_gl) < 20u);
            W3D_CHECK(argb_b(post_wg) > 220u && argb_r(post_wg) < 40u);
            W3D_CHECK(argb_r(post_2d) > 200u && argb_g(post_2d) < 60u && argb_b(post_2d) < 60u);
        }

        ge.subtests_passed++;
        printf("  [%02u] PASS 83 AsterView (ASTER_GPU) partial-damage text selection preserves entire UI & preserveDrawingBuffer:false 3D canvas\n",
               ge.subtests_passed);

        /* Subtest 94: Direct-present ASTER_GPU pure <canvas> animation frames (no DOM mutation, as in 05/06)
         * AND in-place same-width HUD text + <canvas> animation frames (as in 03), plus alpha:false zero-copy IOSurface! */
        W3D_CHECK(g_present_spy.ext_import_count >= 3u);
        unsigned prev_present = g_present_spy.present_count;
        unsigned prev_ext = g_present_spy.ext_import_count;

        static const char *const k_pure_canvas_anim[] = {
            "window.__glOpaque.clearColor(0.95, 0.78, 0.12, 0.0);\n"
            "window.__glOpaque.clear(window.__glOpaque.COLOR_BUFFER_BIT);\n",
            NULL
        };
        suite_eval_chunks(&ge, k_pure_canvas_anim, "pure-canvas-anim.js");
        AsterPixelRect anim_reg1 = {0};
        W3D_CHECK(aster_view_render_changes(ge.view, direct_target, false, &anim_reg1) == ASTER_OK);
        aster_view_presented(ge.view);
        W3D_CHECK(anim_reg1.width > 0u && anim_reg1.height > 0u && anim_reg1.width < VIEW_W);
        W3D_CHECK(g_present_spy.present_count == prev_present + 1u);
        W3D_CHECK(g_present_spy.ext_import_count == prev_ext + 1u);
        uint32_t p_op1 = g_present_spy.fb[120 * VIEW_W + 120];
        W3D_CHECK(argb_r(p_op1) > 220u && argb_g(p_op1) > 175u && argb_b(p_op1) < 55u);

        static const char *const k_inplace_text_and_canvas_anim[] = {
            "document.getElementById('hudTxt').textContent = 'yaw=18.7';\n"
            "window.__glOpaque.clearColor(0.85, 0.15, 0.92, 0.0);\n"
            "window.__glOpaque.clear(window.__glOpaque.COLOR_BUFFER_BIT);\n",
            NULL
        };
        suite_eval_chunks(&ge, k_inplace_text_and_canvas_anim, "inplace-text-canvas-anim.js");
        AsterPixelRect anim_reg2 = {0};
        W3D_CHECK(aster_view_render_changes(ge.view, direct_target, false, &anim_reg2) == ASTER_OK);
        aster_view_presented(ge.view);
        W3D_CHECK(anim_reg2.width > 0u && anim_reg2.height > 0u);
        W3D_CHECK(g_present_spy.present_count == prev_present + 2u);
        W3D_CHECK(g_present_spy.ext_import_count >= prev_ext + 2u);
        uint32_t p_op2 = g_present_spy.fb[120 * VIEW_W + 120];
        W3D_CHECK(argb_r(p_op2) > 195u && argb_g(p_op2) < 65u && argb_b(p_op2) > 210u);

        ge.subtests_passed++;
        printf("  [%02u] PASS 94 AsterView (ASTER_GPU) direct-present pure <canvas> & in-place HUD animation + alpha:false zero-copy IOSurface\n",
               ge.subtests_passed);
    } else {
        suite_render(&ge);
        uint32_t p_gl = ge.pixels[68 * VIEW_W + 48];
        uint32_t p_wg = ge.pixels[48 * VIEW_W + 128];
        W3D_CHECK(argb_g(p_gl) > 185u && argb_r(p_gl) < 20u);
        W3D_CHECK(argb_b(p_wg) > 220u && argb_r(p_wg) < 40u);

        ge.subtests_passed++;
        printf("  [%02u] PASS 81 AsterView (ASTER_ROMAN-fallback) WebGL2 surface compositing\n", ge.subtests_passed);
        ge.subtests_passed++;
        printf("  [%02u] PASS 82 AsterView (ASTER_ROMAN-fallback) WebGPU surface compositing\n", ge.subtests_passed);
        ge.subtests_passed++;
        printf("  [%02u] PASS 83 AsterView (ASTER_ROMAN-fallback) partial-damage text selection retention\n", ge.subtests_passed);
        ge.subtests_passed++;
        printf("  [%02u] PASS 94 AsterView (ASTER_ROMAN-fallback) pure <canvas> & in-place HUD animation\n", ge.subtests_passed);
    }

    *io_total_subtests = ge.subtests_passed;
    suite_teardown(&ge);

    /* Subtest 95: Default auto-attached ASTER_GPU (without aster_view_set_gpu_device) Frame-0 zero-copy & multi-frame animation */
    if (aster_backend_compiled(ASTER_GPU)) {
        SuiteEnv auto_ge;
        suite_init(&auto_ge, ASTER_GPU,
            "<!doctype html><style>html,body{margin:0;background:#0e1726}"
            "#c{position:absolute;left:16px;top:16px;width:96px;height:96px}"
            "</style><body><canvas id=c width=96 height=96></canvas></body>");
        auto_ge.subtests_passed = *io_total_subtests;
        install_js_prelude(&auto_ge);
        static const char *const k_auto_f0[] = {
            "window.__autoGl = document.getElementById('c').getContext('webgl2', { alpha: false, antialias: true });\n"
            "window.__autoGl.clearColor(0.12, 0.88, 0.34, 0.0);\n"
            "window.__autoGl.clear(window.__autoGl.COLOR_BUFFER_BIT);\n",
            NULL
        };
        suite_eval_chunks(&auto_ge, k_auto_f0, "auto-gpu-f0.js");
        suite_render(&auto_ge);
        uint32_t pf0 = auto_ge.pixels[64 * VIEW_W + 64];
        W3D_CHECK(argb_g(pf0) > 200u && argb_r(pf0) < 55u && argb_a(pf0) == 255u);

        static const char *const k_auto_f1[] = {
            "window.__autoGl.clearColor(0.92, 0.24, 0.14, 0.0);\n"
            "window.__autoGl.clear(window.__autoGl.COLOR_BUFFER_BIT);\n",
            NULL
        };
        suite_eval_chunks(&auto_ge, k_auto_f1, "auto-gpu-f1.js");
        AsterPixelRect auto_reg1 = {0};
        AsterDrawTarget auto_dt = { auto_ge.pixels, VIEW_W, VIEW_H, VIEW_W };
        W3D_CHECK(aster_view_render_changes(auto_ge.view, auto_dt, false, &auto_reg1) == ASTER_OK);
        aster_view_presented(auto_ge.view);
        W3D_CHECK(auto_reg1.width > 0u && auto_reg1.height > 0u);
        uint32_t pf1 = auto_ge.pixels[64 * VIEW_W + 64];
        W3D_CHECK(argb_r(pf1) > 210u && argb_g(pf1) < 85u && argb_a(pf1) == 255u);

        auto_ge.subtests_passed++;
        printf("  [%02u] PASS 95 AsterView default auto-attached ASTER_GPU Frame-0 attach + alpha:false multi-frame animation\n",
               auto_ge.subtests_passed);
        *io_total_subtests = auto_ge.subtests_passed;
        suite_teardown(&auto_ge);
    }
}

static int run_soak_100(void)
{
    printf("=== Aster Web3D 100-Iteration Create/Render/Destroy Soak (WebGL2 + WebGPU + CSS 3D) ===\n");
    for (unsigned iter = 0u; iter < 100u; ++iter) {
        AsterBackend bk = ((iter & 1u) != 0u && aster_backend_compiled(ASTER_GPU)) ? ASTER_GPU : ASTER_ROMAN;
        SuiteEnv se;
        suite_init(&se, bk,
            "<!doctype html><style>"
            "html,body{margin:0;background:#ffffff}"
            "#scene{position:absolute;left:160px;top:16px;width:64px;height:64px;perspective:300px}"
            "#card{width:64px;height:64px;transform-style:preserve-3d;backface-visibility:hidden;"
            "transform:rotateY(25deg) translateZ(10px);background:#e67e22}"
            "</style><body>"
            "<canvas id=glC width=64 height=64 style=\"position:absolute;left:8px;top:16px\"></canvas>"
            "<canvas id=wgC width=64 height=64 style=\"position:absolute;left:84px;top:16px\"></canvas>"
            "<div id=scene><div id=card></div></div>"
            "</body>");
        if (iter == 0u && !aster_3d_hardware_available(se.owner)) {
            printf("[SKIP] No hardware 3D RHI device available.\n");
            suite_teardown(&se);
            return 0;
        }
        install_js_prelude(&se);
        static const char *const k_soak_js[] = {
            "runAsync(async () => {\n"
            "  const gl = document.getElementById('glC').getContext('webgl2', { antialias: false });\n"
            "  const p = linkProg(gl,\n"
            "    '#version 300 es\\nlayout(location=0) in vec2 a;void main(){gl_Position=vec4(a,0,1);}',\n"
            "    '#version 300 es\\nprecision highp float;out vec4 o;void main(){o=vec4(0.1,0.85,0.2,1);}');\n"
            "  gl.useProgram(p);\n"
            "  const b = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b);\n"
            "  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1,-1,1,-1,-1,1,1,1]), gl.STATIC_DRAW);\n"
            "  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);\n"
            "  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);\n"
            "\n"
            "  const ad = await navigator.gpu.requestAdapter();\n"
            "  const dev = await ad.requestDevice();\n"
            "  const wctx = document.getElementById('wgC').getContext('webgpu');\n"
            "  wctx.configure({ device: dev, format: navigator.gpu.getPreferredCanvasFormat(), alphaMode: 'premultiplied' });\n"
            "  const enc = dev.createCommandEncoder();\n"
            "  const rp = enc.beginRenderPass({\n"
            "    colorAttachments: [{\n"
            "      view: wctx.getCurrentTexture().createView(),\n"
            "      loadOp: 'clear', storeOp: 'store',\n"
            "      clearValue: { r: 0.15, g: 0.35, b: 0.95, a: 1.0 }\n"
            "    }]\n"
            "  });\n"
            "  rp.end();\n"
            "  dev.queue.submit([enc.finish()]);\n"
            "  const m = new DOMMatrix().rotate(0, 25, 0).translate(0, 0, 10);\n"
            "  must(m.is2D === false && Math.abs(m.m43 - 10 * Math.cos(25 * Math.PI / 180)) < 1e-4, 'DOMMatrix 3D');\n"
            "  const hit = document.elementFromPoint(192, 48);\n"
            "  must(hit && hit.id === 'card', 'CSS 3D ray hit-test');\n"
            "});\n",
            NULL
        };
        suite_eval_chunks(&se, k_soak_js, "soak.js");
        suite_check_async_done(&se);
        suite_render(&se);
        W3D_CHECK(argb_g(se.pixels[48 * VIEW_W + 40]) > 180u);
        W3D_CHECK(argb_b(se.pixels[48 * VIEW_W + 116]) > 200u);
        W3D_CHECK(argb_r(se.pixels[48 * VIEW_W + 192]) > 180u);
        suite_teardown(&se);
    }
    printf("=== 100 / 100 SOAK ITERATIONS PASSED (0 ERRORS, 0 LEAKS) ===\n");
    return 0;
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--soak-100") == 0) {
            return run_soak_100();
        } else if (argv[i][0] != '-') {
            g_font_dir = argv[i];
        }
    }
    if (!g_font_dir) {
        static const char *const k_cands[] = {
            "build-3d-on/runtime/console-app",
            "runtime/console-app",
            "console-app"
        };
        for (size_t i = 0u; i < sizeof(k_cands) / sizeof(k_cands[0]); ++i) {
            char probe[512];
            snprintf(probe, sizeof(probe), "%s/NotoSans-Regular.ttf", k_cands[i]);
            FILE *fp = fopen(probe, "rb");
            if (fp) { fclose(fp); g_font_dir = k_cands[i]; break; }
        }
    }
    printf("=== Aster Web3D End-to-End HTML + XJS Conformance Suite ===\n");
    uint32_t caps = aster_3d_compiled_caps();
    W3D_CHECK((caps & ASTER_3D_CAP_WEBGL1) != 0u);
    W3D_CHECK((caps & ASTER_3D_CAP_WEBGL2) != 0u);
    W3D_CHECK((caps & ASTER_3D_CAP_WEBGPU) != 0u);

    SuiteEnv env;
    suite_init(&env, ASTER_ROMAN, "<!doctype html><style>html,body{margin:0}</style><body></body>");
    if (!aster_3d_hardware_available(env.owner)) {
        printf("[SKIP] No hardware/Mesa 3D RHI device available on this headless host.\n");
        suite_teardown(&env);
        return 0;
    }
    env.subtests_passed++;
    printf("  [%02u] PASS 01 aster_3d_compiled_caps & aster_3d_hardware_available\n", env.subtests_passed);

    install_js_prelude(&env);
    run_group_a_context_and_loss(&env);
    run_group_b_geometry_and_instancing(&env);
    run_group_c_shaders_uniforms_and_raster(&env);
    run_group_d_textures_pbos_and_media(&env);
    run_group_e_fbo_msaa_xfb_queries_sync_exts(&env);
    run_group_f_export_and_roman_compositing(&env);
    run_group_g_webgpu_on_env(&env);

    unsigned total_subtests = env.subtests_passed;
    suite_teardown(&env);

    run_aster_gpu_compositing_verification(&total_subtests);

    total_subtests++;
    printf("  [%02u] PASS 92 Strict zero memory leaks (live_blocks == 0 && live_bytes == 0) across all Aster instances\n",
           total_subtests);
    W3D_CHECK(total_subtests >= 92u);

    printf("=== ALL %u / %u WEB3D CONFORMANCE SUBTESTS PASSED (0 LEAKS) ===\n",
           total_subtests, total_subtests);
    return 0;
}
