/* Aster | Canvas Context Mux, PNG/JPEG Export, ImageBitmap & Image Source Bridge | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../3d/web3d_internal.h"
#include "../dom/canvas.h"
#include "../dom/image.h"
#include "../image/bitmap_internal.h"
#include "../core/base64.h"
#include "../core/media_internal.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/document.h"
#include "../svg/image_style.h"
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Premultiplied 0xAARRGGBB <-> Straight RGBA8 Pixel Conversion Helpers
 * ========================================================================= */

static void unpremul_argb_to_rgba8(const uint32_t *src_argb, uint32_t src_stride_px,
                                   uint8_t *dst_rgba, uint32_t w, uint32_t h)
{
    uint32_t stride = src_stride_px ? src_stride_px : w;
    for (uint32_t y = 0u; y < h; ++y) {
        const uint32_t *srow = src_argb + (size_t)y * stride;
        uint8_t *drow = dst_rgba + (size_t)y * (size_t)w * 4u;
        for (uint32_t x = 0u; x < w; ++x) {
            uint32_t p = srow[x];
            uint32_t a = p >> 24u;
            uint32_t r = (p >> 16u) & 0xFFu;
            uint32_t g = (p >> 8u) & 0xFFu;
            uint32_t b = p & 0xFFu;
            if (a == 0u) {
                drow[0] = 0u; drow[1] = 0u; drow[2] = 0u; drow[3] = 0u;
            } else if (a == 255u) {
                drow[0] = (uint8_t)r; drow[1] = (uint8_t)g;
                drow[2] = (uint8_t)b; drow[3] = 255u;
            } else {
                uint32_t sr = (r * 255u + (a >> 1u)) / a;
                uint32_t sg = (g * 255u + (a >> 1u)) / a;
                uint32_t sb = (b * 255u + (a >> 1u)) / a;
                drow[0] = (uint8_t)(sr > 255u ? 255u : sr);
                drow[1] = (uint8_t)(sg > 255u ? 255u : sg);
                drow[2] = (uint8_t)(sb > 255u ? 255u : sb);
                drow[3] = (uint8_t)a;
            }
            drow += 4u;
        }
    }
}

static void rgba8_to_premul_argb(const uint8_t *src_rgba, bool already_premul,
                                 uint32_t *dst_argb, size_t pixel_count)
{
    for (size_t i = 0u; i < pixel_count; ++i) {
        uint32_t r = src_rgba[i * 4u + 0u];
        uint32_t g = src_rgba[i * 4u + 1u];
        uint32_t b = src_rgba[i * 4u + 2u];
        uint32_t a = src_rgba[i * 4u + 3u];
        uint32_t pr, pg, pb;
        if (a == 0u) {
            pr = pg = pb = 0u;
        } else if (already_premul || a == 255u) {
            pr = r > a ? a : r;
            pg = g > a ? a : g;
            pb = b > a ? a : b;
        } else {
            pr = (r * a + 127u) / 255u;
            pg = (g * a + 127u) / 255u;
            pb = (b * a + 127u) / 255u;
        }
        dst_argb[i] = (a << 24u) | (pr << 16u) | (pg << 8u) | pb;
    }
}

/* =========================================================================
 * Pure-C11 Budgeted PNG Encoder (RGBA8 -> Valid ISO/IEC 15948 PNG)
 * ========================================================================= */

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24u);
    p[1] = (uint8_t)(v >> 16u);
    p[2] = (uint8_t)(v >> 8u);
    p[3] = (uint8_t)v;
}

static uint32_t png_crc32(const uint8_t *data, size_t len)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0u; i < len; ++i) {
        c ^= data[i];
        for (int k = 0; k < 8; ++k) {
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
        }
    }
    return c ^ 0xFFFFFFFFu;
}

static AsterStatus encode_png_rgba8(Aster *owner, const uint8_t *rgba, uint32_t w, uint32_t h,
                                    uint8_t **out_bytes, size_t *out_len)
{
    *out_bytes = NULL;
    *out_len = 0u;
    if (!owner || !rgba || !w || !h) return ASTER_INVALID;
    if ((uint64_t)w * 4u + 1u > SIZE_MAX / (size_t)h) return ASTER_LIMIT;

    size_t row_len = (size_t)w * 4u + 1u;
    size_t raw_len = row_len * (size_t)h;
    size_t blocks = (raw_len + 65534u) / 65535u;
    if (blocks == 0u) blocks = 1u;
    if (raw_len > SIZE_MAX - (blocks * 5u + 64u)) return ASTER_LIMIT;

    size_t zlib_len = 2u + raw_len + blocks * 5u + 4u;
    size_t total = 8u + (12u + 13u) + (12u + zlib_len) + 12u;
    uint8_t *out = (uint8_t *)aster_allocate(owner, total);
    if (!out) return ASTER_NOMEM;

    static const uint8_t sig[8] = { 137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u };
    memcpy(out, sig, 8u);
    size_t pos = 8u;

    /* IHDR chunk */
    write_be32(out + pos, 13u); pos += 4u;
    size_t ihdr_start = pos;
    memcpy(out + pos, "IHDR", 4u); pos += 4u;
    write_be32(out + pos, w); pos += 4u;
    write_be32(out + pos, h); pos += 4u;
    out[pos++] = 8u; /* bit depth */
    out[pos++] = 6u; /* color type: RGBA */
    out[pos++] = 0u; /* compression */
    out[pos++] = 0u; /* filter */
    out[pos++] = 0u; /* interlace */
    write_be32(out + pos, png_crc32(out + ihdr_start, 17u)); pos += 4u;

    /* IDAT chunk */
    write_be32(out + pos, (uint32_t)zlib_len); pos += 4u;
    size_t idat_start = pos;
    memcpy(out + pos, "IDAT", 4u); pos += 4u;
    out[pos++] = 0x78u;
    out[pos++] = 0x01u;

    uint32_t s1 = 1u, s2 = 0u;
    size_t row = 0u, col = 0u, rem = raw_len;
    while (rem > 0u) {
        uint16_t chunk = (uint16_t)(rem > 65535u ? 65535u : rem);
        rem -= chunk;
        out[pos++] = (rem == 0u) ? 1u : 0u;
        out[pos++] = (uint8_t)(chunk & 0xFFu);
        out[pos++] = (uint8_t)(chunk >> 8u);
        uint16_t nlen = (uint16_t)~chunk;
        out[pos++] = (uint8_t)(nlen & 0xFFu);
        out[pos++] = (uint8_t)(nlen >> 8u);

        for (uint16_t i = 0u; i < chunk; ++i) {
            uint8_t b = (col == 0u) ? 0u : rgba[row * (size_t)w * 4u + (col - 1u)];
            if (++col == row_len) { col = 0u; ++row; }
            out[pos++] = b;
            s1 += b;
            if (s1 >= 65521u) s1 -= 65521u;
            s2 += s1;
            if (s2 >= 65521u) s2 -= 65521u;
        }
    }
    write_be32(out + pos, (s2 << 16u) | s1); pos += 4u;
    write_be32(out + pos, png_crc32(out + idat_start, 4u + zlib_len)); pos += 4u;

    /* IEND chunk */
    write_be32(out + pos, 0u); pos += 4u;
    memcpy(out + pos, "IEND", 4u);
    write_be32(out + pos + 4u, png_crc32(out + pos, 4u));
    pos += 8u;

    *out_bytes = out;
    *out_len = pos;
    return ASTER_OK;
}

/* =========================================================================
 * Pure-C11 Budgeted Baseline JFIF JPEG Encoder (ITU-T T.81 Annex K)
 * ========================================================================= */

static const uint8_t jpeg_zz_to_natural[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

static const uint8_t jpeg_std_lum_quant[64] = {
    16, 11, 10, 16,  24,  40,  51,  61,
    12, 12, 14, 19,  26,  58,  60,  55,
    14, 13, 16, 24,  40,  57,  69,  56,
    14, 17, 22, 29,  51,  87,  80,  62,
    18, 22, 37, 56,  68, 109, 103,  77,
    24, 35, 55, 64,  81, 104, 113,  92,
    49, 64, 78, 87, 103, 121, 120, 101,
    72, 92, 95, 98, 112, 100, 103,  99
};

static const uint8_t jpeg_std_chr_quant[64] = {
    17, 18, 24, 47, 99, 99, 99, 99,
    18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99,
    47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99
};

static const uint8_t jpeg_dc_lum_bits[16] = { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0 };
static const uint8_t jpeg_dc_lum_vals[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };
static const uint8_t jpeg_dc_chr_bits[16] = { 0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0 };
static const uint8_t jpeg_dc_chr_vals[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };

static const uint8_t jpeg_ac_lum_bits[16] = { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d };
static const uint8_t jpeg_ac_lum_vals[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

static const uint8_t jpeg_ac_chr_bits[16] = { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77 };
static const uint8_t jpeg_ac_chr_vals[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

typedef struct {
    Aster   *owner;
    uint8_t *data;
    size_t   len;
    size_t   cap;
    uint32_t bit_buf;
    int      bit_cnt;
    bool     oom;
} JpegWriter;

static bool jw_reserve(JpegWriter *w, size_t extra)
{
    if (w->oom) return false;
    if (extra <= w->cap - w->len) return true;
    size_t ncap = w->cap ? w->cap : 4096u;
    while (ncap - w->len < extra) {
        if (ncap > SIZE_MAX / 2u) { w->oom = true; return false; }
        ncap *= 2u;
    }
    uint8_t *nb = w->data
        ? (uint8_t *)aster_reallocate(w->owner, w->data, ncap)
        : (uint8_t *)aster_allocate(w->owner, ncap);
    if (!nb) { w->oom = true; return false; }
    w->data = nb;
    w->cap  = ncap;
    return true;
}

static void jw_put_byte(JpegWriter *w, uint8_t b)
{
    if (jw_reserve(w, 1u)) w->data[w->len++] = b;
}

static void jw_put_bytes(JpegWriter *w, const void *src, size_t n)
{
    if (n && jw_reserve(w, n)) {
        memcpy(w->data + w->len, src, n);
        w->len += n;
    }
}

static void jw_put_be16(JpegWriter *w, uint16_t v)
{
    uint8_t b[2] = { (uint8_t)(v >> 8u), (uint8_t)(v & 0xFFu) };
    jw_put_bytes(w, b, 2u);
}

static void jw_put_bits(JpegWriter *w, uint16_t bits, int nbits)
{
    if (nbits <= 0 || w->oom) return;
    w->bit_buf = (w->bit_buf << nbits) | ((uint32_t)bits & ((1u << nbits) - 1u));
    w->bit_cnt += nbits;
    while (w->bit_cnt >= 8) {
        w->bit_cnt -= 8;
        uint8_t b = (uint8_t)((w->bit_buf >> w->bit_cnt) & 0xFFu);
        jw_put_byte(w, b);
        if (b == 0xFFu) jw_put_byte(w, 0x00u);
    }
}

static void jw_build_huff(const uint8_t bits[16], const uint8_t *vals,
                          uint16_t codes[256], uint8_t lens[256])
{
    memset(codes, 0, 256u * sizeof(uint16_t));
    memset(lens, 0, 256u * sizeof(uint8_t));
    uint16_t code = 0u;
    int idx = 0;
    for (int l = 1; l <= 16; ++l) {
        for (int i = 0; i < (int)bits[l - 1]; ++i) {
            uint8_t sym = vals[idx++];
            codes[sym] = code++;
            lens[sym]  = (uint8_t)l;
        }
        code = (uint16_t)(code << 1u);
    }
}

static int jpeg_bit_cat(int v)
{
    unsigned av = (unsigned)(v < 0 ? -v : v);
    int cat = 0;
    while (av) { ++cat; av >>= 1u; }
    return cat;
}

static void jpeg_encode_du(JpegWriter *w, const float block[64], const float basis[8][8],
                           const uint8_t qtab_zz[64], int *prev_dc,
                           const uint16_t dc_codes[256], const uint8_t dc_lens[256],
                           const uint16_t ac_codes[256], const uint8_t ac_lens[256])
{
    float tmp[64], dct[64];
    for (int r = 0; r < 8; ++r) {
        for (int u = 0; u < 8; ++u) {
            float s = 0.0f;
            for (int x = 0; x < 8; ++x) s += block[r * 8 + x] * basis[u][x];
            tmp[r * 8 + u] = s;
        }
    }
    for (int v = 0; v < 8; ++v) {
        for (int u = 0; u < 8; ++u) {
            float s = 0.0f;
            for (int y = 0; y < 8; ++y) s += basis[v][y] * tmp[y * 8 + u];
            dct[v * 8 + u] = s;
        }
    }
    int zz[64];
    for (int k = 0; k < 64; ++k) {
        zz[k] = (int)lroundf(dct[jpeg_zz_to_natural[k]] / (float)qtab_zz[k]);
    }
    int diff = zz[0] - *prev_dc;
    *prev_dc = zz[0];
    int dcat = jpeg_bit_cat(diff);
    jw_put_bits(w, dc_codes[dcat], dc_lens[dcat]);
    if (dcat > 0) {
        uint16_t dbits = (uint16_t)(diff > 0 ? diff : (diff + (1 << dcat) - 1));
        jw_put_bits(w, dbits, dcat);
    }
    int last_nz = 63;
    while (last_nz > 0 && zz[last_nz] == 0) --last_nz;
    int run = 0;
    for (int k = 1; k <= last_nz; ++k) {
        if (zz[k] == 0) {
            ++run;
            continue;
        }
        while (run >= 16) {
            jw_put_bits(w, ac_codes[0xF0], ac_lens[0xF0]);
            run -= 16;
        }
        int acat = jpeg_bit_cat(zz[k]);
        uint8_t sym = (uint8_t)((run << 4) | acat);
        jw_put_bits(w, ac_codes[sym], ac_lens[sym]);
        uint16_t abits = (uint16_t)(zz[k] > 0 ? zz[k] : (zz[k] + (1 << acat) - 1));
        jw_put_bits(w, abits, acat);
        run = 0;
    }
    if (last_nz < 63) {
        jw_put_bits(w, ac_codes[0x00], ac_lens[0x00]);
    }
}

static void jw_put_dht_table(JpegWriter *w, uint8_t tc_th,
                             const uint8_t bits[16], const uint8_t *vals, size_t nvals)
{
    jw_put_byte(w, 0xFFu);
    jw_put_byte(w, 0xC4u);
    jw_put_be16(w, (uint16_t)(2u + 1u + 16u + nvals));
    jw_put_byte(w, tc_th);
    jw_put_bytes(w, bits, 16u);
    jw_put_bytes(w, vals, nvals);
}

static AsterStatus encode_jpeg_rgba8(Aster *owner, const uint8_t *rgba, uint32_t w, uint32_t h,
                                     double quality, uint8_t **out_bytes, size_t *out_len)
{
    *out_bytes = NULL;
    *out_len = 0u;
    if (!owner || !rgba || !w || !h) return ASTER_INVALID;
    if (w > 65535u || h > 65535u) return ASTER_LIMIT;

    int q = (int)lround(quality * 100.0);
    if (q < 1) q = 1;
    if (q > 100) q = 100;
    int scale = (q < 50) ? (5000 / q) : (200 - q * 2);

    uint8_t qlum_zz[64], qchr_zz[64];
    for (int k = 0; k < 64; ++k) {
        uint8_t nat = jpeg_zz_to_natural[k];
        int lv = ((int)jpeg_std_lum_quant[nat] * scale + 50) / 100;
        int cv = ((int)jpeg_std_chr_quant[nat] * scale + 50) / 100;
        qlum_zz[k] = (uint8_t)(lv < 1 ? 1 : (lv > 255 ? 255 : lv));
        qchr_zz[k] = (uint8_t)(cv < 1 ? 1 : (cv > 255 ? 255 : cv));
    }

    float basis[8][8];
    const float pi = 3.14159265358979323846f;
    for (int u = 0; u < 8; ++u) {
        float cu = (u == 0) ? (0.5f * 0.7071067811865475f) : 0.5f;
        for (int x = 0; x < 8; ++x) {
            basis[u][x] = cu * cosf(((float)(2 * x + 1) * (float)u * pi) / 16.0f);
        }
    }

    uint16_t dc_l_c[256], dc_c_c[256], ac_l_c[256], ac_c_c[256];
    uint8_t  dc_l_l[256], dc_c_l[256], ac_l_l[256], ac_c_l[256];
    jw_build_huff(jpeg_dc_lum_bits, jpeg_dc_lum_vals, dc_l_c, dc_l_l);
    jw_build_huff(jpeg_dc_chr_bits, jpeg_dc_chr_vals, dc_c_c, dc_c_l);
    jw_build_huff(jpeg_ac_lum_bits, jpeg_ac_lum_vals, ac_l_c, ac_l_l);
    jw_build_huff(jpeg_ac_chr_bits, jpeg_ac_chr_vals, ac_c_c, ac_c_l);

    JpegWriter jw;
    memset(&jw, 0, sizeof(jw));
    jw.owner = owner;

    /* SOI + APP0 (JFIF 1.01) */
    static const uint8_t jfif_hdr[20] = {
        0xFFu, 0xD8u,
        0xFFu, 0xE0u, 0x00u, 0x10u, 'J', 'F', 'I', 'F', 0x00u,
        0x01u, 0x01u, 0x00u, 0x00u, 0x01u, 0x00u, 0x01u, 0x00u, 0x00u
    };
    jw_put_bytes(&jw, jfif_hdr, sizeof(jfif_hdr));

    /* DQT (tables 0 and 1 in single segment) */
    jw_put_byte(&jw, 0xFFu); jw_put_byte(&jw, 0xDBu);
    jw_put_be16(&jw, 2u + 65u + 65u);
    jw_put_byte(&jw, 0x00u); jw_put_bytes(&jw, qlum_zz, 64u);
    jw_put_byte(&jw, 0x01u); jw_put_bytes(&jw, qchr_zz, 64u);

    /* SOF0 (Baseline DCT, 3 components YCbCr 4:4:4) */
    jw_put_byte(&jw, 0xFFu); jw_put_byte(&jw, 0xC0u);
    jw_put_be16(&jw, 17u);
    jw_put_byte(&jw, 8u);
    jw_put_be16(&jw, (uint16_t)h);
    jw_put_be16(&jw, (uint16_t)w);
    jw_put_byte(&jw, 3u);
    jw_put_byte(&jw, 1u); jw_put_byte(&jw, 0x11u); jw_put_byte(&jw, 0u);
    jw_put_byte(&jw, 2u); jw_put_byte(&jw, 0x11u); jw_put_byte(&jw, 1u);
    jw_put_byte(&jw, 3u); jw_put_byte(&jw, 0x11u); jw_put_byte(&jw, 1u);

    /* DHT (4 tables: DC0, AC0, DC1, AC1) */
    jw_put_dht_table(&jw, 0x00u, jpeg_dc_lum_bits, jpeg_dc_lum_vals, sizeof(jpeg_dc_lum_vals));
    jw_put_dht_table(&jw, 0x10u, jpeg_ac_lum_bits, jpeg_ac_lum_vals, sizeof(jpeg_ac_lum_vals));
    jw_put_dht_table(&jw, 0x01u, jpeg_dc_chr_bits, jpeg_dc_chr_vals, sizeof(jpeg_dc_chr_vals));
    jw_put_dht_table(&jw, 0x11u, jpeg_ac_chr_bits, jpeg_ac_chr_vals, sizeof(jpeg_ac_chr_vals));

    /* SOS */
    static const uint8_t sos_hdr[14] = {
        0xFFu, 0xDAu, 0x00u, 0x0Cu, 0x03u,
        0x01u, 0x00u, 0x02u, 0x11u, 0x03u, 0x11u,
        0x00u, 0x3Fu, 0x00u
    };
    jw_put_bytes(&jw, sos_hdr, sizeof(sos_hdr));

    int dc_y = 0, dc_cb = 0, dc_cr = 0;
    float blk_y[64], blk_cb[64], blk_cr[64];
    for (uint32_t by = 0u; by < h && !jw.oom; by += 8u) {
        for (uint32_t bx = 0u; bx < w && !jw.oom; bx += 8u) {
            for (uint32_t dy = 0u; dy < 8u; ++dy) {
                uint32_t sy = (by + dy < h) ? (by + dy) : (h - 1u);
                for (uint32_t dx = 0u; dx < 8u; ++dx) {
                    uint32_t sx = (bx + dx < w) ? (bx + dx) : (w - 1u);
                    const uint8_t *px = rgba + ((size_t)sy * (size_t)w + (size_t)sx) * 4u;
                    /* Composite straight RGBA over opaque black per HTML Canvas JPEG spec */
                    uint32_t a = px[3];
                    float r = (float)((px[0] * a + 127u) / 255u);
                    float g = (float)((px[1] * a + 127u) / 255u);
                    float b = (float)((px[2] * a + 127u) / 255u);
                    uint32_t idx = dy * 8u + dx;
                    blk_y[idx]  =  0.299000f * r + 0.587000f * g + 0.114000f * b - 128.0f;
                    blk_cb[idx] = -0.168736f * r - 0.331264f * g + 0.500000f * b;
                    blk_cr[idx] =  0.500000f * r - 0.418688f * g - 0.081312f * b;
                }
            }
            jpeg_encode_du(&jw, blk_y,  basis, qlum_zz, &dc_y,  dc_l_c, dc_l_l, ac_l_c, ac_l_l);
            jpeg_encode_du(&jw, blk_cb, basis, qchr_zz, &dc_cb, dc_c_c, dc_c_l, ac_c_c, ac_c_l);
            jpeg_encode_du(&jw, blk_cr, basis, qchr_zz, &dc_cr, dc_c_c, dc_c_l, ac_c_c, ac_c_l);
        }
    }
    if (jw.bit_cnt > 0) {
        int pad = 8 - jw.bit_cnt;
        jw_put_bits(&jw, (uint16_t)((1u << pad) - 1u), pad);
    }
    jw_put_byte(&jw, 0xFFu);
    jw_put_byte(&jw, 0xD9u);

    if (jw.oom) {
        if (jw.data) aster_free(owner, jw.data);
        return ASTER_NOMEM;
    }
    *out_bytes = jw.data;
    *out_len   = jw.len;
    return ASTER_OK;
}

/* =========================================================================
 * ImageBitmap Class & Image Source Straight-RGBA8 Extraction
 * ========================================================================= */

typedef struct {
    AsterBitmap *bitmap;        /* Premultiplied 0xAARRGGBB for 2D drawImage / compositor */
    uint8_t     *straight_rgba; /* Exact RGBA8 pixels for WebGL/WebGPU upload */
    Aster       *owner;
    uint32_t     width;
    uint32_t     height;
    bool         closed;
} ScriptImageBitmap;

typedef struct {
    AsterScript *script;
    JSValue      orig_get_context;
    JSValue      image_bitmap_proto;
} CanvasExportBinding;

static JSClassID image_bitmap_class;

static void image_bitmap_release_storage(ScriptImageBitmap *ib)
{
    if (!ib) return;
    if (ib->bitmap) {
        aster_bitmap_release(ib->bitmap);
        ib->bitmap = NULL;
    }
    if (ib->straight_rgba && ib->owner) {
        aster_free(ib->owner, ib->straight_rgba);
        ib->straight_rgba = NULL;
    }
    ib->width  = 0u;
    ib->height = 0u;
    ib->closed = true;
}

static void image_bitmap_finalize(JSRuntime *rt, JSValue val)
{
    ScriptImageBitmap *ib = (ScriptImageBitmap *)JS_GetOpaque(val, image_bitmap_class);
    if (!ib) return;
    image_bitmap_release_storage(ib);
    js_free_rt(rt, ib);
}

static JSValue image_bitmap_dim_get(JSContext *ctx, JSValueConst this_val, int is_height)
{
    ScriptImageBitmap *ib = (ScriptImageBitmap *)JS_GetOpaque2(ctx, this_val, image_bitmap_class);
    if (!ib) return JS_EXCEPTION;
    if (ib->closed) return JS_NewUint32(ctx, 0u);
    return JS_NewUint32(ctx, is_height ? ib->height : ib->width);
}

static JSValue image_bitmap_close(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptImageBitmap *ib = (ScriptImageBitmap *)JS_GetOpaque2(ctx, this_val, image_bitmap_class);
    if (!ib) return JS_EXCEPTION;
    image_bitmap_release_storage(ib);
    return JS_UNDEFINED;
}

static JSValue image_bitmap_illegal_ctor(JSContext *ctx, JSValueConst new_target,
                                         int argc, JSValueConst *argv)
{
    (void)new_target; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

bool script_is_image_bitmap(JSContext *ctx, JSValueConst val, AsterBitmap **out_borrowed)
{
    (void)ctx;
    if (out_borrowed) *out_borrowed = NULL;
    if (!JS_IsObject(val) || !image_bitmap_class) return false;
    ScriptImageBitmap *ib = (ScriptImageBitmap *)JS_GetOpaque(val, image_bitmap_class);
    if (!ib) return false;
    if (out_borrowed) *out_borrowed = ib->closed ? NULL : ib->bitmap;
    return true;
}

static AsterStatus bitmap_to_rgba8_owned(Aster *owner, const AsterBitmap *bmp,
                                         uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h)
{
    if (!owner || !bmp || !bmp->width || !bmp->height || !bmp->pixels) return ASTER_INVALID;
    if ((uint64_t)bmp->width * (uint64_t)bmp->height > SIZE_MAX / 4u) return ASTER_LIMIT;
    size_t nbytes = (size_t)bmp->width * (size_t)bmp->height * 4u;
    uint8_t *rgba = (uint8_t *)aster_allocate(owner, nbytes);
    if (!rgba) return ASTER_NOMEM;
    unpremul_argb_to_rgba8(bmp->pixels, bmp->width, rgba, bmp->width, bmp->height);
    *out_rgba = rgba;
    *out_w    = bmp->width;
    *out_h    = bmp->height;
    return ASTER_OK;
}

#if SVG_ENABLE && XML_ENABLE
static AsterStatus rasterize_svg_doc_rgba8(Aster *owner, AsterDocument *svg_doc,
                                           uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h)
{
    if (!owner || !svg_doc) return ASTER_INVALID;
    double vw = 0.0, vh = 0.0;
    AsterImageSize nsz = {0u, 0u};
    if (svg_image_natural_size(svg_doc, &nsz) == ASTER_OK && nsz.width && nsz.height) {
        vw = (double)nsz.width;
        vh = (double)nsz.height;
    } else if (svg_image_concrete_size(svg_doc, 300.0, 150.0, &vw, &vh) != ASTER_OK) {
        return ASTER_INVALID;
    }
    if (!isfinite(vw) || !isfinite(vh) || vw <= 0.0 || vh <= 0.0 ||
        ceil(vw) > 16384.0 || ceil(vh) > 16384.0) {
        return ASTER_INVALID;
    }
    uint32_t iw = (uint32_t)ceil(vw);
    uint32_t ih = (uint32_t)ceil(vh);
    CanvasPaint *tile = NULL;
    AsterStatus st = canvas_paint_create(owner, iw, ih, &tile);
    if (st != ASTER_OK) return st;
    CanvasPaintState state = canvas_paint_state(tile);
    state.transform = (CanvasMatrix){ (double)iw / vw, 0.0, 0.0, (double)ih / vh, 0.0, 0.0 };
    st = canvas_paint_set_state(tile, &state);
    CanvasImageRect rect = { 0.0, 0.0, vw, vh, 0.0, 0.0, vw, vh };
    if (st == ASTER_OK) st = canvas_paint_vector(tile, svg_doc, vw, vh, &rect);
    AsterBitmap *bmp = NULL;
    if (st == ASTER_OK) st = canvas_paint_snapshot(tile, &bmp);
    canvas_paint_destroy(tile);
    if (st != ASTER_OK) return st;
    if (!bmp) {
        size_t nb = (size_t)iw * (size_t)ih * 4u;
        uint8_t *z = (uint8_t *)aster_allocate(owner, nb);
        if (!z) return ASTER_NOMEM;
        memset(z, 0, nb);
        *out_rgba = z; *out_w = iw; *out_h = ih;
        return ASTER_OK;
    }
    st = bitmap_to_rgba8_owned(owner, bmp, out_rgba, out_w, out_h);
    aster_bitmap_release(bmp);
    return st;
}
#endif

static bool try_extract_blob_bytes(JSContext *ctx, AsterScript *s, JSValueConst val,
                                   JSValue *out_ab, const uint8_t **out_ptr, size_t *out_len)
{
    *out_ab = JS_UNDEFINED;
    *out_ptr = NULL;
    *out_len = 0u;
    if (!s || !JS_IsObject(val) || !JS_IsObject(s->helpers)) return false;

    JSValue net = JS_GetPropertyStr(ctx, s->helpers, "network");
    if (!JS_IsObject(net)) { JS_FreeValue(ctx, net); return false; }
    JSValue blobs = JS_GetPropertyStr(ctx, net, "blobs");
    JS_FreeValue(ctx, net);
    if (!JS_IsObject(blobs)) { JS_FreeValue(ctx, blobs); return false; }

    JSAtom get_atom = JS_NewAtom(ctx, "get");
    JSValue info = JS_Invoke(ctx, blobs, get_atom, 1, &val);
    JS_FreeAtom(ctx, get_atom);
    JS_FreeValue(ctx, blobs);
    if (JS_IsException(info) || !JS_IsObject(info)) {
        if (JS_IsException(info)) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, info);
        return false;
    }
    JSValue u8 = JS_GetPropertyStr(ctx, info, "bytes");
    JS_FreeValue(ctx, info);
    if (!JS_IsObject(u8)) { JS_FreeValue(ctx, u8); return false; }

    size_t off = 0u, blen = 0u, bpe = 0u, total = 0u;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, u8, &off, &blen, &bpe);
    JS_FreeValue(ctx, u8);
    if (JS_IsException(ab)) { JS_FreeValue(ctx, JS_GetException(ctx)); return false; }
    uint8_t *raw = JS_GetArrayBuffer(ctx, &total, ab);
    if (!raw || off > total || blen > total - off) {
        JS_FreeValue(ctx, ab);
        return false;
    }
    *out_ab  = ab;
    *out_ptr = raw + off;
    *out_len = blen;
    return true;
}

static AsterStatus extract_source_internal(JSContext *ctx, JSValueConst js_source, bool allow_blob,
                                           uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h)
{
    if (!ctx || !out_rgba || !out_w || !out_h) return ASTER_INVALID;
    *out_rgba = NULL; *out_w = 0u; *out_h = 0u;

    AsterScript *s = script_context(ctx);
    if (!s || !s->owner) return ASTER_CLOSED;
    Aster *owner = s->owner;

    if (!JS_IsObject(js_source)) {
        JS_ThrowTypeError(ctx, "Image source must be an object");
        return ASTER_INVALID;
    }

    /* 1. ImageBitmap */
    if (image_bitmap_class) {
        ScriptImageBitmap *ib = (ScriptImageBitmap *)JS_GetOpaque(js_source, image_bitmap_class);
        if (ib) {
            if (ib->closed || !ib->width || !ib->height) {
                script_dom_error(ctx, "InvalidStateError", "ImageBitmap is detached");
                return ASTER_INVALID;
            }
            if (ib->straight_rgba) {
                size_t nb = (size_t)ib->width * (size_t)ib->height * 4u;
                uint8_t *cp = (uint8_t *)aster_allocate(owner, nb);
                if (!cp) { JS_ThrowOutOfMemory(ctx); return ASTER_NOMEM; }
                memcpy(cp, ib->straight_rgba, nb);
                *out_rgba = cp; *out_w = ib->width; *out_h = ib->height;
                return ASTER_OK;
            }
            if (ib->bitmap) {
                AsterStatus st = bitmap_to_rgba8_owned(owner, ib->bitmap, out_rgba, out_w, out_h);
                if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
                return st;
            }
            script_dom_error(ctx, "InvalidStateError", "ImageBitmap is detached");
            return ASTER_INVALID;
        }
    }

    /* 2. DOM Nodes: <canvas> (2D/WebGL1/WebGL2/WebGPU), <img>, <svg>, <video> */
    ScriptNode *sb = script_binding(s, js_source);
    if (sb && sb->node) {
        AsterNode *node = sb->node;
        if (dom_is(node, "canvas")) {
            uint32_t w = dom_canvas_dimension(node, false);
            uint32_t h = dom_canvas_dimension(node, true);
            if (!w || !h) {
                script_dom_error(ctx, "InvalidStateError", "Source canvas has zero width or height");
                return ASTER_INVALID;
            }
            if (dom_canvas_any_lost(node)) {
                size_t nb = (size_t)w * (size_t)h * 4u;
                uint8_t *z = (uint8_t *)aster_allocate(owner, nb);
                if (!z) { JS_ThrowOutOfMemory(ctx); return ASTER_NOMEM; }
                memset(z, 0, nb);
                *out_rgba = z; *out_w = w; *out_h = h;
                return ASTER_OK;
            }
            AsterBitmap *bmp = NULL;
            AsterStatus st = dom_canvas_any_snapshot(node, false, &bmp);
            if (st != ASTER_OK || !bmp) {
                if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
                else script_dom_error(ctx, "InvalidStateError", "Failed to snapshot canvas");
                return st != ASTER_OK ? st : ASTER_INVALID;
            }
            st = bitmap_to_rgba8_owned(owner, bmp, out_rgba, out_w, out_h);
            aster_bitmap_release(bmp);
            if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
            return st;
        }
        if (dom_is(node, "img")) {
            if (dom_image_broken(node) || !dom_image_complete(node) || !dom_image_has_content(node)) {
                script_dom_error(ctx, "InvalidStateError", "HTMLImageElement is not ready or broken");
                return ASTER_INVALID;
            }
#if SVG_ENABLE && XML_ENABLE
            AsterDocument *vec = dom_image_vector(node);
            if (vec) {
                AsterStatus vst = rasterize_svg_doc_rgba8(owner, vec, out_rgba, out_w, out_h);
                if (vst == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
                else if (vst != ASTER_OK) script_dom_error(ctx, "InvalidStateError", "SVG image decode failed");
                return vst;
            }
#endif
            AsterBitmap *bmp = dom_image_ensure_resolution(node, UINT32_MAX, UINT32_MAX);
            if (!bmp) {
                script_dom_error(ctx, "InvalidStateError", "HTMLImageElement has no bitmap");
                return ASTER_INVALID;
            }
            AsterStatus st = bitmap_to_rgba8_owned(owner, bmp, out_rgba, out_w, out_h);
            if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
            return st;
        }
#if SVG_ENABLE && XML_ENABLE
        if (node->type == ASTER_NODE_ELEMENT && node->ns == ASTER_NS_SVG) {
            HtmlBuffer xml = {0};
            AsterStatus st = dom_xml_serialize(node, true, false, &xml);
            AsterDocument *svg_doc = NULL;
            if (st == ASTER_OK) {
                st = svg_document_decode(owner, html_string(&xml), xml.length, "about:blank", &svg_doc);
            }
            html_buffer_free(owner, &xml);
            if (st == ASTER_OK && svg_doc) {
                st = rasterize_svg_doc_rgba8(owner, svg_doc, out_rgba, out_w, out_h);
                dom_document_destroy(svg_doc);
            }
            if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
            else if (st != ASTER_OK) script_dom_error(ctx, "InvalidStateError", "SVGElement rasterization failed");
            return st;
        }
#endif
        if (dom_is(node, "video")) {
            AsterMediaSnapshot snap;
            memset(&snap, 0, sizeof(snap));
            if (aster_media_video_snapshot(owner, node, &snap) &&
                snap.argb8888 && snap.width && snap.height) {
                size_t nb = (size_t)snap.width * (size_t)snap.height * 4u;
                uint8_t *rgba = (uint8_t *)aster_allocate(owner, nb);
                if (!rgba) {
                    if (snap.release) snap.release(snap.release_ctx);
                    JS_ThrowOutOfMemory(ctx);
                    return ASTER_NOMEM;
                }
                unpremul_argb_to_rgba8(snap.argb8888, snap.stride_bytes / 4u, rgba, snap.width, snap.height);
                if (snap.release) snap.release(snap.release_ctx);
                *out_rgba = rgba; *out_w = snap.width; *out_h = snap.height;
                return ASTER_OK;
            }
            if (dom_image_has_content(node) && dom_image_bitmap(node)) {
                AsterStatus st = bitmap_to_rgba8_owned(owner, dom_image_bitmap(node), out_rgba, out_w, out_h);
                if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
                return st;
            }
            script_dom_error(ctx, "InvalidStateError", "HTMLVideoElement has no video frame");
            return ASTER_INVALID;
        }
        JS_ThrowTypeError(ctx, "Unsupported DOM element image source");
        return ASTER_INVALID;
    }

    /* 3. ImageData */
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue id_ctor = JS_GetPropertyStr(ctx, global, "ImageData");
    JS_FreeValue(ctx, global);
    int is_id = JS_IsFunction(ctx, id_ctor) ? JS_IsInstanceOf(ctx, js_source, id_ctor) : 0;
    JS_FreeValue(ctx, id_ctor);
    if (is_id < 0) return ASTER_INVALID;
    if (is_id > 0) {
        JSValue wv = JS_GetPropertyStr(ctx, js_source, "width");
        JSValue hv = JS_GetPropertyStr(ctx, js_source, "height");
        JSValue dv = JS_GetPropertyStr(ctx, js_source, "data");
        uint32_t w = 0u, h = 0u;
        bool ok = !JS_IsException(wv) && !JS_IsException(hv) && !JS_IsException(dv) &&
                  JS_ToUint32(ctx, &w, wv) == 0 && JS_ToUint32(ctx, &h, hv) == 0;
        JS_FreeValue(ctx, wv);
        JS_FreeValue(ctx, hv);
        if (!ok) { JS_FreeValue(ctx, dv); return ASTER_INVALID; }
        size_t off = 0u, blen = 0u, bpe = 0u, total = 0u;
        JSValue ab = JS_GetTypedArrayBuffer(ctx, dv, &off, &blen, &bpe);
        JS_FreeValue(ctx, dv);
        if (JS_IsException(ab)) return ASTER_INVALID;
        uint8_t *raw = JS_GetArrayBuffer(ctx, &total, ab);
        size_t need = (size_t)w * (size_t)h * 4u;
        if (!raw || !w || !h || !blen || off > total || blen > total - off || blen < need) {
            JS_FreeValue(ctx, ab);
            script_dom_error(ctx, "InvalidStateError", "Detached or invalid ImageData buffer");
            return ASTER_INVALID;
        }
        uint8_t *cp = (uint8_t *)aster_allocate(owner, need);
        JS_FreeValue(ctx, ab);
        if (!cp) { JS_ThrowOutOfMemory(ctx); return ASTER_NOMEM; }
        memcpy(cp, raw + off, need);
        *out_rgba = cp; *out_w = w; *out_h = h;
        return ASTER_OK;
    }

    /* 4. Blob (for createImageBitmap) */
    if (allow_blob) {
        JSValue ab = JS_UNDEFINED;
        const uint8_t *bptr = NULL;
        size_t blen = 0u;
        if (try_extract_blob_bytes(ctx, s, js_source, &ab, &bptr, &blen)) {
            if (!bptr || !blen) {
                JS_FreeValue(ctx, ab);
                script_dom_error(ctx, "InvalidStateError", "Empty Blob image source");
                return ASTER_INVALID;
            }
            AsterBitmap *bmp = NULL;
            AsterStatus st = aster_bitmap_decode(owner, bptr, blen, &bmp);
            if (st == ASTER_OK && bmp) {
                JS_FreeValue(ctx, ab);
                st = bitmap_to_rgba8_owned(owner, bmp, out_rgba, out_w, out_h);
                aster_bitmap_release(bmp);
                if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
                return st;
            }
#if SVG_ENABLE && XML_ENABLE
            AsterDocument *svg_doc = NULL;
            if (svg_document_decode(owner, bptr, blen, "about:blank", &svg_doc) == ASTER_OK && svg_doc) {
                JS_FreeValue(ctx, ab);
                st = rasterize_svg_doc_rgba8(owner, svg_doc, out_rgba, out_w, out_h);
                dom_document_destroy(svg_doc);
                if (st == ASTER_NOMEM) JS_ThrowOutOfMemory(ctx);
                else if (st != ASTER_OK) script_dom_error(ctx, "InvalidStateError", "Could not decode SVG Blob");
                return st;
            }
#endif
            JS_FreeValue(ctx, ab);
            script_dom_error(ctx, "InvalidStateError", "Could not decode Blob image");
            return ASTER_INVALID;
        }
    }

    JS_ThrowTypeError(ctx, "Unsupported image source");
    return ASTER_INVALID;
}

AsterStatus script_extract_image_source_rgba8(JSContext *ctx, JSValueConst js_source,
                                              uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h)
{
    return extract_source_internal(ctx, js_source, false, out_rgba, out_w, out_h);
}

/* =========================================================================
 * window.createImageBitmap(...)
 * ========================================================================= */

static JSValue promise_reject_current_exc(JSContext *ctx, JSValue promise, JSValue funcs[2])
{
    JSValue exc = JS_GetException(ctx);
    JSValue r = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &exc);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, exc);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

static bool parse_cib_options(JSContext *ctx, JSValueConst opts,
                              bool *out_flip_y, int *out_premul_mode,
                              uint32_t *out_rw, uint32_t *out_rh)
{
    *out_flip_y = false;
    *out_premul_mode = 0; /* 0 = default, 1 = premultiply, 2 = none */
    *out_rw = 0u;
    *out_rh = 0u;
    if (JS_IsUndefined(opts) || JS_IsNull(opts)) return true;
    if (!JS_IsObject(opts)) {
        JS_ThrowTypeError(ctx, "ImageBitmapOptions must be an object");
        return false;
    }

    JSValue io = JS_GetPropertyStr(ctx, opts, "imageOrientation");
    if (JS_IsException(io)) return false;
    if (!JS_IsUndefined(io)) {
        if (JS_IsSymbol(io)) { JS_FreeValue(ctx, io); JS_ThrowTypeError(ctx, "Invalid imageOrientation"); return false; }
        const char *s = JS_ToCString(ctx, io);
        JS_FreeValue(ctx, io);
        if (!s) return false;
        if (strcmp(s, "flipY") == 0) *out_flip_y = true;
        else if (strcmp(s, "none") != 0 && strcmp(s, "from-image") != 0) {
            JS_FreeCString(ctx, s);
            JS_ThrowTypeError(ctx, "Invalid imageOrientation");
            return false;
        }
        JS_FreeCString(ctx, s);
    }

    JSValue pa = JS_GetPropertyStr(ctx, opts, "premultiplyAlpha");
    if (JS_IsException(pa)) return false;
    if (!JS_IsUndefined(pa)) {
        if (JS_IsSymbol(pa)) { JS_FreeValue(ctx, pa); JS_ThrowTypeError(ctx, "Invalid premultiplyAlpha"); return false; }
        const char *s = JS_ToCString(ctx, pa);
        JS_FreeValue(ctx, pa);
        if (!s) return false;
        if (strcmp(s, "default") == 0) *out_premul_mode = 0;
        else if (strcmp(s, "premultiply") == 0) *out_premul_mode = 1;
        else if (strcmp(s, "none") == 0) *out_premul_mode = 2;
        else {
            JS_FreeCString(ctx, s);
            JS_ThrowTypeError(ctx, "Invalid premultiplyAlpha");
            return false;
        }
        JS_FreeCString(ctx, s);
    }

    JSValue csc = JS_GetPropertyStr(ctx, opts, "colorSpaceConversion");
    if (JS_IsException(csc)) return false;
    if (!JS_IsUndefined(csc)) {
        if (JS_IsSymbol(csc)) { JS_FreeValue(ctx, csc); JS_ThrowTypeError(ctx, "Invalid colorSpaceConversion"); return false; }
        const char *s = JS_ToCString(ctx, csc);
        JS_FreeValue(ctx, csc);
        if (!s) return false;
        bool ok = (strcmp(s, "default") == 0 || strcmp(s, "none") == 0);
        JS_FreeCString(ctx, s);
        if (!ok) { JS_ThrowTypeError(ctx, "Invalid colorSpaceConversion"); return false; }
    }

    JSValue rwv = JS_GetPropertyStr(ctx, opts, "resizeWidth");
    if (JS_IsException(rwv)) return false;
    if (!JS_IsUndefined(rwv)) {
        uint32_t v = 0u;
        int rc = JS_ToUint32(ctx, &v, rwv);
        JS_FreeValue(ctx, rwv);
        if (rc < 0) return false;
        if (v == 0u) { script_dom_error(ctx, "InvalidStateError", "resizeWidth cannot be 0"); return false; }
        *out_rw = v;
    }
    JSValue rhv = JS_GetPropertyStr(ctx, opts, "resizeHeight");
    if (JS_IsException(rhv)) return false;
    if (!JS_IsUndefined(rhv)) {
        uint32_t v = 0u;
        int rc = JS_ToUint32(ctx, &v, rhv);
        JS_FreeValue(ctx, rhv);
        if (rc < 0) return false;
        if (v == 0u) { script_dom_error(ctx, "InvalidStateError", "resizeHeight cannot be 0"); return false; }
        *out_rh = v;
    }
    return true;
}

static JSValue js_create_image_bitmap(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    JSValue funcs[2] = { JS_UNDEFINED, JS_UNDEFINED };
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) return JS_EXCEPTION;

    if (argc < 1 || argc == 3 || argc == 4) {
        JS_ThrowTypeError(ctx, "Invalid arguments to createImageBitmap");
        return promise_reject_current_exc(ctx, promise, funcs);
    }

    bool has_crop = (argc >= 5);
    int64_t sx = 0, sy = 0, sw = 0, sh = 0;
    JSValueConst opts_arg = JS_UNDEFINED;
    if (has_crop) {
        int32_t ix = 0, iy = 0, iw = 0, ih = 0;
        if (JS_ToInt32(ctx, &ix, argv[1]) < 0 || JS_ToInt32(ctx, &iy, argv[2]) < 0 ||
            JS_ToInt32(ctx, &iw, argv[3]) < 0 || JS_ToInt32(ctx, &ih, argv[4]) < 0) {
            return promise_reject_current_exc(ctx, promise, funcs);
        }
        if (iw == 0 || ih == 0) {
            JS_ThrowRangeError(ctx, "createImageBitmap crop width and height must be non-zero");
            return promise_reject_current_exc(ctx, promise, funcs);
        }
        sx = ix; sy = iy; sw = iw; sh = ih;
        if (sw < 0) { sx += sw; sw = -sw; }
        if (sh < 0) { sy += sh; sh = -sh; }
        if (argc >= 6) opts_arg = argv[5];
    } else if (argc >= 2) {
        opts_arg = argv[1];
    }

    bool flip_y = false;
    int premul_mode = 0;
    uint32_t req_rw = 0u, req_rh = 0u;
    if (!parse_cib_options(ctx, opts_arg, &flip_y, &premul_mode, &req_rw, &req_rh)) {
        return promise_reject_current_exc(ctx, promise, funcs);
    }

    uint8_t *src_rgba = NULL;
    uint32_t src_w = 0u, src_h = 0u;
    if (extract_source_internal(ctx, argv[0], true, &src_rgba, &src_w, &src_h) != ASTER_OK) {
        return promise_reject_current_exc(ctx, promise, funcs);
    }

    AsterScript *s = script_context(ctx);
    Aster *owner = s->owner;
    if (!has_crop) {
        sx = 0; sy = 0; sw = (int64_t)src_w; sh = (int64_t)src_h;
    }
    if (sw <= 0 || sh <= 0 || (uint64_t)sw > 32768u || (uint64_t)sh > 32768u) {
        aster_free(owner, src_rgba);
        JS_ThrowRangeError(ctx, "Invalid ImageBitmap dimensions");
        return promise_reject_current_exc(ctx, promise, funcs);
    }

    uint32_t cw = (uint32_t)sw, ch = (uint32_t)sh;
    uint32_t dw = req_rw ? req_rw : (req_rh ? (uint32_t)fmax(1.0, round((double)cw * (double)req_rh / (double)ch)) : cw);
    uint32_t dh = req_rh ? req_rh : (req_rw ? (uint32_t)fmax(1.0, round((double)ch * (double)req_rw / (double)cw)) : ch);
    if (!dw || !dh || (uint64_t)dw * (uint64_t)dh > SIZE_MAX / 4u) {
        aster_free(owner, src_rgba);
        JS_ThrowRangeError(ctx, "Invalid ImageBitmap output dimensions");
        return promise_reject_current_exc(ctx, promise, funcs);
    }

    size_t out_bytes = (size_t)dw * (size_t)dh * 4u;
    uint8_t *dst_rgba = (uint8_t *)aster_allocate(owner, out_bytes);
    AsterBitmap *bmp = dst_rgba ? (AsterBitmap *)aster_allocate(owner, sizeof(*bmp)) : NULL;
    if (!dst_rgba || !bmp) {
        if (dst_rgba) aster_free(owner, dst_rgba);
        aster_free(owner, src_rgba);
        JS_ThrowOutOfMemory(ctx);
        return promise_reject_current_exc(ctx, promise, funcs);
    }
    *bmp = (AsterBitmap){
        .owner = owner, .width = dw, .height = dh,
        .natural_width = dw, .natural_height = dh, .references = 1u
    };
    if (!aster_bitmap_alloc_pixels(bmp, dw, dh, 1u << 2, false)) {
        aster_free(owner, bmp);
        aster_free(owner, dst_rgba);
        aster_free(owner, src_rgba);
        JS_ThrowOutOfMemory(ctx);
        return promise_reject_current_exc(ctx, promise, funcs);
    }

    for (uint32_t y = 0u; y < dh; ++y) {
        uint32_t eff_y = flip_y ? (dh - 1u - y) : y;
        int64_t src_y = sy + (int64_t)(((uint64_t)eff_y * (uint64_t)ch) / (uint64_t)dh);
        for (uint32_t x = 0u; x < dw; ++x) {
            int64_t src_x = sx + (int64_t)(((uint64_t)x * (uint64_t)cw) / (uint64_t)dw);
            uint8_t *dp = dst_rgba + ((size_t)y * (size_t)dw + (size_t)x) * 4u;
            if (src_x >= 0 && src_x < (int64_t)src_w && src_y >= 0 && src_y < (int64_t)src_h) {
                const uint8_t *sp = src_rgba + ((size_t)src_y * (size_t)src_w + (size_t)src_x) * 4u;
                if (premul_mode == 1) {
                    uint32_t a = sp[3];
                    dp[0] = (uint8_t)((sp[0] * a + 127u) / 255u);
                    dp[1] = (uint8_t)((sp[1] * a + 127u) / 255u);
                    dp[2] = (uint8_t)((sp[2] * a + 127u) / 255u);
                    dp[3] = (uint8_t)a;
                } else {
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                }
            } else {
                dp[0] = 0u; dp[1] = 0u; dp[2] = 0u; dp[3] = 0u;
            }
        }
    }
    aster_free(owner, src_rgba);

    rgba8_to_premul_argb(dst_rgba, premul_mode == 1, bmp->pixels, (size_t)dw * (size_t)dh);
    aster_bitmap_mark_cpu_dirty(bmp);

    JSValue ib_obj = JS_NewObjectClass(ctx, (int)image_bitmap_class);
    ScriptImageBitmap *ib = JS_IsException(ib_obj) ? NULL : (ScriptImageBitmap *)js_mallocz(ctx, sizeof(*ib));
    if (!ib) {
        JS_FreeValue(ctx, ib_obj);
        aster_bitmap_release(bmp);
        aster_free(owner, dst_rgba);
        return promise_reject_current_exc(ctx, promise, funcs);
    }
    ib->bitmap        = bmp;
    ib->straight_rgba = dst_rgba;
    ib->owner         = owner;
    ib->width         = dw;
    ib->height        = dh;
    ib->closed        = false;
    JS_SetOpaque(ib_obj, ib);

    JSValue r = JS_Call(ctx, funcs[0], JS_UNDEFINED, 1, &ib_obj);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, ib_obj);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

/* =========================================================================
 * HTMLCanvasElement.prototype.{getContext, toDataURL, toBlob}
 * ========================================================================= */

static bool parse_export_mime_and_quality(JSContext *ctx, JSValueConst type_arg, JSValueConst qual_arg,
                                          bool *out_is_jpeg, double *out_quality)
{
    *out_is_jpeg = false;
    *out_quality = 0.92;
    if (!JS_IsUndefined(type_arg)) {
        if (JS_IsSymbol(type_arg)) {
            JS_ThrowTypeError(ctx, "Cannot convert Symbol to string");
            return false;
        }
        size_t len = 0u;
        const char *str = JS_ToCStringLen(ctx, &len, type_arg);
        if (!str) return false;
        if (len == 10u) {
            char low[10];
            for (size_t i = 0u; i < 10u; ++i) {
                char c = str[i];
                low[i] = (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
            }
            if (memcmp(low, "image/jpeg", 10u) == 0) *out_is_jpeg = true;
        }
        JS_FreeCString(ctx, str);
    }
    if (JS_IsNumber(qual_arg)) {
        double q = 0.92;
        if (JS_ToFloat64(ctx, &q, qual_arg) == 0 && isfinite(q) && q >= 0.0 && q <= 1.0) {
            *out_quality = q;
        }
    }
    return true;
}

static AsterStatus serialize_canvas_bytes(AsterNode *node, bool is_jpeg, double quality,
                                          uint8_t **out_bytes, size_t *out_len)
{
    *out_bytes = NULL;
    *out_len = 0u;
    uint32_t w = dom_canvas_dimension(node, false);
    uint32_t h = dom_canvas_dimension(node, true);
    if (!w || !h) return ASTER_EOF;

    Aster *owner = node->document->owner;
    if ((uint64_t)w * (uint64_t)h > SIZE_MAX / 4u) return ASTER_LIMIT;
    size_t nbytes = (size_t)w * (size_t)h * 4u;
    uint8_t *rgba = (uint8_t *)aster_allocate(owner, nbytes);
    if (!rgba) return ASTER_NOMEM;

    if (dom_canvas_any_lost(node)) {
        memset(rgba, 0, nbytes);
    } else {
        AsterBitmap *bmp = NULL;
        AsterStatus st = dom_canvas_any_snapshot(node, false, &bmp);
        if (st != ASTER_OK || !bmp) {
            aster_free(owner, rgba);
            return st != ASTER_OK ? st : ASTER_IO;
        }
        unpremul_argb_to_rgba8(bmp->pixels, bmp->width, rgba, w, h);
        aster_bitmap_release(bmp);
    }

    AsterStatus est = is_jpeg
        ? encode_jpeg_rgba8(owner, rgba, w, h, quality, out_bytes, out_len)
        : encode_png_rgba8(owner, rgba, w, h, out_bytes, out_len);
    aster_free(owner, rgba);
    return est;
}

static JSValue js_canvas_to_data_url(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    AsterNode *node = script_node(ctx, this_val);
    if (!node || !dom_is(node, "canvas")) {
        if (node) JS_ThrowTypeError(ctx, "Illegal invocation");
        return JS_EXCEPTION;
    }
    bool is_jpeg = false;
    double quality = 0.92;
    if (!parse_export_mime_and_quality(ctx,
                                       argc > 0 ? argv[0] : JS_UNDEFINED,
                                       argc > 1 ? argv[1] : JS_UNDEFINED,
                                       &is_jpeg, &quality)) {
        return JS_EXCEPTION;
    }

    uint8_t *enc = NULL;
    size_t enc_len = 0u;
    AsterStatus st = serialize_canvas_bytes(node, is_jpeg, quality, &enc, &enc_len);
    if (st == ASTER_EOF) return JS_NewString(ctx, "data:,");
    if (st != ASTER_OK || !enc) return script_status(ctx, st != ASTER_OK ? st : ASTER_IO);

    Aster *owner = node->document->owner;
    const char *prefix = is_jpeg ? "data:image/jpeg;base64," : "data:image/png;base64,";
    size_t plen = strlen(prefix);
    size_t b64_len = 4u * ((enc_len + 2u) / 3u);
    char *url = (char *)aster_allocate(owner, plen + b64_len + 1u);
    if (!url) {
        aster_free(owner, enc);
        return JS_ThrowOutOfMemory(ctx);
    }
    memcpy(url, prefix, plen);
    aster_base64_encode(enc, enc_len, (uint8_t *)(url + plen));
    url[plen + b64_len] = '\0';
    aster_free(owner, enc);

    JSValue res = JS_NewStringLen(ctx, url, plen + b64_len);
    aster_free(owner, url);
    return res;
}

static JSValue to_blob_microtask(JSContext *ctx, int argc, JSValueConst *argv)
{
    if (argc < 2) return JS_UNDEFINED;
    JSValue ret = JS_Call(ctx, argv[0], JS_UNDEFINED, 1, &argv[1]);
    if (JS_IsException(ret)) {
        script_report_uncaught(script_context(ctx), NULL, false);
        return JS_UNDEFINED;
    }
    JS_FreeValue(ctx, ret);
    return JS_UNDEFINED;
}

static JSValue js_canvas_to_blob(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    AsterNode *node = script_node(ctx, this_val);
    if (!node || !dom_is(node, "canvas")) {
        if (node) JS_ThrowTypeError(ctx, "Illegal invocation");
        return JS_EXCEPTION;
    }
    if (argc < 1 || !JS_IsFunction(ctx, argv[0])) {
        return JS_ThrowTypeError(ctx, "Callback function required");
    }

    bool is_jpeg = false;
    double quality = 0.92;
    if (!parse_export_mime_and_quality(ctx,
                                       argc > 1 ? argv[1] : JS_UNDEFINED,
                                       argc > 2 ? argv[2] : JS_UNDEFINED,
                                       &is_jpeg, &quality)) {
        return JS_EXCEPTION;
    }

    uint8_t *enc = NULL;
    size_t enc_len = 0u;
    AsterStatus st = serialize_canvas_bytes(node, is_jpeg, quality, &enc, &enc_len);
    JSValue blob = JS_NULL;
    if (st == ASTER_OK && enc) {
        Aster *owner = node->document->owner;
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue blob_ctor = JS_GetPropertyStr(ctx, global, "Blob");
        JS_FreeValue(ctx, global);
        if (JS_IsFunction(ctx, blob_ctor)) {
            JSValue ab = JS_NewArrayBufferCopy(ctx, enc, enc_len);
            JSValue u8 = JS_IsException(ab) ? JS_EXCEPTION : JS_NewTypedArray(ctx, 1, &ab, JS_TYPED_ARRAY_UINT8);
            JS_FreeValue(ctx, ab);
            if (!JS_IsException(u8)) {
                JSValue parts = JS_NewArray(ctx);
                JSValue opts  = JS_NewObject(ctx);
                JS_DefinePropertyValueUint32(ctx, parts, 0u, u8, JS_PROP_C_W_E);
                JS_DefinePropertyValueStr(ctx, opts, "type",
                                          JS_NewString(ctx, is_jpeg ? "image/jpeg" : "image/png"),
                                          JS_PROP_C_W_E);
                JSValue cargs[2] = { parts, opts };
                blob = JS_CallConstructor(ctx, blob_ctor, 2, cargs);
                JS_FreeValue(ctx, parts);
                JS_FreeValue(ctx, opts);
            }
        }
        JS_FreeValue(ctx, blob_ctor);
        aster_free(owner, enc);
        if (JS_IsException(blob)) return JS_EXCEPTION;
    } else if (st != ASTER_EOF) {
        return script_status(ctx, st);
    }

    JSValue job_args[2] = { argv[0], blob };
    int rc = JS_EnqueueJob(ctx, to_blob_microtask, 2, job_args);
    JS_FreeValue(ctx, blob);
    return rc < 0 ? JS_EXCEPTION : JS_UNDEFINED;
}

#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
static JSValue get_cached_ctx3d(JSContext *ctx, ScriptNode *sb)
{
    if (!sb || !JS_IsObject(sb->state)) return JS_UNDEFINED;
    return JS_GetPropertyStr(ctx, sb->state, "__aster_ctx3d");
}

static void set_cached_ctx3d(JSContext *ctx, ScriptNode *sb, JSValueConst ctx_obj)
{
    if (!sb) return;
    if (!JS_IsObject(sb->state)) {
        JS_FreeValue(ctx, sb->state);
        sb->state = JS_NewArray(ctx);
        if (JS_IsException(sb->state)) {
            sb->state = JS_UNDEFINED;
            JS_FreeValue(ctx, JS_GetException(ctx));
            return;
        }
    }
    JS_SetPropertyStr(ctx, sb->state, "__aster_ctx3d", JS_DupValue(ctx, ctx_obj));
    script_binding_changed(sb);
}
#endif

static JSValue js_canvas_get_context(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    CanvasExportBinding *b = s ? (CanvasExportBinding *)s->canvas_export_binding : NULL;
    if (!b) return JS_ThrowTypeError(ctx, "Canvas binding unavailable");

    ScriptNode *sb = script_binding2(ctx, this_val);
    if (!sb) return JS_EXCEPTION;
    AsterNode *node = sb->node;
    if (!node || !dom_is(node, "canvas")) {
        return JS_ThrowTypeError(ctx, "Illegal HTMLCanvasElement receiver");
    }
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    if (JS_IsSymbol(argv[0])) return JS_ThrowTypeError(ctx, "Cannot convert Symbol to string");

    size_t len = 0u;
    const char *id = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!id) return JS_EXCEPTION;

    /* 1. 2D Context */
    if (len == 2u && memcmp(id, "2d", 2u) == 0) {
        JS_FreeCString(ctx, id);
#if ASTER_ENABLE_3D
        if (node->canvas_3d != NULL) return JS_NULL;
#endif
        return JS_Call(ctx, b->orig_get_context, this_val, argc, argv);
    }

    /* 2. WebGL 1.0 ('webgl' / 'experimental-webgl') & WebGL 2.0 ('webgl2') */
    bool want_webgl1 = (len == 5u && memcmp(id, "webgl", 5u) == 0) ||
                       (len == 18u && memcmp(id, "experimental-webgl", 18u) == 0);
    bool want_webgl2 = (len == 6u && memcmp(id, "webgl2", 6u) == 0);
    if (want_webgl1 || want_webgl2) {
        JS_FreeCString(ctx, id);
#if ASTER_WEBGL_ENABLE
        if (node->canvas != NULL) return JS_NULL;
        DomCanvas3DMode target_mode = want_webgl2 ? DOM_CANVAS_3D_WEBGL2 : DOM_CANVAS_3D_WEBGL1;
        if (node->canvas_3d != NULL && node->canvas_3d->mode != target_mode) return JS_NULL;
        if (node->canvas_3d != NULL && node->canvas_3d->mode == target_mode) {
            JSValue cached = get_cached_ctx3d(ctx, sb);
            if (JS_IsObject(cached)) return cached;
            JS_FreeValue(ctx, cached);
        }
        JSValue res = script_webgl_get_context(ctx, node, want_webgl2,
                                               argc > 1 ? argv[1] : JS_UNDEFINED);
        if (!JS_IsException(res) && JS_IsObject(res)) {
            set_cached_ctx3d(ctx, sb, res);
        }
        return res;
#else
        return JS_NULL;
#endif
    }

    /* 3. WebGPU ('webgpu') */
    if (len == 6u && memcmp(id, "webgpu", 6u) == 0) {
        JS_FreeCString(ctx, id);
#if ASTER_WEBGPU_ENABLE
        if (node->canvas != NULL) return JS_NULL;
        if (node->canvas_3d != NULL && node->canvas_3d->mode != DOM_CANVAS_3D_WEBGPU) return JS_NULL;
        if (node->canvas_3d != NULL && node->canvas_3d->mode == DOM_CANVAS_3D_WEBGPU) {
            JSValue cached = get_cached_ctx3d(ctx, sb);
            if (JS_IsObject(cached)) return cached;
            JS_FreeValue(ctx, cached);
        }
        JSValue res = script_webgpu_get_canvas_context(ctx, node);
        if (!JS_IsException(res) && JS_IsObject(res)) {
            set_cached_ctx3d(ctx, sb, res);
        }
        return res;
#else
        return JS_NULL;
#endif
    }

    JS_FreeCString(ctx, id);
    return JS_NULL;
}

/* =========================================================================
 * Realm Initialization & Teardown
 * ========================================================================= */

int script_canvas_export_init(AsterScript *s)
{
    if (!s || !s->context || !s->owner) return -1;
    JSContext *ctx = s->context;

    CanvasExportBinding *b = (CanvasExportBinding *)aster_allocate(s->owner, sizeof(*b));
    if (!b) return -1;
    b->script             = s;
    b->orig_get_context   = JS_UNDEFINED;
    b->image_bitmap_proto = JS_UNDEFINED;
    s->canvas_export_binding = b;

    if (!image_bitmap_class) JS_NewClassID(&image_bitmap_class);
    JSClassDef ib_cls = { .class_name = "ImageBitmap", .finalizer = image_bitmap_finalize };
    if (script_ensure_class(s->runtime, image_bitmap_class, &ib_cls) < 0) return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ib_proto = JS_NewObject(ctx);
    JSValue ib_ctor = JS_NewCFunction2(ctx, image_bitmap_illegal_ctor, "ImageBitmap",
                                       0, JS_CFUNC_constructor, 0);
    if (JS_IsException(global) || JS_IsException(ib_proto) || JS_IsException(ib_ctor)) {
        JS_FreeValue(ctx, ib_ctor);
        JS_FreeValue(ctx, ib_proto);
        JS_FreeValue(ctx, global);
        return -1;
    }

    static const JSCFunctionListEntry ib_members[] = {
        { "width", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0,
          .u.getset = { .get.getter_magic = image_bitmap_dim_get } },
        { "height", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1,
          .u.getset = { .get.getter_magic = image_bitmap_dim_get } },
        JS_CFUNC_DEF("close", 0, image_bitmap_close),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "ImageBitmap", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, ib_proto, ib_members,
                                   (int)(sizeof(ib_members) / sizeof(ib_members[0]))) < 0 ||
        JS_SetConstructor(ctx, ib_ctor, ib_proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "ImageBitmap", ib_ctor,
                                  JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0) {
        JS_FreeValue(ctx, ib_proto);
        JS_FreeValue(ctx, global);
        return -1;
    }
    b->image_bitmap_proto = JS_DupValue(ctx, ib_proto);
    JS_SetClassProto(ctx, image_bitmap_class, ib_proto);

    JSValue cib_fn = JS_NewCFunction(ctx, js_create_image_bitmap, "createImageBitmap", 1);
    if (JS_IsException(cib_fn) ||
        JS_DefinePropertyValueStr(ctx, global, "createImageBitmap", cib_fn, JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, global);
        return -1;
    }
    JS_FreeValue(ctx, global);

    JSValue canvas_proto = s->prototypes[SCRIPT_CANVAS];
    b->orig_get_context = JS_GetPropertyStr(ctx, canvas_proto, "getContext");
    if (JS_IsException(b->orig_get_context)) {
        b->orig_get_context = JS_UNDEFINED;
        return -1;
    }
#if defined(ASTER_JS_ENGINE_XJS)
    b->orig_get_context = JS_DupValue(ctx, b->orig_get_context);
#endif

    static const JSCFunctionListEntry canvas_overrides[] = {
        { "getContext", JS_PROP_C_W_E, JS_DEF_CFUNC, 0,
          .u.func = { 1, JS_CFUNC_generic, { .generic = js_canvas_get_context } } },
        { "toDataURL", JS_PROP_C_W_E, JS_DEF_CFUNC, 0,
          .u.func = { 0, JS_CFUNC_generic, { .generic = js_canvas_to_data_url } } },
        { "toBlob", JS_PROP_C_W_E, JS_DEF_CFUNC, 0,
          .u.func = { 1, JS_CFUNC_generic, { .generic = js_canvas_to_blob } } }
    };
    if (JS_SetPropertyFunctionList(ctx, canvas_proto, canvas_overrides, 3) < 0) return -1;
    return 0;
}

void script_canvas_export_destroy(AsterScript *s)
{
    if (!s || !s->canvas_export_binding) return;
    CanvasExportBinding *b = (CanvasExportBinding *)s->canvas_export_binding;
    s->canvas_export_binding = NULL;
    if (s->context) {
        JS_FreeValue(s->context, b->orig_get_context);
        JS_FreeValue(s->context, b->image_bitmap_proto);
    }
    aster_free(s->owner, b);
}

int script_web3d_init(AsterScript *s)
{
    if (script_canvas_export_init(s) < 0) return -1;
#if ASTER_WEBGL_ENABLE
    if (script_webgl_init(s) < 0) return -1;
#endif
#if ASTER_WEBGPU_ENABLE
    if (script_webgpu_init(s) < 0) return -1;
#endif
    return 0;
}

void script_web3d_destroy(AsterScript *s)
{
    if (!s) return;
#if ASTER_WEBGPU_ENABLE
    script_webgpu_destroy(s);
#endif
#if ASTER_WEBGL_ENABLE
    script_webgl_destroy(s);
#endif
    script_canvas_export_destroy(s);
}
