/*
 * Aster | A S T E R
 * Embedded / EMB Live Stream Acceptance Suite (works with ASTER_RTC_ENABLE=ON and OFF) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Verifies:
 *   1. Vendor embedded C SDK / RTMP-WHIP pusher exposed via aster.emb.custom("vendor.rtc")
 *   2. Simultaneous multi-<video> live display: local push preview (MediaStream.fromId -> srcObject)
 *      + remote digital-human/live stream (src="aster-stream://...")
 *   3. Real rendered framebuffer pixel verification (initial frames, dynamic resize & repaint,
 *      track.enabled=false blanking, overlay UI preservation)
 *   4. Live stream PCM audio routing to AudioOut + muted suppression
 *   5. EMB control projection ("media.stream") + vendor business events (ASR/TTS/push stats)
 *   6. Hardware hole-punch mode (ASTER_LIVE_STREAM_HOLE_PUNCH + VideoOut viewport verification)
 */
#include "aster/media.h"
#if EMB_ENABLE
#include "aster/emb.h"
#endif
#include "aster/view.h"
#include "aster/script.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

struct AsterMediaAudioTrack   { uint32_t rate; uint8_t ch; };
struct AsterMediaVideoSurface { uint64_t id; };

typedef struct {
    unsigned opens;
    unsigned closes;
    uint32_t frames_written;
    int16_t  last_sample;
} MockAudioOut;

static AsterStatus ao_open(void *ctx, const AsterMediaAudioTrackConfig *cfg,
                           AsterMediaAudioPullFn pull_cb, void *pull_opaque,
                           AsterMediaAudioTrack **out_track)
{
    (void)pull_cb; (void)pull_opaque;
    MockAudioOut *m = (MockAudioOut *)ctx;
    ++m->opens;
    AsterMediaAudioTrack *t = (AsterMediaAudioTrack *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    t->rate = cfg->sample_rate_hz;
    t->ch = cfg->channels;
    *out_track = t;
    return ASTER_OK;
}

static void ao_close(void *ctx, AsterMediaAudioTrack *track)
{
    ++((MockAudioOut *)ctx)->closes;
    free(track);
}

static AsterStatus ao_write(void *ctx, AsterMediaAudioTrack *track,
                            const void *data, uint32_t frames, uint32_t *out_written)
{
    (void)track;
    MockAudioOut *m = (MockAudioOut *)ctx;
    const int16_t *pcm = (const int16_t *)data;
    if (frames > 0u) m->last_sample = pcm[0];
    m->frames_written += frames;
    if (out_written) *out_written = frames;
    return ASTER_OK;
}

typedef struct {
    unsigned surfaces_created;
    unsigned surfaces_destroyed;
    unsigned viewport_updates;
    AsterMediaViewport last_vp;
} MockVideoOut;

static AsterStatus vo_create_surface(void *ctx, uint64_t sid, AsterMediaVideoSurface **out_surf)
{
    MockVideoOut *m = (MockVideoOut *)ctx;
    ++m->surfaces_created;
    AsterMediaVideoSurface *s = (AsterMediaVideoSurface *)calloc(1u, sizeof(*s));
    if (!s) return ASTER_NOMEM;
    s->id = sid;
    *out_surf = s;
    return ASTER_OK;
}

static void vo_destroy_surface(void *ctx, AsterMediaVideoSurface *surf)
{
    ++((MockVideoOut *)ctx)->surfaces_destroyed;
    free(surf);
}

static AsterStatus vo_set_viewport(void *ctx, AsterMediaVideoSurface *surf, const AsterMediaViewport *vp)
{
    (void)surf;
    MockVideoOut *m = (MockVideoOut *)ctx;
    m->last_vp = *vp;
    ++m->viewport_updates;
    return ASTER_OK;
}

/* Simulated Vendor Embedded C SDK / Pusher (e.g. Aliyun ARTC C SDK / RTMP-WHIP pusher) */
typedef struct {
    Aster   *owner;
    uint64_t reg_id;
    bool     pushing;
    bool     in_room;
    unsigned vp_calls;
    AsterMediaViewport last_stream_vp;
} VendorEmbRtcCtx;

static AsterStatus hw_stream_vp(void *ctx, const char *stream_id, const AsterMediaViewport *vp)
{
    (void)stream_id;
    VendorEmbRtcCtx *v = (VendorEmbRtcCtx *)ctx;
    ++v->vp_calls;
    v->last_stream_vp = *vp;
    return ASTER_OK;
}

static void fill_solid_argb(uint32_t *buf, uint32_t w, uint32_t h, uint32_t argb)
{
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; ++i) buf[i] = argb;
}

#if EMB_ENABLE
static AsterStatus vendor_rtc_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                   const AsterEmbValue *args, AsterEmbValue *out_res,
                                   AsterEmbError *err)
{
    (void)handle;
    VendorEmbRtcCtx *v = (VendorEmbRtcCtx *)ctx;
    if (strcmp(method, "startLive") == 0) {
        const char *room = NULL;
        (void)aster_emb_obj_get_str(args, "room", &room, NULL);
        v->pushing = true;
        v->in_room = true;

        /* 1. Register local camera push preview stream (no camera lock contention!) */
        AsterMediaLiveStreamDesc local_desc;
        memset(&local_desc, 0, sizeof(local_desc));
        local_desc.stream_id = "pub-preview";
        local_desc.label = "Local Push Preview";
        local_desc.flags = ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_LOCAL | ASTER_LIVE_STREAM_SNAPSHOT;
        local_desc.width = 160u;
        local_desc.height = 120u;
        CHECK(aster_media_live_stream_register(v->owner, &local_desc) == ASTER_OK);

        /* 2. Register remote digital-human / live stream (video + audio) */
        AsterMediaLiveStreamDesc remote_desc;
        memset(&remote_desc, 0, sizeof(remote_desc));
        remote_desc.stream_id = "dh-remote";
        remote_desc.label = "Aliyun Digital Human";
        remote_desc.flags = ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_AUDIO |
                            ASTER_LIVE_STREAM_REMOTE | ASTER_LIVE_STREAM_SNAPSHOT;
        remote_desc.width = 160u;
        remote_desc.height = 120u;
        remote_desc.audio_rate_hz = 16000u;
        remote_desc.audio_channels = 1u;
        CHECK(aster_media_live_stream_register(v->owner, &remote_desc) == ASTER_OK);

        AsterEmbField fields[] = {
            { "room",            aster_emb_val_str(room ? room : "default") },
            { "previewStreamId", aster_emb_val_str("pub-preview") },
            { "remoteStreamId",  aster_emb_val_str("dh-remote") },
            { "pushing",         aster_emb_val_bool(true) }
        };
        AsterEmbValue obj = aster_emb_val_object(fields, sizeof(fields) / sizeof(fields[0]));
        return aster_emb_value_clone(v->owner, &obj, out_res);
    }
    if (strcmp(method, "stopLive") == 0) {
        v->pushing = false;
        v->in_room = false;
        (void)aster_media_live_stream_unregister(v->owner, "pub-preview");
        (void)aster_media_live_stream_unregister(v->owner, "dh-remote");
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown vendor.rtc method");
    return ASTER_UNSUPPORTED;
}
#endif

static size_t g_js_errors = 0;
static void log_cb(void *ctx, bool is_err, const char *msg, size_t len)
{
    (void)ctx;
    if (is_err) {
        ++g_js_errors;
        fprintf(stderr, "[JS ERR] %.*s\n", (int)len, msg);
    }
}

static bool pixel_close_rgb(uint32_t px, uint8_t er, uint8_t eg, uint8_t eb, int tol)
{
    uint8_t a = (uint8_t)((px >> 24) & 0xFFu);
    uint8_t r = (uint8_t)((px >> 16) & 0xFFu);
    uint8_t g = (uint8_t)((px >> 8) & 0xFFu);
    uint8_t b = (uint8_t)(px & 0xFFu);
    int dr = (int)r - (int)er; if (dr < 0) dr = -dr;
    int dg = (int)g - (int)eg; if (dg < 0) dg = -dg;
    int db = (int)b - (int)eb; if (db < 0) db = -db;
    return a >= 250u && dr <= tol && dg <= tol && db <= tol;
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 32u * 1024u * 1024u;
    cfg.policy.emb = true;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    CHECK(aster_mount(a, argv[1]) == ASTER_OK);

    MockAudioOut ao_ctx;
    memset(&ao_ctx, 0, sizeof(ao_ctx));
    AsterMediaAudioOut ao = {
        .struct_size = sizeof(ao),
        .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "emb-i2s-pcm",
        .context = &ao_ctx,
        .caps = ASTER_AUDIO_OUT_CAP_PUSH,
        .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 16000u,
        .preferred_channels = 1u,
        .max_tracks = 1u,
        .open_track = ao_open,
        .close_track = ao_close,
        .write_frames = ao_write
    };
    CHECK(aster_media_register_audio_out(a, &ao) == ASTER_OK);

    VendorEmbRtcCtx vctx;
    memset(&vctx, 0, sizeof(vctx));
    vctx.owner = a;

#if EMB_ENABLE
    AsterEmbProvider vp;
    memset(&vp, 0, sizeof(vp));
    vp.name = "vendor.rtc";
    vp.domain = ASTER_EMB_DOMAIN_CUSTOM;
    vp.custom_namespace = "vendor.rtc";
    vp.context = &vctx;
    vp.ops.call_sync = vendor_rtc_call;
    CHECK(aster_emb_register_custom(a, "vendor.rtc", &vp, &vctx.reg_id) == ASTER_OK);
#else
    AsterMediaLiveStreamDesc local_desc = {
        .stream_id = "pub-preview", .label = "Local Push Preview",
        .flags = ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_LOCAL | ASTER_LIVE_STREAM_SNAPSHOT,
        .width = 160u, .height = 120u
    };
    AsterMediaLiveStreamDesc remote_desc = {
        .stream_id = "dh-remote", .label = "Aliyun Digital Human",
        .flags = ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_AUDIO | ASTER_LIVE_STREAM_REMOTE | ASTER_LIVE_STREAM_SNAPSHOT,
        .width = 160u, .height = 120u, .audio_rate_hz = 16000u, .audio_channels = 1u
    };
    CHECK(aster_media_live_stream_register(a, &local_desc) == ASTER_OK);
    CHECK(aster_media_live_stream_register(a, &remote_desc) == ASTER_OK);
#endif

    const char *html =
        "<!doctype html><html><body style='margin:0;background:#101010;'>"
        "<div id='stage' style='position:relative;width:320px;height:240px;'>"
        "  <video id='local-vid' style='position:absolute;left:0px;top:0px;width:160px;height:120px;display:block;object-fit:fill;'></video>"
        "  <video id='remote-vid' style='position:absolute;left:160px;top:0px;width:160px;height:120px;display:block;object-fit:fill;'></video>"
        "  <div id='overlay' style='position:absolute;left:170px;top:10px;width:40px;height:20px;background:#ffffff;'></div>"
        "</div></body></html>";

    AsterDocument *doc = NULL;
    CHECK(aster_document_create(a, &doc) == ASTER_OK);

    AsterScriptConfig scfg = { .log = log_cb, .stack_limit = 4u * 1024u * 1024u };
    AsterScript *js = NULL;
    CHECK(aster_script_create(doc, &scfg, &js) == ASTER_OK);

    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vcfg;
    aster_view_config_init(&vcfg);
#if ASTER_BACKEND_ROMAN_COMPILED
    vcfg.backend = ASTER_ROMAN;
#elif ASTER_BACKEND_CAIRO_COMPILED
    vcfg.backend = ASTER_CAIRO;
#else
    vcfg.backend = ASTER_THORVG;
#endif
    vcfg.width = 320;
    vcfg.height = 240;
    vcfg.fonts = &font;
    vcfg.font_count = 1u;
    AsterView *view = NULL;
    CHECK(aster_view_create(doc, &vcfg, &view) == ASTER_OK);

    AsterHTMLParser *parser = NULL;
    CHECK(aster_html_parser_create(doc, NULL, NULL, &parser) == ASTER_OK);
    CHECK(aster_html_parser_feed(parser, html, strlen(html), true) == ASTER_OK);
    aster_html_parser_destroy(parser);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);

    uint32_t *px = (uint32_t *)calloc(320u * 240u, sizeof(uint32_t));
    CHECK(px != NULL);
    AsterDrawTarget tgt = { .pixels = px, .width = 320, .height = 240, .stride_pixels = 320 };

    /* 1. Start live session via EMB, verify media.stream listing, bind both <video> elements */
    const char *setup_js =
        "globalThis.EMB_RES = { started:false, streamCount:0, events:[], resizes:0, localMeta:0, remoteMeta:0 };\n"
        "(async () => {\n"
        "  let localId = 'pub-preview', remoteId = 'dh-remote';\n"
        "  if (globalThis.aster && aster.emb) {\n"
        "    const vrtc = aster.emb.custom('vendor.rtc');\n"
        "    globalThis._vrtc = vrtc;\n"
        "    vrtc.on('asrSubtitle', ev => EMB_RES.events.push('asr:' + ev.text));\n"
        "    vrtc.on('pushStats', ev => EMB_RES.events.push('kbps:' + ev.kbps));\n"
        "    const r = await vrtc.call('startLive', { room: 'living-room', pushUrl: 'rtmp://edge.test/live/1' });\n"
        "    localId = r.previewStreamId; remoteId = r.remoteStreamId;\n"
        "    const list = await aster.emb.custom('media.stream').call('list');\n"
        "    EMB_RES.streamCount = list.length;\n"
        "  }\n"
        "  const lv = document.getElementById('local-vid');\n"
        "  const rv = document.getElementById('remote-vid');\n"
        "  lv.addEventListener('loadedmetadata', () => EMB_RES.localMeta++);\n"
        "  rv.addEventListener('loadedmetadata', () => EMB_RES.remoteMeta++);\n"
        "  rv.addEventListener('resize', () => EMB_RES.resizes++);\n"
        "  globalThis.LOCAL_STREAM = MediaStream.fromId(localId);\n"
        "  lv.srcObject = globalThis.LOCAL_STREAM;\n"
        "  rv.src = 'aster-stream://' + remoteId;\n"
        "  EMB_RES.started = true;\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, setup_js, strlen(setup_js), "emb-setup.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 128, NULL) == ASTER_OK);

#if EMB_ENABLE
    CHECK(vctx.pushing && vctx.in_room);
    /* Emit EMB business events (ASR subtitle & push bitrate telemetry) from C SDK */
    AsterEmbField asr_f[] = { { "text", aster_emb_val_str("打开客厅空调") } };
    AsterEmbValue asr_v = aster_emb_val_object(asr_f, 1u);
    CHECK(aster_emb_emit(a, vctx.reg_id, "asrSubtitle", &asr_v) == ASTER_OK);
    AsterEmbField stat_f[] = { { "kbps", aster_emb_val_u64(1850u) } };
    AsterEmbValue stat_v = aster_emb_val_object(stat_f, 1u);
    CHECK(aster_emb_emit(a, vctx.reg_id, "pushStats", &stat_v) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
#endif

    /* 2. Push real ARGB frames to both streams + PCM audio to remote stream */
    uint32_t *green_frame = (uint32_t *)malloc(160u * 120u * sizeof(uint32_t));
    uint32_t *blue_frame  = (uint32_t *)malloc(160u * 120u * sizeof(uint32_t));
    uint32_t *red_frame   = (uint32_t *)malloc(200u * 150u * sizeof(uint32_t));
    CHECK(green_frame && blue_frame && red_frame);
    fill_solid_argb(green_frame, 160u, 120u, 0xFF00CC44u);
    fill_solid_argb(blue_frame,  160u, 120u, 0xFF1166EEu);
    fill_solid_argb(red_frame,   200u, 150u, 0xFFEE2233u);

    CHECK(aster_media_live_stream_push_video_argb(a, "pub-preview", 160u, 120u, 160u * 4u, green_frame) == ASTER_OK);
    CHECK(aster_media_live_stream_push_video_argb(a, "dh-remote", 160u, 120u, 160u * 4u, blue_frame) == ASTER_OK);

    int16_t pcm[160];
    for (size_t i = 0; i < 160u; ++i) pcm[i] = (int16_t)(1000 + (int)i);
    CHECK(aster_media_live_stream_push_audio_pcm(a, "dh-remote", 16000u, 1u, pcm, 160u) == ASTER_OK);
    CHECK(ao_ctx.opens == 1u && ao_ctx.frames_written == 160u && ao_ctx.last_sample == 1000);

    CHECK(aster_pump(a, 128, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);

    /* Pixel verification: local-vid at (80,60) is green; remote-vid at (240,60) is blue; overlay at (185,20) is white! */
    CHECK(pixel_close_rgb(px[60 * 320 + 80],  0x00, 0xCC, 0x44, 6));
    CHECK(pixel_close_rgb(px[60 * 320 + 240], 0x11, 0x66, 0xEE, 6));
    CHECK(pixel_close_rgb(px[20 * 320 + 185], 0xFF, 0xFF, 0xFF, 4));

    /* 3. Dynamic resize & frame update: remote switches to 200x150 red frame */
    CHECK(aster_media_live_stream_push_video_argb(a, "dh-remote", 200u, 150u, 200u * 4u, red_frame) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    CHECK(pixel_close_rgb(px[60 * 320 + 240], 0xEE, 0x22, 0x33, 6));

    /* 4. Track disable -> local-vid turns black; remote muted -> AudioOut stops receiving PCM */
    const char *ctrl_js =
        "(() => {\n"
        "  if (!EMB_RES.started) throw Error('not started');\n"
        "  const rv = document.getElementById('remote-vid');\n"
        "  if (rv.videoWidth !== 200 || rv.videoHeight !== 150) throw Error('bad dim: ' + rv.videoWidth + 'x' + rv.videoHeight);\n"
        "  if (EMB_RES.resizes < 1) throw Error('missing resize event');\n"
        "  const vtracks = LOCAL_STREAM.getVideoTracks();\n"
        "  if (vtracks.length !== 1 || vtracks[0].kind !== 'video') throw Error('bad video tracks');\n"
        "  vtracks[0].enabled = false;\n"
        "  rv.muted = true;\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, ctrl_js, strlen(ctrl_js), "ctrl.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    CHECK(pixel_close_rgb(px[60 * 320 + 80], 0x00, 0x00, 0x00, 4));

    uint32_t frames_before_mute = ao_ctx.frames_written;
    CHECK(aster_media_live_stream_push_audio_pcm(a, "dh-remote", 16000u, 1u, pcm, 160u) == ASTER_OK);
    CHECK(ao_ctx.frames_written == frames_before_mute);

#if EMB_ENABLE
    const char *emb_check_js =
        "(() => {\n"
        "  if (EMB_RES.streamCount < 2) throw Error('streamCount: ' + EMB_RES.streamCount);\n"
        "  if (EMB_RES.events.length !== 2) throw Error('events: ' + JSON.stringify(EMB_RES.events));\n"
        "  if (EMB_RES.events[0] !== 'asr:打开客厅空调' || EMB_RES.events[1] !== 'kbps:1850') throw Error('event mismatch');\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, emb_check_js, strlen(emb_check_js), "emb-check.js", false) == ASTER_OK);
#endif

    /* 5. Hardware Hole-Punch Live Stream verification (RK3506 / DRM / RGA underlay path) */
    MockVideoOut vo_ctx;
    memset(&vo_ctx, 0, sizeof(vo_ctx));
    AsterMediaVideoOut vo = {
        .struct_size = sizeof(vo),
        .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-drm-rga",
        .context = &vo_ctx,
        .caps = ASTER_VIDEO_OUT_CAP_HOLE_PUNCH | ASTER_VIDEO_OUT_CAP_MULTI_SURFACE,
        .supported_formats = ASTER_VIDEO_FMT_NV12 | ASTER_VIDEO_FMT_DMA_BUF,
        .max_surfaces = 4u,
        .create_surface = vo_create_surface,
        .destroy_surface = vo_destroy_surface,
        .set_viewport = vo_set_viewport
    };
    CHECK(aster_media_register_video_out(a, &vo) == ASTER_OK);

    AsterMediaLiveStreamDesc hw_desc;
    memset(&hw_desc, 0, sizeof(hw_desc));
    hw_desc.stream_id = "hw-dh-plane";
    hw_desc.label = "HW DRM Digital Human";
    hw_desc.flags = ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_REMOTE | ASTER_LIVE_STREAM_HOLE_PUNCH;
    hw_desc.width = 640u;
    hw_desc.height = 360u;
    hw_desc.context = &vctx;
    hw_desc.set_viewport = hw_stream_vp;
    CHECK(aster_media_live_stream_register(a, &hw_desc) == ASTER_OK);

    const char *hw_js =
        "(() => {\n"
        "  document.getElementById('local-vid').srcObject = null;\n"
        "  document.getElementById('remote-vid').removeAttribute('src');\n"
        "  document.getElementById('remote-vid').load();\n"
        "  const hw = document.createElement('video');\n"
        "  hw.id = 'hw-vid';\n"
        "  hw.style.cssText = 'position:absolute;left:20px;top:120px;width:280px;height:100px;display:block;object-fit:fill;';\n"
        "  document.getElementById('stage').appendChild(hw);\n"
        "  const badge = document.createElement('div');\n"
        "  badge.style.cssText = 'position:absolute;left:30px;top:130px;width:40px;height:20px;background:#ff8800;';\n"
        "  document.getElementById('stage').appendChild(badge);\n"
        "  hw.srcObject = MediaStream.fromId('hw-dh-plane');\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, hw_js, strlen(hw_js), "hw-hp.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 128, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);

    /* Verify hole-punch viewport coordinates AND alpha=0 punch inside video + opaque badge above it */
    CHECK(vo_ctx.surfaces_created >= 1u);
    CHECK(vctx.vp_calls >= 1u);
    CHECK(vctx.last_stream_vp.dst_x == 20 && vctx.last_stream_vp.dst_y == 120 &&
          vctx.last_stream_vp.dst_w == 280 && vctx.last_stream_vp.dst_h == 100);
    CHECK((vctx.last_stream_vp.flags & ASTER_MEDIA_VP_VISIBLE) != 0u);
    CHECK((vctx.last_stream_vp.flags & ASTER_MEDIA_VP_HOLE_PUNCH) != 0u);
#if ASTER_BACKEND_CAIRO_COMPILED
    /* DEST_OUT alpha=0 hole-punching is implemented on Cairo & GPU backends (not ThorVG CPU). */
    CHECK(px[180 * 320 + 200] == 0x00000000u);
#endif
    CHECK(pixel_close_rgb(px[140 * 320 + 45], 0xFF, 0x88, 0x00, 4));

    free(green_frame);
    free(blue_frame);
    free(red_frame);
    free(px);
    CHECK(g_js_errors == 0u);

    aster_view_destroy(view);
    aster_script_destroy(js);
    aster_document_destroy(doc);
    aster_close(a);
    CHECK(aster_destroy(a) == ASTER_OK);
    printf("[live_stream_emb_test] EMB live push/pull + multi-<video> pixels + hole-punch + AudioOut PASSED (RTC_ENABLE=%d)\n",
           (int)ASTER_RTC_ENABLE);
    return 0;
}
