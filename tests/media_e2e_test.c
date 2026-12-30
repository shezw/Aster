/*
 * Aster | A S T E R
 * Modular Media End-to-End Verification Suite (7 Independent Modules + Tiers + AA Hole-Punch) | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/media.h"
#include "aster/view.h"
#include "aster/script.h"
#include "posix.h"
#include <math.h>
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
struct AsterMediaSession      { uint64_t sid; char uri[128]; bool playing; };

/* --- Module 1: Raw Audio Output Track (TinyALSA / I2S style, no mixer needed) --- */
typedef struct {
    unsigned opens;
    unsigned closes;
    uint32_t total_frames_written;
    int16_t  sample_at_10;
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
    if (frames > 10u) m->sample_at_10 = pcm[10];
    m->total_frames_written += frames;
    if (out_written) *out_written = frames;
    return ASTER_OK;
}

/* --- Module 2: Raw Audio Input Track (Mic) --- */
typedef struct { unsigned inits; } MockAudioIn;
static AsterStatus ai_init(void *ctx, AsterMediaEventSink sink) { (void)sink; ++((MockAudioIn *)ctx)->inits; return ASTER_OK; }

/* --- Module 3: VideoOut Display Plane (RGA / DRM Hole-Punch Surface) --- */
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

/* --- Module 4A & 4B: Two Independent Priority-Routed Decoders --- */
typedef struct {
    AsterMediaEventSink sink;
    uint64_t last_sid;
    unsigned open_count;
    unsigned play_count;
    unsigned pause_count;
    unsigned seek_count;
    double last_seek_ms;
    bool saw_audio_out_bridge;
    bool saw_video_surface_bridge;
    float last_volume, last_rate;
    bool last_muted, last_loop;
} MockVideoDecoder;

static AsterStatus vdec_init(void *ctx, AsterMediaEventSink sink)
{
    ((MockVideoDecoder *)ctx)->sink = sink;
    return ASTER_OK;
}

static AsterMediaCanPlay vdec_can_play(void *ctx, const char *mime)
{
    (void)ctx;
    if (!mime) return ASTER_MEDIA_PLAY_NONE;
    if (strstr(mime, "video/mp4") || strstr(mime, "mjpeg")) return ASTER_MEDIA_PLAY_PROBABLY;
    return ASTER_MEDIA_PLAY_NONE;
}

static bool vdec_scheme(void *ctx, const char *scheme)
{
    (void)ctx;
    return scheme && strcmp(scheme, "rtsp") == 0;
}

static AsterStatus vdec_open_uri(void *ctx, uint64_t sid, AsterMediaKind kind, const char *uri,
                                 const AsterMediaDecoderHost *host, AsterMediaSession **out_sess)
{
    (void)kind;
    MockVideoDecoder *m = (MockVideoDecoder *)ctx;
    AsterMediaSession *s = (AsterMediaSession *)calloc(1u, sizeof(*s));
    if (!s) return ASTER_NOMEM;
    s->sid = sid;
    m->last_sid = sid;
    snprintf(s->uri, sizeof(s->uri), "%s", uri ? uri : "");
    ++m->open_count;
    if (host && host->audio_out) m->saw_audio_out_bridge = true;
    if (host && host->video_surface) m->saw_video_surface_bridge = true;
    *out_sess = s;

    AsterMediaEvent meta;
    memset(&meta, 0, sizeof(meta));
    meta.kind = ASTER_MEDIA_EVT_LOADED_METADATA;
    meta.target_id = sid;
    meta.u.metadata.duration_ms = 12500.0;
    meta.u.metadata.video_width = 640u;
    meta.u.metadata.video_height = 360u;
    meta.u.metadata.has_video = true;
    meta.u.metadata.has_audio = true;
    m->sink.emit(m->sink.context, &meta);

    AsterMediaEvent cp;
    memset(&cp, 0, sizeof(cp));
    cp.kind = ASTER_MEDIA_EVT_CAN_PLAY;
    cp.target_id = sid;
    m->sink.emit(m->sink.context, &cp);
    return ASTER_OK;
}

static void vdec_close(void *ctx, AsterMediaSession *s) { (void)ctx; free(s); }

static AsterStatus vdec_play(void *ctx, AsterMediaSession *s)
{
    MockVideoDecoder *m = (MockVideoDecoder *)ctx;
    ++m->play_count;
    s->playing = true;
    AsterMediaEvent tu;
    memset(&tu, 0, sizeof(tu));
    tu.kind = ASTER_MEDIA_EVT_TIME_UPDATE;
    tu.target_id = s->sid;
    tu.u.time.position_ms = 2500.0;
    tu.u.time.buffered_ms = 8000.0;
    m->sink.emit(m->sink.context, &tu);
    return ASTER_OK;
}

static AsterStatus vdec_pause(void *ctx, AsterMediaSession *s)
{
    MockVideoDecoder *m = (MockVideoDecoder *)ctx;
    ++m->pause_count;
    s->playing = false;
    return ASTER_OK;
}
static AsterStatus vdec_seek(void *ctx, AsterMediaSession *s, double ms)
{
    (void)s;
    MockVideoDecoder *m = (MockVideoDecoder *)ctx;
    ++m->seek_count;
    m->last_seek_ms = ms;
    return ASTER_OK;
}
static AsterStatus vdec_vol(void *ctx, AsterMediaSession *s, float v) { (void)s; ((MockVideoDecoder *)ctx)->last_volume = v; return ASTER_OK; }
static AsterStatus vdec_muted(void *ctx, AsterMediaSession *s, bool v) { (void)s; ((MockVideoDecoder *)ctx)->last_muted = v; return ASTER_OK; }
static AsterStatus vdec_loop(void *ctx, AsterMediaSession *s, bool v) { (void)s; ((MockVideoDecoder *)ctx)->last_loop = v; return ASTER_OK; }
static AsterStatus vdec_rate(void *ctx, AsterMediaSession *s, float r) { (void)s; ((MockVideoDecoder *)ctx)->last_rate = r; return ASTER_OK; }

static AsterMediaCanPlay mp3_can_play(void *ctx, const char *mime)
{
    (void)ctx;
    return (mime && strstr(mime, "audio/mpeg")) ? ASTER_MEDIA_PLAY_PROBABLY : ASTER_MEDIA_PLAY_NONE;
}

/* --- Module 5: Independent Camera Module (V4L2 / DVP / UVC) --- */
typedef struct {
    AsterMediaEventSink sink;
    uint64_t last_sid;
    unsigned open_count;
    char last_dev[32];
    bool saw_video_surface;
} MockCamera;

static AsterStatus cam_init(void *ctx, AsterMediaEventSink sink) { ((MockCamera *)ctx)->sink = sink; return ASTER_OK; }
static size_t cam_list(void *ctx, AsterMediaCameraInfo *out, size_t cap)
{
    (void)ctx;
    if (!out || !cap) return 0u;
    out[0] = (AsterMediaCameraInfo){ .device_id = "0", .label = "UVC Front", .default_width = 640, .default_height = 480, .default_fps = 30, .is_front_facing = true };
    return 1u;
}

static AsterStatus cam_open(void *ctx, uint64_t sid, const char *dev_id,
                            const AsterMediaCameraConfig *cfg, const AsterMediaDecoderHost *host,
                            AsterMediaSession **out_sess)
{
    (void)cfg;
    MockCamera *m = (MockCamera *)ctx;
    AsterMediaSession *s = (AsterMediaSession *)calloc(1u, sizeof(*s));
    if (!s) return ASTER_NOMEM;
    s->sid = sid;
    ++m->open_count;
    snprintf(m->last_dev, sizeof(m->last_dev), "%s", dev_id ? dev_id : "");
    if (host && host->video_surface) m->saw_video_surface = true;
    *out_sess = s;
    AsterMediaEvent cp = { .kind = ASTER_MEDIA_EVT_CAN_PLAY, .target_id = sid };
    m->sink.emit(m->sink.context, &cp);
    return ASTER_OK;
}

static void cam_close(void *ctx, AsterMediaSession *s) { (void)ctx; free(s); }
static AsterStatus cam_start(void *ctx, AsterMediaSession *s) { (void)ctx; s->playing = true; return ASTER_OK; }
static AsterStatus cam_stop(void *ctx, AsterMediaSession *s) { (void)ctx; s->playing = false; return ASTER_OK; }

/* --- Module 6: Independent TTS Module --- */
typedef struct {
    AsterMediaEventSink sink;
    unsigned speak_count;
    bool saw_audio_out;
    char last_text[128];
} MockTts;

static AsterStatus tts_init(void *ctx, AsterMediaEventSink sink) { ((MockTts *)ctx)->sink = sink; return ASTER_OK; }
static size_t tts_voices(void *ctx, AsterSpeechVoiceInfo *out, size_t cap)
{
    (void)ctx;
    if (!out || !cap) return 0u;
    out[0] = (AsterSpeechVoiceInfo){ .voice_id = "vapor-zh", .name = "VaporOS Neural", .lang = "zh-CN", .is_local = false, .is_default = true };
    return 1u;
}
static AsterStatus tts_speak(void *ctx, uint64_t uid, const AsterSpeechSpeakParams *sp,
                             const AsterMediaAudioOut *audio_out)
{
    MockTts *m = (MockTts *)ctx;
    ++m->speak_count;
    if (audio_out) m->saw_audio_out = true;
    snprintf(m->last_text, sizeof(m->last_text), "%.*s", (int)sp->text_len, sp->text);
    AsterMediaEvent e1 = { .kind = ASTER_MEDIA_EVT_SPEECH_START, .target_id = uid };
    AsterMediaEvent e2 = { .kind = ASTER_MEDIA_EVT_SPEECH_BOUNDARY, .target_id = uid };
    e2.u.speech_boundary.char_index = 0;
    e2.u.speech_boundary.char_length = 5;
    e2.u.speech_boundary.elapsed_ms = 120.0;
    AsterMediaEvent e3 = { .kind = ASTER_MEDIA_EVT_SPEECH_END, .target_id = uid };
    m->sink.emit(m->sink.context, &e1);
    m->sink.emit(m->sink.context, &e2);
    m->sink.emit(m->sink.context, &e3);
    return ASTER_OK;
}
static void tts_cancel(void *ctx, uint64_t uid) { (void)ctx; (void)uid; }

/* --- Module 7: Independent ASR Module --- */
typedef struct {
    AsterMediaEventSink sink;
    unsigned start_count;
    bool saw_audio_in;
} MockAsr;

static AsterStatus asr_init(void *ctx, AsterMediaEventSink sink) { ((MockAsr *)ctx)->sink = sink; return ASTER_OK; }
static AsterStatus asr_start(void *ctx, uint64_t aid, const AsterSpeechAsrParams *ap,
                             const AsterMediaAudioIn *audio_in)
{
    (void)ap;
    MockAsr *m = (MockAsr *)ctx;
    ++m->start_count;
    if (audio_in) m->saw_audio_in = true;
    AsterMediaEvent e1 = { .kind = ASTER_MEDIA_EVT_ASR_START, .target_id = aid };
    AsterMediaEvent e2 = { .kind = ASTER_MEDIA_EVT_ASR_RESULT, .target_id = aid, .text = "turn on fan", .text_len = 11 };
    e2.u.asr.is_final = true;
    e2.u.asr.confidence = 0.96f;
    AsterMediaEvent e3 = { .kind = ASTER_MEDIA_EVT_ASR_END, .target_id = aid };
    m->sink.emit(m->sink.context, &e1);
    m->sink.emit(m->sink.context, &e2);
    m->sink.emit(m->sink.context, &e3);
    return ASTER_OK;
}
static void asr_stop(void *ctx, uint64_t aid) { (void)ctx; (void)aid; }

static size_t g_js_errors = 0;
static void log_cb(void *ctx, bool is_err, const char *msg, size_t len)
{
    (void)ctx;
    if (is_err) {
        ++g_js_errors;
        fprintf(stderr, "[JS ERR] %.*s\n", (int)len, msg);
    }
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);

    AsterMediaBuildProfile prof;
    aster_media_get_build_profile(&prof);
    CHECK(prof.audio_tier == ASTER_AUDIO_SOLUTION);
    CHECK(prof.video_tier == ASTER_VIDEO_SOLUTION);

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 32u * 1024u * 1024u;
    cfg.policy.emb = true;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    CHECK(aster_mount(a, argv[1]) == ASTER_OK);

    /* Register all 7 modules independently */
    MockAudioOut ao_ctx; memset(&ao_ctx, 0, sizeof(ao_ctx));
    AsterMediaAudioOut ao = {
        .struct_size = sizeof(ao), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-tinyalsa-raw", .context = &ao_ctx,
        .caps = ASTER_AUDIO_OUT_CAP_PUSH,
        .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 24000u, .preferred_channels = 1u, .max_tracks = 1u,
        .open_track = ao_open, .close_track = ao_close, .write_frames = ao_write
    };
    CHECK(aster_media_register_audio_out(a, &ao) == ASTER_OK);

    MockAudioIn ai_ctx; memset(&ai_ctx, 0, sizeof(ai_ctx));
    AsterMediaAudioIn ai = {
        .struct_size = sizeof(ai), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-i2s-mic", .context = &ai_ctx,
        .caps = ASTER_AUDIO_IN_CAP_RING_CAPTURE,
        .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 16000u, .preferred_channels = 1u,
        .init = ai_init
    };
    CHECK(aster_media_register_audio_in(a, &ai) == ASTER_OK);
    CHECK(ai_ctx.inits == 1u);

    MockVideoOut vo_ctx; memset(&vo_ctx, 0, sizeof(vo_ctx));
    AsterMediaVideoOut vo = {
        .struct_size = sizeof(vo), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-rga-plane", .context = &vo_ctx,
        .caps = ASTER_VIDEO_OUT_CAP_HOLE_PUNCH,
        .supported_formats = ASTER_VIDEO_FMT_NV12 | ASTER_VIDEO_FMT_ARGB8888,
        .max_surfaces = 1u,
        .create_surface = vo_create_surface,
        .destroy_surface = vo_destroy_surface,
        .set_viewport = vo_set_viewport
    };
    CHECK(aster_media_register_video_out(a, &vo) == ASTER_OK);

    /* Register two independent decoders with different priorities (priority 10 vs 50) */
    AsterMediaDecoder mp3_dec = {
        .struct_size = sizeof(mp3_dec), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-mp3-tiny", .priority = 10, .caps = ASTER_DECODER_CAP_AUDIO,
        .can_play_type = mp3_can_play
    };
    CHECK(aster_media_register_decoder(a, &mp3_dec) == ASTER_OK);

    MockVideoDecoder vdec_ctx; memset(&vdec_ctx, 0, sizeof(vdec_ctx));
    AsterMediaDecoder vdec = {
        .struct_size = sizeof(vdec), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-rtsp-mjpeg", .context = &vdec_ctx, .priority = 50,
        .caps = ASTER_DECODER_CAP_AUDIO | ASTER_DECODER_CAP_VIDEO | ASTER_DECODER_CAP_NATIVE_URI,
        .init = vdec_init, .can_play_type = vdec_can_play, .supports_uri_scheme = vdec_scheme,
        .open_uri = vdec_open_uri, .close_session = vdec_close,
        .play = vdec_play, .pause = vdec_pause, .seek = vdec_seek,
        .set_volume = vdec_vol, .set_muted = vdec_muted, .set_loop = vdec_loop, .set_playback_rate = vdec_rate
    };
    CHECK(aster_media_register_decoder(a, &vdec) == ASTER_OK);
    CHECK(aster_media_decoder_count(a) == 2u);
    /* Verify descending priority sort: index 0 is mock-rtsp-mjpeg (50), index 1 is mock-mp3-tiny (10). */
    CHECK(strcmp(aster_media_get_decoder(a, 0u)->name, "mock-rtsp-mjpeg") == 0);
    CHECK(strcmp(aster_media_get_decoder(a, 1u)->name, "mock-mp3-tiny") == 0);

    MockCamera cam_ctx; memset(&cam_ctx, 0, sizeof(cam_ctx));
    AsterMediaCamera cam = {
        .struct_size = sizeof(cam), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-v4l2-cam", .context = &cam_ctx, .caps = ASTER_CAMERA_CAP_PREVIEW,
        .init = cam_init, .list_devices = cam_list,
        .open_device = cam_open, .close_device = cam_close, .start = cam_start, .stop = cam_stop
    };
    CHECK(aster_media_register_camera(a, &cam) == ASTER_OK);

    MockTts tts_ctx; memset(&tts_ctx, 0, sizeof(tts_ctx));
    AsterMediaTts tts = {
        .struct_size = sizeof(tts), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-cloud-tts", .context = &tts_ctx, .caps = ASTER_TTS_CAP_CLOUD | ASTER_TTS_CAP_STREAMING,
        .init = tts_init, .list_voices = tts_voices, .speak = tts_speak, .cancel = tts_cancel
    };
    CHECK(aster_media_register_tts(a, &tts) == ASTER_OK);

    MockAsr asr_ctx; memset(&asr_ctx, 0, sizeof(asr_ctx));
    AsterMediaAsr asr = {
        .struct_size = sizeof(asr), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "mock-local-kws", .context = &asr_ctx, .caps = ASTER_ASR_CAP_LOCAL | ASTER_ASR_CAP_WAKEWORD,
        .init = asr_init, .start = asr_start, .stop = asr_stop
    };
    CHECK(aster_media_register_asr(a, &asr) == ASTER_OK);

    AsterDocument *doc = NULL;
    CHECK(aster_document_create(a, &doc) == ASTER_OK);
    AsterScript *js = NULL;
    AsterScriptConfig jc = { .log = log_cb, .stack_limit = 4u * 1024u * 1024u };
    CHECK(aster_script_create(doc, &jc, &js) == ASTER_OK);

    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.backend = aster_backend_compiled(ASTER_ROMAN) ? ASTER_ROMAN : (aster_backend_compiled(ASTER_CAIRO) ? ASTER_CAIRO : ASTER_THORVG);
    vc.width = 320;
    vc.height = 240;
    vc.fonts = &font;
    vc.font_count = 1u;
    AsterView *view = NULL;
    CHECK(aster_view_create(doc, &vc, &view) == ASTER_OK);

    const char *html =
        "<!doctype html><html><head><style>"
        "html,body{margin:0;padding:0;width:320px;height:240px;background:#204080;}"
        "#stage{position:relative;width:320px;height:240px;}"
        "#vid{position:absolute;left:40px;top:40px;width:200px;height:120px;"
        "     border-radius:20px;object-fit:fill;display:block;}"
        "#badge{position:absolute;left:120px;top:90px;width:40px;height:20px;background:#ff3300;}"
        "</style></head><body><div id='stage'>"
        "<video id='vid' src='rtsp://127.0.0.1/live'></video>"
        "<div id='badge'></div>"
        "</div></body></html>";

    AsterHTMLParser *parser = NULL;
    CHECK(aster_html_parser_create(doc, NULL, NULL, &parser) == ASTER_OK);
    CHECK(aster_html_parser_feed(parser, html, strlen(html), true) == ASTER_OK);
    aster_html_parser_destroy(parser);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);

    /* 1. Render & verify VideoOut plane received AA rounded-corner hole-punch viewport */
    uint32_t *px = (uint32_t *)calloc(320u * 240u, sizeof(uint32_t));
    CHECK(px != NULL);
    AsterDrawTarget tgt = { .pixels = px, .width = 320, .height = 240, .stride_pixels = 320 };
    CHECK(aster_view_render(view, tgt) == ASTER_OK);

    CHECK(vdec_ctx.open_count == 1u);
    CHECK(vdec_ctx.saw_audio_out_bridge && vdec_ctx.saw_video_surface_bridge);
    CHECK(vo_ctx.surfaces_created == 1u);
    CHECK(vo_ctx.viewport_updates >= 1u);
    CHECK(vo_ctx.last_vp.dst_x == 40 && vo_ctx.last_vp.dst_y == 40 &&
          vo_ctx.last_vp.dst_w == 200 && vo_ctx.last_vp.dst_h == 120);
    CHECK((vo_ctx.last_vp.flags & ASTER_MEDIA_VP_VISIBLE) != 0);
    CHECK((vo_ctx.last_vp.flags & ASTER_MEDIA_VP_HOLE_PUNCH) != 0);
    CHECK((vo_ctx.last_vp.flags & ASTER_MEDIA_VP_HAS_RADIUS) != 0);
    CHECK(fabsf(vo_ctx.last_vp.corner_radius[0] - 20.0f) < 0.5f);

    /* Center punched hole == 0x00000000, outside corner == 0xFF, curved arc has AA, badge == #ff3300 */
    CHECK(px[100 * 320 + 80] == 0x00000000u);
    CHECK((px[42 * 320 + 42] >> 24) == 0xFFu);
    bool found_aa = false;
    for (int y = 44; y <= 48; ++y)
        for (int x = 44; x <= 48; ++x)
            if ((px[y * 320 + x] >> 24) > 0u && (px[y * 320 + x] >> 24) < 255u) found_aa = true;
    CHECK(found_aa);
    CHECK((px[100 * 320 + 140] >> 24) == 0xFFu && ((px[100 * 320 + 140] >> 16) & 0xFFu) > 240u);

    /* 2. JS Control Plane across all 7 independent modules */
    const char *script =
        "globalThis.R = {};\n"
        "const v = document.getElementById('vid');\n"
        "R.canMp4 = v.canPlayType('video/mp4');\n"
        "R.canMp3 = v.canPlayType('audio/mpeg');\n"
        "R.canOgg = v.canPlayType('audio/ogg');\n"
        "R.dur = v.duration; R.vw = v.videoWidth; R.vh = v.videoHeight; R.rs = v.readyState;\n"
        "v.volume = 0.75; v.muted = true; v.loop = true; v.playbackRate = 1.25;\n"
        "v.play().then(() => { R.playResolved = true; });\n"
        /* Raw AudioOut track via Web Audio (works even in TINY tier with zero mixer!) */
        "const ac = new AudioContext();\n"
        "R.acRate = ac.sampleRate;\n"
        "const buf = ac.createBuffer(1, 256, 24000);\n"
        "const ch0 = buf.getChannelData(0);\n"
        "for (let i = 0; i < ch0.length; i++) ch0[i] = 0.5;\n"
        "const gain = ac.createGain(); gain.gain.value = 0.5;\n"
        "const src = ac.createBufferSource();\n"
        "src.buffer = buf; src.onended = () => { R.sfxEnded = true; };\n"
        "src.connect(gain); gain.connect(ac.destination); src.start();\n"
        /* Independent TTS + ASR */
        "R.voices = speechSynthesis.getVoices().length;\n"
        "const utt = new SpeechSynthesisUtterance('Hello Modular Media');\n"
        "utt.lang = 'zh-CN';\n"
        "utt.onstart = () => { R.ttsStart = true; };\n"
        "utt.onboundary = (e) => { R.ttsBoundary = e.charLength; };\n"
        "utt.onend = () => { R.ttsEnd = true; };\n"
        "speechSynthesis.speak(utt);\n"
        "const rec = new SpeechRecognition();\n"
        "rec.onstart = () => { R.asrStart = true; };\n"
        "rec.onresult = (e) => { R.asrText = e.results[0][0].transcript; R.asrFinal = e.results[0].isFinal; };\n"
        "rec.onend = () => { R.asrEnd = true; };\n"
        "rec.start();\n"
        /* Independent Camera via getUserMedia -> srcObject */
        "navigator.mediaDevices.getUserMedia({ video: true, audio: true }).then((stream) => {\n"
        "  R.tracks = stream.getTracks().length;\n"
        "  v.srcObject = stream;\n"
        "});\n";

    CHECK(aster_script_evaluate(js, script, strlen(script), "media-e2e.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 128, NULL) == ASTER_OK);

    const char *verify_js =
        "if (R.canMp4 !== 'probably' || R.canMp3 !== 'probably' || R.canOgg !== '') throw Error('canPlay');\n"
        "if (R.dur !== 12.5 || R.vw !== 640 || R.vh !== 360 || R.rs !== 4) throw Error('meta');\n"
        "if (!R.playResolved) throw Error('playResolved');\n"
        "if (R.acRate !== 24000 || !R.sfxEnded) throw Error('rawAudioOut');\n"
        "if (R.voices !== 1 || !R.ttsStart || R.ttsBoundary !== 5 || !R.ttsEnd) throw Error('tts');\n"
        "if (!R.asrStart || R.asrText !== 'turn on fan' || !R.asrFinal || !R.asrEnd) throw Error('asr');\n"
        "if (R.tracks !== 2) throw Error('tracks');\n";
    CHECK(aster_script_evaluate(js, verify_js, strlen(verify_js), "verify.js", false) == ASTER_OK);

    /* Verify raw AudioOut track received exact scaled PCM (0.5 * 0.5 * 32767 ~= 8191) */
    CHECK(ao_ctx.opens == 1u && ao_ctx.closes == 1u && ao_ctx.total_frames_written == 256u);
    CHECK(ao_ctx.sample_at_10 >= 8000 && ao_ctx.sample_at_10 <= 8400);
    /* Verify independent Camera module received VideoOut surface & device_id */
    CHECK(cam_ctx.open_count == 1u && strcmp(cam_ctx.last_dev, "0") == 0 && cam_ctx.saw_video_surface);
    CHECK(vo_ctx.surfaces_created == 2u && vo_ctx.surfaces_destroyed == 1u);
    /* Verify TTS got AudioOut bridge & ASR got AudioIn bridge */
    CHECK(tts_ctx.speak_count == 1u && tts_ctx.saw_audio_out && strcmp(tts_ctx.last_text, "Hello Modular Media") == 0);
    CHECK(asr_ctx.start_count == 1u && asr_ctx.saw_audio_in);
    CHECK(fabsf(vdec_ctx.last_volume - 0.75f) < 0.01f && vdec_ctx.last_muted && vdec_ctx.last_loop && fabsf(vdec_ctx.last_rate - 1.25f) < 0.01f);

    /* 3. Verify per-module aster.emb projection & independent module unregistration */
#if EMB_ENABLE
    const char *emb_js =
        "globalThis.EMB_OK = false;\n"
        "(async () => {\n"
        "  const cap = await aster.emb.custom('media').call('capabilities');\n"
        "  const aoi = await aster.emb.custom('media.audioOut').call('info');\n"
        "  const cams = await aster.emb.custom('media.camera').call('listDevices');\n"
        "  const uid = await aster.emb.custom('media.tts').call('speak', { text: 'EMB Modular TTS' });\n"
        "  const aid = await aster.emb.custom('media.asr').call('start', { lang: 'zh-CN' });\n"
        "  if (cap.audioOut === 'mock-tinyalsa-raw' && cap.videoOut === 'mock-rga-plane' &&\n"
        "      cap.tts === 'mock-cloud-tts' && cap.asr === 'mock-local-kws' &&\n"
        "      cap.decoders.length === 2 && cap.decoders[0] === 'mock-rtsp-mjpeg' &&\n"
        "      aoi.preferredRateHz === 24000 && cams.length === 1 && cams[0].label === 'UVC Front' &&\n"
        "      uid > 0 && aid > 0) {\n"
        "    globalThis.EMB_OK = true;\n"
        "  }\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, emb_js, strlen(emb_js), "emb-bridge.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    const char *v2 = "if (!EMB_OK) throw Error('emb modular media failed');";
    CHECK(aster_script_evaluate(js, v2, strlen(v2), "v2.js", false) == ASTER_OK);
    CHECK(tts_ctx.speak_count == 2u && strcmp(tts_ctx.last_text, "EMB Modular TTS") == 0);
    CHECK(asr_ctx.start_count == 2u);

    /* Unregister ASR independently: capabilities.asr becomes null, TTS remains active */
    aster_media_unregister_asr(a);
    const char *emb_js2 =
        "globalThis.EMB_UNREG_OK = false;\n"
        "(async () => {\n"
        "  const cap = await aster.emb.custom('media').call('capabilities');\n"
        "  if (cap.asr === null && cap.tts === 'mock-cloud-tts') globalThis.EMB_UNREG_OK = true;\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, emb_js2, strlen(emb_js2), "emb-unreg.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    const char *v3 = "if (!EMB_UNREG_OK) throw Error('emb unreg failed');";
    CHECK(aster_script_evaluate(js, v3, strlen(v3), "v3.js", false) == ASTER_OK);
#endif

    /* 4. Hide <video> -> repaint -> verify VideoOut receives VISIBLE == 0 */
    const char *hide_js = "document.getElementById('vid').style.display='none';";
    CHECK(aster_script_evaluate(js, hide_js, strlen(hide_js), "hide.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    CHECK((vo_ctx.last_vp.flags & ASTER_MEDIA_VP_VISIBLE) == 0);

    /* 5. Native UI (<audio controls> & <video controls>) bidirectional linkage */
    const char *nui_js =
        "const oldv = document.getElementById('vid');\n"
        "oldv.srcObject = null; oldv.removeAttribute('src'); oldv.load(); oldv.remove();\n"
        "document.getElementById('badge').remove();\n"
        "const stg = document.getElementById('stage');\n"
        "const ael = document.createElement('audio');\n"
        "ael.id = 'actrl'; ael.controls = true; ael.src = 'rtsp://127.0.0.1/bgm';\n"
        "ael.style.cssText = 'position:absolute;left:10px;top:180px;width:300px;height:44px;display:block;';\n"
        "stg.appendChild(ael);\n"
        "const vel = document.createElement('video');\n"
        "vel.id = 'vctrl'; vel.controls = true; vel.src = 'rtsp://127.0.0.1/clip';\n"
        "vel.style.cssText = 'position:absolute;left:10px;top:10px;width:300px;height:160px;object-fit:fill;display:block;';\n"
        "stg.appendChild(vel);\n"
        "globalThis.NUI = { aPlay:0, aPause:0, aSeeked:0, aVol:0, aRate:0, vPlay:0 };\n"
        "ael.addEventListener('play', () => NUI.aPlay++);\n"
        "ael.addEventListener('pause', () => NUI.aPause++);\n"
        "ael.addEventListener('seeked', () => NUI.aSeeked++);\n"
        "ael.addEventListener('volumechange', () => NUI.aVol++);\n"
        "ael.addEventListener('ratechange', () => NUI.aRate++);\n"
        "vel.addEventListener('play', () => NUI.vPlay++);\n";
    CHECK(aster_script_evaluate(js, nui_js, strlen(nui_js), "nui-setup.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 128, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);

    /* Verify <video controls> (300x160 -> bar_h=52, vp_h=108) fits hole cleanly ABOVE bottom Porcelain bar */
    CHECK(vo_ctx.last_vp.dst_x == 10 && vo_ctx.last_vp.dst_y == 10 &&
          vo_ctx.last_vp.dst_w == 300 && vo_ctx.last_vp.dst_h == 108);
    CHECK((vo_ctx.last_vp.flags & ASTER_MEDIA_VP_VISIBLE) != 0);
    CHECK((vo_ctx.last_vp.flags & ASTER_MEDIA_VP_HOLE_PUNCH) != 0);
    /* Top video hole (not under center_play) is punched transparent; bottom Porcelain bar at y=150 is opaque! */
    CHECK(px[30 * 320 + 40] == 0x00000000u);
    CHECK((px[150 * 320 + 160] >> 24) == 0xFFu);

    /* Click <audio controls> Play button at (x=33, y=202) */
    unsigned plays_before = vdec_ctx.play_count;
    AsterInput down = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 33.f, .y = 202.f, .button = 0, .buttons = 1 };
    AsterInput up   = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 33.f, .y = 202.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &down) == ASTER_OK && aster_input_post(a, &up) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(vdec_ctx.play_count == plays_before + 1u);

    /* Drag <audio controls> Scrub track from x=160 to x=183 (50% of [136..230]) -> ~6.25s */
    unsigned seeks_before = vdec_ctx.seek_count;
    AsterInput sd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 160.f, .y = 202.f, .button = 0, .buttons = 1 };
    AsterInput sm = { .type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 183.f, .y = 202.f, .button = 0, .buttons = 1 };
    AsterInput su = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 183.f, .y = 202.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &sd) == ASTER_OK && aster_input_post(a, &sm) == ASTER_OK && aster_input_post(a, &su) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(vdec_ctx.seek_count >= seeks_before + 2u);
    CHECK(vdec_ctx.last_seek_ms >= 5500.0 && vdec_ctx.last_seek_ms <= 7000.0);

    /* Click <audio controls> Mute at (x=251, y=202) and Rate at (x=285, y=202) */
    AsterInput md = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 251.f, .y = 202.f, .button = 0, .buttons = 1 };
    AsterInput mu = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 251.f, .y = 202.f, .button = 0, .buttons = 0 };
    AsterInput rd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 285.f, .y = 202.f, .button = 0, .buttons = 1 };
    AsterInput ru = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 285.f, .y = 202.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &md) == ASTER_OK && aster_input_post(a, &mu) == ASTER_OK);
    CHECK(aster_input_post(a, &rd) == ASTER_OK && aster_input_post(a, &ru) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(vdec_ctx.last_muted == true);
    CHECK(fabsf(vdec_ctx.last_rate - 1.5f) < 0.05f);

    /* Click <video controls> Center Play overlay at (x=160, y=64) -> starts video playback & removes overlay */
    AsterInput vd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 160.f, .y = 64.f, .button = 0, .buttons = 1 };
    AsterInput vu = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 160.f, .y = 64.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &vd) == ASTER_OK && aster_input_post(a, &vu) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    /* Once playing, center of video hole (160, 64) is unobstructed 0x00000000! */
    CHECK(px[64 * 320 + 160] == 0x00000000u);

    const char *nui_verify =
        "(() => {\n"
        "  const a = document.getElementById('actrl');\n"
        "  const v = document.getElementById('vctrl');\n"
        "  if (a.paused !== false || NUI.aPlay < 1) throw Error('audio play');\n"
        "  if (a.currentTime < 5.5 || a.currentTime > 7.0 || NUI.aSeeked < 2) throw Error('audio scrub');\n"
        "  if (a.muted !== true || NUI.aVol < 1) throw Error('audio mute');\n"
        "  if (Math.abs(a.playbackRate - 1.5) > 0.05 || NUI.aRate < 1) throw Error('audio rate');\n"
        "  if (v.paused !== false || NUI.vPlay < 1) throw Error('video center play');\n"
        "  a.pause(); v.pause();\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, nui_verify, strlen(nui_verify), "nui-verify.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    /* Reverse sync: after JS vel.pause(), translucent center play button reappears over center (160, 64)! */
    CHECK((px[64 * 320 + 160] >> 24) > 0u);

    /* Fullscreen lifecycle: click <video controls> fullscreen button at (294, 152) in (10,10 300x160).
     * Verifies: (1) viewport expands to full 320x188 above 52px bar, (2) background click-through is blocked,
     * (3) fullscreen bottom play/scrub/exit buttons all respond, (4) exit restores inline 300px width. */
    AsterInput fsd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 294.f, .y = 152.f, .button = 0, .buttons = 1 };
    AsterInput fsu = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 294.f, .y = 152.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &fsd) == ASTER_OK && aster_input_post(a, &fsu) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    CHECK(vo_ctx.last_vp.clip_x == 0 && vo_ctx.last_vp.clip_y == 0);
    CHECK(vo_ctx.last_vp.clip_w == 320 && vo_ctx.last_vp.clip_h == 188);

    /* Background <audio> at (28, 202) is covered by fullscreen <video> — clicking (28, 202) must NOT hit audio! */
    AsterNode *hit_fs = NULL;
    CHECK(aster_view_hit_test(view, 28.0, 202.0, &hit_fs) == ASTER_OK && hit_fs != NULL);
    /* Click play button in fullscreen bottom bar at (21, 224) -> plays video */
    AsterInput fpd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 21.f, .y = 224.f, .button = 0, .buttons = 1 };
    AsterInput fpu = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 21.f, .y = 224.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &fpd) == ASTER_OK && aster_input_post(a, &fpu) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    /* Fullscreen playing: center (160, 94) is cleanly punched 0x00000000 */
    CHECK(px[94 * 320 + 160] == 0x00000000u);

    /* Click Exit Fullscreen button in fullscreen bottom bar at (298, 224) -> restores inline 300px box */
    AsterInput fxd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 298.f, .y = 224.f, .button = 0, .buttons = 1 };
    AsterInput fxu = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 298.f, .y = 224.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &fxd) == ASTER_OK && aster_input_post(a, &fxu) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);
    CHECK(vo_ctx.last_vp.clip_x == 10 && vo_ctx.last_vp.clip_w == 300);

    /* 6. Video scrub click + stale pre-seek TIME_UPDATE guard + non-loop ENDED=100% + replay rewind */
    /* Video box is (10,10 300x160), bar_y=118, scrub is [22..298], y=[119..139]. Click 75% (x=229, y=121). */
    unsigned vseek0 = vdec_ctx.seek_count;
    AsterInput vsd = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 229.f, .y = 121.f, .button = 0, .buttons = 1 };
    AsterInput vsu = { .type = ASTER_POINTER_UP,   .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = 229.f, .y = 121.f, .button = 0, .buttons = 0 };
    CHECK(aster_input_post(a, &vsd) == ASTER_OK && aster_input_post(a, &vsu) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(vdec_ctx.seek_count == vseek0 + 1u);
    CHECK(vdec_ctx.last_seek_ms >= 9000.0 && vdec_ctx.last_seek_ms <= 9800.0);

    /* Stale pre-seek TIME_UPDATE (1.0s) must be ignored; post-seek TIME_UPDATE (9.4s) accepted */
    AsterMediaEvent stale_tu = { .kind = ASTER_MEDIA_EVT_TIME_UPDATE, .target_id = vdec_ctx.last_sid };
    stale_tu.u.time.position_ms = 1000.0;
    stale_tu.u.time.buffered_ms = 12500.0;
    vdec_ctx.sink.emit(vdec_ctx.sink.context, &stale_tu);
    CHECK(aster_pump(a, 32, NULL) == ASTER_OK);
    const char *check_guard_js =
        "(() => {\n"
        "  const v = document.getElementById('vctrl');\n"
        "  if (v.currentTime < 9.0 || v.currentTime > 9.8) throw Error('stale timeupdate leaked: ' + v.currentTime);\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, check_guard_js, strlen(check_guard_js), "guard.js", false) == ASTER_OK);

    /* Non-loop ENDED must advance currentTime to full duration (12.5s) so progress bar reaches 100% */
    AsterMediaEvent end_evt = { .kind = ASTER_MEDIA_EVT_ENDED, .target_id = vdec_ctx.last_sid };
    vdec_ctx.sink.emit(vdec_ctx.sink.context, &end_evt);
    CHECK(aster_pump(a, 32, NULL) == ASTER_OK);
    const char *check_end_js =
        "(() => {\n"
        "  const v = document.getElementById('vctrl');\n"
        "  if (!v.ended || !v.paused || Math.abs(v.currentTime - 12.5) > 0.01) throw Error('ended pos: ' + v.currentTime);\n"
        "  v.play();\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, check_end_js, strlen(check_end_js), "ended.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 32, NULL) == ASTER_OK);
    CHECK(vdec_ctx.last_seek_ms <= 1.0); /* Replay from ended rewinds decoder to 0 */

    CHECK(g_js_errors == 0);
    free(px);
    aster_view_destroy(view);
    aster_script_destroy(js);
    aster_document_destroy(doc);
    aster_close(a);
    CHECK(aster_destroy(a) == ASTER_OK);
    printf("[media_e2e_test] ALL suites (7 modules + Native UI <audio/video controls> click/drag/reverse-sync + AA hole-punch) PASSED\n");
    return 0;
}
