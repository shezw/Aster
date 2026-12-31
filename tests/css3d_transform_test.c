/* Aster | CSS Transforms Level 2 & 4x4 DOMMatrix Test | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "test_memory.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 240, H = 240 };

static uint64_t g_now_ns = UINT64_C(1000000000);
static uint64_t clock_ns(void *unused) { (void)unused; return g_now_ns; }

typedef struct {
    TestMemory memory;
    Aster *owner;
    AsterDocument *document;
    AsterView *view;
    AsterScript *script;
    unsigned errors;
} State;

static void log_message(void *opaque, bool error, const char *message, size_t length)
{
    State *s = opaque;
    if (error) ++s->errors;
    fprintf(error ? stderr : stdout, "%.*s\n", (int)length, message);
}

static void eval_js(State *s, const char *code)
{
    OK(aster_script_evaluate(s->script, code, strlen(code), "css3d-test.js", false));
    CHECK(!s->errors);
}

static void setup_scene(State *s, AsterBackend backend, const char *html)
{
    OK(aster_document_create(s->owner, &s->document));
    AsterScriptConfig js = {
        .context = s,
        .log = log_message,
        .stack_limit = 4 * 1024 * 1024,
        .execution_limit_ns = UINT64_C(30000000000)
    };
    OK(aster_script_create(s->document, &js, &s->script));
    AsterHTMLParser *parser = NULL;
    OK(aster_html_parser_create(s->document, NULL, NULL, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));
    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig cfg;
    aster_view_config_init(&cfg);
    cfg.width = W;
    cfg.height = H;
    cfg.backend = backend;
    cfg.fonts = &font;
    cfg.font_count = 1;
    OK(aster_view_create(s->document, &cfg, &s->view));
}

static void teardown_scene(State *s, size_t baseline)
{
    aster_script_collect(s->script);
    OK(aster_script_destroy(s->script));
    OK(aster_document_destroy(s->document));
    s->script = NULL;
    s->document = NULL;
    s->view = NULL;
    CHECK(aster_memory_stats(s->owner).live_bytes == baseline);
}

static void test_dom_matrix_4x4(State *s, AsterBackend backend)
{
    size_t baseline = aster_memory_stats(s->owner).live_bytes;
    setup_scene(s, backend, "<!doctype html><style>html,body{margin:0}</style><body></body>");
    eval_js(s,
        "function assert(c, msg) { if (!c) throw new Error('DOMMatrix fail: ' + msg); }\n"
        "function near(a, b, eps = 1e-6, msg = '') {\n"
        "  if (Math.abs(a - b) > eps) throw new Error('near fail ' + msg + ': ' + a + ' vs ' + b);\n"
        "}\n"
        "const id = new DOMMatrix();\n"
        "assert(id.is2D === true && id.isIdentity === true, 'identity flags');\n"
        "assert(id.toString() === 'matrix(1, 0, 0, 1, 0, 0)', '2d toString: ' + id.toString());\n"
        "assert(id.m11 === 1 && id.m22 === 1 && id.m33 === 1 && id.m44 === 1 && id.m43 === 0, 'identity elements');\n"
        "\n"
        "const m3 = new DOMMatrix('matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1)');\n"
        "assert(m3.is2D === false && m3.isIdentity === false, 'matrix3d is2D=false');\n"
        "assert(m3.m41 === 10 && m3.m42 === 20 && m3.m43 === 30 && m3.m44 === 1, 'matrix3d translation');\n"
        "assert(m3.toString() === 'matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1)', '3d toString: ' + m3.toString());\n"
        "\n"
        "let pctThrew = false;\n"
        "try { new DOMMatrix('translate3d(50%, 10px, 5px)'); } catch (e) { pctThrew = (e instanceof DOMException && e.name === 'SyntaxError'); }\n"
        "assert(pctThrew, 'percentage in DOMMatrix string must throw SyntaxError');\n"
        "\n"
        "const dyn = new DOMMatrix([1, 2, 3, 4, 5, 6]);\n"
        "assert(dyn.is2D === true && dyn.a === 1 && dyn.f === 6, '6-seq constructor');\n"
        "dyn.m41 = 9; assert(dyn.is2D === true && dyn.e === 9, '2D setter preserves is2D');\n"
        "dyn.m43 = 7; assert(dyn.is2D === false, 'setting m43 flips is2D to false');\n"
        "dyn.m43 = 0; assert(dyn.is2D === false, 'is2D stays false once 3D');\n"
        "\n"
        "const f64 = DOMMatrixReadOnly.fromFloat64Array(new Float64Array([1,0,0,0, 0,2,0,0, 0,0,3,0, 4,5,6,1]));\n"
        "assert(f64.is2D === false && f64.m22 === 2 && f64.m33 === 3 && f64.m43 === 6, 'fromFloat64Array');\n"
        "const f32 = DOMMatrix.fromFloat32Array(f64.toFloat32Array());\n"
        "assert(f32.is2D === false && f32.m41 === 4 && f32.m43 === 6, 'Float32Array round-trip');\n"
        "const cloned = DOMMatrix.fromMatrix({ m11: 2, m22: 3, m33: 4, m44: 1, is2D: false });\n"
        "assert(cloned.is2D === false && cloned.m33 === 4, 'fromMatrix dictionary');\n"
        "\n"
        "const comp = new DOMMatrix()\n"
        "  .translate(15, -25, 40)\n"
        "  .rotateAxisAngle(1, 2, 3, 37)\n"
        "  .scale(1.5, 2.0, 0.75, 5, -5, 10)\n"
        "  .skewX(12)\n"
        "  .skewY(-8);\n"
        "const persp = new DOMMatrix('perspective(400px)').multiply(comp);\n"
        "const inv = persp.inverse();\n"
        "const prod = persp.multiply(inv).toFloat64Array();\n"
        "for (let c = 0; c < 4; ++c) {\n"
        "  for (let r = 0; r < 4; ++r) {\n"
        "    near(prod[c * 4 + r], c === r ? 1 : 0, 1e-8, 'inv[' + c + ',' + r + ']');\n"
        "  }\n"
        "}\n"
        "const pre = inv.clone ? new DOMMatrix(inv.toFloat64Array()) : DOMMatrix.fromMatrix(inv);\n"
        "pre.preMultiplySelf(persp);\n"
        "near(pre.m11, 1, 1e-8, 'preMultiply m11'); near(pre.m43, 0, 1e-8, 'preMultiply m43');\n"
        "\n"
        "const sing = new DOMMatrix().scale(1, 1, 0);\n"
        "sing.invertSelf();\n"
        "assert(sing.is2D === false, 'singular invertSelf sets is2D=false');\n"
        "for (const v of sing.toFloat64Array()) assert(Number.isNaN(v), 'singular entry must be NaN');\n"
        "\n"
        "const rotY90 = new DOMMatrix('rotate3d(0, 1, 0, 90deg) translate3d(0, 0, 10px)');\n"
        "const pt = new DOMPoint(0, 5, 0, 1).matrixTransform(rotY90);\n"
        "near(pt.x, 10, 1e-6, '4D point x'); near(pt.y, 5, 1e-6, '4D point y'); near(pt.z, 0, 1e-6, '4D point z'); near(pt.w, 1, 1e-6, '4D point w');\n"
        "const pt2 = persp.transformPoint({ x: 3, y: -4, z: 12, w: 1 });\n"
        "near(pt2.w, persp.m14 * 3 + persp.m24 * (-4) + persp.m34 * 12 + persp.m44, 1e-7, '4D point w perspective');\n"
        "const quad = DOMQuad.fromRect({ x: 10, y: 20, width: 30, height: 40 });\n"
        "assert(quad.getBounds().width === 30 && quad.getBounds().height === 40, 'DOMQuad bounds');\n"
    );
    teardown_scene(s, baseline);
    puts("PASS 4x4 DOMMatrix / DOMMatrixReadOnly / 4D DOMPoint / DOMQuad on XJS");
}

static void test_css3d_parsing_and_transitions(State *s, AsterBackend backend)
{
    size_t baseline = aster_memory_stats(s->owner).live_bytes;
    setup_scene(s, backend,
        "<!doctype html><style>"
        "html,body{margin:0}"
        "#stage{width:200px;height:100px;perspective:600px;perspective-origin:left 25% bottom 10px;"
        "transform-style:preserve-3d;backface-visibility:hidden}"
        "#box{width:80px;height:60px;"
        "transform:translate3d(10px,20px,30px) rotate3d(0,1,0,90deg) scale3d(2,1.5,0.5);"
        "translate:5px 10px 15px;scale:2 3 4;rotate:y 90deg}"
        "#r2d{width:40px;height:40px;transform:rotateZ(90deg)}"
        "#anim{width:60px;height:60px;transform:rotateY(0deg);transition:transform 1s linear}"
        "</style><body>"
        "<div id=stage><div id=box></div><div id=r2d></div><div id=anim></div></div>"
        "</body>");
    eval_js(s,
        "function assert(c, msg) { if (!c) throw new Error('CSS3D parse fail: ' + msg); }\n"
        "function near(a, b, eps = 1e-4, msg = '') {\n"
        "  if (Math.abs(a - b) > eps) throw new Error('near fail ' + msg + ': ' + a + ' vs ' + b);\n"
        "}\n"
        "const st = getComputedStyle(document.getElementById('stage'));\n"
        "assert(st.perspective === '600px', 'perspective: ' + st.perspective);\n"
        "assert(st.perspectiveOrigin === '50px 90px', 'perspective-origin: ' + st.perspectiveOrigin);\n"
        "assert(st.transformStyle === 'preserve-3d', 'transform-style: ' + st.transformStyle);\n"
        "assert(st.backfaceVisibility === 'hidden', 'backface-visibility: ' + st.backfaceVisibility);\n"
        "\n"
        "const bs = getComputedStyle(document.getElementById('box'));\n"
        "assert(bs.transform.startsWith('matrix3d('), 'computed 3D transform must serialize as matrix3d: ' + bs.transform);\n"
        "assert(bs.translate === '5px 10px 15px', 'individual 3D translate: ' + bs.translate);\n"
        "assert(bs.scale === '2 3 4', 'individual 3D scale: ' + bs.scale);\n"
        "assert(bs.rotate === 'y 90deg', 'individual 3D rotate: ' + bs.rotate);\n"
        "const bm = new DOMMatrix(bs.transform);\n"
        "near(bm.m41, 10, 1e-4, 'm41'); near(bm.m42, 20, 1e-4, 'm42'); near(bm.m43, 30, 1e-4, 'm43');\n"
        "near(bm.m13, -2, 1e-4, 'rotateY(90) * scaleX(2) -> m13=-2');\n"
        "near(bm.m31, 0.5, 1e-4, 'rotateY(90) * scaleZ(0.5) -> m31=0.5');\n"
        "\n"
        "const rs = getComputedStyle(document.getElementById('r2d'));\n"
        "assert(rs.transform.startsWith('matrix('), 'rotateZ(90deg) is 2D matrix(): ' + rs.transform);\n"
        "\n"
        "const anim = document.getElementById('anim');\n"
        "void getComputedStyle(anim).transform;\n"
        "anim.style.transform = 'matrix3d(0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 40, 1)';\n"
    );
    uint32_t *pixels = calloc(W * H, sizeof(uint32_t));
    CHECK(pixels != NULL);
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    g_now_ns += UINT64_C(500000000); /* t = 0.5s (50% quaternion SLERP between 0deg and 90deg Y rotation) */
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    eval_js(s,
        "const mid = new DOMMatrix(getComputedStyle(document.getElementById('anim')).transform);\n"
        "const c0 = Math.hypot(mid.m11, mid.m12, mid.m13);\n"
        "const c2 = Math.hypot(mid.m31, mid.m32, mid.m33);\n"
        "if (Math.abs(c0 - 1) > 1e-4 || Math.abs(c2 - 1) > 1e-4)\n"
        "  throw new Error('SLERP non-unit basis norm: ' + c0 + ', ' + c2);\n"
        "if (Math.abs(mid.m11 - Math.SQRT1_2) > 1e-3 || Math.abs(mid.m13 + Math.SQRT1_2) > 1e-3)\n"
        "  throw new Error('SLERP 45deg angle mismatch: m11=' + mid.m11 + ' m13=' + mid.m13);\n"
        "if (Math.abs(mid.m43 - 20) > 1e-3)\n"
        "  throw new Error('3D Z translation midpoint mismatch: m43=' + mid.m43);\n"
        "/* Mid-flight retargeting exercises 3D MATRIX_3D snapshot capture */\n"
        "document.getElementById('anim').style.transform = 'rotateX(90deg) translateZ(10px)';\n"
    );
    g_now_ns += UINT64_C(500000000);
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    g_now_ns += UINT64_C(500000000);
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    free(pixels);
    teardown_scene(s, baseline);
    puts("PASS CSS Transforms Level 2 properties, matrix3d serialization & 4x4 quaternion SLERP transition");
}

static bool same_rgb_neighborhood(const uint32_t *px, int x, int y, uint32_t target)
{
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            if (px[(y + dy) * W + (x + dx)] != target) return false;
        }
    }
    return true;
}

static void verify_cube_pixels_and_hits(State *s, const uint32_t *pixels,
                                        uint32_t c_a, const char *id_a,
                                        uint32_t c_b, const char *id_b,
                                        uint32_t c_c, const char *id_c,
                                        uint32_t culled_1, uint32_t culled_2, uint32_t culled_3)
{
    unsigned n_a = 0, n_b = 0, n_c = 0, n_culled = 0;
    for (unsigned i = 0; i < W * H; ++i) {
        uint32_t p = pixels[i];
        if (p == c_a) ++n_a;
        else if (p == c_b) ++n_b;
        else if (p == c_c) ++n_c;
        else if (p == culled_1 || p == culled_2 || p == culled_3) ++n_culled;
    }
    if (n_culled != 0 || n_a < 400 || n_b < 300 || n_c < 300) {
        fprintf(stderr, "Cube pixel check failed: %s=%u %s=%u %s=%u culled=%u\n",
                id_a, n_a, id_b, n_b, id_c, n_c, n_culled);
    }
    CHECK(n_culled == 0);
    CHECK(n_a >= 400 && n_b >= 300 && n_c >= 300);

    unsigned tested = 0, hits_ok = 0;
    for (int y = 4; y < H - 4; y += 4) {
        for (int x = 4; x < W - 4; x += 4) {
            uint32_t p = pixels[y * W + x];
            const char *expected = NULL;
            if (p == c_a && same_rgb_neighborhood(pixels, x, y, c_a)) expected = id_a;
            else if (p == c_b && same_rgb_neighborhood(pixels, x, y, c_b)) expected = id_b;
            else if (p == c_c && same_rgb_neighborhood(pixels, x, y, c_c)) expected = id_c;
            else if (p == 0xffffffffu && same_rgb_neighborhood(pixels, x, y, 0xffffffffu)) expected = "scene";
            if (!expected) continue;
            ++tested;
            AsterNode *hit = NULL;
            OK(aster_view_hit_test(s->view, (double)x + 0.5, (double)y + 0.5, &hit));
            CHECK(hit != NULL);
            AsterStringView id = aster_node_attribute(hit, "id", NULL);
            if (id.data && strlen(expected) == id.length && !memcmp(id.data, expected, id.length)) {
                ++hits_ok;
            } else {
                fprintf(stderr, "3D hit mismatch at (%d,%d): expected #%s, got #%.*s\n",
                        x, y, expected, (int)id.length, id.data ? id.data : "(none)");
            }
        }
    }
    CHECK(tested >= 100);
    CHECK(hits_ok == tested);

    /* Verify JS document.elementFromPoint matches C hit testing on rotated 3D faces */
    char js_buf[1024];
    int found_a = -1, found_b = -1, found_c = -1;
    for (int y = 6; y < H - 6; y += 2) {
        for (int x = 6; x < W - 6; x += 2) {
            if (found_a < 0 && same_rgb_neighborhood(pixels, x, y, c_a)) found_a = y * W + x;
            if (found_b < 0 && same_rgb_neighborhood(pixels, x, y, c_b)) found_b = y * W + x;
            if (found_c < 0 && same_rgb_neighborhood(pixels, x, y, c_c)) found_c = y * W + x;
        }
    }
    CHECK(found_a >= 0 && found_b >= 0 && found_c >= 0);
    int n = snprintf(js_buf, sizeof(js_buf),
        "const ha = document.elementFromPoint(%d.5, %d.5);\n"
        "const hb = document.elementFromPoint(%d.5, %d.5);\n"
        "const hc = document.elementFromPoint(%d.5, %d.5);\n"
        "if (!ha || ha.id !== '%s') throw new Error('elementFromPoint A: ' + (ha && ha.id));\n"
        "if (!hb || hb.id !== '%s') throw new Error('elementFromPoint B: ' + (hb && hb.id));\n"
        "if (!hc || hc.id !== '%s') throw new Error('elementFromPoint C: ' + (hc && hc.id));\n",
        found_a % W, found_a / W,
        found_b % W, found_b / W,
        found_c % W, found_c / W,
        id_a, id_b, id_c);
    CHECK(n > 0 && (size_t)n < sizeof(js_buf));
    eval_js(s, js_buf);
}

static void test_preserve3d_cube_and_hit_testing(State *s, AsterBackend backend)
{
    size_t baseline = aster_memory_stats(s->owner).live_bytes;
    /* Deliberately place front/left/top FIRST in DOM order and back/right/bottom LAST
     * so without preserve-3d depth sorting & backface culling, back/right/bottom would occlude front/left/top! */
    setup_scene(s, backend,
        "<!doctype html><style>"
        "html,body{margin:0;background:#fff}"
        "#scene{position:relative;width:240px;height:240px;perspective:500px;perspective-origin:50% 50%;background:#fff}"
        "#cube{position:absolute;left:70px;top:70px;width:100px;height:100px;"
        "transform-style:preserve-3d;transform:rotateX(-25deg) rotateY(35deg)}"
        ".face{position:absolute;left:0;top:0;width:100px;height:100px;backface-visibility:hidden}"
        "#front{background:#ff0000;transform:translateZ(50px)}"
        "#left{background:#00ff00;transform:rotateY(-90deg) translateZ(50px)}"
        "#top{background:#0000ff;transform:rotateX(90deg) translateZ(50px)}"
        "#bottom{background:#ffff00;transform:rotateX(-90deg) translateZ(50px)}"
        "#right{background:#ff00ff;transform:rotateY(90deg) translateZ(50px)}"
        "#back{background:#00ffff;transform:rotateY(180deg) translateZ(50px)}"
        "</style><body>"
        "<div id=scene><div id=cube>"
        "<div id=front class=face></div>"
        "<div id=left class=face></div>"
        "<div id=top class=face></div>"
        "<div id=bottom class=face></div>"
        "<div id=right class=face></div>"
        "<div id=back class=face></div>"
        "</div></div></body>");

    uint32_t *pixels = calloc(W * H, sizeof(uint32_t));
    CHECK(pixels != NULL);
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));

    /* Pose 1: rotateX(-25deg) rotateY(35deg) -> front (red), left (green), top (blue) visible */
    verify_cube_pixels_and_hits(s, pixels,
        0xffff0000u, "front",
        0xff00ff00u, "left",
        0xff0000ffu, "top",
        0xff00ffffu, 0xffff00ffu, 0xffffff00u);

    /* Even with backface-visibility: visible on all 6 faces, preserve-3d depth sorting
     * ensures the front 3 faces of the closed cube occlude the rear 3 faces! */
    eval_js(s, "for (const el of document.querySelectorAll('.face')) el.style.backfaceVisibility = 'visible';");
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    verify_cube_pixels_and_hits(s, pixels,
        0xffff0000u, "front",
        0xff00ff00u, "left",
        0xff0000ffu, "top",
        0xff00ffffu, 0xffff00ffu, 0xffffff00u);

    /* Pose 2: restore backface-visibility: hidden and rotate cube to expose back (cyan), right (magenta), bottom (yellow)! */
    eval_js(s,
        "for (const el of document.querySelectorAll('.face')) el.style.backfaceVisibility = 'hidden';\n"
        "document.getElementById('cube').style.transform = 'rotateX(25deg) rotateY(-145deg)';\n");
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    verify_cube_pixels_and_hits(s, pixels,
        0xff00ffffu, "back",
        0xffff00ffu, "right",
        0xffffff00u, "bottom",
        0xffff0000u, 0xff00ff00u, 0xff0000ffu);

    /* Standalone backface-visibility: hidden cull check for both pixels and elementFromPoint */
    eval_js(s,
        "document.body.innerHTML = '<div id=under style=\"position:absolute;left:40px;top:40px;width:120px;height:120px;background:#00ff00\"></div>' +\n"
        "  '<div id=flipped style=\"position:absolute;left:40px;top:40px;width:120px;height:120px;background:#ff0000;backface-visibility:hidden;transform:perspective(400px) rotateY(180deg)\"></div>';\n"
        "const h = document.elementFromPoint(100, 100);\n"
        "if (!h || h.id !== 'under') throw new Error('flipped backface-visibility:hidden must not intercept hit, got: ' + (h && h.id));\n");
    OK(aster_view_render(s->view, (AsterDrawTarget){ pixels, W, H, W }));
    CHECK(pixels[100 * W + 100] == 0xff00ff00u);

    free(pixels);
    teardown_scene(s, baseline);
    puts("PASS preserve-3d 6-face cube depth ordering, backface-visibility:hidden culling & 100% 3D ray-plane hit accuracy");
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    (void)test_instance;
    State s = {0};
    AsterConfig config;
    aster_config_init(&config);
    config.platform = aster_posix_platform();
    config.platform.context = &s.memory;
    config.platform.allocate = test_allocate;
    config.platform.deallocate = test_free;
    config.platform.now_ns = clock_ns;
    OK(aster_create(&config, &s.owner));
    OK(aster_mount(s.owner, argv[1]));
    AsterBackend backend = !strcmp(argv[2], "roman") ? ASTER_ROMAN
        : (!strcmp(argv[2], "cairo") ? ASTER_CAIRO : ASTER_THORVG);

    size_t base = s.memory.bytes;
    test_dom_matrix_4x4(&s, backend);
    CHECK(s.memory.bytes == base);
    test_css3d_parsing_and_transitions(&s, backend);
    CHECK(s.memory.bytes == base);
    test_preserve3d_cube_and_hit_testing(&s, backend);
    CHECK(s.memory.bytes == base);

    OK(aster_destroy(s.owner));
    CHECK(!s.memory.bytes && !s.memory.blocks);
    puts("PASS ALL CSS Transforms Level 2, 4x4 DOMMatrix, preserve-3d & 3D hit-test verification checks");
    return 0;
}
