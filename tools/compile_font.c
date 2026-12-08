/* Aster | A S T E R | Offline Static Bitmap Font Compiler (.astf) | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "static_font.h"
#include "aster/pbt.h"
#include "posix.h"
#include "vendor_memory.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_ADVANCES_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float size_px;
    int32_t size_26_6;
    uint8_t bold;
} FaceSpec;

typedef struct {
    FaceSpec *items;
    size_t count, cap;
} FaceList;

static bool add_face_spec(FaceList *list, float size_px, bool bold)
{
    if (!(size_px > 0.0f && size_px <= 256.0f)) return true;
    int32_t s266 = (int32_t)lroundf(size_px * 64.0f);
    if (s266 <= 0) return true;
    uint8_t b = bold ? 1u : 0u;
    for (size_t i = 0; i < list->count; ++i) {
        if (list->items[i].size_26_6 == s266 && list->items[i].bold == b) return true;
    }
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2u : 16u;
        FaceSpec *grown = (FaceSpec *)realloc(list->items, next * sizeof(*grown));
        if (!grown) return false;
        list->items = grown;
        list->cap = next;
    }
    list->items[list->count++] = (FaceSpec){ .size_px = size_px, .size_26_6 = s266, .bold = b };
    return true;
}

static int cmp_face_spec(const void *a, const void *b)
{
    const FaceSpec *fa = (const FaceSpec *)a;
    const FaceSpec *fb = (const FaceSpec *)b;
    if (fa->size_26_6 != fb->size_26_6) return fa->size_26_6 < fb->size_26_6 ? -1 : 1;
    if (fa->bold != fb->bold) return fa->bold < fb->bold ? -1 : 1;
    return 0;
}

static char *read_file_all(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

static bool strncaseeq(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    }
    return true;
}

static void scan_css_block(const char *p, const char *end, FaceList *list)
{
    float sizes[16];
    size_t size_count = 0;
    bool has_bold = false;
    bool has_normal = false;

    const char *cur = p;
    while (cur < end) {
        while (cur < end && (isspace((unsigned char)*cur) || *cur == ';')) ++cur;
        if (cur >= end) break;
        const char *prop_start = cur;
        while (cur < end && *cur != ':' && *cur != ';') ++cur;
        if (cur >= end || *cur != ':') { ++cur; continue; }
        const char *prop_end = cur;
        while (prop_end > prop_start && isspace((unsigned char)prop_end[-1])) --prop_end;
        ++cur;
        while (cur < end && isspace((unsigned char)*cur)) ++cur;
        const char *val_start = cur;
        while (cur < end && *cur != ';') ++cur;
        const char *val_end = cur;
        while (val_end > val_start && isspace((unsigned char)val_end[-1])) --val_end;

        size_t plen = (size_t)(prop_end - prop_start);
        size_t vlen = (size_t)(val_end - val_start);
        if (plen == 9 && strncaseeq(prop_start, "font-size", 9) && vlen >= 3) {
            char tmp[64];
            size_t copy = vlen < sizeof(tmp) - 1u ? vlen : sizeof(tmp) - 1u;
            memcpy(tmp, val_start, copy);
            tmp[copy] = '\0';
            char *ep = NULL;
            float px = strtof(tmp, &ep);
            if (ep && ep > tmp && strncaseeq(ep, "px", 2) && px > 0.0f && size_count < 16u) {
                sizes[size_count++] = px;
            }
        } else if (plen == 11 && strncaseeq(prop_start, "font-weight", 11) && vlen >= 1) {
            if ((vlen >= 4 && strncaseeq(val_start, "bold", 4)) ||
                (vlen >= 3 && isdigit((unsigned char)val_start[0]) && atoi(val_start) >= 600)) {
                has_bold = true;
            } else {
                has_normal = true;
            }
        }
    }

    for (size_t i = 0; i < size_count; ++i) {
        if (has_bold) (void)add_face_spec(list, sizes[i], true);
        if (has_normal || !has_bold) (void)add_face_spec(list, sizes[i], false);
    }
}

static void extract_css_faces(const char *css, size_t len, FaceList *list)
{
    const char *p = css;
    const char *end = css + len;
    while (p < end) {
        const char *open = (const char *)memchr(p, '{', (size_t)(end - p));
        if (!open) break;
        const char *close = (const char *)memchr(open + 1, '}', (size_t)(end - (open + 1)));
        if (!close) break;
        /* Skip nested @media / @keyframes headers by recursing on inner blocks. */
        const char *inner = (const char *)memchr(open + 1, '{', (size_t)(close - (open + 1)));
        if (inner) {
            p = open + 1;
            continue;
        }
        scan_css_block(open + 1, close, list);
        p = close + 1;
    }
}

static void extract_html_faces(const char *html, size_t len, FaceList *list)
{
    const char *p = html;
    const char *end = html + len;
    bool found_style = false;
    while (p < end) {
        const char *lt = (const char *)memchr(p, '<', (size_t)(end - p));
        if (!lt) break;
        if ((size_t)(end - lt) >= 6 && strncaseeq(lt + 1, "style", 5) &&
            (lt[6] == '>' || isspace((unsigned char)lt[6]))) {
            const char *gt = (const char *)memchr(lt + 6, '>', (size_t)(end - (lt + 6)));
            if (!gt) break;
            const char *body = gt + 1;
            const char *close = body;
            while (close < end) {
                const char *c = (const char *)memchr(close, '<', (size_t)(end - close));
                if (!c) { close = end; break; }
                if ((size_t)(end - c) >= 8 && strncaseeq(c, "</style>", 8)) {
                    close = c;
                    break;
                }
                close = c + 1;
            }
            extract_css_faces(body, (size_t)(close - body), list);
            found_style = true;
            p = close < end ? close + 8 : end;
        } else {
            p = lt + 1;
        }
    }
    if (!found_style) extract_css_faces(html, len, list);
}

static bool parse_sizes_arg(const char *arg, FaceList *list)
{
    const char *p = arg;
    while (*p) {
        while (*p && (*p == ',' || isspace((unsigned char)*p))) ++p;
        if (!*p) break;
        char *ep = NULL;
        float px = strtof(p, &ep);
        if (!ep || ep == p || px <= 0.0f) return false;
        p = ep;
        bool bold = false;
        if (*p == 'b' || *p == 'B') { bold = true; ++p; }
        if (!add_face_spec(list, px, bold)) return false;
    }
    return true;
}

static void fill_font_metrics(FT_Face face, float size, AsterFontMetrics *out)
{
    AsterFontMetrics r = { .ex = size * 0.5f, .ch = size * 0.5f, .cap = size * 0.7f, .ic = size };
    float scale = size / (float)face->units_per_EM;
    r.ascent = (float)face->ascender * scale;
    r.descent = (float)(-face->descender) * scale;
    r.line_height = (float)face->height * scale;
    if (r.line_height <= 0.0f) r.line_height = r.ascent + r.descent;

    TT_OS2 *os2 = (TT_OS2 *)FT_Get_Sfnt_Table(face, FT_SFNT_OS2);
    if (os2 && os2->version != 0xffff && os2->version >= 2 && os2->sxHeight > 0) {
        r.ex = (float)os2->sxHeight * scale;
    } else {
        FT_UInt g = FT_Get_Char_Index(face, 'x');
        if (g && FT_Load_Glyph(face, g, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0)
            r.ex = (float)face->glyph->metrics.horiBearingY * scale;
    }
    if (os2 && os2->version != 0xffff && os2->version >= 2 && os2->sCapHeight > 0) {
        r.cap = (float)os2->sCapHeight * scale;
    } else {
        FT_UInt g = FT_Get_Char_Index(face, 'H');
        if (g && FT_Load_Glyph(face, g, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0)
            r.cap = (float)face->glyph->metrics.horiBearingY * scale;
    }
    {
        FT_UInt g = FT_Get_Char_Index(face, '0');
        if (g && FT_Load_Glyph(face, g, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0)
            r.ch = (float)face->glyph->metrics.horiAdvance * scale;
    }
    {
        FT_UInt g = FT_Get_Char_Index(face, 0x6c34u);
        if (g && FT_Load_Glyph(face, g, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0)
            r.ic = (float)face->glyph->metrics.horiAdvance * scale;
    }
    r.average = (os2 && os2->version != 0xffff && os2->xAvgCharWidth > 0)
        ? (float)os2->xAvgCharWidth * scale : r.ch;
    r.max_advance = fmaxf(r.average, (float)face->max_advance_width * scale);
    *out = r;
}

typedef struct {
    uint8_t *data;
    size_t len, cap;
} ByteBuf;

static bool buf_append(ByteBuf *b, const void *src, size_t n)
{
    if (b->len + n > b->cap) {
        size_t next = b->cap ? b->cap * 2u : 4096u;
        while (next < b->len + n) next *= 2u;
        uint8_t *grown = (uint8_t *)realloc(b->data, next);
        if (!grown) return false;
        b->data = grown;
        b->cap = next;
    }
    if (n) memcpy(b->data + b->len, src, n);
    b->len += n;
    return true;
}

static bool buf_align4(ByteBuf *b)
{
    uint8_t zeros[4] = {0, 0, 0, 0};
    size_t rem = b->len & 3u;
    if (!rem) return true;
    return buf_append(b, zeros, 4u - rem);
}

int main(int argc, char **argv)
{
    const char *ttf_path = NULL;
    const char *out_path = NULL;
    const char *sizes_arg = NULL;
    const char *html_paths[64];
    size_t html_count = 0;
    const char *css_paths[64];
    size_t css_count = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--ttf") == 0 && i + 1 < argc) ttf_path = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "--html") == 0 && i + 1 < argc) {
            if (html_count < 64u) html_paths[html_count++] = argv[++i];
            else ++i;
        } else if (strcmp(argv[i], "--css") == 0 && i + 1 < argc) {
            if (css_count < 64u) css_paths[css_count++] = argv[++i];
            else ++i;
        } else if (strcmp(argv[i], "--sizes") == 0 && i + 1 < argc) sizes_arg = argv[++i];
        else {
            fprintf(stderr, "usage: aster-compile-font --ttf FONT.ttf --out FONT.astf [--html file.html ...] [--css file.css ...] [--sizes 11,15b,...]\n");
            return 2;
        }
    }
    if (!ttf_path || !out_path) {
        fprintf(stderr, "aster-compile-font: --ttf and --out are required\n");
        return 2;
    }

    FaceList list = {0};
    for (size_t hi = 0; hi < html_count; ++hi) {
        size_t hlen = 0;
        char *html = read_file_all(html_paths[hi], &hlen);
        if (!html) {
            fprintf(stderr, "aster-compile-font: failed to read %s\n", html_paths[hi]);
            free(list.items);
            return 1;
        }
        extract_html_faces(html, hlen, &list);
        free(html);
    }
    for (size_t ci = 0; ci < css_count; ++ci) {
        size_t clen = 0;
        char *css = read_file_all(css_paths[ci], &clen);
        if (!css) {
            fprintf(stderr, "aster-compile-font: failed to read %s\n", css_paths[ci]);
            free(list.items);
            return 1;
        }
        extract_css_faces(css, clen, &list);
        free(css);
    }
    if (sizes_arg && !parse_sizes_arg(sizes_arg, &list)) {
        fprintf(stderr, "aster-compile-font: invalid --sizes '%s'\n", sizes_arg);
        free(list.items);
        return 2;
    }
    if (!list.count) {
        /* Fallback sensible default set if no sizes found in HTML. */
        const float defaults[] = { 11, 12, 13, 14, 15, 16, 18, 20, 23 };
        for (size_t i = 0; i < sizeof(defaults) / sizeof(defaults[0]); ++i) {
            (void)add_face_spec(&list, defaults[i], false);
            (void)add_face_spec(&list, defaults[i], true);
        }
    }
    qsort(list.items, list.count, sizeof(list.items[0]), cmp_face_spec);

    size_t ttf_len = 0;
    char *ttf_bytes = read_file_all(ttf_path, &ttf_len);
    if (!ttf_bytes || !ttf_len) {
        fprintf(stderr, "aster-compile-font: failed to read font %s\n", ttf_path);
        free(ttf_bytes);
        free(list.items);
        return 1;
    }

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = (size_t)32u * 1024u * 1024u;
    Aster *aster = NULL;
    if (aster_create(&cfg, &aster) != ASTER_OK) {
        fprintf(stderr, "aster-compile-font: aster_create failed\n");
        free(ttf_bytes);
        free(list.items);
        return 1;
    }
    AsterVendorScope scope = { .owner = aster, .tag = &scope };
    AsterVendorScope *prev_scope = aster_vendor_enter(&scope);

    FT_Library lib = NULL;
    FT_Face face = NULL;
    if (FT_Init_FreeType(&lib) != 0) {
        fprintf(stderr, "aster-compile-font: FT_Init_FreeType failed\n");
        aster_vendor_leave(prev_scope);
        aster_destroy(aster);
        free(ttf_bytes);
        free(list.items);
        return 1;
    }
    if (FT_New_Memory_Face(lib, (const FT_Byte *)ttf_bytes, (FT_Long)ttf_len, 0, &face) != 0 ||
        FT_Select_Charmap(face, FT_ENCODING_UNICODE) != 0) {
        fprintf(stderr, "aster-compile-font: failed to open font %s\n", ttf_path);
        if (face) FT_Done_Face(face);
        FT_Done_FreeType(lib);
        aster_vendor_leave(prev_scope);
        aster_destroy(aster);
        free(ttf_bytes);
        free(list.items);
        return 1;
    }

    uint16_t ascii_gid[ASTF_ASCII_COUNT];
    uint16_t max_gid = 0;
    for (unsigned c = 0; c < ASTF_ASCII_COUNT; ++c) {
        FT_UInt g = FT_Get_Char_Index(face, ASTF_ASCII_FIRST + c);
        if (g > UINT16_MAX) g = 0;
        ascii_gid[c] = (uint16_t)g;
        if (g > max_gid) max_gid = (uint16_t)g;
    }

    size_t map_len = (size_t)max_gid + 1u;
    uint8_t *glyph_map = (uint8_t *)malloc(map_len);
    if (!glyph_map) {
        FT_Done_Face(face);
        FT_Done_FreeType(lib);
        free(list.items);
        return 1;
    }
    memset(glyph_map, 0xFF, map_len);
    for (unsigned c = 0; c < ASTF_ASCII_COUNT; ++c) {
        if (ascii_gid[c] != 0 && glyph_map[ascii_gid[c]] == 0xFFu) {
            glyph_map[ascii_gid[c]] = (uint8_t)c;
        }
    }

    AstfHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = ASTF_MAGIC;
    hdr.version = ASTF_VERSION;
    hdr.face_count = (uint16_t)list.count;
    hdr.flags = (FT_HAS_KERNING(face) ? 0u : ASTF_FLAG_NO_KERNING) |
                ((face->style_flags & FT_STYLE_FLAG_BOLD) ? ASTF_FLAG_BOLD_FACE : 0u) |
                ASTF_FLAG_HAS_SHA256;
    hdr.units_per_em = (uint16_t)face->units_per_EM;
    hdr.max_glyph_id = max_gid;
    hdr.bbox_xmin = (int16_t)face->bbox.xMin;
    hdr.bbox_ymin = (int16_t)face->bbox.yMin;
    hdr.bbox_xmax = (int16_t)face->bbox.xMax;
    hdr.bbox_ymax = (int16_t)face->bbox.yMax;
    hdr.ascender = (int16_t)face->ascender;
    hdr.descender = (int16_t)face->descender;
    hdr.height = (int16_t)face->height;
    hdr.glyph_map_off = (uint32_t)sizeof(AstfHeader);

    size_t faces_off = (sizeof(AstfHeader) + map_len + 3u) & ~(size_t)3u;
    hdr.faces_off = (uint32_t)faces_off;

    size_t faces_bytes = list.count * sizeof(AstfFace);
    AstfFace *faces = (AstfFace *)calloc(list.count, sizeof(AstfFace));
    ByteBuf bitmaps = {0};
    if (!faces) {
        free(glyph_map);
        FT_Done_Face(face);
        FT_Done_FreeType(lib);
        free(list.items);
        return 1;
    }

    size_t bitmap_base_off = faces_off + faces_bytes;
    bool ok = true;

    for (size_t fi = 0; fi < list.count && ok; ++fi) {
        const FaceSpec *sp = &list.items[fi];
        AstfFace *af = &faces[fi];
        af->size_26_6 = sp->size_26_6;
        af->bold = sp->bold;
        af->size_px = sp->size_px;
        fill_font_metrics(face, sp->size_px, &af->metrics);

        if (FT_Set_Char_Size(face, 0, sp->size_26_6 < 64 ? 64 : sp->size_26_6, 72, 72) != 0) {
            ok = false;
            break;
        }

        for (unsigned c = 0; c < ASTF_ASCII_COUNT && ok; ++c) {
            uint16_t gid = ascii_gid[c];
            AstfGlyph *ag = &af->glyphs[c];
            ag->glyph_id = gid;
            if (!gid) continue;

            FT_Fixed adv = 0;
            if (FT_Get_Advance(face, gid, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP, &adv) != 0) {
                ok = false;
                break;
            }
            int adv266 = (int)(((int64_t)adv + 512) / 1024);
            if (adv266 < INT16_MIN || adv266 > INT16_MAX) { ok = false; break; }
            ag->advance_26_6 = (int16_t)adv266;

            bool embolden = sp->bold != 0;
            FT_Int32 load_flags = ((sp->size_26_6 < 64 || embolden) ? 0 : FT_LOAD_RENDER) |
                                  FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP;
            if (FT_Load_Glyph(face, gid, load_flags) != 0) { ok = false; break; }
            if (sp->size_26_6 < 64) {
                FT_Matrix scale = { sp->size_26_6 * 1024, 0, 0, sp->size_26_6 * 1024 };
                FT_Outline_Transform(&face->glyph->outline, &scale);
            }
            if (embolden && face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
                FT_Pos xstrength = (FT_Pos)sp->size_26_6 / 32;
                if (xstrength < 16) xstrength = 16;
                FT_Outline_EmboldenXY(&face->glyph->outline, xstrength, 0);
                FT_Outline_Translate(&face->glyph->outline, -(xstrength / 2), 0);
            }
            if (sp->size_26_6 < 64 || embolden) {
                if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0) { ok = false; break; }
            }

            FT_Bitmap *b = &face->glyph->bitmap;
            if (b->width && b->rows) {
                if (b->pixel_mode != FT_PIXEL_MODE_GRAY || b->width > UINT16_MAX || b->rows > UINT16_MAX) {
                    ok = false;
                    break;
                }
                if (!buf_align4(&bitmaps)) { ok = false; break; }
                ag->left = (int16_t)face->glyph->bitmap_left;
                ag->top = (int16_t)face->glyph->bitmap_top;
                ag->width = (uint16_t)b->width;
                ag->height = (uint16_t)b->rows;
                ag->bitmap_off = (uint32_t)(bitmap_base_off + bitmaps.len);

                size_t stride = ((size_t)b->width + 3u) & ~(size_t)3u;
                uint8_t pad[4] = {0, 0, 0, 0};
                const uint8_t *src = b->buffer;
                if (b->pitch < 0) src += (size_t)(b->rows - 1u) * (size_t)(-b->pitch);
                for (unsigned row = 0; row < b->rows; ++row) {
                    if (!buf_append(&bitmaps, src + (ptrdiff_t)row * b->pitch, b->width)) { ok = false; break; }
                    if (stride > b->width && !buf_append(&bitmaps, pad, stride - b->width)) { ok = false; break; }
                }
            }
        }
    }

    if (ok) {
        uint8_t ttf_sha[ASTF_SHA256_SIZE];
        pbt_sha256(ttf_bytes, ttf_len, ttf_sha);
        ByteBuf out = {0};
        hdr.total_bytes = (uint32_t)(bitmap_base_off + bitmaps.len + ASTF_SHA256_SIZE);
        ok = buf_append(&out, &hdr, sizeof(hdr)) &&
             buf_append(&out, glyph_map, map_len) &&
             buf_align4(&out) &&
             buf_append(&out, faces, faces_bytes) &&
             buf_append(&out, bitmaps.data, bitmaps.len) &&
             buf_append(&out, ttf_sha, ASTF_SHA256_SIZE);
        if (ok && out.len == hdr.total_bytes && aster_astf_validate_bytes(out.data, out.len)) {
            FILE *wf = fopen(out_path, "wb");
            if (!wf || fwrite(out.data, 1, out.len, wf) != out.len || fclose(wf) != 0) {
                fprintf(stderr, "aster-compile-font: failed to write %s\n", out_path);
                ok = false;
            } else {
                fprintf(stderr, "aster-compile-font: %s (%zu B, %zu faces:", out_path, out.len, list.count);
                for (size_t fi = 0; fi < list.count; ++fi) {
                    fprintf(stderr, " %.4g%s", list.items[fi].size_px, list.items[fi].bold ? "b" : "");
                }
                fprintf(stderr, ")\n");
            }
        } else {
            ok = false;
        }
        free(out.data);
    }

    free(bitmaps.data);
    free(faces);
    free(glyph_map);
    FT_Done_Face(face);
    FT_Done_FreeType(lib);
    aster_vendor_leave(prev_scope);
    aster_destroy(aster);
    free(ttf_bytes);
    free(list.items);
    return ok ? 0 : 1;
}
