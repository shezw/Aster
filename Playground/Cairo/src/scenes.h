/*
 * Aster | A S T E R
 * Playground/Cairo/src/scenes.h | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_CAIRO_SCENES_H
#define ASTER_CAIRO_SCENES_H
#include <cairo.h>
#include <stdint.h>
#include <stddef.h>

typedef struct { const char *name, *description; int kind; } SceneSpec;
typedef struct {
    cairo_path_t path;
    cairo_path_data_t data[51]; /* move + 12 cubics + close */
} CurvePath;
typedef struct {
    const SceneSpec *spec;
    unsigned width, height, frame;
    uint32_t *bitmap;
    size_t asset_bytes, adapter_bytes;
    cairo_surface_t *surface, *image, *blur_surface;
    cairo_t *cr, *blur_cr;
    cairo_pattern_t *gradients[128], *mask;
    CurvePath *curves;
    uint32_t *blur_pixels, *blur_scratch;
    int blur_x, blur_y, blur_w, blur_h;
} PlayScene;

const SceneSpec *play_specs(size_t *count);
void play_scene_init(PlayScene *s, const SceneSpec *spec, unsigned w, unsigned h);
void play_engine_init(PlayScene *s, uint32_t *pixels);
void play_scene_build(PlayScene *s);
void play_scene_update(PlayScene *s, unsigned frame);
void play_scene_render(PlayScene *s);
void play_scene_destroy(PlayScene *s);
void play_engine_term(void);
void play_scene_release_assets(PlayScene *s);
void play_check(cairo_status_t status, const char *operation);
#endif
