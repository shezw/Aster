/* Aster | A S T E R | 2026-12-30
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "outline.h"
#include "text_internal.h"
#include <math.h>

typedef struct {
    TextOutlineVisitor visit;
    void *context;
    AsterStatus status;
    double scale, x, y, last_x, last_y;
    bool open;
} Outline;

static int emit(Outline *o, AsterPathOp op, const double p[6])
{
    if (o->status == ASTER_OK) o->status = o->visit(o->context, op, p);
    return o->status == ASTER_OK ? 0 : 1;
}

AsterStatus text_layout_outline(AsterTextLayout *l, TextOutlineVisitor visit, void *context, TextInk *ink)
{
    if (ink) *ink = (TextInk){ .empty = true };
    if (!l || !ink) return ASTER_INVALID;
    AsterText *t = l->text;
    if (t->owner->closed) return ASTER_CLOSED;
    t->scope.failed = false;
    for (size_t i = 0; i < ASTER_MAX_FONTS; ++i) t->fonts[i].io_status = ASTER_OK;
    AsterVendorScope *previous = aster_vendor_enter(&t->scope);
    AsterStatus status = ASTER_OK;
    TextInk bounds = { .empty = true };

    for (size_t i = 0; i < l->metrics.glyphs && status == ASTER_OK; ++i) {
        const AsterGlyph *g = &l->glyphs[i];
        if (g->invisible || !g->size_26_6 || g->font >= ASTER_TEXT_EDGE_FONT) continue;
        AsterFont *font = aster_font(t, g->font);
        if (!font || !font->info.units_per_em) { status = ASTER_CORRUPT; break; }

        XF_SfntOutline shape = {0};
        XF_SfntStatus xst = xf_sfnt_load_outline(font->face, g->glyph, &shape);
        if (xst != XF_SFNT_OK) {
            status = aster_xf_status(t, xst);
            break;
        }
        if (!shape.count || !shape.has_bounds) {
            xf_sfnt_free_outline(font->face, &shape);
            continue;
        }
        if (g->bold) {
            float xstrength = (float)font->info.units_per_em / 32.0f;
            if (xstrength < 1.0f) xstrength = 1.0f;
            xf_sfnt_embolden_outline(&shape, xstrength, 0.0f);
        }
        double scale = (double)g->size_26_6 / (64.0 * (double)font->info.units_per_em);
        TextInk b = {
            g->x + (double)shape.xmin * scale,
            g->y - (double)shape.ymax * scale,
            g->x + (double)shape.xmax * scale,
            g->y - (double)shape.ymin * scale,
            false
        };
        if (bounds.empty) bounds = b;
        else {
            bounds.left   = fmin(bounds.left, b.left);
            bounds.top    = fmin(bounds.top, b.top);
            bounds.right  = fmax(bounds.right, b.right);
            bounds.bottom = fmax(bounds.bottom, b.bottom);
        }
        if (visit) {
            Outline out = { .visit = visit, .context = context, .scale = scale, .x = g->x, .y = g->y };
            int err = 0;
            for (size_t k = 0; k < shape.count && !err; ++k) {
                const XF_OutlineOp *op = &shape.ops[k];
                double p[6] = {0};
                switch ((XF_PathVerb)op->verb) {
                    case XF_PATH_MOVE:
                        if (out.open && emit(&out, ASTER_CLOSE, p)) { err = 1; break; }
                        p[0] = out.last_x = out.x + (double)op->pts[0] * out.scale;
                        p[1] = out.last_y = out.y - (double)op->pts[1] * out.scale;
                        out.open = true;
                        err = emit(&out, ASTER_MOVE, p);
                        break;
                    case XF_PATH_LINE:
                        p[0] = out.x + (double)op->pts[0] * out.scale;
                        p[1] = out.y - (double)op->pts[1] * out.scale;
                        out.last_x = p[0]; out.last_y = p[1];
                        err = emit(&out, ASTER_LINE, p);
                        break;
                    case XF_PATH_QUAD: {
                        double cx = out.x + (double)op->pts[0] * out.scale;
                        double cy = out.y - (double)op->pts[1] * out.scale;
                        double x  = out.x + (double)op->pts[2] * out.scale;
                        double y  = out.y - (double)op->pts[3] * out.scale;
                        p[0] = out.last_x + (cx - out.last_x) * (2.0 / 3.0);
                        p[1] = out.last_y + (cy - out.last_y) * (2.0 / 3.0);
                        p[2] = x + (cx - x) * (2.0 / 3.0);
                        p[3] = y + (cy - y) * (2.0 / 3.0);
                        p[4] = x;
                        p[5] = y;
                        out.last_x = x; out.last_y = y;
                        err = emit(&out, ASTER_CUBIC, p);
                        break;
                    }
                    case XF_PATH_CUBIC:
                        p[0] = out.x + (double)op->pts[0] * out.scale;
                        p[1] = out.y - (double)op->pts[1] * out.scale;
                        p[2] = out.x + (double)op->pts[2] * out.scale;
                        p[3] = out.y - (double)op->pts[3] * out.scale;
                        p[4] = out.x + (double)op->pts[4] * out.scale;
                        p[5] = out.y - (double)op->pts[5] * out.scale;
                        out.last_x = p[4]; out.last_y = p[5];
                        err = emit(&out, ASTER_CUBIC, p);
                        break;
                    case XF_PATH_CLOSE:
                        if (out.open) {
                            err = emit(&out, ASTER_CLOSE, p);
                            out.open = false;
                        }
                        break;
                }
            }
            if (!err && out.open) {
                const double p[6] = {0};
                err = emit(&out, ASTER_CLOSE, p);
            }
            status = out.status;
            if (err && status == ASTER_OK) status = ASTER_CORRUPT;
        }
        xf_sfnt_free_outline(font->face, &shape);
    }
    status = aster_text_error(t, status);
    aster_vendor_leave(previous);
    if (status == ASTER_OK) *ink = bounds;
    return status;
}

AsterStatus text_font_baselines(AsterText *t, uint32_t id, float size, const char *language, TextBaselines *out)
{
    (void)language;
    if (!t || !out) return ASTER_INVALID;
    *out = (TextBaselines){0};
    AsterFontMetrics metrics;
    AsterStatus status = aster_text_font_metrics(t, id, size, &metrics);
    if (status != ASTER_OK || !size) return status;
    t->scope.failed = false;
    for (size_t i = 0; i < ASTER_MAX_FONTS; ++i) t->fonts[i].io_status = ASTER_OK;
    AsterVendorScope *previous = aster_vendor_enter(&t->scope);
    int units = (int)lroundf(size * 64.0f);
    status = aster_font_size(t, id, units);
    if (status == ASTER_OK) {
        AsterFont *font = aster_font(t, id);
        const XF_SfntFaceInfo *info = &font->info;
        double ascent = metrics.ascent, descent = metrics.descent;
        if (info->has_os2 && info->os2_typo_ascender >= 0 && info->os2_typo_descender <= 0 &&
            info->os2_typo_ascender != info->os2_typo_descender) {
            ascent = info->os2_typo_ascender;
            descent = -info->os2_typo_descender;
        }
        double em = ascent + descent, over = em > 0 ? size * ascent / em : size * .8;
        *out = (TextBaselines){ metrics.ascent, metrics.descent, over, over - size, metrics.ascent * .8, -metrics.descent, 0 };
#if !MCU_OPTIMIZE
        int eff_units = units < 64 ? 64 : units;
        double scale = units < 64 ? units / (64.0 * 64.0) : 1.0 / 64.0;
        const uint32_t tags[3] = {
            XF_TAG('h','a','n','g'),
            XF_TAG('i','d','e','o'),
            XF_TAG('r','o','m','n')
        };
        double *values[3] = { &out->hanging, &out->ideographic, &out->alphabetic };
        for (unsigned i = 0; i < 3; ++i) {
            int32_t pos = 0;
            XF_SfntStatus bst = xf_sfnt_baseline(font->face, tags[i], XF_TAG('l','a','t','n'), eff_units, &pos);
            if (bst == XF_SFNT_OK) *values[i] = (double)pos * scale;
            else if (bst != XF_SFNT_ERR_NOT_FOUND) { status = aster_xf_status(t, bst); break; }
        }
#endif
    }
    status = aster_text_error(t, status);
    aster_vendor_leave(previous);
    return status;
}
