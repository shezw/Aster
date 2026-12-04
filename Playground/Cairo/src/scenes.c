/*
 * Aster | A S T E R
 * Playground/Cairo/src/scenes.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "scenes.h"
#include "profile.h"
#include "blur.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if ASTER_PROFILED
#define scene_malloc ap_malloc
#define scene_free ap_free
#else
#define scene_malloc malloc
#define scene_free free
#endif
enum { EMPTY, RECTS, CURVES, RECOLOR, MORPH, GRADIENTS, BITMAPS,
       BITMAP_EDIT, CLIP, MASK, GROUPS, BLUR };
static const SceneSpec specs[] = {
    {"empty", "Empty initialized CPU canvas", EMPTY},
    {"rects", "256 opaque axis-aligned rectangles", RECTS},
    {"curves_static", "96 filled/stroked paths, 12 cubic segments each", CURVES},
    {"curves_recolor", "Same 96 paths; update fill colors every frame", RECOLOR},
    {"curves_morph", "Same 96 paths; rebuild 12 cubic segments every frame", MORPH},
    {"gradients", "128 rounded rectangles with independent 3-stop gradients", GRADIENTS},
    {"bitmap_transform", "12 bilinear transformed pictures sharing one 256x256 bitmap", BITMAPS},
    {"bitmap_update", "Rewrite 256x256 pixels and refresh one borrowed picture", BITMAP_EDIT},
    {"clip", "64 overlapping shapes under one circular path clip", CLIP},
    {"alpha_mask", "64 shapes under a gradient alpha mask", MASK},
    {"alpha_groups", "4 nested translucent groups, 3 overlapping shapes per level", GROUPS},
    {"blur", "24 circles in a small group, Aster box blur matching ThorVG sigma=6 quality=50", BLUR}
};

const SceneSpec *play_specs(size_t *count)
{
    *count = sizeof(specs) / sizeof(specs[0]);
    return specs;
}
void play_check(cairo_status_t status, const char *operation)
{
    if (status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "Cairo: %s: %s\n", operation, cairo_status_to_string(status));
        exit(2);
    }
}
static void color(cairo_t *cr, unsigned i, unsigned frame, uint8_t alpha)
{
    cairo_set_source_rgba(cr, (48 + (i * 31 + frame * 3) % 192) / 255.0,
        (60 + (i * 53 + frame) % 180) / 255.0,
        (80 + (i * 17 + frame * 2) % 170) / 255.0, alpha / 255.0);
}
static void path_move(CurvePath *p, unsigned *n, float x, float y)
{
    p->data[*n].header.type = CAIRO_PATH_MOVE_TO;
    p->data[(*n)++].header.length = 2;
    p->data[*n].point.x = x; p->data[(*n)++].point.y = y;
}
static void path_cubic(CurvePath *p, unsigned *n, float x1, float y1,
                       float x2, float y2, float x3, float y3)
{
    p->data[*n].header.type = CAIRO_PATH_CURVE_TO;
    p->data[(*n)++].header.length = 4;
    p->data[*n].point.x = x1; p->data[(*n)++].point.y = y1;
    p->data[*n].point.x = x2; p->data[(*n)++].point.y = y2;
    p->data[*n].point.x = x3; p->data[(*n)++].point.y = y3;
}
static void bitmap_pixels(PlayScene *s, unsigned frame)
{
    for (unsigned y = 0; y < 256; ++y)
        for (unsigned x = 0; x < 256; ++x) {
            unsigned checker = ((x / 16 + y / 16) & 1) ? 42 : 0;
            s->bitmap[y * 256 + x] = 0xff000000u |
                (((x + frame * 3 + checker) & 255) << 16) |
                (((y + frame + checker) & 255) << 8) |
                ((x / 2 + y / 2 + checker) & 255);
        }
}
void play_scene_init(PlayScene *s, const SceneSpec *spec, unsigned w, unsigned h)
{
    memset(s, 0, sizeof(*s));
    s->spec = spec;
    s->width = w;
    s->height = h;
    if (spec->kind == BITMAPS || spec->kind == BITMAP_EDIT) {
        s->asset_bytes = 256 * 256 * sizeof(uint32_t);
        s->bitmap = malloc(s->asset_bytes);
        if (!s->bitmap) exit(2);
        bitmap_pixels(s, 0);
    }
}
static void flower(PlayScene *s, CurvePath *p, unsigned index, unsigned frame)
{
    const float pi = 3.14159265358979323846f;
    float tw = s->width / 12.0f, th = s->height / 8.0f;
    float cx = (index % 12 + 0.5f) * tw, cy = (index / 12 + 0.5f) * th;
    float r = fminf(tw, th) * 0.38f;
    float phase = frame * 0.045f + index * 0.1f;
    unsigned cursor = 0;
    p->path.status = CAIRO_STATUS_SUCCESS;
    p->path.data = p->data;
    p->path.num_data = 51;
    for (unsigned j = 0; j < 12; ++j) {
        float a = j * (2 * pi / 12), b = (j + 1) * (2 * pi / 12);
        float ra = r * (1 + 0.18f * sinf(3 * a + phase));
        float rb = r * (1 + 0.18f * sinf(3 * b + phase));
        float x0 = cx + cosf(a) * ra, y0 = cy + sinf(a) * ra;
        float x1 = cx + cosf(b) * rb, y1 = cy + sinf(b) * rb;
        if (!j) path_move(p, &cursor, x0, y0);
        path_cubic(p, &cursor, x0 - sinf(a) * r * 0.20f,
            y0 + cosf(a) * r * 0.20f, x1 + sinf(b) * r * 0.20f,
            y1 - cosf(b) * r * 0.20f, x1, y1);
    }
    p->data[cursor].header.type = CAIRO_PATH_CLOSE_PATH;
    p->data[cursor].header.length = 1;
}

static void circle(cairo_t *cr, float cx, float cy, float r)
{
    float k = r * 0.552284f;
    cairo_new_sub_path(cr);
    cairo_move_to(cr, cx + r, cy);
    cairo_curve_to(cr, cx + r, cy + k, cx + k, cy + r, cx, cy + r);
    cairo_curve_to(cr, cx - k, cy + r, cx - r, cy + k, cx - r, cy);
    cairo_curve_to(cr, cx - r, cy - k, cx - k, cy - r, cx, cy - r);
    cairo_curve_to(cr, cx + k, cy - r, cx + r, cy - k, cx + r, cy);
    cairo_close_path(cr);
}
static void roundrect(cairo_t *cr, float x, float y, float w, float h, float r)
{
    float k = r * 0.552284f;
    cairo_move_to(cr, x + r, y);
    cairo_line_to(cr, x + w - r, y);
    cairo_curve_to(cr, x + w - r + k, y, x + w, y + r - k, x + w, y + r);
    cairo_line_to(cr, x + w, y + h - r);
    cairo_curve_to(cr, x + w, y + h - r + k, x + w - r + k, y + h, x + w - r, y + h);
    cairo_line_to(cr, x + r, y + h);
    cairo_curve_to(cr, x + r - k, y + h, x, y + h - r + k, x, y + h - r);
    cairo_line_to(cr, x, y + r);
    cairo_curve_to(cr, x, y + r - k, x + r - k, y, x + r, y);
    cairo_close_path(cr);
}
static void circles(PlayScene *s, cairo_t *cr, unsigned count, float span)
{
    for (unsigned i = 0; i < count; ++i) {
        float x = s->width * 0.5f + ((int)(i % 8) - 3.5f) * span / 8;
        float y = s->height * 0.5f + ((int)(i / 8) - 3.5f) * span / 8;
        circle(cr, x, y, span / 9);
        color(cr, i, 0, 210);
        cairo_fill(cr);
    }
}
static void group_bounds(PlayScene *s, unsigned depth, double b[4])
{
    b[0] = b[1] = 1e30; b[2] = b[3] = -1e30;
    for (unsigned d = depth; d < 4; ++d)
        for (unsigned i = 0; i < 3; ++i) {
            float r = fminf(s->width, s->height) * (0.30f - d * 0.035f);
            float x = s->width * (0.37f + i * 0.12f) + d * 5;
            float y = s->height * (0.44f + (i & 1) * 0.16f);
            b[0] = fmin(b[0], x - r); b[1] = fmin(b[1], y - r);
            b[2] = fmax(b[2], x + r); b[3] = fmax(b[3], y + r);
        }
}
static void clip_bounds(cairo_t *cr, const double b[4])
{
    double x = floor(b[0]) - 1, y = floor(b[1]) - 1;
    cairo_rectangle(cr, x, y, ceil(b[2]) + 1 - x, ceil(b[3]) + 1 - y);
    cairo_clip(cr);
}
static void nested_group(PlayScene *s, unsigned depth)
{
    cairo_t *cr = s->cr;
    double b[4]; group_bounds(s, depth, b);
    cairo_save(cr);
    clip_bounds(cr, b);
    cairo_push_group(cr);
    for (unsigned i = 0; i < 3; ++i) {
        float r = fminf(s->width, s->height) * (0.30f - depth * 0.035f);
        float x = s->width * (0.37f + i * 0.12f) + depth * 5;
        float y = s->height * (0.44f + (i & 1) * 0.16f);
        circle(cr, x, y, r);
        color(cr, depth * 3 + i, 0, 255);
        cairo_fill(cr);
    }
    if (depth < 3) nested_group(s, depth + 1);
    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, 180 / 255.0);
    cairo_restore(cr);
}
void play_engine_init(PlayScene *s, uint32_t *pixels)
{
    s->surface = cairo_image_surface_create_for_data((unsigned char *)pixels,
        CAIRO_FORMAT_ARGB32, (int)s->width, (int)s->height, (int)s->width * 4);
    play_check(cairo_surface_status(s->surface), "target surface");
    s->cr = cairo_create(s->surface);
    cairo_set_antialias(s->cr, CAIRO_ANTIALIAS_GRAY);
    cairo_set_miter_limit(s->cr, 4);
    play_check(cairo_status(s->cr), "context");
}
void play_scene_build(PlayScene *s)
{
    int kind = s->spec->kind;
    if (kind == CURVES || kind == RECOLOR || kind == MORPH) {
        s->adapter_bytes = 96 * sizeof(CurvePath);
        s->curves = scene_malloc(s->adapter_bytes);
        if (!s->curves) exit(2);
        for (unsigned i = 0; i < 96; ++i) flower(s, s->curves + i, i, 0);
    } else if (kind == GRADIENTS) {
        float tw = s->width / 16.0f, th = s->height / 8.0f;
        for (unsigned i = 0; i < 128; ++i) {
            float x = (i % 16) * tw + 2, y = (i / 16) * th + 2;
            cairo_pattern_t *p = s->gradients[i] = cairo_pattern_create_linear(x, y, x + tw, y + th);
            cairo_pattern_add_color_stop_rgba(p, 0, 36/255.0, 140/255.0, 240/255.0, 1);
            cairo_pattern_add_color_stop_rgba(p, .5, (80+i)/255.0, 70/255.0, 180/255.0, 220/255.0);
            cairo_pattern_add_color_stop_rgba(p, 1, 250/255.0, 160/255.0, 60/255.0, 1);
            cairo_pattern_set_extend(p, CAIRO_EXTEND_PAD);
            play_check(cairo_pattern_status(p), "gradient");
        }
    } else if (kind == BITMAPS || kind == BITMAP_EDIT) {
        s->image = cairo_image_surface_create_for_data((unsigned char *)s->bitmap,
            CAIRO_FORMAT_ARGB32, 256, 256, 256 * 4);
        play_check(cairo_surface_status(s->image), "bitmap surface");
    } else if (kind == MASK) {
        s->mask = cairo_pattern_create_linear(0, 0, s->width, 0);
        cairo_pattern_add_color_stop_rgba(s->mask, 0, 1, 1, 1, 0);
        cairo_pattern_add_color_stop_rgba(s->mask, 1, 1, 1, 1, 1);
        cairo_pattern_set_extend(s->mask, CAIRO_EXTEND_PAD);
        play_check(cairo_pattern_status(s->mask), "alpha mask");
    } else if (kind == BLUR) {
        float span = fminf(s->width, s->height) * .5f;
        float r = span / 9, step = span / 8;
        s->blur_x = (int)fmax(0, floor(s->width*.5f - 3.5f*step - r) - 11);
        s->blur_y = (int)fmax(0, floor(s->height*.5f - 3.5f*step - r) - 11);
        s->blur_w = (int)fmin(s->width, ceil(s->width*.5f + 3.5f*step + r) + 11) - s->blur_x;
        s->blur_h = (int)fmin(s->height, ceil(s->height*.5f - 1.5f*step + r) + 11) - s->blur_y;
        size_t bytes = (size_t)s->blur_w * s->blur_h * 4;
        s->adapter_bytes = 2 * bytes;
        s->blur_pixels = scene_malloc(bytes); s->blur_scratch = scene_malloc(bytes);
        if (!s->blur_pixels || !s->blur_scratch) exit(2);
        memset(s->blur_pixels, 0, bytes);
        memset(s->blur_scratch, 0, bytes);
        s->blur_surface = cairo_image_surface_create_for_data((unsigned char *)s->blur_pixels,
            CAIRO_FORMAT_ARGB32, s->blur_w, s->blur_h, s->blur_w * 4);
        play_check(cairo_surface_status(s->blur_surface), "blur surface");
        s->blur_cr = cairo_create(s->blur_surface);
        cairo_translate(s->blur_cr, -s->blur_x, -s->blur_y);
        cairo_set_antialias(s->blur_cr, CAIRO_ANTIALIAS_GRAY);
        play_check(cairo_status(s->blur_cr), "blur context");
    }
}
void play_scene_update(PlayScene *s, unsigned frame)
{
    s->frame = frame;
    if (s->spec->kind == MORPH)
        for (unsigned i = 0; i < 96; ++i) flower(s, s->curves + i, i, frame);
    else if (s->spec->kind == BITMAP_EDIT) {
        cairo_surface_flush(s->image);
        bitmap_pixels(s, frame);
        cairo_surface_mark_dirty(s->image);
    }
}
void play_scene_render(PlayScene *s)
{
    int kind = s->spec->kind;
    if (kind == EMPTY) return;
    cairo_t *cr = s->cr;
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgb(cr, 12/255.0, 18/255.0, 30/255.0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    if (kind == RECTS || kind == GRADIENTS) {
        unsigned count = kind == RECTS ? 256 : 128;
        float tw = s->width / 16.0f, th = s->height / (float)(count / 16);
        for (unsigned i = 0; i < count; ++i) {
            float x = (i % 16) * tw + 2, y = (i / 16) * th + 2;
            if (kind == RECTS) { cairo_rectangle(cr, x, y, tw-4, th-4); color(cr, i, 0, 255); }
            else { roundrect(cr, x, y, tw-4, th-4, 5); cairo_set_source(cr, s->gradients[i]); }
            cairo_fill(cr);
        }
    } else if (kind == CURVES || kind == RECOLOR || kind == MORPH) {
        for (unsigned i = 0; i < 96; ++i) {
            cairo_append_path(cr, &s->curves[i].path);
            color(cr, i, kind == RECOLOR ? s->frame : 0, 220);
            cairo_fill_preserve(cr);
            cairo_set_line_width(cr, 1.25);
            cairo_set_source_rgb(cr, 225/255.0, 235/255.0, 245/255.0);
            cairo_stroke(cr);
        }
    } else if (kind == BITMAPS || kind == BITMAP_EDIT) {
        unsigned count = kind == BITMAPS ? 12 : 1;
        for (unsigned i = 0; i < count; ++i) {
            float angle = kind == BITMAPS ? ((int)(i % 3) - 1) * .13f : 0;
            float sx = kind == BITMAPS ? s->width/(4.0f*256)*.85f : s->width*.8f/256;
            float sy = kind == BITMAPS ? s->height/(3.0f*256)*.85f : s->height*.8f/256;
            float cx = kind == BITMAPS ? (i%4+.5f)*s->width/4 : s->width*.5f;
            float cy = kind == BITMAPS ? (i/4+.5f)*s->height/3 : s->height*.5f;
            float xx = cosf(angle)*sx, xy = -sinf(angle)*sy;
            float yx = sinf(angle)*sx, yy = cosf(angle)*sy;
            cairo_matrix_t m = {xx, yx, xy, yy, cx-128*(xx+xy), cy-128*(yx+yy)};
            cairo_save(cr); cairo_transform(cr, &m);
            cairo_set_source_surface(cr, s->image, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
            cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
            cairo_rectangle(cr, 0, 0, 256, 256); cairo_fill(cr);
            cairo_restore(cr);
        }
    } else if (kind == CLIP) {
        circle(cr, s->width/2.0f, s->height/2.0f, fminf(s->width,s->height)*.38f);
        cairo_clip(cr);
        circles(s, cr, 64, fminf(s->width,s->height)*.9f);
    } else if (kind == MASK) {
        float span = fminf(s->width,s->height)*.9f;
        float r = span*(3.5f/8+1.0f/9);
        double b[4] = {s->width*.5f-r, s->height*.5f-r, s->width*.5f+r, s->height*.5f+r};
        clip_bounds(cr, b);
        cairo_push_group(cr);
        circles(s, cr, 64, span);
        cairo_pop_group_to_source(cr);
        cairo_mask(cr, s->mask);
    } else if (kind == GROUPS) nested_group(s, 0);
    else if (kind == BLUR) {
        cairo_save(s->blur_cr);
        cairo_set_operator(s->blur_cr, CAIRO_OPERATOR_CLEAR); cairo_paint(s->blur_cr);
        cairo_set_operator(s->blur_cr, CAIRO_OPERATOR_OVER);
        circles(s, s->blur_cr, 24, fminf(s->width,s->height)*.5f);
        cairo_restore(s->blur_cr);
        play_check(cairo_status(s->blur_cr), "draw blur input");
        cairo_surface_flush(s->blur_surface);
        play_blur(s->blur_pixels, s->blur_scratch, s->blur_w, s->blur_h);
        cairo_surface_mark_dirty(s->blur_surface);
        cairo_set_source_surface(cr, s->blur_surface, s->blur_x, s->blur_y);
        cairo_paint(cr);
    }
    cairo_restore(cr);
    play_check(cairo_status(cr), "render");
    cairo_surface_flush(s->surface);
}
void play_scene_destroy(PlayScene *s)
{
    if (s->image) cairo_surface_destroy(s->image);
    if (s->blur_cr) cairo_destroy(s->blur_cr);
    if (s->blur_surface) cairo_surface_destroy(s->blur_surface);
    if (s->mask) cairo_pattern_destroy(s->mask);
    for (unsigned i = 0; i < 128; ++i)
        if (s->gradients[i]) cairo_pattern_destroy(s->gradients[i]);
    scene_free(s->curves); scene_free(s->blur_pixels); scene_free(s->blur_scratch);
    cairo_destroy(s->cr); cairo_surface_destroy(s->surface);
}
void play_engine_term(void) { cairo_debug_reset_static_data(); }
void play_scene_release_assets(PlayScene *s) { free(s->bitmap); s->bitmap = NULL; }
