/*
 * Aster | A S T E R
 * Playground/Cairo/src/lifecycle_test.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "scenes.h"
#include "profile.h"
#include <stdio.h>
#include <stdlib.h>
int main(void)
{
    ApStats startup = ap_stats();
    if (!startup.live_bytes) return 1;
    uint32_t *pixels = calloc(320 * 240, 4);
    if (!pixels) return 1;
    size_t count; const SceneSpec *specs = play_specs(&count);
    for (unsigned repeat = 0; repeat < 3; ++repeat)
        for (size_t i = 0; i < count; ++i) {
            PlayScene scene;
            play_scene_init(&scene, specs + i, 320, 240);
            ap_scope(1);
            play_engine_init(&scene, pixels); play_scene_build(&scene);
            for (unsigned frame = 0; frame < 10; ++frame) {
                play_scene_update(&scene, frame); play_scene_render(&scene);
            }
            play_scene_destroy(&scene); play_engine_term(); ap_scope(0);
            play_scene_release_assets(&scene);
            ApStats end = ap_stats();
            if (end.live_bytes != startup.live_bytes || end.live_blocks != startup.live_blocks || end.failures) {
                fprintf(stderr, "Lifecycle leak: %s round %u\n", specs[i].name, repeat); return 1;
            }
        }
    free(pixels);
    puts("PASS 36 scene lifecycles: no growth above Pixman startup dispatch tables");
    return 0;
}
