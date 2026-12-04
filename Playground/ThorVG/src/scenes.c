/*
 * Aster | A S T E R
 * Playground/ThorVG/src/scenes.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "scenes.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    {"blur", "24 circles in a small group, Gaussian blur sigma=6 quality=50", BLUR}
};

const SceneSpec *play_specs(size_t *count)
{
    *count = sizeof(specs) / sizeof(specs[0]);
    return specs;
}
void play_check(Tvg_Result result, const char *operation, int line)
{
    if (result != TVG_RESULT_SUCCESS) {
        fprintf(stderr, "ThorVG error %d at line %d: %s\n", result, line, operation);
        exit(2);
    }
}
static Tvg_Paint shape(void)
{
    Tvg_Paint p = tvg_shape_new();
    if (!p) { fputs("Cannot create shape\n", stderr); exit(2); }
    return p;
}
static void color(Tvg_Paint p, unsigned i, unsigned frame, uint8_t alpha)
{
    TVG(tvg_shape_set_fill_color(p, (uint8_t)(48 + (i * 31 + frame * 3) % 192),
        (uint8_t)(60 + (i * 53 + frame) % 180),
        (uint8_t)(80 + (i * 17 + frame * 2) % 170), alpha));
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
static void flower(PlayScene *s, Tvg_Paint p, unsigned index, unsigned frame)
{
    const float pi = 3.14159265358979323846f;
    float tw = s->width / 12.0f, th = s->height / 8.0f;
    float cx = (index % 12 + 0.5f) * tw, cy = (index / 12 + 0.5f) * th;
    float r = fminf(tw, th) * 0.38f;
    float phase = frame * 0.045f + index * 0.1f;
    TVG(tvg_shape_reset(p));
    for (unsigned j = 0; j < 12; ++j) {
        float a = j * (2 * pi / 12), b = (j + 1) * (2 * pi / 12);
        float ra = r * (1 + 0.18f * sinf(3 * a + phase));
        float rb = r * (1 + 0.18f * sinf(3 * b + phase));
        float x0 = cx + cosf(a) * ra, y0 = cy + sinf(a) * ra;
        float x1 = cx + cosf(b) * rb, y1 = cy + sinf(b) * rb;
        if (!j) TVG(tvg_shape_move_to(p, x0, y0));
        TVG(tvg_shape_cubic_to(p, x0 - sinf(a) * r * 0.20f,
            y0 + cosf(a) * r * 0.20f, x1 + sinf(b) * r * 0.20f,
            y1 - cosf(b) * r * 0.20f, x1, y1));
    }
    TVG(tvg_shape_close(p));
}
static Tvg_Paint circles(PlayScene *s, unsigned count, float span)
{
    Tvg_Paint scene = tvg_scene_new();
    for (unsigned i = 0; i < count; ++i) {
        Tvg_Paint p = shape();
        float x = s->width * 0.5f + ((int)(i % 8) - 3.5f) * span / 8;
        float y = s->height * 0.5f + ((int)(i / 8) - 3.5f) * span / 8;
        TVG(tvg_shape_append_circle(p, x, y, span / 9, span / 9, true));
        color(p, i, 0, 210);
        TVG(tvg_scene_add(scene, p));
    }
    return scene;
}
static Tvg_Paint nested_group(PlayScene *s, unsigned depth)
{
    Tvg_Paint group = tvg_scene_new();
    for (unsigned i = 0; i < 3; ++i) {
        Tvg_Paint p = shape();
        float radius = fminf(s->width, s->height) * (0.30f - depth * 0.035f);
        float x = s->width * (0.37f + i * 0.12f) + depth * 5;
        float y = s->height * (0.44f + (i & 1) * 0.16f);
        TVG(tvg_shape_append_circle(p, x, y, radius, radius, true));
        color(p, depth * 3 + i, 0, 255);
        TVG(tvg_scene_add(group, p));
    }
    if (depth < 3) TVG(tvg_scene_add(group, nested_group(s, depth + 1)));
    TVG(tvg_paint_set_opacity(group, 180));
    return group;
}
void play_scene_build(PlayScene *s, Tvg_Canvas canvas)
{
    s->canvas = canvas;
    int kind = s->spec->kind;
    if (kind == EMPTY) return;
    Tvg_Paint bg = shape();
    TVG(tvg_shape_append_rect(bg, 0, 0, s->width, s->height, 0, 0, true));
    TVG(tvg_shape_set_fill_color(bg, 12, 18, 30, 255));
    TVG(tvg_canvas_add(canvas, bg));

    if (kind == RECTS || kind == GRADIENTS) {
        unsigned count = kind == RECTS ? 256 : 128;
        unsigned rows = count / 16;
        float tw = s->width / 16.0f, th = s->height / (float)rows;
        for (unsigned i = 0; i < count; ++i) {
            Tvg_Paint p = shape();
            float x = (i % 16) * tw + 2, y = (i / 16) * th + 2;
            float radius = kind == GRADIENTS ? 5 : 0;
            TVG(tvg_shape_append_rect(p, x, y, tw - 4, th - 4, radius, radius, true));
            if (kind == GRADIENTS) {
                Tvg_Gradient g = tvg_linear_gradient_new();
                Tvg_Color_Stop stops[] = {{0, 36, 140, 240, 255},
                    {0.5f, (uint8_t)(80 + i), 70, 180, 220}, {1, 250, 160, 60, 255}};
                TVG(tvg_linear_gradient_set(g, x, y, x + tw, y + th));
                TVG(tvg_gradient_set_color_stops(g, stops, 3));
                TVG(tvg_shape_set_gradient(p, g));
            } else color(p, i, 0, 255);
            TVG(tvg_canvas_add(canvas, p));
        }
    } else if (kind == CURVES || kind == RECOLOR || kind == MORPH) {
        for (unsigned i = 0; i < 96; ++i) {
            Tvg_Paint p = shape();
            flower(s, p, i, 0);
            color(p, i, 0, 220);
            TVG(tvg_shape_set_stroke_width(p, 1.25f));
            TVG(tvg_shape_set_stroke_color(p, 225, 235, 245, 255));
            TVG(tvg_canvas_add(canvas, p));
            s->paints[s->count++] = p;
        }
    } else if (kind == BITMAPS || kind == BITMAP_EDIT) {
        unsigned count = kind == BITMAPS ? 12 : 1;
        for (unsigned i = 0; i < count; ++i) {
            Tvg_Paint p = tvg_picture_new();
            TVG(tvg_picture_load_raw(p, s->bitmap, 256, 256, TVG_COLORSPACE_ARGB8888, false));
            TVG(tvg_picture_set_filter(p, TVG_FILTER_METHOD_BILINEAR));
            float angle = kind == BITMAPS ? ((int)(i % 3) - 1) * 0.13f : 0;
            float sx = kind == BITMAPS ? s->width / (4.0f * 256) * 0.85f : s->width * 0.8f / 256;
            float sy = kind == BITMAPS ? s->height / (3.0f * 256) * 0.85f : s->height * 0.8f / 256;
            float cx = kind == BITMAPS ? (i % 4 + 0.5f) * s->width / 4 : s->width * 0.5f;
            float cy = kind == BITMAPS ? (i / 4 + 0.5f) * s->height / 3 : s->height * 0.5f;
            Tvg_Matrix m = {cosf(angle) * sx, -sinf(angle) * sy, 0,
                sinf(angle) * sx, cosf(angle) * sy, 0, 0, 0, 1};
            m.e13 = cx - 128 * (m.e11 + m.e12);
            m.e23 = cy - 128 * (m.e21 + m.e22);
            TVG(tvg_paint_set_transform(p, &m));
            TVG(tvg_canvas_add(canvas, p));
            s->paints[s->count++] = p;
        }
    } else if (kind == CLIP || kind == MASK) {
        Tvg_Paint group = circles(s, 64, fminf(s->width, s->height) * 0.9f);
        Tvg_Paint mask = shape();
        if (kind == CLIP) {
            float r = fminf(s->width, s->height) * 0.38f;
            TVG(tvg_shape_append_circle(mask, s->width / 2.0f, s->height / 2.0f, r, r, true));
            TVG(tvg_paint_set_clip(group, mask));
        } else {
            TVG(tvg_shape_append_rect(mask, 0, 0, s->width, s->height, 0, 0, true));
            Tvg_Gradient g = tvg_linear_gradient_new();
            Tvg_Color_Stop stops[] = {{0, 255, 255, 255, 0}, {1, 255, 255, 255, 255}};
            TVG(tvg_linear_gradient_set(g, 0, 0, s->width, 0));
            TVG(tvg_gradient_set_color_stops(g, stops, 2));
            TVG(tvg_shape_set_gradient(mask, g));
            TVG(tvg_paint_set_mask_method(group, mask, TVG_MASK_METHOD_ALPHA));
        }
        TVG(tvg_canvas_add(canvas, group));
    } else if (kind == GROUPS) {
        TVG(tvg_canvas_add(canvas, nested_group(s, 0)));
    } else if (kind == BLUR) {
        Tvg_Paint group = circles(s, 24, fminf(s->width, s->height) * 0.5f);
        TVG(tvg_scene_add_effect_gaussian_blur(group, 6, 0, 0, 50));
        TVG(tvg_canvas_add(canvas, group));
    }
}
void play_scene_update(PlayScene *s, unsigned frame)
{
    if (s->spec->kind == RECOLOR)
        for (unsigned i = 0; i < s->count; ++i) color(s->paints[i], i, frame, 220);
    else if (s->spec->kind == MORPH)
        for (unsigned i = 0; i < s->count; ++i) flower(s, s->paints[i], i, frame);
    else if (s->spec->kind == BITMAP_EDIT) {
        bitmap_pixels(s, frame);
        TVG(tvg_picture_load_raw(s->paints[0], s->bitmap, 256, 256, TVG_COLORSPACE_ARGB8888, false));
    }
}
void play_scene_release_assets(PlayScene *s) { free(s->bitmap); s->bitmap = NULL; }
