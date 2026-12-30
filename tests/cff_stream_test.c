/* Aster | A S T E R | 2026-12-30
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Verify streamed CFF/CID glyph metrics, outlines, Roman rasters, and fault
 * recovery through pure-C11 XFont. */
#include "text_internal.h"
#include "test_memory.h"
#include <inttypes.h>
#include <math.h>

static uint64_t hash = UINT64_C(14695981039346656037);
static void number(int64_t value)
{
    uint64_t n = (uint64_t)value;
    for (unsigned i = 0; i < 8; ++i) {
        hash ^= (uint8_t)(n >> (8 * i));
        hash *= UINT64_C(1099511628211);
    }
}

static void glyph(XF_SfntFace *face, uint32_t id, int32_t size_26_6)
{
    XF_SfntGlyphMetrics m;
    CHECK(xf_sfnt_glyph_metrics(face, id, size_26_6, true, &m) == XF_SFNT_OK);
    number((int64_t)id);
    number(m.hori_advance);
    number(m.width);
    number(m.height);
    number(m.hori_bearing_x);
    number(m.hori_bearing_y);
    number(m.bbox_xmin);
    number(m.bbox_ymin);
    number(m.bbox_xmax);
    number(m.bbox_ymax);

    XF_SfntOutline out = {0};
    CHECK(xf_sfnt_load_outline(face, id, &out) == XF_SFNT_OK);
    number((int64_t)out.count);
    for (size_t i = 0; i < out.count; ++i) {
        number(out.ops[i].verb);
        unsigned npts = out.ops[i].verb == XF_PATH_CUBIC ? 6u :
                        out.ops[i].verb == XF_PATH_QUAD  ? 4u :
                        out.ops[i].verb == XF_PATH_CLOSE ? 0u : 2u;
        for (unsigned k = 0; k < npts; ++k)
            number((int64_t)llround((double)out.ops[i].pts[k] * 64.0));
    }
    xf_sfnt_free_outline(face, &out);

    XF_SfntBitmap bmp = {0};
    CHECK(xf_sfnt_render_glyph(face, id, size_26_6, 0, 0, false, &bmp) == XF_SFNT_OK);
    number(bmp.left);
    number(bmp.top);
    number((int64_t)bmp.width);
    number((int64_t)bmp.height);
    number(bmp.is_bgra ? 1 : 0);
    for (uint32_t y = 0; y < bmp.height; ++y)
        for (uint32_t x = 0; x < bmp.width; ++x)
            number(bmp.pixels[(size_t)y * (size_t)bmp.stride + x]);
    xf_sfnt_free_bitmap(face, &bmp);
}

static size_t reads, fail_read, read_bytes;
static AsterStatus monitored_read(void *context, uint64_t offset, void *buffer, size_t count, size_t *got)
{
    AsterFont *f = context;
    *got = 0;
    if (++reads == fail_read) return ASTER_IO;
    read_bytes += count;
    AsterStatus st = aster_resource_seek(f->resource, offset);
    if (st != ASTER_OK) return st;
    if (!count) return ASTER_OK;
    return aster_resource_read(f->resource, buffer, count, got);
}

static void faults(const char *root, const char *name)
{
    uint64_t expected = 0;
    for (unsigned io = 0; io < 2; ++io) {
        size_t required = 0;
        for (size_t n = 0; !n || n <= required; ++n) {
            TestMemory memory = {0};
            Aster *a = test_instance(&memory);
            OK(aster_mount(a, root));
            AsterText *t;
            OK(aster_text_create(a, 0, &t));
            aster_text_set_font_cache_tier(t, ASTER_FONT_CACHE_NONE);
            uint32_t id;
            OK(aster_text_add_font(t, name, &id));
            AsterFont *f = aster_font(t, id);
            CHECK(f != NULL);
            XF_SfntFace *face = f->face;
            AsterVendorScope *previous = aster_vendor_enter(&t->scope);
            uint32_t gid = 0;
            CHECK(xf_sfnt_glyph_index(face, 0x9f8d, 0, &gid) == XF_SFNT_OK && gid);
            f->host_stream.context = f;
            f->host_stream.read = monitored_read;
            reads = 0;
            fail_read = io ? n : 0;
            size_t before = memory.calls;
            if (!io && n) memory.fail_at = before + n;

            XF_SfntOutline out = {0};
            XF_SfntStatus st = xf_sfnt_load_outline(face, gid, &out);
            xf_sfnt_free_outline(face, &out);
            if (st == XF_SFNT_OK) {
                XF_SfntBitmap bmp = {0};
                st = xf_sfnt_render_glyph(face, gid, 24 * 64, 0, 0, false, &bmp);
                xf_sfnt_free_bitmap(face, &bmp);
            }
            if (!n) required = io ? reads : memory.calls - before;
            else CHECK(st != XF_SFNT_OK || t->scope.failed || f->io_status != ASTER_OK);

            memory.fail_at = 0;
            fail_read = 0;
            f->io_status = ASTER_OK;
            t->scope.failed = false;
            hash = UINT64_C(14695981039346656037);
            glyph(face, gid, 24 * 64);
            if (!expected) expected = hash;
            CHECK(hash == expected);
            size_t stable = aster_memory_stats(a).live_bytes;
            for (unsigned repeat = 0; repeat < (n ? 2u : 1000u); ++repeat) {
                hash = UINT64_C(14695981039346656037);
                glyph(face, gid, 24 * 64);
                CHECK(hash == expected && aster_memory_stats(a).live_bytes == stable);
            }
            aster_vendor_leave(previous);
            aster_text_destroy(t);
            OK(aster_destroy(a));
            CHECK(!memory.bytes && !memory.blocks);
        }
        CHECK(required);
        printf("FAULTS %s recovered=%zu\n", io ? "stream" : "allocation", required);
    }
}

static void malformed(const char *root, const char *name)
{
    TestMemory memory = {0};
    Aster *a = test_instance(&memory);
    OK(aster_mount(a, root));
    AsterText *t;
    OK(aster_text_create(a, 0, &t));
    aster_text_set_font_cache_tier(t, ASTER_FONT_CACHE_NONE);
    uint32_t id;
    OK(aster_text_add_font(t, name, &id));
    AsterFont *font = aster_font(t, id);
    CHECK(font != NULL);
    XF_SfntFace *face = font->face;
    AsterVendorScope *previous = aster_vendor_enter(&t->scope);
    font->host_stream.context = font;
    font->host_stream.read = monitored_read;
    reads = read_bytes = 0;
    fail_read = 0;
    uint32_t bad = 0, good = 0;
    CHECK(xf_sfnt_glyph_index(face, 'A', 0, &bad) == XF_SFNT_OK && bad);
    CHECK(xf_sfnt_glyph_index(face, 'C', 0, &good) == XF_SFNT_OK && good);
    size_t stable = 0;
    for (unsigned i = 0; i < 100; ++i) {
        XF_SfntOutline out = {0};
        CHECK(xf_sfnt_load_outline(face, bad, &out) != XF_SFNT_OK);
        xf_sfnt_free_outline(face, &out);
        hash = UINT64_C(14695981039346656037);
        glyph(face, good, 24 * 64);
        size_t live = aster_memory_stats(a).live_bytes;
        if (i) CHECK(live == stable);
        stable = live;
    }
    aster_vendor_leave(previous);
    aster_text_destroy(t);
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
    printf("MALFORMED rejected and recovered: %s\n", name);
}

int main(int argc, char **argv)
{
    CHECK(argc == 4);
    if (!strcmp(argv[3], "faults")) {
        faults(argv[1], argv[2]);
        return 0;
    }
    if (!strcmp(argv[3], "malformed")) {
        malformed(argv[1], argv[2]);
        return 0;
    }
    TestMemory memory = {0};
    Aster *a = test_instance(&memory);
    a->config.memory_limit = a->memory.limit_bytes = 16 * 1024 * 1024;
    OK(aster_mount(a, argv[1]));
    AsterText *t;
    OK(aster_text_create(a, 0, &t));
    uint32_t id;
    OK(aster_text_add_font(t, argv[2], &id));
    AsterFont *font = aster_font(t, id);
    CHECK(font != NULL);
    XF_SfntFace *face = font->face;
    AsterVendorScope *previous = aster_vendor_enter(&t->scope);
    font->host_stream.context = font;
    font->host_stream.read = monitored_read;
    reads = read_bytes = 0;
    fail_read = 0;
    size_t opened = aster_memory_stats(a).live_bytes;
    unsigned step = (unsigned)strtoul(argv[3], NULL, 10);
    CHECK(step);
    const unsigned sizes[] = {12, 24, 48};
    size_t count = 0;
    for (unsigned s = 0; s < 3; ++s) {
        hash = UINT64_C(14695981039346656037);
        int32_t size_26_6 = (int32_t)(sizes[s] * 64u);
        for (uint32_t gid = 0; gid < font->info.num_glyphs; gid += step) {
            glyph(face, gid, size_26_6);
            ++count;
        }
        printf("GLYPHS font=%s size=%u count=%u step=%u hash=%016" PRIx64 "\n",
               argv[2], sizes[s], font->info.num_glyphs, step, hash);
        fflush(stdout);
    }
    printf("MEMORY opened=%zu live=%zu peak=%zu glyph_loads=%zu\n",
           opened, aster_memory_stats(a).live_bytes, aster_memory_stats(a).peak_bytes, count);
    printf("IO requests=%zu requested_bytes=%zu\n", reads, read_bytes);
    aster_vendor_leave(previous);
    aster_text_destroy(t);
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
