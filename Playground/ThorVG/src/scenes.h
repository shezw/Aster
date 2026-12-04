/*
 * Aster | A S T E R
 * Playground/ThorVG/src/scenes.h | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_SCENES_H
#define ASTER_SCENES_H
#include <stddef.h>
#include <stdint.h>
#include "thorvg_capi.h"
#define PLAY_MAX_PAINTS 256
typedef struct {
    const char *name;
    const char *description;
    int kind;
} SceneSpec;
typedef struct {
    const SceneSpec *spec;
    Tvg_Canvas canvas;
    Tvg_Paint paints[PLAY_MAX_PAINTS];
    unsigned count, width, height;
    uint32_t *bitmap;
    size_t asset_bytes;
} PlayScene;
const SceneSpec *play_specs(size_t *count);
void play_check(Tvg_Result result, const char *operation, int line);
#define TVG(call) play_check((call), #call, __LINE__)
void play_scene_init(PlayScene *s, const SceneSpec *spec, unsigned w, unsigned h);
void play_scene_build(PlayScene *s, Tvg_Canvas canvas);
void play_scene_update(PlayScene *s, unsigned frame);
void play_scene_release_assets(PlayScene *s);
#endif
