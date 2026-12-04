/*
 * Aster | A S T E R
 * Playground/ThorVG/src/main.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "scenes.h"
#include "profile.h"
#include "host.h"
#include "display.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    ApStats heap;
    uint64_t rss;
} Snapshot;
static Snapshot snap(const char *name)
{
    Snapshot s = {name, ap_stats(), host_rss_bytes()};
    return s;
}
static void render(Tvg_Canvas canvas, int empty)
{
    if (empty) return;
    TVG(tvg_canvas_update(canvas));
    TVG(tvg_canvas_draw(canvas, true));
    TVG(tvg_canvas_sync(canvas));
}
static int compare_u64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
static uint64_t hash_pixels(const uint32_t *p, size_t count)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < count; ++i) {
        uint32_t value = p[i];
        for (unsigned j = 0; j < 4; ++j) {
            h ^= (value >> (j * 8)) & 255u;
            h *= UINT64_C(1099511628211);
        }
    }
    return h;
}
static void save_ppm(const char *path, const uint32_t *p, unsigned w, unsigned h)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (size_t i = 0; i < (size_t)w * h; ++i) {
        unsigned char rgb[] = {(unsigned char)(p[i] >> 16), (unsigned char)(p[i] >> 8), (unsigned char)p[i]};
        if (fwrite(rgb, 1, 3, f) != 3) exit(2);
    }
    if (fclose(f)) exit(2);
}
static void write_stats(FILE *f, ApStats s)
{
    fprintf(f, "{\"live_bytes\":%" PRIu64 ",\"peak_bytes\":%" PRIu64
        ",\"live_blocks\":%" PRIu64 ",\"peak_blocks\":%" PRIu64
        ",\"allocation_calls\":%" PRIu64 ",\"free_calls\":%" PRIu64
        ",\"realloc_calls\":%" PRIu64 ",\"requested_total\":%" PRIu64
        ",\"failures\":%" PRIu64 ",\"largest_request\":%" PRIu64 "}",
        s.live_bytes, s.peak_bytes, s.live_blocks, s.peak_blocks,
        s.allocation_calls, s.free_calls, s.realloc_calls,
        s.requested_total, s.failures, s.largest_request);
}
static void write_array(FILE *f, const char *name, const uint64_t *v, unsigned n)
{
    fprintf(f, ",\n\"%s\":[", name);
    for (unsigned i = 0; i < n; ++i) fprintf(f, "%s%" PRIu64, i ? "," : "", v[i]);
    fputs("]", f);
}
static unsigned number(const char *s, unsigned minimum)
{
    char *end = NULL;
    unsigned long n = strtoul(s, &end, 10);
    if (!*s || *end || n < minimum || n > 100000) { fprintf(stderr, "Invalid number: %s\n", s); exit(2); }
    return (unsigned)n;
}
static unsigned positive(const char *s) { return number(s, 1); }
int main(int argc, char **argv)
{
    const char *scene_name = "gradients", *json_path = NULL, *image_path = NULL;
    unsigned width = 800, height = 480, frames = 120, warmup = 12, view_seconds = 0;
    int headless = 0, single_frame = 0, fixed_frame = 0, require_single_cpu = 0;
    size_t spec_count;
    const SceneSpec *specs = play_specs(&spec_count), *spec = NULL;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--headless")) headless = 1;
        else if (!strcmp(argv[i], "--require-single-cpu")) require_single_cpu = 1;
        else if (!strcmp(argv[i], "--single-frame")) single_frame = 1;
        else if (!strcmp(argv[i], "--fixed-frame")) fixed_frame = 1;
        else if (!strcmp(argv[i], "--list")) {
            for (size_t j = 0; j < spec_count; ++j) printf("%s\t%s\n", specs[j].name, specs[j].description);
            return 0;
        } else if (i + 1 < argc && !strcmp(argv[i], "--scene")) scene_name = argv[++i];
        else if (i + 1 < argc && !strcmp(argv[i], "--json")) json_path = argv[++i];
        else if (i + 1 < argc && !strcmp(argv[i], "--image")) image_path = argv[++i];
        else if (i + 1 < argc && !strcmp(argv[i], "--width")) width = positive(argv[++i]);
        else if (i + 1 < argc && !strcmp(argv[i], "--height")) height = positive(argv[++i]);
        else if (i + 1 < argc && !strcmp(argv[i], "--frames")) frames = positive(argv[++i]);
        else if (i + 1 < argc && !strcmp(argv[i], "--warmup")) warmup = number(argv[++i], 0);
        else if (i + 1 < argc && !strcmp(argv[i], "--view-seconds")) view_seconds = positive(argv[++i]);
        else {
            fprintf(stderr, "Usage: %s [--scene NAME] [--headless] [--width N --height N] "
                "[--frames N --warmup N] [--single-frame | --fixed-frame] [--require-single-cpu] "
                "[--json FILE] [--image PPM] [--view-seconds N] [--list]\n", argv[0]);
            return 2;
        }
    }
    if (width > 4096 || height > 4096 || frames > 10000) return 2;
    if (single_frame) {
        if (!headless || view_seconds || fixed_frame) {
            fputs("--single-frame requires --headless and excludes preview/fixed-frame\n", stderr);
            return 2;
        }
        frames = warmup = 0;
    }
    for (size_t i = 0; i < spec_count; ++i)
        if (!strcmp(scene_name, specs[i].name)) spec = &specs[i];
    if (!spec) { fprintf(stderr, "Unknown scene: %s\n", scene_name); return 2; }

    Display display = display_open(width, height, headless);
    Snapshot stages[9];
    unsigned stage_count = 0;
    stages[stage_count++] = snap("sdl_baseline");
    size_t pixel_count = (size_t)width * height;
    uint32_t *pixels = calloc(pixel_count, sizeof(*pixels));
    uint64_t *draw_times = frames ? calloc(frames, sizeof(*draw_times)) : NULL;
    uint64_t *mutation_times = frames ? calloc(frames, sizeof(*mutation_times)) : NULL;
    if (!pixels || (frames && (!draw_times || !mutation_times))) return 2;
    /* Touch every output page before the engine baseline is taken. */
    for (size_t i = 0; i < pixel_count; ++i) pixels[i] = 0xff0c121eu;
    PlayScene scene;
    play_scene_init(&scene, spec, width, height);
    stages[stage_count++] = snap("host_buffers");
    ap_scope(1);
    uint64_t started = host_now_ns();
    TVG(tvg_engine_init(0));
    Tvg_Canvas canvas = tvg_swcanvas_create(TVG_ENGINE_OPTION_DEFAULT);
    if (!canvas) return 2;
    TVG(tvg_swcanvas_set_target(canvas, pixels, width, width, height, TVG_COLORSPACE_ARGB8888));
    uint64_t init_ns = host_now_ns() - started;
    ap_scope(0);
    stages[stage_count++] = snap("engine_init");
    ap_scope(1);
    started = host_now_ns();
    play_scene_build(&scene, canvas);
    uint64_t build_ns = host_now_ns() - started;
    ap_scope(0);
    stages[stage_count++] = snap("scene_build");
    HostExecution execution_before = host_execution();
    if (require_single_cpu && (!ASTER_HEADLESS_ONLY || execution_before.threads != 1 ||
            execution_before.affinity_count != 1 || execution_before.cpu != execution_before.affinity_cpu)) {
        fputs("Single-CPU constraint unavailable: require SDL-free binary, one thread, one allowed CPU\n", stderr);
        return 4;
    }
    uint64_t cold_process_start = host_cpu_ns(), cold_thread_start = host_thread_cpu_ns();
    ap_scope(1);
    started = host_now_ns();
    render(canvas, spec->kind == 0);
    uint64_t cold_ns = host_now_ns() - started;
    ap_scope(0);
    uint64_t cold_thread_ns = host_thread_cpu_ns() - cold_thread_start;
    uint64_t cold_process_ns = host_cpu_ns() - cold_process_start;
    HostExecution execution_after = host_execution();
    if (require_single_cpu && (execution_after.threads != 1 || execution_after.affinity_count != 1 ||
            execution_after.cpu != execution_before.affinity_cpu || execution_after.affinity_cpu != execution_before.affinity_cpu)) {
        fputs("Single-CPU constraint changed during rendering\n", stderr);
        return 4;
    }
    uint64_t first_hash = hash_pixels(pixels, pixel_count);
    stages[stage_count++] = snap("cold_frame");
    ap_scope(1);
    for (unsigned i = 0; i < warmup; ++i) {
        if (!fixed_frame) play_scene_update(&scene, i + 1);
        render(canvas, spec->kind == 0);
    }
    ap_scope(0);
    stages[stage_count++] = snap("warm");
    ApStats before_frames = ap_stats();
    uint64_t cpu_start = host_cpu_ns();
    for (unsigned i = 0; i < frames; ++i) {
        ap_scope(1);
        started = host_now_ns();
        if (!fixed_frame) play_scene_update(&scene, warmup + i + 1);
        mutation_times[i] = fixed_frame ? 0 : host_now_ns() - started;
        started = host_now_ns();
        render(canvas, spec->kind == 0);
        draw_times[i] = host_now_ns() - started;
        ap_scope(0);
    }
    uint64_t cpu_ns = host_cpu_ns() - cpu_start;
    ApStats after_frames = ap_stats();
    stages[stage_count++] = snap("steady");
    uint64_t final_hash = hash_pixels(pixels, pixel_count);
    uint64_t benchmark_peak_rss = host_peak_rss_bytes();
    if (image_path) save_ppm(image_path, pixels, width, height);
    if (!headless) {
        char title[200];
        snprintf(title, sizeof(title), "Aster / ThorVG CPU / %s / %ux%u", scene_name, width, height);
        display_title(&display, title);
        uint64_t end = host_now_ns() + (uint64_t)view_seconds * 1000000000;
        int interactive = !json_path && !view_seconds;
        unsigned frame = warmup + frames + 1;
        do {
            if (!present(&display, pixels, width)) break;
            if (!view_seconds && !interactive) break;
            /* Preview work happens after the benchmark snapshot. */
            ap_scope(1);
            if (!fixed_frame) play_scene_update(&scene, frame++);
            render(canvas, spec->kind == 0);
            ap_scope(0);
            display_delay();
        } while (interactive || host_now_ns() < end);
    }
    ap_scope(1);
    started = host_now_ns();
    TVG(tvg_canvas_destroy(canvas));
    uint64_t destroy_ns = host_now_ns() - started;
    ap_scope(0);
    stages[stage_count++] = snap("canvas_destroy");
    ap_scope(1);
    started = host_now_ns();
    TVG(tvg_engine_term());
    uint64_t term_ns = host_now_ns() - started;
    ap_scope(0);
    stages[stage_count++] = snap("engine_term");
    ApStats finished = ap_stats();

    FILE *out = json_path ? fopen(json_path, "w") : stdout;
    if (!out) { perror(json_path); return 2; }
    DisplayVersion sdl = display_version();
    /* Both modes retain the existing cold-frame measurement; no hidden warmup. */
    fprintf(out, "{\n\"schema\":1,\"scene\":\"%s\",\"description\":\"%s\","
        "\"variant\":\"%s\",\"thorvg\":\"1.1.2\",\"sdl\":\"%u.%u.%u\","
        "\"width\":%u,\"height\":%u,\"frames\":%u,\"warmup\":%u,"
        "\"windowed\":%s,\"workers\":0,\"simd\":false,"
        "\"output_bytes\":%zu,\"asset_bytes\":%zu,\"harness_timing_bytes\":%zu,"
        "\"init_ns\":%" PRIu64 ",\"build_ns\":%" PRIu64 ",\"cold_render_ns\":%" PRIu64
        ",\"steady_cpu_ns\":%" PRIu64 ",\"benchmark_peak_rss_bytes\":%" PRIu64
        ",\"first_hash\":\"%016" PRIx64 "\",\"final_hash\":\"%016" PRIx64 "\","
        "\"steady_allocation_calls\":%" PRIu64 ",\"steady_realloc_calls\":%" PRIu64 ",\n\"stages\":[",
        scene_name, spec->description, ASTER_PROFILED ? "profiled" : "native",
        sdl.major, sdl.minor, sdl.patch, width, height, frames, warmup,
        headless ? "false" : "true", pixel_count * 4, scene.asset_bytes,
        (size_t)frames * sizeof(uint64_t) * 2, init_ns, build_ns, cold_ns,
        cpu_ns, benchmark_peak_rss, first_hash, final_hash,
        after_frames.allocation_calls - before_frames.allocation_calls,
        after_frames.realloc_calls - before_frames.realloc_calls);
    for (unsigned i = 0; i < stage_count; ++i) {
        fprintf(out, "%s{\"name\":\"%s\",\"rss_bytes\":%" PRIu64 ",\"heap\":",
            i ? "," : "", stages[i].name, stages[i].rss);
        write_stats(out, stages[i].heap);
        fputs("}", out);
    }
    fputs("]", out);
    fprintf(out, ",\n\"single_frame\":%s,\"fixed_frame\":%s,\"render_passes\":%u,"
        "\"destroy_ns\":%" PRIu64 ",\"term_ns\":%" PRIu64,
        single_frame ? "true" : "false", fixed_frame ? "true" : "false",
        1 + warmup + frames, destroy_ns, term_ns);
    fprintf(out, ",\n\"execution\":{\"required_single_cpu\":%s,\"display_backend\":\"%s\","
        "\"auto_vectorization_disabled\":%s,\"threads_before\":%d,\"threads_after\":%d,"
        "\"affinity_count_before\":%d,\"affinity_count_after\":%d,"
        "\"affinity_cpu_before\":%d,\"affinity_cpu_after\":%d,\"cpu_before\":%d,\"cpu_after\":%d,"
        "\"cold_thread_cpu_ns\":%" PRIu64 ",\"cold_process_cpu_ns\":%" PRIu64 "}",
        require_single_cpu ? "true" : "false", ASTER_HEADLESS_ONLY ? "none" : "sdl",
        ASTER_DISABLE_AUTOVECTOR ? "true" : "false", execution_before.threads, execution_after.threads,
        execution_before.affinity_count, execution_after.affinity_count,
        execution_before.affinity_cpu, execution_after.affinity_cpu, execution_before.cpu, execution_after.cpu,
        cold_thread_ns, cold_process_ns);
    write_array(out, "render_ns", draw_times, frames);
    write_array(out, "mutation_ns", mutation_times, frames);
    fputs("\n}\n", out);
    if (out != stdout && fclose(out)) return 2;
    if (frames) qsort(draw_times, frames, sizeof(*draw_times), compare_u64);
    fprintf(stderr, "%s %s: heap_peak=%" PRIu64 " bytes, render_median=%.3f ms, remaining=%" PRIu64 "\n",
        ASTER_PROFILED ? "profiled" : "native", scene_name,
        after_frames.peak_bytes, (frames ? draw_times[frames / 2] : cold_ns) / 1e6, finished.live_bytes);
    play_scene_release_assets(&scene);
    free(pixels);
    free(draw_times);
    free(mutation_times);
    display_close(&display);
    return ASTER_PROFILED && (finished.live_bytes || finished.live_blocks || finished.failures) ? 3 : 0;
}
