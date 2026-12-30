/* Aster | A S T E R | 2026-12-30
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include <math.h>

static AsterStatus glyph_metric(AsterText *t, AsterFont *font, uint32_t cp, bool advance, float scale, float *value)
{
    uint32_t glyph = 0;
    XF_SfntStatus st = xf_sfnt_glyph_index(font->face, cp, 0, &glyph);
    if (st != XF_SFNT_OK) return aster_xf_status(t, st);
    if (!glyph) return aster_text_error(t, ASTER_OK);

    if (advance) {
        int32_t adv_fu = 0;
        st = xf_sfnt_glyph_advance(font->face, glyph, &adv_fu);
        if (st != XF_SFNT_OK) return aster_xf_status(t, st);
        *value = (float)adv_fu * scale;
    } else {
        XF_SfntGlyphMetrics gm = {0};
        st = xf_sfnt_glyph_metrics(font->face, glyph, 0, true, &gm);
        if (st != XF_SFNT_OK) return aster_xf_status(t, st);
        *value = (float)gm.hori_bearing_y * scale;
    }
    return aster_text_error(t, ASTER_OK);
}

AsterStatus aster_text_font_metrics(AsterText *t, uint32_t id, float size, AsterFontMetrics *out)
{
    if (!t || !out || !aster_text_font_present(t, id) || !isfinite(size) || size < 0 || size > 4096) return ASTER_INVALID;
    *out = (AsterFontMetrics){0};
    if (t->owner->closed) return ASTER_CLOSED;
    if (!size) return ASTER_OK;
    {
        AsterFont *af = aster_font(t, id);
        if (af && af->astf.header) {
            int32_t s266 = (int32_t)lroundf(size * 64.0f);
            const AstfFace *sf = astf_find_face_any_weight(&af->astf, s266);
            if (sf && fabsf(sf->size_px - size) <= 1e-4f) {
                *out = sf->metrics;
                return ASTER_OK;
            }
        }
    }
    TextMetricCache *slot = &t->metric_cache[0];
    for (unsigned i = 0; i < 32; ++i) {
        TextMetricCache *entry = &t->metric_cache[i];
        if (entry->used && entry->font == id && entry->size == size) {
            entry->used = ++t->metric_tick;
            *out = entry->metrics;
            return ASTER_OK;
        }
        if (entry->used < slot->used) slot = entry;
    }
    t->scope.failed = false;
    for (size_t i = 0; i < ASTER_MAX_FONTS; ++i) t->fonts[i].io_status = ASTER_OK;
    AsterVendorScope *previous = aster_vendor_enter(&t->scope);
    AsterFont *font = aster_font(t, id);
    const XF_SfntFaceInfo *info = &font->info;
    AsterStatus status = info->units_per_em ? ASTER_OK : ASTER_CORRUPT;
    AsterFontMetrics result = { .ex = size * .5f, .ch = size * .5f, .cap = size * .7f, .ic = size };
    if (status == ASTER_OK) {
        float scale = size / (float)info->units_per_em;
        result.ascent = (float)info->ascender * scale;
        result.descent = (float)(-info->descender) * scale;
        result.line_height = (float)info->height * scale;
        if (result.line_height <= 0) result.line_height = result.ascent + result.descent;
        if (info->has_os2 && info->os2_version >= 2 && info->os2_sx_height > 0) {
            result.ex = (float)info->os2_sx_height * scale;
        } else {
            status = glyph_metric(t, font, 'x', false, scale, &result.ex);
        }
        if (status == ASTER_OK) {
            if (info->has_os2 && info->os2_version >= 2 && info->os2_s_cap_height > 0) {
                result.cap = (float)info->os2_s_cap_height * scale;
            } else {
                status = glyph_metric(t, font, 'H', false, scale, &result.cap);
            }
        }
        if (status == ASTER_OK) status = glyph_metric(t, font, '0', true, scale, &result.ch);
        if (status == ASTER_OK) status = glyph_metric(t, font, 0x6c34u, true, scale, &result.ic);
        result.average = (info->has_os2 && info->os2_x_avg_char_width > 0)
            ? (float)info->os2_x_avg_char_width * scale : result.ch;
        result.max_advance = fmaxf(result.average, (float)info->max_advance_width * scale);
    }
    status = aster_text_error(t, status);
    if (status == ASTER_OK) {
        *out = result;
        *slot = (TextMetricCache){ id, size, ++t->metric_tick, result };
    }
    aster_vendor_leave(previous);
    return status;
}
