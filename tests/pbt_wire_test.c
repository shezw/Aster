/* Aster | Binary Acceleration Wire Format Unit Tests (PBT/ASBC/ASTB/ASTF) | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/pbt.h"
#include "aster/astbc.h"
#include "aster/astf.h"
#include "aster/slot_abi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

static void wr_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void wr_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static int test_sha256(void)
{
    /* NIST FIPS 180-4 test vectors: "" and "abc" */
    static const uint8_t exp_empty[32] = {
        0xe3,0xb0,0xc4,0x42,0x98,0xfc,0x1c,0x14,0x9a,0xfb,0xf4,0xc8,0x99,0x6f,0xb9,0x24,
        0x27,0xae,0x41,0xe4,0x64,0x9b,0x93,0x4c,0xa4,0x95,0x99,0x1b,0x78,0x52,0xb8,0x55
    };
    static const uint8_t exp_abc[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    uint8_t got[32];
    pbt_sha256("", 0, got);
    CHECK(memcmp(got, exp_empty, 32) == 0);

    pbt_sha256("abc", 3, got);
    CHECK(memcmp(got, exp_abc, 32) == 0);

    /* Streaming multi-chunk equivalence over 257 bytes */
    uint8_t msg[257];
    for (size_t i = 0; i < sizeof(msg); ++i) msg[i] = (uint8_t)(i * 37u + 11u);
    uint8_t oneshot[32], streamed[32];
    pbt_sha256(msg, sizeof(msg), oneshot);

    PbtSha256Ctx ctx;
    pbt_sha256_init(&ctx);
    pbt_sha256_update(&ctx, msg, 1);
    pbt_sha256_update(&ctx, msg + 1, 63);
    pbt_sha256_update(&ctx, msg + 64, 128);
    pbt_sha256_update(&ctx, msg + 192, sizeof(msg) - 192);
    pbt_sha256_final(&ctx, streamed);
    CHECK(memcmp(oneshot, streamed, 32) == 0);
    return 0;
}

static int test_arch_names(void)
{
    PbtArch a = PBT_ARCH_NONE;
    CHECK(pbt_arch_from_name("none", &a) && a == PBT_ARCH_NONE);
    CHECK(pbt_arch_from_name("arm32", &a) && a == PBT_ARCH_ARM32);
    CHECK(pbt_arch_from_name("arm64", &a) && a == PBT_ARCH_ARM64);
    CHECK(pbt_arch_from_name("aarch64", &a) && a == PBT_ARCH_ARM64);
    CHECK(pbt_arch_from_name("x86_64", &a) && a == PBT_ARCH_X86_64);
    CHECK(pbt_arch_from_name("amd64", &a) && a == PBT_ARCH_X86_64);
    CHECK(pbt_arch_from_name("riscv64", &a) && a == PBT_ARCH_RISCV64);
    CHECK(pbt_arch_from_name("rv64", &a) && a == PBT_ARCH_RISCV64);
    CHECK(pbt_arch_from_name("riscv32", &a) && a == PBT_ARCH_RISCV32);
    CHECK(pbt_arch_from_name("rv32", &a) && a == PBT_ARCH_RISCV32);
    CHECK(!pbt_arch_from_name("mips64", &a));
    CHECK(strcmp(pbt_arch_name(PBT_ARCH_RISCV32), "riscv32") == 0);
    CHECK(strcmp(pbt_arch_name(PBT_ARCH_RISCV64), "riscv64") == 0);
    CHECK(strcmp(pbt_arch_name(PBT_ARCH_X86_64), "x86_64") == 0);
    return 0;
}

static int test_pbtb_bundle(void)
{
    /* Synthesize a valid minimal CSSB and minimal JSB, then pack into PBTB. */
    uint8_t cssb[sizeof(PbtCssbHeader) + sizeof(PbtSectionEntry) + 16];
    memset(cssb, 0, sizeof(cssb));
    uint8_t css_sha[32];
    pbt_sha256("body{color:red}", 15, css_sha);
    PbtCssbHeader ch = {
        .magic = PBT_MAGIC_CSSB,
        .version = PBT_FORMAT_VER,
        .section_count = 1,
        .total_size = (uint32_t)sizeof(cssb),
        .schema_hash = UINT64_C(0x1122334455667788)
    };
    memcpy(ch.source_sha256, css_sha, 32);
    PbtSectionEntry csec = {
        .kind = PBT_SEC_CSS_SHEET,
        .arch = PBT_ARCH_NONE,
        .offset = (uint32_t)(sizeof(PbtCssbHeader) + sizeof(PbtSectionEntry)),
        .size = 16
    };
    memcpy(cssb, &ch, sizeof(ch));
    memcpy(cssb + sizeof(ch), &csec, sizeof(csec));
    CHECK(pbt_validate_cssb(cssb, sizeof(cssb), ch.schema_hash));
    CHECK(!pbt_validate_cssb(cssb, sizeof(cssb), ch.schema_hash + 1u));

    uint8_t jsb[sizeof(PbtJsbHeader) + sizeof(PbtSectionEntry) + 24];
    memset(jsb, 0, sizeof(jsb));
    uint8_t js_sha[32];
    pbt_sha256("1+2", 3, js_sha);
    PbtJsbHeader jh = {
        .magic = PBT_MAGIC_JSB,
        .version = PBT_FORMAT_VER,
        .section_count = 1,
        .total_size = (uint32_t)sizeof(jsb),
        .js_abi_hash = UINT64_C(0x8877665544332211),
        .func_count = 1
    };
    memcpy(jh.source_sha256, js_sha, 32);
    PbtSectionEntry jsec = {
        .kind = PBT_SEC_JS_BC,
        .arch = PBT_ARCH_NONE,
        .offset = (uint32_t)(sizeof(PbtJsbHeader) + sizeof(PbtSectionEntry)),
        .size = 24
    };
    memcpy(jsb, &jh, sizeof(jh));
    memcpy(jsb + sizeof(jh), &jsec, sizeof(jsec));
    CHECK(pbt_validate_jsb(jsb, sizeof(jsb), jh.js_abi_hash));

    PbtBundleInput inputs[2];
    memset(inputs, 0, sizeof(inputs));
    inputs[0].kind = PBT_ENTRY_CSSB;
    inputs[0].key = "styles.css";
    memcpy(inputs[0].source_sha256, css_sha, 32);
    inputs[0].payload = cssb;
    inputs[0].payload_size = (uint32_t)sizeof(cssb);

    inputs[1].kind = PBT_ENTRY_JSB;
    inputs[1].arch_mask = (uint16_t)(1u << PBT_ARCH_ARM64);
    inputs[1].key = "app.js";
    memcpy(inputs[1].source_sha256, js_sha, 32);
    inputs[1].payload = jsb;
    inputs[1].payload_size = (uint32_t)sizeof(jsb);

    size_t need = 0;
    CHECK(pbt_bundle_size(inputs, 2, &need));
    CHECK(need >= 2u * PBT_PAGE_ALIGN);
    uint8_t *bundle = (uint8_t *)malloc(need);
    CHECK(bundle != NULL);
    size_t written = 0;
    CHECK(pbt_bundle_write(inputs, 2, ch.schema_hash, jh.js_abi_hash, bundle, need, &written));
    CHECK(written == need);
    CHECK(pbt_validate_bundle(bundle, written));

    const PbtBundleEntry *e_css = pbt_bundle_find(bundle, written, "styles.css", css_sha);
    const PbtBundleEntry *e_js  = pbt_bundle_find(bundle, written, NULL, js_sha);
    CHECK(e_css && e_css->kind == PBT_ENTRY_CSSB && (e_css->payload_offset % PBT_PAGE_ALIGN) == 0);
    CHECK(e_js && e_js->kind == PBT_ENTRY_JSB && (e_js->payload_offset % PBT_PAGE_ALIGN) == 0);
    CHECK(pbt_bundle_find(bundle, written, "missing.js", NULL) == NULL);

    /* Truncation must fail validation */
    CHECK(!pbt_validate_bundle(bundle, written - 1u));
    free(bundle);
    return 0;
}

static int test_astbc(void)
{
    const char *src = "console.log('aster');";
    const uint8_t payload[12] = { 0x02, 0x05, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99 };
    uint8_t img[ASTER_ASTBC_HEADER_SIZE + sizeof(payload)];
    CHECK(aster_astbc_encode_header(img, ASTER_ASTBC_PROFILE_LINES, (uint32_t)sizeof(payload),
                                    (const uint8_t *)src, strlen(src)));
    memcpy(img + ASTER_ASTBC_HEADER_SIZE, payload, sizeof(payload));

    AsterAstbcInfo info;
    CHECK(aster_astbc_parse(img, sizeof(img), &info));
    CHECK(info.version == ASTER_ASTBC_VERSION);
    CHECK(info.profile == ASTER_ASTBC_PROFILE_LINES);
    CHECK(info.payload_size == sizeof(payload));
    CHECK(info.source_size == strlen(src));
    CHECK(strcmp(info.qjs_version, ASTER_ASTBC_QJS_VERSION) == 0);
    CHECK(aster_astbc_verify(img, sizeof(img), (const uint8_t *)src, strlen(src), &info));

    /* Tampered source must fail verify */
    CHECK(!aster_astbc_verify(img, sizeof(img), (const uint8_t *)"console.log('other');", strlen(src), &info));
    /* Tampered QJS stamp must fail parse */
    img[56] = '9';
    CHECK(!aster_astbc_parse(img, sizeof(img), &info));
    return 0;
}

static int test_astb(void)
{
    /* Build valid 2-node, 1-slot ASTB: <div class="card">Hello</div> */
    const char *s0 = "div";
    const char *s1 = "card";
    const char *s2 = "Hello";
    const size_t str_bytes = 3 + 4 + 5;
    uint8_t buf[256];
    size_t pos = 0;

    wr_u32(buf + 0, ASTER_SLOT_ASTB_MAGIC);
    wr_u16(buf + 4, ASTER_SLOT_ABI_VERSION);
    wr_u16(buf + 6, 0);
    wr_u16(buf + 8, 2);  /* node_count */
    wr_u16(buf + 10, 1); /* slot_count */
    wr_u16(buf + 12, 3); /* str_count */
    wr_u32(buf + 14, (uint32_t)str_bytes);
    wr_u16(buf + 18, 0);
    pos = 20;

    wr_u32(buf + pos, 0);  pos += 4;
    wr_u32(buf + pos, 3);  pos += 4;
    wr_u32(buf + pos, 7);  pos += 4;
    wr_u32(buf + pos, 12); pos += 4;
    memcpy(buf + pos, s0, 3); pos += 3;
    memcpy(buf + pos, s1, 4); pos += 4;
    memcpy(buf + pos, s2, 5); pos += 5;

    /* Node 0: HTML element "div", static_class="card", parent=0xFFFF */
    buf[pos++] = ASTER_SLOT_NODE_HTML;
    buf[pos++] = 0; /* attr_count */
    wr_u16(buf + pos, 0xFFFFu); pos += 2;
    wr_u16(buf + pos, 0); pos += 2; /* name="div" */
    wr_u16(buf + pos, 1); pos += 2; /* class="card" */
    wr_u16(buf + pos, 0); pos += 2; /* action_mask */
    wr_u16(buf + pos, 0); pos += 2; /* action_id */

    /* Node 1: TEXT "Hello", parent=0 */
    buf[pos++] = ASTER_SLOT_NODE_TEXT;
    buf[pos++] = 0;
    wr_u16(buf + pos, 0); pos += 2;
    wr_u16(buf + pos, 2); pos += 2;
    wr_u16(buf + pos, 0xFFFFu); pos += 2;
    wr_u16(buf + pos, 0); pos += 2;
    wr_u16(buf + pos, 0); pos += 2;

    /* slot_map[0] = node 1 */
    wr_u16(buf + pos, 1); pos += 2;

    AsterSlotAstbInfo info;
    CHECK(aster_slot_astb_validate(buf, pos, &info));
    CHECK(info.node_count == 2 && info.slot_count == 1 && info.str_count == 3);
    /* Trailing byte must fail */
    buf[pos] = 0;
    CHECK(!aster_slot_astb_validate(buf, pos + 1u, &info));
    /* Out-of-bounds slot target must fail */
    wr_u16(buf + pos - 2u, 2);
    CHECK(!aster_slot_astb_validate(buf, pos, &info));
    return 0;
}

static int test_astf(void)
{
    size_t hdr_sz = sizeof(AstfHeader);
    size_t map_len = 4; /* aligned to 4 */
    size_t faces_off = hdr_sz + map_len;
    size_t bmp_off = faces_off + sizeof(AstfFace);
    size_t bmp_sz = 16;
    size_t total = bmp_off + bmp_sz + ASTF_SHA256_SIZE;

    uint8_t *buf = (uint8_t *)calloc(1, total);
    CHECK(buf != NULL);
    AstfHeader *h = (AstfHeader *)buf;
    h->magic = ASTF_MAGIC;
    h->version = ASTF_VERSION;
    h->face_count = 1;
    h->total_bytes = (uint32_t)total;
    h->flags = ASTF_FLAG_NO_KERNING | ASTF_FLAG_HAS_SHA256;
    h->units_per_em = 1000;
    h->max_glyph_id = 3;
    h->glyph_map_off = (uint32_t)hdr_sz;
    h->faces_off = (uint32_t)faces_off;

    AstfFace *f = (AstfFace *)(buf + faces_off);
    f->size_26_6 = 16 * 64;
    f->size_px = 16.0f;
    f->glyphs[0].glyph_id = 1;
    f->glyphs[0].width = 4;
    f->glyphs[0].height = 4;
    f->glyphs[0].bitmap_off = (uint32_t)bmp_off;

    uint8_t sha[32];
    pbt_sha256("fake-ttf", 8, sha);
    memcpy(buf + bmp_off + bmp_sz, sha, 32);

    CHECK(aster_astf_validate_bytes(buf, total));
    const uint8_t *got_sha = astf_source_sha256(buf, h);
    CHECK(got_sha != NULL && memcmp(got_sha, sha, 32) == 0);

    /* Bitmap overflowing into SHA-256 trailer must be rejected! */
    f->glyphs[0].height = 8;
    CHECK(!aster_astf_validate_bytes(buf, total));
    free(buf);
    return 0;
}

int main(void)
{
    if (test_sha256())      return 1;
    if (test_arch_names())  return 1;
    if (test_pbtb_bundle()) return 1;
    if (test_astbc())       return 1;
    if (test_astb())        return 1;
    if (test_astf())        return 1;
    printf("[pbt_wire_test] ALL 6 wire format suites PASSED\n");
    return 0;
}
