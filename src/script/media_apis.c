/*
 * Aster | A S T E R
 * Web Media JS APIs: Practical Game Web Audio Subset, Web Speech API & MediaStream | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "script_internal.h"
#include "media_internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_ACTIVE_VOICES     32u
#define MAX_ACTIVE_UTTERANCES 16u
#define MAX_ACTIVE_ASR        4u

typedef struct {
    bool     active;
    uint64_t voice_id;
    JSValue  source_obj; /* Duplicated JS AudioBufferSourceNode while playing */
} ActiveVoiceEntry;

typedef struct {
    bool     active;
    uint64_t utterance_id;
    JSValue  utt_obj; /* Duplicated SpeechSynthesisUtterance while active */
} ActiveUtteranceEntry;

typedef struct {
    bool     active;
    uint64_t asr_id;
    JSValue  asr_obj; /* Duplicated SpeechRecognition while active */
} ActiveAsrEntry;

typedef struct MediaApisState {
    AsterScript         *script;
    uint64_t             listener_id;
    uint64_t             next_id;
    JSClassID            audio_ctx_class;
    JSClassID            audio_buf_class;
    JSClassID            buf_src_class;
    JSClassID            gain_node_class;
    JSClassID            analyser_class;
    JSClassID            media_stream_class;
    JSClassID            media_track_class;
    JSClassID            utterance_class;
    JSClassID            speech_rec_class;
    bool                 speech_paused;
    ActiveVoiceEntry     voices[MAX_ACTIVE_VOICES];
    ActiveUtteranceEntry utterances[MAX_ACTIVE_UTTERANCES];
    ActiveAsrEntry       asrs[MAX_ACTIVE_ASR];
} MediaApisState;

typedef struct {
    AsterScript *script;
    uint32_t     fft_size;
    float        smoothing;
    float        min_decibels;
    float        max_decibels;
} JsAnalyserNode;

typedef struct {
    AsterScript *script;
    bool         closed;
    bool         suspended;
    uint32_t     sample_rate;
} JsAudioContext;

typedef struct {
    AsterScript    *script;
    AsterAudioClip *clip;       /* Owned by active provider if decoded/created via provider */
    uint32_t        channels;
    uint32_t        length;
    uint32_t        sample_rate;
    float          *pcm_f32;    /* Optional procedural channel data for createBuffer() */
} JsAudioBuffer;

typedef struct {
    AsterScript *script;
    float        gain;
    uint64_t     last_voice_id;
} JsGainNode;

typedef struct {
    AsterScript *script;
    JSValue      buffer_obj;
    JSValue      dest_gain_obj;
    JSValue      onended;
    bool         loop;
    float        playback_rate;
    uint64_t     voice_id;
} JsBufferSource;

enum { MEDIA_STREAM_MAX_TRACKS = 16 };

typedef struct {
    AsterScript *script;
    char         id[64];
    char         kind[16];
    char         label[64];
    char         stream_id[64];
    char         uri[96];
    char         content_hint[32];
    bool         enabled;
    bool         muted;
    bool         ended;
    uint32_t     width;
    uint32_t     height;
    uint32_t     fps;
    uint32_t     sample_rate;
    JSValue      onended;
    JSValue      onmute;
    JSValue      onunmute;
} JsMediaStreamTrack;

typedef struct {
    AsterScript *script;
    char         id[64];
    char         uri[96];
    JSValue      tracks[MEDIA_STREAM_MAX_TRACKS];
    size_t       track_count;
    JSValue      onaddtrack;
    JSValue      onremovetrack;
} JsMediaStream;

typedef struct {
    AsterScript *script;
    uint64_t     asr_id;
    bool         running;
} JsSpeechRec;

static MediaApisState *get_state(AsterScript *s)
{
    return s ? (MediaApisState *)s->media_binding : NULL;
}

static void call_handler_prop(AsterScript *s, JSValueConst target, const char *prop,
                              int argc, JSValueConst *argv)
{
    JSContext *ctx = s->context;
    JSValue fn = JS_GetPropertyStr(ctx, target, prop);
    if (JS_IsFunction(ctx, fn)) {
        JSValue r = JS_Call(ctx, fn, target, argc, argv);
        if (JS_IsException(r)) script_report_exception(s);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, fn);
}

static void on_media_apis_event(void *opaque, const AsterMediaEvent *ev)
{
    MediaApisState *st = (MediaApisState *)opaque;
    if (!st || !st->script || st->script->owner->closed) return;
    AsterScript *s = st->script;
    JSContext *ctx = s->context;

    script_enter(s);

    if (ev->kind == ASTER_MEDIA_EVT_VOICE_ENDED) {
        for (uint32_t i = 0; i < MAX_ACTIVE_VOICES; ++i) {
            if (st->voices[i].active && st->voices[i].voice_id == ev->target_id) {
                JSValue obj = st->voices[i].source_obj;
                st->voices[i].active = false;
                st->voices[i].source_obj = JS_UNDEFINED;
                JsBufferSource *bs = (JsBufferSource *)JS_GetOpaque(obj, st->buf_src_class);
                if (bs && bs->voice_id == ev->target_id) bs->voice_id = 0;
                JSValue e = JS_NewObject(ctx);
                if (!JS_IsException(e)) {
                    (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "ended"));
                    call_handler_prop(s, obj, "onended", 1, &e);
                    JS_FreeValue(ctx, e);
                }
                JS_FreeValue(ctx, obj);
                break;
            }
        }
    } else if (ev->kind >= ASTER_MEDIA_EVT_SPEECH_START && ev->kind <= ASTER_MEDIA_EVT_SPEECH_ERROR) {
        for (uint32_t i = 0; i < MAX_ACTIVE_UTTERANCES; ++i) {
            if (st->utterances[i].active && st->utterances[i].utterance_id == ev->target_id) {
                JSValue utt = st->utterances[i].utt_obj;
                const char *prop = "onstart";
                const char *type = "start";
                bool done = false;
                if (ev->kind == ASTER_MEDIA_EVT_SPEECH_BOUNDARY) { prop = "onboundary"; type = "boundary"; }
                else if (ev->kind == ASTER_MEDIA_EVT_SPEECH_END) { prop = "onend"; type = "end"; done = true; }
                else if (ev->kind == ASTER_MEDIA_EVT_SPEECH_ERROR) { prop = "onerror"; type = "error"; done = true; }

                JSValue e = JS_NewObject(ctx);
                if (!JS_IsException(e)) {
                    (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, type));
                    (void)JS_SetPropertyStr(ctx, e, "utterance", JS_DupValue(ctx, utt));
                    if (ev->kind == ASTER_MEDIA_EVT_SPEECH_BOUNDARY) {
                        (void)JS_SetPropertyStr(ctx, e, "charIndex", JS_NewUint32(ctx, ev->u.speech_boundary.char_index));
                        (void)JS_SetPropertyStr(ctx, e, "charLength", JS_NewUint32(ctx, ev->u.speech_boundary.char_length));
                        (void)JS_SetPropertyStr(ctx, e, "elapsedTime", JS_NewFloat64(ctx, ev->u.speech_boundary.elapsed_ms));
                    } else if (ev->kind == ASTER_MEDIA_EVT_SPEECH_ERROR) {
                        (void)JS_SetPropertyStr(ctx, e, "error", JS_NewString(ctx, ev->text ? ev->text : "synthesis-failed"));
                    }
                    call_handler_prop(s, utt, prop, 1, &e);
                    JS_FreeValue(ctx, e);
                }
                if (done) {
                    st->utterances[i].active = false;
                    st->utterances[i].utt_obj = JS_UNDEFINED;
                    JS_FreeValue(ctx, utt);
                }
                break;
            }
        }
    } else if (ev->kind >= ASTER_MEDIA_EVT_ASR_START && ev->kind <= ASTER_MEDIA_EVT_ASR_ERROR) {
        for (uint32_t i = 0; i < MAX_ACTIVE_ASR; ++i) {
            if (st->asrs[i].active && st->asrs[i].asr_id == ev->target_id) {
                JSValue rec = st->asrs[i].asr_obj;
                JsSpeechRec *r = (JsSpeechRec *)JS_GetOpaque(rec, st->speech_rec_class);
                bool done = false;
                JSValue e = JS_NewObject(ctx);
                if (!JS_IsException(e)) {
                    if (ev->kind == ASTER_MEDIA_EVT_ASR_START) {
                        (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "start"));
                        call_handler_prop(s, rec, "onstart", 1, &e);
                    } else if (ev->kind == ASTER_MEDIA_EVT_ASR_SPEECH_START) {
                        (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "speechstart"));
                        call_handler_prop(s, rec, "onspeechstart", 1, &e);
                    } else if (ev->kind == ASTER_MEDIA_EVT_ASR_SPEECH_END) {
                        (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "speechend"));
                        call_handler_prop(s, rec, "onspeechend", 1, &e);
                    } else if (ev->kind == ASTER_MEDIA_EVT_ASR_RESULT) {
                        JSValue alt = JS_NewObject(ctx);
                        (void)JS_SetPropertyStr(ctx, alt, "transcript",
                            JS_NewStringLen(ctx, ev->text ? ev->text : "", ev->text ? ev->text_len : 0));
                        (void)JS_SetPropertyStr(ctx, alt, "confidence", JS_NewFloat64(ctx, (double)ev->u.asr.confidence));
                        JSValue res_item = JS_NewArray(ctx);
                        (void)JS_SetPropertyUint32(ctx, res_item, 0, alt);
                        (void)JS_SetPropertyStr(ctx, res_item, "isFinal", JS_NewBool(ctx, ev->u.asr.is_final));
                        JSValue results = JS_NewArray(ctx);
                        (void)JS_SetPropertyUint32(ctx, results, 0, res_item);
                        (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "result"));
                        (void)JS_SetPropertyStr(ctx, e, "resultIndex", JS_NewInt32(ctx, 0));
                        (void)JS_SetPropertyStr(ctx, e, "results", results);
                        call_handler_prop(s, rec, "onresult", 1, &e);
                    } else if (ev->kind == ASTER_MEDIA_EVT_ASR_END) {
                        (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "end"));
                        call_handler_prop(s, rec, "onend", 1, &e);
                        done = true;
                    } else if (ev->kind == ASTER_MEDIA_EVT_ASR_ERROR) {
                        (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "error"));
                        (void)JS_SetPropertyStr(ctx, e, "error", JS_NewString(ctx, ev->text ? ev->text : "audio-capture"));
                        call_handler_prop(s, rec, "onerror", 1, &e);
                        done = true;
                    }
                    JS_FreeValue(ctx, e);
                }
                if (done) {
                    if (r) { r->running = false; r->asr_id = 0; }
                    st->asrs[i].active = false;
                    st->asrs[i].asr_obj = JS_UNDEFINED;
                    JS_FreeValue(ctx, rec);
                }
                break;
            }
        }
    }

    script_leave(s);
}

/* =========================================================================
 * A. Practical Game / HMI Web Audio Subset
 * ========================================================================= */

static void audio_ctx_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    JsAudioContext *ac = (JsAudioContext *)JS_GetOpaque(val, JS_GetClassID(val));
    if (ac) aster_free(ac->script->owner, ac);
}

static void audio_buf_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    JsAudioBuffer *ab = (JsAudioBuffer *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!ab) return;
    if (ab->clip) {
        const AsterMediaAudioOut *ao = aster_media_get_audio_out(ab->script->owner);
        if (ao && ao->clip_destroy) ao->clip_destroy(ao->context, ab->clip);
    }
    if (ab->pcm_f32) aster_free(ab->script->owner, ab->pcm_f32);
    aster_free(ab->script->owner, ab);
}

static void gain_node_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    JsGainNode *gn = (JsGainNode *)JS_GetOpaque(val, JS_GetClassID(val));
    if (gn) aster_free(gn->script->owner, gn);
}

static void buf_src_finalizer(JSRuntime *rt, JSValue val)
{
    JsBufferSource *bs = (JsBufferSource *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!bs) return;
    JS_FreeValueRT(rt, bs->buffer_obj);
    JS_FreeValueRT(rt, bs->dest_gain_obj);
    JS_FreeValueRT(rt, bs->onended);
    aster_free(bs->script->owner, bs);
}

static void buf_src_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    JsBufferSource *bs = (JsBufferSource *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!bs) return;
    JS_MarkValue(rt, bs->buffer_obj, mark_func);
    JS_MarkValue(rt, bs->dest_gain_obj, mark_func);
    JS_MarkValue(rt, bs->onended, mark_func);
}

static JSValue audio_buf_get_channel_data(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsAudioBuffer *ab = st ? (JsAudioBuffer *)JS_GetOpaque(self, st->audio_buf_class) : NULL;
    if (!ab) return JS_ThrowTypeError(ctx, "AudioBuffer required");
    uint32_t ch = 0;
    if (argc > 0 && JS_ToUint32(ctx, &ch, argv[0]) < 0) return JS_EXCEPTION;
    if (ch >= ab->channels) return JS_ThrowRangeError(ctx, "Channel index out of range");
    if (!ab->pcm_f32) {
        size_t bytes = (size_t)ab->channels * (size_t)ab->length * sizeof(float);
        ab->pcm_f32 = (float *)aster_allocate(s->owner, bytes ? bytes : 4u);
        if (!ab->pcm_f32) return JS_ThrowOutOfMemory(ctx);
        memset(ab->pcm_f32, 0, bytes);
    }
    /* Return a Float32Array view backed by a copy that we read back on start(), or direct TypedArray */
    JSValue arr = JS_NewTypedArray(ctx, 1, (JSValueConst[]){ JS_NewUint32(ctx, ab->length) }, JS_TYPED_ARRAY_FLOAT32);
    if (JS_IsException(arr)) return arr;
    size_t boff = 0, blen = 0, bpe = 0;
    JSValue abuf = JS_GetTypedArrayBuffer(ctx, arr, &boff, &blen, &bpe);
    if (!JS_IsException(abuf)) {
        size_t raw_sz = 0;
        uint8_t *raw = JS_GetArrayBuffer(ctx, &raw_sz, abuf);
        if (raw && raw_sz >= boff + ab->length * sizeof(float)) {
            memcpy(raw + boff, ab->pcm_f32 + (size_t)ch * ab->length, ab->length * sizeof(float));
        }
        JS_FreeValue(ctx, abuf);
    }
    /* Stash on object so procedural writes into getChannelData(ch) are visible at start(). */
    char key[16];
    key[0] = '_'; key[1] = 'c'; key[2] = 'h'; key[3] = (char)('0' + ch); key[4] = '\0';
    (void)JS_SetPropertyStr(ctx, self, key, JS_DupValue(ctx, arr));
    return arr;
}

static JSValue audio_buf_prop(JSContext *ctx, JSValueConst self, int id)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsAudioBuffer *ab = st ? (JsAudioBuffer *)JS_GetOpaque(self, st->audio_buf_class) : NULL;
    if (!ab) return JS_ThrowTypeError(ctx, "AudioBuffer required");
    if (id == 0) return JS_NewUint32(ctx, ab->sample_rate);
    if (id == 1) return JS_NewUint32(ctx, ab->length);
    if (id == 2) return JS_NewUint32(ctx, ab->channels);
    return JS_NewFloat64(ctx, ab->sample_rate ? (double)ab->length / (double)ab->sample_rate : 0.0);
}

static JSValue make_audio_buffer(AsterScript *s, AsterAudioClip *clip, uint32_t ch, uint32_t len, uint32_t rate)
{
    JSContext *ctx = s->context;
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->audio_buf_class);
    if (JS_IsException(obj)) return obj;
    JsAudioBuffer *ab = (JsAudioBuffer *)aster_allocate(s->owner, sizeof(*ab));
    if (!ab) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *ab = (JsAudioBuffer){ .script = s, .clip = clip, .channels = ch, .length = len, .sample_rate = rate, .pcm_f32 = NULL };
    JS_SetOpaque(obj, ab);
    return obj;
}

static int16_t *extract_buffer_s16(AsterScript *s, JSValueConst buf_obj, JsAudioBuffer *ab, float scale)
{
    if (!ab || !ab->length || !ab->channels) return NULL;
    size_t samples = (size_t)ab->length * (size_t)ab->channels;
    int16_t *pcm = (int16_t *)aster_allocate(s->owner, samples * sizeof(int16_t));
    if (!pcm) return NULL;
    memset(pcm, 0, samples * sizeof(int16_t));

    JSContext *ctx = s->context;
    for (uint32_t ch = 0; ch < ab->channels && ch < 2u; ++ch) {
        char key[16];
        key[0] = '_'; key[1] = 'c'; key[2] = 'h'; key[3] = (char)('0' + ch); key[4] = '\0';
        JSValue arr = JS_GetPropertyStr(ctx, buf_obj, key);
        if (!JS_IsUndefined(arr)) {
            size_t boff = 0, blen = 0, bpe = 0;
            JSValue abuf = JS_GetTypedArrayBuffer(ctx, arr, &boff, &blen, &bpe);
            if (!JS_IsException(abuf)) {
                size_t raw_sz = 0;
                uint8_t *raw = JS_GetArrayBuffer(ctx, &raw_sz, abuf);
                if (raw && raw_sz >= boff + ab->length * sizeof(float)) {
                    const float *src = (const float *)(raw + boff);
                    for (uint32_t i = 0; i < ab->length; ++i) {
                        float v = src[i] * scale;
                        if (v > 1.0f) v = 1.0f;
                        if (v < -1.0f) v = -1.0f;
                        pcm[i * ab->channels + ch] = (int16_t)(v * 32767.0f);
                    }
                }
                JS_FreeValue(ctx, abuf);
            }
        }
        JS_FreeValue(ctx, arr);
    }
    return pcm;
}

static AsterAudioClip *ensure_clip_from_buffer(AsterScript *s, JSValueConst buf_obj, JsAudioBuffer *ab)
{
    if (ab->clip) return ab->clip;
    const AsterMediaAudioOut *ao = aster_media_get_audio_out(s->owner);
    if (!ao || !ao->clip_create_raw || !ab->length || !ab->channels) return NULL;

    int16_t *pcm = extract_buffer_s16(s, buf_obj, ab, 1.0f);
    if (!pcm) return NULL;
    size_t samples = (size_t)ab->length * (size_t)ab->channels;

    AsterAudioClipDesc desc = {
        .format = (uint8_t)ASTER_AUDIO_FMT_PCM_S16LE,
        .sample_rate_hz = ab->sample_rate,
        .channels = (uint8_t)ab->channels,
        .frame_count = ab->length,
        .data = (const uint8_t *)pcm,
        .data_bytes = samples * sizeof(int16_t),
        .flags = 0u
    };
    AsterAudioClip *clip = NULL;
    if (ao->clip_create_raw(ao->context, &desc, &clip) == ASTER_OK) ab->clip = clip;
    aster_free(s->owner, pcm);
    return ab->clip;
}

static JSValue gain_connect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    return argc > 0 ? JS_DupValue(ctx, argv[0]) : JS_UNDEFINED;
}

static JSValue gain_value_get(JSContext *ctx, JSValueConst self)
{
    JSValue node = JS_GetPropertyStr(ctx, self, "_node");
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsGainNode *gn = st ? (JsGainNode *)JS_GetOpaque(node, st->gain_node_class) : NULL;
    JS_FreeValue(ctx, node);
    return JS_NewFloat64(ctx, gn ? (double)gn->gain : 1.0);
}

static JSValue gain_value_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    double v = 1.0;
    if (JS_ToFloat64(ctx, &v, val) < 0) return JS_EXCEPTION;
    if (!isfinite(v)) return JS_UNDEFINED;
    if (v < 0.0) v = 0.0;
    if (v > 2.0) v = 2.0;
    JSValue node = JS_GetPropertyStr(ctx, self, "_node");
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsGainNode *gn = st ? (JsGainNode *)JS_GetOpaque(node, st->gain_node_class) : NULL;
    JS_FreeValue(ctx, node);
    if (gn) {
        gn->gain = (float)v;
        const AsterMediaAudioOut *ao = aster_media_get_audio_out(s->owner);
        if (ao && ao->voice_set_gain && gn->last_voice_id)
            ao->voice_set_gain(ao->context, gn->last_voice_id, gn->gain);
    }
    return JS_UNDEFINED;
}

static JSValue buf_src_connect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsBufferSource *bs = st ? (JsBufferSource *)JS_GetOpaque(self, st->buf_src_class) : NULL;
    if (!bs) return JS_ThrowTypeError(ctx, "AudioBufferSourceNode required");
    if (argc > 0 && JS_GetOpaque(argv[0], st->gain_node_class)) {
        JS_FreeValue(ctx, bs->dest_gain_obj);
        bs->dest_gain_obj = JS_DupValue(ctx, argv[0]);
    }
    return argc > 0 ? JS_DupValue(ctx, argv[0]) : JS_UNDEFINED;
}

static JSValue buf_src_start(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsBufferSource *bs = st ? (JsBufferSource *)JS_GetOpaque(self, st->buf_src_class) : NULL;
    if (!bs) return JS_ThrowTypeError(ctx, "AudioBufferSourceNode required");
    JsAudioBuffer *ab = (JsAudioBuffer *)JS_GetOpaque(bs->buffer_obj, st->audio_buf_class);
    if (!ab) return JS_UNDEFINED;
    const AsterMediaAudioOut *ao = aster_media_get_audio_out(s->owner);
    if (!ao) return JS_UNDEFINED;

    float gain = 1.0f;
    JsGainNode *gn = (JsGainNode *)JS_GetOpaque(bs->dest_gain_obj, st->gain_node_class);
    if (gn) gain = gn->gain;

    /* Read live playbackRate.value if mutated via JS */
    JSValue pr_obj = JS_GetPropertyStr(ctx, self, "playbackRate");
    if (JS_IsObject(pr_obj)) {
        JSValue pv = JS_GetPropertyStr(ctx, pr_obj, "value");
        double r = 1.0;
        if (JS_ToFloat64(ctx, &r, pv) == 0 && isfinite(r) && r > 0.0) bs->playback_rate = (float)r;
        JS_FreeValue(ctx, pv);
    }
    JS_FreeValue(ctx, pr_obj);

    /* Fast-path: AudioOut exposes clip_play (e.g., HW mixer or MID/FULL mixer). */
    if (ao->clip_play && ao->clip_create_raw) {
        AsterAudioClip *clip = ensure_clip_from_buffer(s, bs->buffer_obj, ab);
        if (!clip) return JS_UNDEFINED;

        AsterAudioPlayParams params = {
            .gain = gain,
            .pan = 0.0f,
            .playback_rate = bs->playback_rate,
            .loop = bs->loop,
            .user_tag = 0
        };
        uint64_t vid = 0;
        if (ao->clip_play(ao->context, clip, &params, &vid) == ASTER_OK && vid) {
            bs->voice_id = vid;
            if (gn) gn->last_voice_id = vid;
            for (uint32_t i = 0; i < MAX_ACTIVE_VOICES; ++i) {
                if (!st->voices[i].active) {
                    st->voices[i] = (ActiveVoiceEntry){ .active = true, .voice_id = vid, .source_obj = JS_DupValue(ctx, self) };
                    break;
                }
            }
        }
        return JS_UNDEFINED;
    }

    /* Raw-track path (TINY single-track ALSA / TinyALSA / I2S sink): write PCM frames directly. */
    if (ao->open_track && ao->write_frames && ao->close_track) {
        int16_t *pcm = extract_buffer_s16(s, bs->buffer_obj, ab, gain);
        if (!pcm) return JS_UNDEFINED;
        AsterMediaAudioTrackConfig tcfg = {
            .sample_rate_hz = ab->sample_rate,
            .channels = (uint8_t)ab->channels,
            .format = ASTER_AUDIO_FMT_PCM_S16LE,
            .period_frames = 0u,
            .track_slot = 0u
        };
        AsterMediaAudioTrack *track = NULL;
        if (ao->open_track(ao->context, &tcfg, NULL, NULL, &track) == ASTER_OK && track) {
            if (ao->start) (void)ao->start(ao->context, track);
            uint32_t written = 0u;
            (void)ao->write_frames(ao->context, track, pcm, ab->length, &written);
            if (ao->drain) (void)ao->drain(ao->context, track);
            ao->close_track(ao->context, track);
            JSValue e = JS_NewObject(ctx);
            if (!JS_IsException(e)) {
                (void)JS_SetPropertyStr(ctx, e, "type", JS_NewString(ctx, "ended"));
                call_handler_prop(s, self, "onended", 1, &e);
                JS_FreeValue(ctx, e);
            }
        }
        aster_free(s->owner, pcm);
    }
    return JS_UNDEFINED;
}

static JSValue buf_src_stop(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsBufferSource *bs = st ? (JsBufferSource *)JS_GetOpaque(self, st->buf_src_class) : NULL;
    if (!bs || !bs->voice_id) return JS_UNDEFINED;
    const AsterMediaAudioOut *ao = aster_media_get_audio_out(s->owner);
    if (ao && ao->voice_stop) ao->voice_stop(ao->context, bs->voice_id);
    for (uint32_t i = 0; i < MAX_ACTIVE_VOICES; ++i) {
        if (st->voices[i].active && st->voices[i].voice_id == bs->voice_id) {
            st->voices[i].active = false;
            JS_FreeValue(ctx, st->voices[i].source_obj);
            st->voices[i].source_obj = JS_UNDEFINED;
            break;
        }
    }
    bs->voice_id = 0;
    return JS_UNDEFINED;
}

static JSValue buf_src_get(JSContext *ctx, JSValueConst self, int id)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsBufferSource *bs = st ? (JsBufferSource *)JS_GetOpaque(self, st->buf_src_class) : NULL;
    if (!bs) return JS_ThrowTypeError(ctx, "AudioBufferSourceNode required");
    if (id == 0) return JS_DupValue(ctx, bs->buffer_obj);
    if (id == 1) return JS_NewBool(ctx, bs->loop);
    return JS_DupValue(ctx, bs->onended);
}

static JSValue buf_src_set(JSContext *ctx, JSValueConst self, JSValueConst val, int id)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsBufferSource *bs = st ? (JsBufferSource *)JS_GetOpaque(self, st->buf_src_class) : NULL;
    if (!bs) return JS_ThrowTypeError(ctx, "AudioBufferSourceNode required");
    if (id == 0) { JS_FreeValue(ctx, bs->buffer_obj); bs->buffer_obj = JS_DupValue(ctx, val); }
    else if (id == 1) { bs->loop = JS_ToBool(ctx, val) != 0; }
    else { JS_FreeValue(ctx, bs->onended); bs->onended = JS_DupValue(ctx, val); }
    return JS_UNDEFINED;
}

static JSValue audio_ctx_create_buffer(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    if (argc < 3) return JS_ThrowTypeError(ctx, "createBuffer(channels, length, sampleRate) required");
    uint32_t ch = 0, len = 0, rate = 0;
    if (JS_ToUint32(ctx, &ch, argv[0]) < 0 || JS_ToUint32(ctx, &len, argv[1]) < 0 ||
        JS_ToUint32(ctx, &rate, argv[2]) < 0)
        return JS_EXCEPTION;
    if (ch < 1u || ch > 2u || !len || rate < 8000u || rate > 192000u)
        return JS_ThrowRangeError(ctx, "Invalid AudioBuffer parameters");
    size_t max_bytes = 512u * 1024u;
    if ((size_t)ch * (size_t)len * 2u > max_bytes)
        return script_dom_error(ctx, "QuotaExceededError", "AudioBuffer exceeds platform clip budget");
    return make_audio_buffer(s, NULL, ch, len, rate);
}

static JSValue audio_ctx_decode(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc; (void)argv;
    JSValue funcs[2], prom = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(prom)) return prom;
    script_dom_error(ctx, "EncodingError", "decodeAudioData requires a decoder-backed clip loader");
    JSValue err = JS_GetException(ctx);
    JSValue r = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return prom;
}

static JSValue audio_ctx_create_gain(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->gain_node_class);
    if (JS_IsException(obj)) return obj;
    JsGainNode *gn = (JsGainNode *)aster_allocate(s->owner, sizeof(*gn));
    if (!gn) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *gn = (JsGainNode){ .script = s, .gain = 1.0f, .last_voice_id = 0 };
    JS_SetOpaque(obj, gn);

    static const JSCFunctionListEntry param_props[] = {
        JS_CGETSET_DEF("value", gain_value_get, gain_value_set),
    };
    JSValue param = JS_NewObject(ctx);
    (void)JS_SetPropertyStr(ctx, param, "_node", JS_DupValue(ctx, obj));
    (void)JS_SetPropertyFunctionList(ctx, param, param_props, 1);
    (void)JS_SetPropertyStr(ctx, obj, "gain", param);
    return obj;
}

static void analyser_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    JsAnalyserNode *an = (JsAnalyserNode *)JS_GetOpaque(val, JS_GetClassID(val));
    if (an) aster_free(an->script->owner, an);
}

static JSValue analyser_get(JSContext *ctx, JSValueConst self, int id)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsAnalyserNode *an = st ? (JsAnalyserNode *)JS_GetOpaque(self, st->analyser_class) : NULL;
    if (!an) return JS_ThrowTypeError(ctx, "AnalyserNode required");
    if (id == 0) return JS_NewUint32(ctx, an->fft_size);
    if (id == 1) return JS_NewUint32(ctx, an->fft_size / 2u);
    if (id == 2) return JS_NewFloat64(ctx, (double)an->smoothing);
    if (id == 3) return JS_NewFloat64(ctx, (double)an->min_decibels);
    return JS_NewFloat64(ctx, (double)an->max_decibels);
}

static JSValue analyser_set(JSContext *ctx, JSValueConst self, JSValueConst val, int id)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsAnalyserNode *an = st ? (JsAnalyserNode *)JS_GetOpaque(self, st->analyser_class) : NULL;
    if (!an) return JS_ThrowTypeError(ctx, "AnalyserNode required");
    if (id == 0) {
        uint32_t v = 2048u;
        if (JS_ToUint32(ctx, &v, val) < 0) return JS_EXCEPTION;
        if (v < 32u || v > 32768u || (v & (v - 1u)) != 0u) {
            return script_dom_error(ctx, "IndexSizeError", "fftSize must be power of two in [32, 32768]");
        }
        an->fft_size = v;
    } else {
        double d = 0.0;
        if (JS_ToFloat64(ctx, &d, val) < 0) return JS_EXCEPTION;
        if (id == 2) an->smoothing = (float)d;
        else if (id == 3) an->min_decibels = (float)d;
        else if (id == 4) an->max_decibels = (float)d;
    }
    return JS_UNDEFINED;
}

static JSValue analyser_fill_data(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mode)
{
    (void)self;
    if (argc < 1) return JS_UNDEFINED;
    size_t boff = 0, blen = 0, bpe = 0, raw_sz = 0;
    JSValue abuf = JS_GetTypedArrayBuffer(ctx, argv[0], &boff, &blen, &bpe);
    if (JS_IsException(abuf)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return JS_UNDEFINED;
    }
    uint8_t *raw = JS_GetArrayBuffer(ctx, &raw_sz, abuf);
    if (raw && boff + blen <= raw_sz) {
        uint8_t *dst = raw + boff;
        if (mode == 0) {
            memset(dst, 128, blen); /* byte time domain silence = 128 */
        } else if (mode == 1) {
            memset(dst, 0, blen);   /* byte frequency domain silence = 0 */
        } else if (mode == 2 && bpe == sizeof(float)) {
            memset(dst, 0, blen);   /* float time domain = 0.0f */
        } else if (mode == 3 && bpe == sizeof(float)) {
            float *f = (float *)dst;
            size_t cnt = blen / sizeof(float);
            for (size_t i = 0; i < cnt; ++i) f[i] = -100.0f;
        }
    }
    JS_FreeValue(ctx, abuf);
    return JS_UNDEFINED;
}

static JSValue audio_node_disconnect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)ctx; (void)self; (void)argc; (void)argv;
    return JS_UNDEFINED;
}

static JSValue audio_ctx_create_analyser(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->analyser_class);
    if (JS_IsException(obj)) return obj;
    JsAnalyserNode *an = (JsAnalyserNode *)aster_allocate(s->owner, sizeof(*an));
    if (!an) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *an = (JsAnalyserNode){
        .script = s, .fft_size = 2048u, .smoothing = 0.8f,
        .min_decibels = -100.0f, .max_decibels = -30.0f
    };
    JS_SetOpaque(obj, an);
    return obj;
}

static JSValue audio_ctx_create_media_stream_source(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1 || !JS_IsObject(argv[0])) return JS_ThrowTypeError(ctx, "MediaStream required");
    JSValue node = JS_NewObject(ctx);
    if (JS_IsException(node)) return node;
    (void)JS_SetPropertyStr(ctx, node, "mediaStream", JS_DupValue(ctx, argv[0]));
    (void)JS_SetPropertyStr(ctx, node, "connect", JS_NewCFunction(ctx, gain_connect, "connect", 1));
    (void)JS_SetPropertyStr(ctx, node, "disconnect", JS_NewCFunction(ctx, audio_node_disconnect, "disconnect", 0));
    return node;
}

static JSValue audio_ctx_create_source(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->buf_src_class);
    if (JS_IsException(obj)) return obj;
    JsBufferSource *bs = (JsBufferSource *)aster_allocate(s->owner, sizeof(*bs));
    if (!bs) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *bs = (JsBufferSource){
        .script = s, .buffer_obj = JS_NULL, .dest_gain_obj = JS_NULL,
        .onended = JS_NULL, .loop = false, .playback_rate = 1.0f, .voice_id = 0
    };
    JS_SetOpaque(obj, bs);
    JSValue pr = JS_NewObject(ctx);
    (void)JS_SetPropertyStr(ctx, pr, "value", JS_NewFloat64(ctx, 1.0));
    (void)JS_SetPropertyStr(ctx, obj, "playbackRate", pr);
    return obj;
}

static JSValue audio_ctx_state_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int id)
{
    (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsAudioContext *ac = st ? (JsAudioContext *)JS_GetOpaque(self, st->audio_ctx_class) : NULL;
    if (ac) {
        if (id == 0) ac->suspended = false;
        else if (id == 1) ac->suspended = true;
        else ac->closed = true;
    }
    JSValue funcs[2], prom = JS_NewPromiseCapability(ctx, funcs);
    if (!JS_IsException(prom)) {
        JSValue r = JS_Call(ctx, funcs[0], JS_UNDEFINED, 0, NULL);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
    }
    return prom;
}

static JSValue audio_ctx_prop(JSContext *ctx, JSValueConst self, int id)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsAudioContext *ac = st ? (JsAudioContext *)JS_GetOpaque(self, st->audio_ctx_class) : NULL;
    if (!ac) return JS_ThrowTypeError(ctx, "AudioContext required");
    if (id == 0) return JS_NewUint32(ctx, ac->sample_rate);
    return JS_NewString(ctx, ac->closed ? "closed" : (ac->suspended ? "suspended" : "running"));
}

static JSValue audio_ctx_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    (void)new_target; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->audio_ctx_class);
    if (JS_IsException(obj)) return obj;
    JsAudioContext *ac = (JsAudioContext *)aster_allocate(s->owner, sizeof(*ac));
    if (!ac) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    const AsterMediaAudioOut *ao = aster_media_get_audio_out(s->owner);
    uint32_t rate = (ao && ao->preferred_rate_hz) ? ao->preferred_rate_hz : 24000u;
    *ac = (JsAudioContext){ .script = s, .closed = false, .suspended = false, .sample_rate = rate };
    JS_SetOpaque(obj, ac);
    JSValue dest = JS_NewObject(ctx);
    (void)JS_SetPropertyStr(ctx, dest, "maxChannelCount", JS_NewUint32(ctx, (ao && ao->preferred_channels) ? ao->preferred_channels : 2u));
    (void)JS_SetPropertyStr(ctx, obj, "destination", dest);
    return obj;
}

/* =========================================================================
 * B. Web Speech API (speechSynthesis + SpeechRecognition)
 * ========================================================================= */

static JSValue utterance_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    (void)new_target;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->utterance_class);
    if (JS_IsException(obj)) return obj;
    JSValue txt = (argc > 0 && !JS_IsUndefined(argv[0])) ? JS_ToString(ctx, argv[0]) : JS_NewString(ctx, "");
    if (JS_IsException(txt)) { JS_FreeValue(ctx, obj); return txt; }
    (void)JS_SetPropertyStr(ctx, obj, "text", txt);
    (void)JS_SetPropertyStr(ctx, obj, "lang", JS_NewString(ctx, ""));
    (void)JS_SetPropertyStr(ctx, obj, "voice", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "rate", JS_NewFloat64(ctx, 1.0));
    (void)JS_SetPropertyStr(ctx, obj, "pitch", JS_NewFloat64(ctx, 1.0));
    (void)JS_SetPropertyStr(ctx, obj, "volume", JS_NewFloat64(ctx, 1.0));
    (void)JS_SetPropertyStr(ctx, obj, "onstart", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onboundary", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onend", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onerror", JS_NULL);
    return obj;
}

static JSValue speech_get_voices(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    const AsterMediaTts *tts = aster_media_get_tts(s->owner);
    if (!tts || !tts->list_voices) return arr;
    AsterSpeechVoiceInfo voices[32];
    size_t n = tts->list_voices(tts->context, voices, 32u);
    for (size_t i = 0; i < n; ++i) {
        JSValue v = JS_NewObject(ctx);
        if (JS_IsException(v)) break;
        (void)JS_SetPropertyStr(ctx, v, "voiceURI", JS_NewString(ctx, voices[i].voice_id ? voices[i].voice_id : ""));
        (void)JS_SetPropertyStr(ctx, v, "name", JS_NewString(ctx, voices[i].name ? voices[i].name : ""));
        (void)JS_SetPropertyStr(ctx, v, "lang", JS_NewString(ctx, voices[i].lang ? voices[i].lang : ""));
        (void)JS_SetPropertyStr(ctx, v, "localService", JS_NewBool(ctx, voices[i].is_local));
        (void)JS_SetPropertyStr(ctx, v, "default", JS_NewBool(ctx, voices[i].is_default));
        (void)JS_SetPropertyUint32(ctx, arr, (uint32_t)i, v);
    }
    return arr;
}

static JSValue speech_speak(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1 || !JS_IsObject(argv[0])) return JS_ThrowTypeError(ctx, "SpeechSynthesisUtterance required");
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    const AsterMediaTts *tts = aster_media_get_tts(s->owner);
    if (!tts || !tts->speak) return JS_UNDEFINED;

    JSValue tval = JS_GetPropertyStr(ctx, argv[0], "text");
    size_t tlen = 0;
    const char *text = JS_ToCStringLen(ctx, &tlen, tval);
    JSValue lval = JS_GetPropertyStr(ctx, argv[0], "lang");
    const char *lang = JS_IsString(lval) ? JS_ToCString(ctx, lval) : NULL;
    JSValue vobj = JS_GetPropertyStr(ctx, argv[0], "voice");
    const char *voice_id = NULL;
    JSValue vid_val = JS_UNDEFINED;
    if (JS_IsObject(vobj)) {
        vid_val = JS_GetPropertyStr(ctx, vobj, "voiceURI");
        if (JS_IsString(vid_val)) voice_id = JS_ToCString(ctx, vid_val);
    }
    double rate = 1.0, pitch = 1.0, volume = 1.0;
    JSValue rval = JS_GetPropertyStr(ctx, argv[0], "rate");
    JSValue pval = JS_GetPropertyStr(ctx, argv[0], "pitch");
    JSValue volval = JS_GetPropertyStr(ctx, argv[0], "volume");
    (void)JS_ToFloat64(ctx, &rate, rval);
    (void)JS_ToFloat64(ctx, &pitch, pval);
    (void)JS_ToFloat64(ctx, &volume, volval);

    uint64_t uid = aster_media_next_id(s->owner);
    AsterSpeechSpeakParams sp = {
        .text = text ? text : "",
        .text_len = text ? tlen : 0,
        .lang = (lang && *lang) ? lang : NULL,
        .voice_id = (voice_id && *voice_id) ? voice_id : NULL,
        .rate = (float)(isfinite(rate) ? rate : 1.0),
        .pitch = (float)(isfinite(pitch) ? pitch : 1.0),
        .volume = (float)(isfinite(volume) ? volume : 1.0)
    };

    /* Register utterance BEFORE calling speech_speak in case provider emits synchronously. */
    int slot = -1;
    for (uint32_t i = 0; i < MAX_ACTIVE_UTTERANCES; ++i) {
        if (!st->utterances[i].active) {
            st->utterances[i] = (ActiveUtteranceEntry){ .active = true, .utterance_id = uid, .utt_obj = JS_DupValue(ctx, argv[0]) };
            slot = (int)i;
            break;
        }
    }
    AsterStatus status = tts->speak(tts->context, uid, &sp, aster_media_get_audio_out(s->owner));
    if (status != ASTER_OK && slot >= 0 && st->utterances[slot].active) {
        st->utterances[slot].active = false;
        JS_FreeValue(ctx, st->utterances[slot].utt_obj);
        st->utterances[slot].utt_obj = JS_UNDEFINED;
    }

    if (text) JS_FreeCString(ctx, text);
    if (lang) JS_FreeCString(ctx, lang);
    if (voice_id) JS_FreeCString(ctx, voice_id);
    JS_FreeValue(ctx, tval); JS_FreeValue(ctx, lval); JS_FreeValue(ctx, vobj);
    JS_FreeValue(ctx, vid_val); JS_FreeValue(ctx, rval); JS_FreeValue(ctx, pval); JS_FreeValue(ctx, volval);
    return JS_UNDEFINED;
}

static JSValue speech_ctrl(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int id)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    const AsterMediaTts *tts = aster_media_get_tts(s->owner);
    if (id == 0) {
        if (tts && tts->cancel) tts->cancel(tts->context, 0);
        if (st) {
            st->speech_paused = false;
            for (uint32_t i = 0; i < MAX_ACTIVE_UTTERANCES; ++i) {
                if (st->utterances[i].active) {
                    st->utterances[i].active = false;
                    JS_FreeValue(ctx, st->utterances[i].utt_obj);
                    st->utterances[i].utt_obj = JS_UNDEFINED;
                }
            }
        }
    } else if (id == 1) {
        if (tts && tts->pause) (void)tts->pause(tts->context);
        if (st) st->speech_paused = true;
    } else {
        if (tts && tts->resume) (void)tts->resume(tts->context);
        if (st) st->speech_paused = false;
    }
    return JS_UNDEFINED;
}

static JSValue speech_prop(JSContext *ctx, JSValueConst self, int id)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    if (!st) return JS_FALSE;
    if (id == 2) return JS_NewBool(ctx, st->speech_paused);
    uint32_t active = 0;
    for (uint32_t i = 0; i < MAX_ACTIVE_UTTERANCES; ++i)
        if (st->utterances[i].active) ++active;
    return JS_NewBool(ctx, id == 0 ? (active > 0) : (active > 1));
}

static void speech_rec_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    JsSpeechRec *r = (JsSpeechRec *)JS_GetOpaque(val, JS_GetClassID(val));
    if (r) aster_free(r->script->owner, r);
}

static JSValue speech_rec_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    (void)new_target; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue obj = JS_NewObjectClass(ctx, st->speech_rec_class);
    if (JS_IsException(obj)) return obj;
    JsSpeechRec *r = (JsSpeechRec *)aster_allocate(s->owner, sizeof(*r));
    if (!r) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *r = (JsSpeechRec){ .script = s, .asr_id = 0, .running = false };
    JS_SetOpaque(obj, r);
    (void)JS_SetPropertyStr(ctx, obj, "lang", JS_NewString(ctx, ""));
    (void)JS_SetPropertyStr(ctx, obj, "continuous", JS_FALSE);
    (void)JS_SetPropertyStr(ctx, obj, "interimResults", JS_FALSE);
    (void)JS_SetPropertyStr(ctx, obj, "maxAlternatives", JS_NewInt32(ctx, 1));
    (void)JS_SetPropertyStr(ctx, obj, "onstart", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onspeechstart", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onspeechend", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onresult", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onend", JS_NULL);
    (void)JS_SetPropertyStr(ctx, obj, "onerror", JS_NULL);
    return obj;
}

static JSValue speech_rec_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int id)
{
    (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsSpeechRec *r = st ? (JsSpeechRec *)JS_GetOpaque(self, st->speech_rec_class) : NULL;
    if (!r) return JS_ThrowTypeError(ctx, "SpeechRecognition required");
    const AsterMediaAsr *asr = aster_media_get_asr(s->owner);
    if (id == 0) {
        if (r->running) return script_dom_error(ctx, "InvalidStateError", "SpeechRecognition already started");
        if (!asr || !asr->start) return script_dom_error(ctx, "NotSupportedError", "ASR module unavailable");
        JSValue lval = JS_GetPropertyStr(ctx, self, "lang");
        JSValue cval = JS_GetPropertyStr(ctx, self, "continuous");
        JSValue ival = JS_GetPropertyStr(ctx, self, "interimResults");
        const char *lang = JS_IsString(lval) ? JS_ToCString(ctx, lval) : NULL;
        AsterSpeechAsrParams ap = {
            .lang = (lang && *lang) ? lang : NULL,
            .continuous = JS_ToBool(ctx, cval) != 0,
            .interim_results = JS_ToBool(ctx, ival) != 0,
            .max_alternatives = 1u
        };
        uint64_t aid = aster_media_next_id(s->owner);
        int slot = -1;
        for (uint32_t i = 0; i < MAX_ACTIVE_ASR; ++i) {
            if (!st->asrs[i].active) {
                st->asrs[i] = (ActiveAsrEntry){ .active = true, .asr_id = aid, .asr_obj = JS_DupValue(ctx, self) };
                slot = (int)i;
                break;
            }
        }
        r->asr_id = aid;
        r->running = true;
        AsterStatus status = asr->start(asr->context, aid, &ap, aster_media_get_audio_in(s->owner));
        if (lang) JS_FreeCString(ctx, lang);
        JS_FreeValue(ctx, lval); JS_FreeValue(ctx, cval); JS_FreeValue(ctx, ival);
        if (status != ASTER_OK) {
            r->running = false; r->asr_id = 0;
            if (slot >= 0 && st->asrs[slot].active) {
                st->asrs[slot].active = false;
                JS_FreeValue(ctx, st->asrs[slot].asr_obj);
                st->asrs[slot].asr_obj = JS_UNDEFINED;
            }
            return script_status(ctx, status);
        }
    } else if (r->running) {
        if (id == 1 && asr && asr->stop) asr->stop(asr->context, r->asr_id);
        else if (id == 2 && asr && asr->abort) asr->abort(asr->context, r->asr_id);
        else if (id == 2 && asr && asr->stop) asr->stop(asr->context, r->asr_id);
        r->running = false;
    }
    return JS_UNDEFINED;
}

/* =========================================================================
 * C. MediaStream, MediaStreamTrack & navigator.mediaDevices
 * ========================================================================= */

static void copy_cstr_trunc(char *dst, size_t cap, const char *src)
{
    if (!dst || !cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void dispatch_js_event_simple(AsterScript *s, JSValueConst target, const char *type,
                                     const char *on_prop)
{
    JSContext *ctx = s->context;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
    JSValue ev = JS_UNDEFINED;
    if (JS_IsFunction(ctx, ev_ctor)) {
        JSValue tstr = JS_NewString(ctx, type);
        ev = JS_CallConstructor(ctx, ev_ctor, 1, &tstr);
        JS_FreeValue(ctx, tstr);
    }
    JS_FreeValue(ctx, ev_ctor);
    JS_FreeValue(ctx, global);
    if (JS_IsUndefined(ev) || JS_IsException(ev)) {
        if (JS_IsException(ev)) JS_FreeValue(ctx, JS_GetException(ctx));
        ev = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, ev, "type", JS_NewString(ctx, type));
    }
    if (on_prop) call_handler_prop(s, target, on_prop, 1, &ev);
    JSValue disp = JS_GetPropertyStr(ctx, target, "dispatchEvent");
    if (JS_IsFunction(ctx, disp)) {
        JSValue r = JS_Call(ctx, disp, target, 1, &ev);
        if (JS_IsException(r)) script_report_exception(s);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, disp);
    JS_FreeValue(ctx, ev);
}

static void media_track_finalizer(JSRuntime *rt, JSValue val)
{
    JsMediaStreamTrack *tr = (JsMediaStreamTrack *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!tr) return;
    JS_FreeValueRT(rt, tr->onended);
    JS_FreeValueRT(rt, tr->onmute);
    JS_FreeValueRT(rt, tr->onunmute);
    aster_free(tr->script->owner, tr);
}

static void media_track_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    JsMediaStreamTrack *tr = (JsMediaStreamTrack *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!tr) return;
    JS_MarkValue(rt, tr->onended, mark_func);
    JS_MarkValue(rt, tr->onmute, mark_func);
    JS_MarkValue(rt, tr->onunmute, mark_func);
}

static JsMediaStreamTrack *get_track_opaque(JSContext *ctx, JSValueConst val)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    return st ? (JsMediaStreamTrack *)JS_GetOpaque(val, st->media_track_class) : NULL;
}

static JSValue media_track_get(JSContext *ctx, JSValueConst self, int id)
{
    JsMediaStreamTrack *tr = get_track_opaque(ctx, self);
    if (!tr) return JS_ThrowTypeError(ctx, "MediaStreamTrack required");
    switch (id) {
    case 0: return JS_NewString(ctx, tr->id);
    case 1: return JS_NewString(ctx, tr->kind);
    case 2: return JS_NewString(ctx, tr->label);
    case 3: return JS_NewBool(ctx, tr->enabled);
    case 4: return JS_NewBool(ctx, tr->muted);
    case 5: return JS_NewString(ctx, tr->ended ? "ended" : "live");
    case 6: return JS_NewString(ctx, tr->content_hint);
    case 7: return JS_DupValue(ctx, tr->onended);
    case 8: return JS_DupValue(ctx, tr->onmute);
    case 9: return JS_DupValue(ctx, tr->onunmute);
    default: return JS_UNDEFINED;
    }
}

static JSValue media_track_set(JSContext *ctx, JSValueConst self, JSValueConst val, int id)
{
    JsMediaStreamTrack *tr = get_track_opaque(ctx, self);
    if (!tr) return JS_ThrowTypeError(ctx, "MediaStreamTrack required");
    if (id == 3) {
        bool en = JS_ToBool(ctx, val) != 0;
        tr->enabled = en;
        if (tr->stream_id[0]) {
            aster_media_live_stream_set_track_enabled(tr->script->owner, tr->stream_id,
                                                      strcmp(tr->kind, "video") == 0, en);
        }
    } else if (id == 6) {
        const char *cs = JS_ToCString(ctx, val);
        if (!cs) return JS_EXCEPTION;
        copy_cstr_trunc(tr->content_hint, sizeof(tr->content_hint), cs);
        JS_FreeCString(ctx, cs);
    } else if (id == 7) {
        JS_FreeValue(ctx, tr->onended);
        tr->onended = JS_IsFunction(ctx, val) ? JS_DupValue(ctx, val) : JS_NULL;
    } else if (id == 8) {
        JS_FreeValue(ctx, tr->onmute);
        tr->onmute = JS_IsFunction(ctx, val) ? JS_DupValue(ctx, val) : JS_NULL;
    } else if (id == 9) {
        JS_FreeValue(ctx, tr->onunmute);
        tr->onunmute = JS_IsFunction(ctx, val) ? JS_DupValue(ctx, val) : JS_NULL;
    }
    return JS_UNDEFINED;
}

static JSValue media_track_stop(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    JsMediaStreamTrack *tr = get_track_opaque(ctx, self);
    if (!tr) return JS_ThrowTypeError(ctx, "MediaStreamTrack required");
    if (!tr->ended) {
        tr->ended = true;
        tr->enabled = false;
        if (tr->stream_id[0]) {
            aster_media_live_stream_set_track_enabled(tr->script->owner, tr->stream_id,
                                                      strcmp(tr->kind, "video") == 0, false);
        }
        dispatch_js_event_simple(tr->script, self, "ended", "onended");
    }
    return JS_UNDEFINED;
}

static JSValue media_track_clone(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    JsMediaStreamTrack *tr = get_track_opaque(ctx, self);
    if (!tr) return JS_ThrowTypeError(ctx, "MediaStreamTrack required");
    JSValue c = script_media_create_track(tr->script, NULL, tr->stream_id[0] ? tr->stream_id : NULL,
                                          tr->kind, tr->label, tr->uri[0] ? tr->uri : NULL,
                                          tr->width, tr->height);
    if (!JS_IsException(c)) {
        JsMediaStreamTrack *ctr = get_track_opaque(ctx, c);
        if (ctr) {
            ctr->enabled = tr->enabled;
            ctr->muted = tr->muted;
            ctr->ended = tr->ended;
            ctr->fps = tr->fps;
            ctr->sample_rate = tr->sample_rate;
        }
    }
    return c;
}

static JSValue media_track_get_settings(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    JsMediaStreamTrack *tr = get_track_opaque(ctx, self);
    if (!tr) return JS_ThrowTypeError(ctx, "MediaStreamTrack required");
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    (void)JS_SetPropertyStr(ctx, o, "deviceId", JS_NewString(ctx, tr->stream_id[0] ? tr->stream_id : "0"));
    if (strcmp(tr->kind, "video") == 0) {
        uint32_t w = tr->width, h = tr->height;
        if (tr->stream_id[0]) {
            AsterMediaLiveStreamInfo info;
            if (aster_media_live_stream_find(tr->script->owner, tr->stream_id, &info)) {
                if (info.width) w = info.width;
                if (info.height) h = info.height;
            }
        }
        (void)JS_SetPropertyStr(ctx, o, "width", JS_NewUint32(ctx, w ? w : 640u));
        (void)JS_SetPropertyStr(ctx, o, "height", JS_NewUint32(ctx, h ? h : 480u));
        (void)JS_SetPropertyStr(ctx, o, "frameRate", JS_NewUint32(ctx, tr->fps ? tr->fps : 30u));
    } else {
        (void)JS_SetPropertyStr(ctx, o, "sampleRate", JS_NewUint32(ctx, tr->sample_rate ? tr->sample_rate : 48000u));
        (void)JS_SetPropertyStr(ctx, o, "channelCount", JS_NewUint32(ctx, 1u));
        (void)JS_SetPropertyStr(ctx, o, "echoCancellation", JS_TRUE);
        (void)JS_SetPropertyStr(ctx, o, "noiseSuppression", JS_TRUE);
    }
    return o;
}

static JSValue media_track_get_capabilities(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    return media_track_get_settings(ctx, self, argc, argv);
}

static JSValue media_track_get_constraints(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_NewObject(ctx);
}

static JSValue media_track_apply_constraints(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    JSValue funcs[2], prom = JS_NewPromiseCapability(ctx, funcs);
    if (!JS_IsException(prom)) {
        JSValue r = JS_Call(ctx, funcs[0], JS_UNDEFINED, 0, NULL);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
    }
    return prom;
}

JSValue script_media_create_track(AsterScript *s, const char *track_id, const char *stream_id,
                                  const char *kind, const char *label, const char *uri,
                                  uint32_t width, uint32_t height)
{
    if (!s || !kind) return JS_ThrowTypeError(s->context, "Invalid track arguments");
    JSContext *ctx = s->context;
    MediaApisState *st = get_state(s);
    if (!st) return JS_ThrowTypeError(ctx, "Media APIs unavailable");
    JSValue obj = JS_NewObjectClass(ctx, st->media_track_class);
    if (JS_IsException(obj)) return obj;
    JsMediaStreamTrack *tr = (JsMediaStreamTrack *)aster_allocate(s->owner, sizeof(*tr));
    if (!tr) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    memset(tr, 0, sizeof(*tr));
    tr->script = s;
    tr->enabled = true;
    tr->width = width;
    tr->height = height;
    tr->fps = 30u;
    tr->sample_rate = 48000u;
    tr->onended = JS_NULL;
    tr->onmute = JS_NULL;
    tr->onunmute = JS_NULL;
    if (track_id && *track_id) {
        copy_cstr_trunc(tr->id, sizeof(tr->id), track_id);
    } else {
        snprintf(tr->id, sizeof(tr->id), "aster-track-%llu", (unsigned long long)(++st->next_id));
    }
    copy_cstr_trunc(tr->kind, sizeof(tr->kind), kind);
    copy_cstr_trunc(tr->label, sizeof(tr->label), (label && *label) ? label : kind);
    if (stream_id && *stream_id) copy_cstr_trunc(tr->stream_id, sizeof(tr->stream_id), stream_id);
    if (uri && *uri) {
        copy_cstr_trunc(tr->uri, sizeof(tr->uri), uri);
    } else if (stream_id && *stream_id) {
        snprintf(tr->uri, sizeof(tr->uri), "aster-stream://%s", tr->stream_id);
    }
    JS_SetOpaque(obj, tr);
    return obj;
}

bool script_media_track_info(AsterScript *s, JSValueConst track_obj,
                             const char **out_id, const char **out_stream_id, const char **out_kind)
{
    MediaApisState *st = get_state(s);
    if (!st) return false;
    JsMediaStreamTrack *tr = (JsMediaStreamTrack *)JS_GetOpaque(track_obj, st->media_track_class);
    if (!tr) return false;
    if (out_id) *out_id = tr->id;
    if (out_stream_id) *out_stream_id = tr->stream_id[0] ? tr->stream_id : NULL;
    if (out_kind) *out_kind = tr->kind;
    return true;
}

static void media_stream_finalizer(JSRuntime *rt, JSValue val)
{
    JsMediaStream *ms = (JsMediaStream *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!ms) return;
    for (size_t i = 0; i < ms->track_count; ++i) JS_FreeValueRT(rt, ms->tracks[i]);
    JS_FreeValueRT(rt, ms->onaddtrack);
    JS_FreeValueRT(rt, ms->onremovetrack);
    aster_free(ms->script->owner, ms);
}

static void media_stream_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    JsMediaStream *ms = (JsMediaStream *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!ms) return;
    for (size_t i = 0; i < ms->track_count; ++i) JS_MarkValue(rt, ms->tracks[i], mark_func);
    JS_MarkValue(rt, ms->onaddtrack, mark_func);
    JS_MarkValue(rt, ms->onremovetrack, mark_func);
}

static JsMediaStream *get_stream_opaque(JSContext *ctx, JSValueConst val)
{
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    return st ? (JsMediaStream *)JS_GetOpaque(val, st->media_stream_class) : NULL;
}

bool script_media_stream_add_track_js(AsterScript *s, JSValueConst stream_obj, JSValueConst track_obj)
{
    if (!s) return false;
    MediaApisState *st = get_state(s);
    if (!st) return false;
    JsMediaStream *ms = (JsMediaStream *)JS_GetOpaque(stream_obj, st->media_stream_class);
    JsMediaStreamTrack *tr = (JsMediaStreamTrack *)JS_GetOpaque(track_obj, st->media_track_class);
    if (!ms || !tr) return false;
    for (size_t i = 0; i < ms->track_count; ++i) {
        JsMediaStreamTrack *ex = (JsMediaStreamTrack *)JS_GetOpaque(ms->tracks[i], st->media_track_class);
        if (ex && strcmp(ex->id, tr->id) == 0) return true;
    }
    if (ms->track_count >= MEDIA_STREAM_MAX_TRACKS) return false;
    ms->tracks[ms->track_count++] = JS_DupValue(s->context, track_obj);
    if (!ms->uri[0] && tr->uri[0]) copy_cstr_trunc(ms->uri, sizeof(ms->uri), tr->uri);
    return true;
}

JSValue script_media_create_stream(AsterScript *s, const char *stream_id, const char *uri,
                                   bool has_video, bool has_audio)
{
    JSContext *ctx = s->context;
    MediaApisState *st = get_state(s);
    if (!st) return JS_ThrowTypeError(ctx, "Media APIs unavailable");
    JSValue obj = JS_NewObjectClass(ctx, st->media_stream_class);
    if (JS_IsException(obj)) return obj;
    JsMediaStream *ms = (JsMediaStream *)aster_allocate(s->owner, sizeof(*ms));
    if (!ms) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    memset(ms, 0, sizeof(*ms));
    ms->script = s;
    ms->onaddtrack = JS_NULL;
    ms->onremovetrack = JS_NULL;
    if (stream_id && *stream_id) {
        copy_cstr_trunc(ms->id, sizeof(ms->id), stream_id);
    } else {
        snprintf(ms->id, sizeof(ms->id), "aster-stream-%llu", (unsigned long long)(++st->next_id));
    }
    if (uri && *uri) {
        copy_cstr_trunc(ms->uri, sizeof(ms->uri), uri);
    } else if (stream_id && *stream_id) {
        snprintf(ms->uri, sizeof(ms->uri), "aster-stream://%s", ms->id);
    }
    JS_SetOpaque(obj, ms);

    uint32_t w = 0u, h = 0u;
    const char *label = NULL;
    if (stream_id && *stream_id) {
        AsterMediaLiveStreamInfo info;
        if (aster_media_live_stream_find(s->owner, stream_id, &info)) {
            w = info.width;
            h = info.height;
            label = info.label;
        }
    }
    if (has_video) {
        JSValue vt = script_media_create_track(s, NULL, stream_id, "video",
                                               label ? label : "Aster Video",
                                               ms->uri[0] ? ms->uri : "camera://0", w, h);
        if (!JS_IsException(vt)) {
            (void)script_media_stream_add_track_js(s, obj, vt);
            JS_FreeValue(ctx, vt);
        }
    }
    if (has_audio) {
        JSValue at = script_media_create_track(s, NULL, stream_id, "audio",
                                               label ? label : "Aster Audio",
                                               ms->uri[0] ? ms->uri : "mic://0", 0u, 0u);
        if (!JS_IsException(at)) {
            (void)script_media_stream_add_track_js(s, obj, at);
            JS_FreeValue(ctx, at);
        }
    }
    return obj;
}

static JSValue media_stream_get_tracks_filtered(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mode)
{
    (void)argc; (void)argv;
    JsMediaStream *ms = get_stream_opaque(ctx, self);
    JSValue arr = JS_NewArray(ctx);
    if (!ms || JS_IsException(arr)) return arr;
    uint32_t idx = 0u;
    for (size_t i = 0; i < ms->track_count; ++i) {
        JsMediaStreamTrack *tr = get_track_opaque(ctx, ms->tracks[i]);
        if (!tr) continue;
        if (mode == 1 && strcmp(tr->kind, "video") != 0) continue;
        if (mode == 2 && strcmp(tr->kind, "audio") != 0) continue;
        (void)JS_SetPropertyUint32(ctx, arr, idx++, JS_DupValue(ctx, ms->tracks[i]));
    }
    return arr;
}

static JSValue media_stream_get_track_by_id(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    JsMediaStream *ms = get_stream_opaque(ctx, self);
    if (!ms) return JS_ThrowTypeError(ctx, "MediaStream required");
    if (argc < 1) return JS_NULL;
    const char *tid = JS_ToCString(ctx, argv[0]);
    if (!tid) return JS_EXCEPTION;
    JSValue found = JS_NULL;
    for (size_t i = 0; i < ms->track_count; ++i) {
        JsMediaStreamTrack *tr = get_track_opaque(ctx, ms->tracks[i]);
        if (tr && strcmp(tr->id, tid) == 0) {
            found = JS_DupValue(ctx, ms->tracks[i]);
            break;
        }
    }
    JS_FreeCString(ctx, tid);
    return found;
}

static JSValue media_stream_add_track(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    if (!get_stream_opaque(ctx, self)) return JS_ThrowTypeError(ctx, "MediaStream required");
    if (argc < 1 || !get_track_opaque(ctx, argv[0])) return JS_ThrowTypeError(ctx, "MediaStreamTrack required");
    (void)script_media_stream_add_track_js(s, self, argv[0]);
    return JS_UNDEFINED;
}

static JSValue media_stream_remove_track(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    JsMediaStream *ms = get_stream_opaque(ctx, self);
    if (!ms) return JS_ThrowTypeError(ctx, "MediaStream required");
    if (argc < 1) return JS_UNDEFINED;
    JsMediaStreamTrack *target = get_track_opaque(ctx, argv[0]);
    if (!target) return JS_UNDEFINED;
    for (size_t i = 0; i < ms->track_count; ++i) {
        JsMediaStreamTrack *tr = get_track_opaque(ctx, ms->tracks[i]);
        if (tr == target) {
            JS_FreeValue(ctx, ms->tracks[i]);
            for (size_t j = i + 1u; j < ms->track_count; ++j) ms->tracks[j - 1u] = ms->tracks[j];
            --ms->track_count;
            break;
        }
    }
    return JS_UNDEFINED;
}

static JSValue media_stream_clone(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    JsMediaStream *ms = get_stream_opaque(ctx, self);
    if (!ms) return JS_ThrowTypeError(ctx, "MediaStream required");
    JSValue copy = script_media_create_stream(ms->script, NULL, ms->uri[0] ? ms->uri : NULL, false, false);
    if (JS_IsException(copy)) return copy;
    for (size_t i = 0; i < ms->track_count; ++i) {
        JSValue ct = media_track_clone(ctx, ms->tracks[i], 0, NULL);
        if (!JS_IsException(ct)) {
            (void)script_media_stream_add_track_js(ms->script, copy, ct);
            JS_FreeValue(ctx, ct);
        }
    }
    return copy;
}

static JSValue media_stream_prop_get(JSContext *ctx, JSValueConst self, int id)
{
    JsMediaStream *ms = get_stream_opaque(ctx, self);
    if (!ms) return JS_ThrowTypeError(ctx, "MediaStream required");
    if (id == 0) return JS_NewString(ctx, ms->id);
    if (id == 1) {
        for (size_t i = 0; i < ms->track_count; ++i) {
            JsMediaStreamTrack *tr = get_track_opaque(ctx, ms->tracks[i]);
            if (tr && !tr->ended) return JS_TRUE;
        }
        return JS_FALSE;
    }
    if (id == 2) return JS_DupValue(ctx, ms->onaddtrack);
    return JS_DupValue(ctx, ms->onremovetrack);
}

static JSValue media_stream_prop_set(JSContext *ctx, JSValueConst self, JSValueConst val, int id)
{
    JsMediaStream *ms = get_stream_opaque(ctx, self);
    if (!ms) return JS_ThrowTypeError(ctx, "MediaStream required");
    if (id == 2) {
        JS_FreeValue(ctx, ms->onaddtrack);
        ms->onaddtrack = JS_IsFunction(ctx, val) ? JS_DupValue(ctx, val) : JS_NULL;
    } else if (id == 3) {
        JS_FreeValue(ctx, ms->onremovetrack);
        ms->onremovetrack = JS_IsFunction(ctx, val) ? JS_DupValue(ctx, val) : JS_NULL;
    }
    return JS_UNDEFINED;
}

static JSValue media_stream_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    (void)new_target;
    AsterScript *s = script_context(ctx);
    JSValue stream = script_media_create_stream(s, NULL, NULL, false, false);
    if (JS_IsException(stream) || argc < 1 || JS_IsUndefined(argv[0]) || JS_IsNull(argv[0])) return stream;

    JsMediaStream *src_ms = get_stream_opaque(ctx, argv[0]);
    if (src_ms) {
        for (size_t i = 0; i < src_ms->track_count; ++i) {
            (void)script_media_stream_add_track_js(s, stream, src_ms->tracks[i]);
        }
        return stream;
    }
    if (JS_IsArray(ctx, argv[0])) {
        JSValue len_v = JS_GetPropertyStr(ctx, argv[0], "length");
        uint32_t len = 0u;
        (void)JS_ToUint32(ctx, &len, len_v);
        JS_FreeValue(ctx, len_v);
        for (uint32_t i = 0; i < len && i < MEDIA_STREAM_MAX_TRACKS; ++i) {
            JSValue item = JS_GetPropertyUint32(ctx, argv[0], i);
            if (get_track_opaque(ctx, item)) (void)script_media_stream_add_track_js(s, stream, item);
            JS_FreeValue(ctx, item);
        }
    }
    return stream;
}

/* MediaStream.fromId(streamId): binds an EMB / native external live stream to a standard MediaStream. */
static JSValue media_stream_from_id(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    if (argc < 1) return JS_ThrowTypeError(ctx, "streamId required");
    const char *sid = JS_ToCString(ctx, argv[0]);
    if (!sid) return JS_EXCEPTION;
    if (!*sid) {
        JS_FreeCString(ctx, sid);
        return JS_ThrowTypeError(ctx, "Non-empty streamId required");
    }
    AsterMediaLiveStreamInfo info;
    bool found = aster_media_live_stream_find(s->owner, sid, &info);
    bool has_v = found ? ((info.flags & ASTER_LIVE_STREAM_VIDEO) != 0u) : true;
    bool has_a = found ? ((info.flags & ASTER_LIVE_STREAM_AUDIO) != 0u) : true;
    char uri[96];
    snprintf(uri, sizeof(uri), "aster-stream://%s", sid);
    JSValue ms = script_media_create_stream(s, sid, uri, has_v, has_a);
    JS_FreeCString(ctx, sid);
    return ms;
}

static JSValue media_track_illegal_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    (void)new_target; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static JSValue enumerate_devices(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    JSValue funcs[2], prom = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(prom)) return prom;

    JSValue arr = JS_NewArray(ctx);
    uint32_t idx = 0u;
    const AsterMediaCamera *cam = aster_media_get_camera(s->owner);
    if (cam && cam->list_devices) {
        AsterMediaCameraInfo devs[8];
        size_t n = cam->list_devices(cam->context, devs, 8u);
        for (size_t i = 0; i < n; ++i) {
            JSValue d = JS_NewObject(ctx);
            (void)JS_SetPropertyStr(ctx, d, "deviceId", JS_NewString(ctx, devs[i].device_id ? devs[i].device_id : "0"));
            (void)JS_SetPropertyStr(ctx, d, "kind", JS_NewString(ctx, "videoinput"));
            (void)JS_SetPropertyStr(ctx, d, "label", JS_NewString(ctx, devs[i].label ? devs[i].label : "Camera"));
            (void)JS_SetPropertyStr(ctx, d, "groupId", JS_NewString(ctx, "aster-video"));
            (void)JS_SetPropertyUint32(ctx, arr, idx++, d);
        }
    } else if (cam) {
        JSValue d = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, d, "deviceId", JS_NewString(ctx, "0"));
        (void)JS_SetPropertyStr(ctx, d, "kind", JS_NewString(ctx, "videoinput"));
        (void)JS_SetPropertyStr(ctx, d, "label", JS_NewString(ctx, cam->name ? cam->name : "Camera"));
        (void)JS_SetPropertyStr(ctx, d, "groupId", JS_NewString(ctx, "aster-video"));
        (void)JS_SetPropertyUint32(ctx, arr, idx++, d);
    }
    const AsterMediaAudioIn *ain = aster_media_get_audio_in(s->owner);
    if (ain) {
        JSValue d = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, d, "deviceId", JS_NewString(ctx, "default"));
        (void)JS_SetPropertyStr(ctx, d, "kind", JS_NewString(ctx, "audioinput"));
        (void)JS_SetPropertyStr(ctx, d, "label", JS_NewString(ctx, ain->name ? ain->name : "Microphone"));
        (void)JS_SetPropertyStr(ctx, d, "groupId", JS_NewString(ctx, "aster-audio-in"));
        (void)JS_SetPropertyUint32(ctx, arr, idx++, d);
    }
    const AsterMediaAudioOut *ao = aster_media_get_audio_out(s->owner);
    if (ao) {
        JSValue d = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, d, "deviceId", JS_NewString(ctx, "default"));
        (void)JS_SetPropertyStr(ctx, d, "kind", JS_NewString(ctx, "audiooutput"));
        (void)JS_SetPropertyStr(ctx, d, "label", JS_NewString(ctx, ao->name ? ao->name : "Speaker"));
        (void)JS_SetPropertyStr(ctx, d, "groupId", JS_NewString(ctx, "aster-audio-out"));
        (void)JS_SetPropertyUint32(ctx, arr, idx++, d);
    }
    size_t lsc = aster_media_live_stream_count(s->owner);
    for (size_t i = 0; i < lsc; ++i) {
        AsterMediaLiveStreamInfo info;
        if (aster_media_live_stream_info(s->owner, i, &info) != ASTER_OK) break;
        if (!(info.flags & ASTER_LIVE_STREAM_LOCAL)) continue;
        if (info.flags & ASTER_LIVE_STREAM_VIDEO) {
            JSValue d = JS_NewObject(ctx);
            (void)JS_SetPropertyStr(ctx, d, "deviceId", JS_NewString(ctx, info.stream_id));
            (void)JS_SetPropertyStr(ctx, d, "kind", JS_NewString(ctx, "videoinput"));
            (void)JS_SetPropertyStr(ctx, d, "label", JS_NewString(ctx, info.label));
            (void)JS_SetPropertyStr(ctx, d, "groupId", JS_NewString(ctx, "aster-live-local"));
            (void)JS_SetPropertyUint32(ctx, arr, idx++, d);
        }
        if (info.flags & ASTER_LIVE_STREAM_AUDIO) {
            JSValue d = JS_NewObject(ctx);
            (void)JS_SetPropertyStr(ctx, d, "deviceId", JS_NewString(ctx, info.stream_id));
            (void)JS_SetPropertyStr(ctx, d, "kind", JS_NewString(ctx, "audioinput"));
            (void)JS_SetPropertyStr(ctx, d, "label", JS_NewString(ctx, info.label));
            (void)JS_SetPropertyStr(ctx, d, "groupId", JS_NewString(ctx, "aster-live-local"));
            (void)JS_SetPropertyUint32(ctx, arr, idx++, d);
        }
    }
    JSValue r = JS_Call(ctx, funcs[0], JS_UNDEFINED, 1, &arr);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, arr);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return prom;
}

static JSValue get_supported_constraints(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    static const char *const keys[] = {
        "width", "height", "frameRate", "facingMode", "deviceId",
        "echoCancellation", "noiseSuppression", "autoGainControl",
        "sampleRate", "channelCount"
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        (void)JS_SetPropertyStr(ctx, o, keys[i], JS_TRUE);
    }
    return o;
}

static bool find_local_live_stream(Aster *owner, bool want_video, bool want_audio, char *out_id, size_t cap)
{
    size_t n = aster_media_live_stream_count(owner);
    for (size_t i = 0; i < n; ++i) {
        AsterMediaLiveStreamInfo info;
        if (aster_media_live_stream_info(owner, i, &info) != ASTER_OK) break;
        if (!(info.flags & ASTER_LIVE_STREAM_LOCAL)) continue;
        if (want_video && !(info.flags & ASTER_LIVE_STREAM_VIDEO)) continue;
        if (want_audio && !(info.flags & ASTER_LIVE_STREAM_AUDIO)) continue;
        copy_cstr_trunc(out_id, cap, info.stream_id);
        return true;
    }
    return false;
}

static JSValue get_user_media(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    JSValue funcs[2], prom = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(prom)) return prom;

    bool want_video = false, want_audio = false;
    char req_dev[64] = {0};
    if (argc > 0 && JS_IsObject(argv[0])) {
        JSValue vv = JS_GetPropertyStr(ctx, argv[0], "video");
        JSValue av = JS_GetPropertyStr(ctx, argv[0], "audio");
        want_video = JS_IsObject(vv) ? true : (JS_ToBool(ctx, vv) != 0);
        want_audio = JS_IsObject(av) ? true : (JS_ToBool(ctx, av) != 0);
        if (JS_IsObject(vv)) {
            JSValue dv = JS_GetPropertyStr(ctx, vv, "deviceId");
            if (JS_IsString(dv)) {
                const char *ds = JS_ToCString(ctx, dv);
                if (ds) { copy_cstr_trunc(req_dev, sizeof(req_dev), ds); JS_FreeCString(ctx, ds); }
            }
            JS_FreeValue(ctx, dv);
        }
        JS_FreeValue(ctx, vv); JS_FreeValue(ctx, av);
    }

    char local_sid[64] = {0};
    bool has_local_live = false;
    if (req_dev[0] && aster_media_live_stream_find(s->owner, req_dev, NULL)) {
        copy_cstr_trunc(local_sid, sizeof(local_sid), req_dev);
        has_local_live = true;
    } else {
        has_local_live = find_local_live_stream(s->owner, want_video, want_audio, local_sid, sizeof(local_sid));
    }

    const AsterMediaCamera *cam = aster_media_get_camera(s->owner);
    const AsterMediaAudioIn *ain = aster_media_get_audio_in(s->owner);
    bool ok_v = !want_video || (cam != NULL) || has_local_live;
    bool ok_a = !want_audio || (ain != NULL) || has_local_live;
    if ((!want_video && !want_audio) || !ok_v || !ok_a) {
        script_dom_error(ctx, "NotFoundError", "Requested capture device unavailable");
        JSValue err = JS_GetException(ctx);
        JSValue r = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err);
        JS_FreeValue(ctx, r); JS_FreeValue(ctx, err);
    } else {
        char uri[96];
        const char *sid_for_tracks = NULL;
        if (has_local_live) {
            snprintf(uri, sizeof(uri), "aster-stream://%s", local_sid);
            sid_for_tracks = local_sid;
        } else {
            snprintf(uri, sizeof(uri), "%s", want_video ? "camera://0" : "mic://0");
        }
        JSValue stream = script_media_create_stream(s, sid_for_tracks, uri, want_video, want_audio);
        if (!JS_IsException(stream)) {
            JSValue r = JS_Call(ctx, funcs[0], JS_UNDEFINED, 1, &stream);
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, stream);
        }
    }
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return prom;
}

const char *script_media_stream_uri(AsterScript *s, JSValueConst val, bool *out_is_video)
{
    MediaApisState *st = get_state(s);
    if (!st) return NULL;
    JsMediaStream *ms = (JsMediaStream *)JS_GetOpaque(val, st->media_stream_class);
    if (!ms) return NULL;
    bool has_v = false;
    const char *uri = ms->uri[0] ? ms->uri : NULL;
    for (size_t i = 0; i < ms->track_count; ++i) {
        JsMediaStreamTrack *tr = (JsMediaStreamTrack *)JS_GetOpaque(ms->tracks[i], st->media_track_class);
        if (!tr) continue;
        if (strcmp(tr->kind, "video") == 0) {
            has_v = true;
            if (tr->uri[0]) uri = tr->uri;
        } else if (!uri && tr->uri[0]) {
            uri = tr->uri;
        }
    }
    if (out_is_video) *out_is_video = has_v;
    return uri;
}

/* =========================================================================
 * Init / Teardown
 * ========================================================================= */

int script_media_apis_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JSRuntime *rt = s->runtime;
    MediaApisState *st = (MediaApisState *)aster_allocate(s->owner, sizeof(*st));
    if (!st) return -1;
    memset(st, 0, sizeof(*st));
    st->script = s;
    s->media_binding = st;

    st->listener_id = aster_media_add_listener(s->owner, on_media_apis_event, st);

    static JSClassID s_audio_ctx_class, s_audio_buf_class, s_buf_src_class, s_gain_node_class, s_analyser_class;
    static JSClassID s_media_stream_class, s_media_track_class, s_utterance_class, s_speech_rec_class;
    st->audio_ctx_class    = JS_NewClassID(&s_audio_ctx_class);
    st->audio_buf_class    = JS_NewClassID(&s_audio_buf_class);
    st->buf_src_class      = JS_NewClassID(&s_buf_src_class);
    st->gain_node_class    = JS_NewClassID(&s_gain_node_class);
    st->analyser_class     = JS_NewClassID(&s_analyser_class);
    st->media_stream_class = JS_NewClassID(&s_media_stream_class);
    st->media_track_class  = JS_NewClassID(&s_media_track_class);
    st->utterance_class    = JS_NewClassID(&s_utterance_class);
    st->speech_rec_class   = JS_NewClassID(&s_speech_rec_class);

    JSClassDef ac_def = { .class_name = "AudioContext", .finalizer = audio_ctx_finalizer };
    JSClassDef ab_def = { .class_name = "AudioBuffer", .finalizer = audio_buf_finalizer };
    JSClassDef bs_def = { .class_name = "AudioBufferSourceNode", .finalizer = buf_src_finalizer, .gc_mark = buf_src_mark };
    JSClassDef gn_def = { .class_name = "GainNode", .finalizer = gain_node_finalizer };
    JSClassDef an_def = { .class_name = "AnalyserNode", .finalizer = analyser_finalizer };
    JSClassDef ms_def = { .class_name = "MediaStream", .finalizer = media_stream_finalizer, .gc_mark = media_stream_mark };
    JSClassDef mt_def = { .class_name = "MediaStreamTrack", .finalizer = media_track_finalizer, .gc_mark = media_track_mark };
    JSClassDef ut_def = { .class_name = "SpeechSynthesisUtterance" };
    JSClassDef sr_def = { .class_name = "SpeechRecognition", .finalizer = speech_rec_finalizer };

    if (script_ensure_class(rt, st->audio_ctx_class, &ac_def) < 0 ||
        script_ensure_class(rt, st->audio_buf_class, &ab_def) < 0 ||
        script_ensure_class(rt, st->buf_src_class, &bs_def) < 0 ||
        script_ensure_class(rt, st->gain_node_class, &gn_def) < 0 ||
        script_ensure_class(rt, st->analyser_class, &an_def) < 0 ||
        script_ensure_class(rt, st->media_stream_class, &ms_def) < 0 ||
        script_ensure_class(rt, st->media_track_class, &mt_def) < 0 ||
        script_ensure_class(rt, st->utterance_class, &ut_def) < 0 ||
        script_ensure_class(rt, st->speech_rec_class, &sr_def) < 0)
        return -1;

    /* AudioBuffer prototype */
    static const JSCFunctionListEntry ab_props[] = {
        JS_CFUNC_DEF("getChannelData", 1, audio_buf_get_channel_data),
        JS_CGETSET_MAGIC_DEF("sampleRate", audio_buf_prop, NULL, 0),
        JS_CGETSET_MAGIC_DEF("length", audio_buf_prop, NULL, 1),
        JS_CGETSET_MAGIC_DEF("numberOfChannels", audio_buf_prop, NULL, 2),
        JS_CGETSET_MAGIC_DEF("duration", audio_buf_prop, NULL, 3),
    };
    JSValue ab_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, ab_proto, ab_props, sizeof(ab_props) / sizeof(*ab_props));
    JS_SetClassProto(ctx, st->audio_buf_class, ab_proto);

    /* GainNode prototype */
    static const JSCFunctionListEntry gn_props[] = {
        JS_CFUNC_DEF("connect", 1, gain_connect),
        JS_CFUNC_DEF("disconnect", 0, audio_node_disconnect),
    };
    JSValue gn_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, gn_proto, gn_props, sizeof(gn_props) / sizeof(*gn_props));
    JS_SetClassProto(ctx, st->gain_node_class, gn_proto);

    /* AnalyserNode prototype */
    static const JSCFunctionListEntry an_props[] = {
        JS_CFUNC_DEF("connect", 1, gain_connect),
        JS_CFUNC_DEF("disconnect", 0, audio_node_disconnect),
        JS_CFUNC_MAGIC_DEF("getByteTimeDomainData", 1, analyser_fill_data, 0),
        JS_CFUNC_MAGIC_DEF("getByteFrequencyData", 1, analyser_fill_data, 1),
        JS_CFUNC_MAGIC_DEF("getFloatTimeDomainData", 1, analyser_fill_data, 2),
        JS_CFUNC_MAGIC_DEF("getFloatFrequencyData", 1, analyser_fill_data, 3),
        JS_CGETSET_MAGIC_DEF("fftSize", analyser_get, analyser_set, 0),
        JS_CGETSET_MAGIC_DEF("frequencyBinCount", analyser_get, NULL, 1),
        JS_CGETSET_MAGIC_DEF("smoothingTimeConstant", analyser_get, analyser_set, 2),
        JS_CGETSET_MAGIC_DEF("minDecibels", analyser_get, analyser_set, 3),
        JS_CGETSET_MAGIC_DEF("maxDecibels", analyser_get, analyser_set, 4),
    };
    JSValue an_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, an_proto, an_props, sizeof(an_props) / sizeof(*an_props));
    JS_SetClassProto(ctx, st->analyser_class, an_proto);

    /* AudioBufferSourceNode prototype */
    static const JSCFunctionListEntry bs_props[] = {
        JS_CFUNC_DEF("connect", 1, buf_src_connect),
        JS_CFUNC_DEF("disconnect", 0, audio_node_disconnect),
        JS_CFUNC_DEF("start", 0, buf_src_start),
        JS_CFUNC_DEF("stop", 0, buf_src_stop),
        JS_CGETSET_MAGIC_DEF("buffer", buf_src_get, buf_src_set, 0),
        JS_CGETSET_MAGIC_DEF("loop", buf_src_get, buf_src_set, 1),
        JS_CGETSET_MAGIC_DEF("onended", buf_src_get, buf_src_set, 2),
    };
    JSValue bs_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, bs_proto, bs_props, sizeof(bs_props) / sizeof(*bs_props));
    JS_SetClassProto(ctx, st->buf_src_class, bs_proto);

    /* AudioContext prototype + global constructors */
    static const JSCFunctionListEntry ac_props[] = {
        JS_CFUNC_DEF("createBuffer", 3, audio_ctx_create_buffer),
        JS_CFUNC_DEF("decodeAudioData", 1, audio_ctx_decode),
        JS_CFUNC_DEF("createGain", 0, audio_ctx_create_gain),
        JS_CFUNC_DEF("createAnalyser", 0, audio_ctx_create_analyser),
        JS_CFUNC_DEF("createMediaStreamSource", 1, audio_ctx_create_media_stream_source),
        JS_CFUNC_DEF("createBufferSource", 0, audio_ctx_create_source),
        JS_CFUNC_MAGIC_DEF("resume", 0, audio_ctx_state_op, 0),
        JS_CFUNC_MAGIC_DEF("suspend", 0, audio_ctx_state_op, 1),
        JS_CFUNC_MAGIC_DEF("close", 0, audio_ctx_state_op, 2),
        JS_CGETSET_MAGIC_DEF("sampleRate", audio_ctx_prop, NULL, 0),
        JS_CGETSET_MAGIC_DEF("state", audio_ctx_prop, NULL, 1),
    };
    JSValue ac_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, ac_proto, ac_props, sizeof(ac_props) / sizeof(*ac_props));
    JS_SetClassProto(ctx, st->audio_ctx_class, JS_DupValue(ctx, ac_proto));
    JSValue ac_ctor = JS_NewCFunction2(ctx, audio_ctx_ctor, "AudioContext", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, ac_ctor, ac_proto);

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue et_ctor = JS_GetPropertyStr(ctx, global, "EventTarget");
    JSValue et_proto = JS_IsFunction(ctx, et_ctor) ? JS_GetPropertyStr(ctx, et_ctor, "prototype") : JS_UNDEFINED;
    JS_FreeValue(ctx, et_ctor);

    /* MediaStreamTrack prototype + constructor (inherits EventTarget) */
    static const JSCFunctionListEntry mt_props[] = {
        JS_CFUNC_DEF("stop", 0, media_track_stop),
        JS_CFUNC_DEF("clone", 0, media_track_clone),
        JS_CFUNC_DEF("getSettings", 0, media_track_get_settings),
        JS_CFUNC_DEF("getCapabilities", 0, media_track_get_capabilities),
        JS_CFUNC_DEF("getConstraints", 0, media_track_get_constraints),
        JS_CFUNC_DEF("applyConstraints", 1, media_track_apply_constraints),
        JS_CGETSET_MAGIC_DEF("id", media_track_get, NULL, 0),
        JS_CGETSET_MAGIC_DEF("kind", media_track_get, NULL, 1),
        JS_CGETSET_MAGIC_DEF("label", media_track_get, NULL, 2),
        JS_CGETSET_MAGIC_DEF("enabled", media_track_get, media_track_set, 3),
        JS_CGETSET_MAGIC_DEF("muted", media_track_get, NULL, 4),
        JS_CGETSET_MAGIC_DEF("readyState", media_track_get, NULL, 5),
        JS_CGETSET_MAGIC_DEF("contentHint", media_track_get, media_track_set, 6),
        JS_CGETSET_MAGIC_DEF("onended", media_track_get, media_track_set, 7),
        JS_CGETSET_MAGIC_DEF("onmute", media_track_get, media_track_set, 8),
        JS_CGETSET_MAGIC_DEF("onunmute", media_track_get, media_track_set, 9),
    };
    JSValue mt_proto = JS_NewObject(ctx);
    if (JS_IsObject(et_proto)) (void)JS_SetPrototype(ctx, mt_proto, et_proto);
    JS_SetPropertyFunctionList(ctx, mt_proto, mt_props, sizeof(mt_props) / sizeof(*mt_props));
    JS_SetClassProto(ctx, st->media_track_class, JS_DupValue(ctx, mt_proto));
    JSValue mt_ctor = JS_NewCFunction2(ctx, media_track_illegal_ctor, "MediaStreamTrack", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, mt_ctor, mt_proto);

    /* MediaStream prototype + constructor + static fromId (inherits EventTarget) */
    static const JSCFunctionListEntry ms_props[] = {
        JS_CFUNC_MAGIC_DEF("getTracks", 0, media_stream_get_tracks_filtered, 0),
        JS_CFUNC_MAGIC_DEF("getVideoTracks", 0, media_stream_get_tracks_filtered, 1),
        JS_CFUNC_MAGIC_DEF("getAudioTracks", 0, media_stream_get_tracks_filtered, 2),
        JS_CFUNC_DEF("getTrackById", 1, media_stream_get_track_by_id),
        JS_CFUNC_DEF("addTrack", 1, media_stream_add_track),
        JS_CFUNC_DEF("removeTrack", 1, media_stream_remove_track),
        JS_CFUNC_DEF("clone", 0, media_stream_clone),
        JS_CGETSET_MAGIC_DEF("id", media_stream_prop_get, NULL, 0),
        JS_CGETSET_MAGIC_DEF("active", media_stream_prop_get, NULL, 1),
        JS_CGETSET_MAGIC_DEF("onaddtrack", media_stream_prop_get, media_stream_prop_set, 2),
        JS_CGETSET_MAGIC_DEF("onremovetrack", media_stream_prop_get, media_stream_prop_set, 3),
    };
    JSValue ms_proto = JS_NewObject(ctx);
    if (JS_IsObject(et_proto)) (void)JS_SetPrototype(ctx, ms_proto, et_proto);
    JS_SetPropertyFunctionList(ctx, ms_proto, ms_props, sizeof(ms_props) / sizeof(*ms_props));
    JS_SetClassProto(ctx, st->media_stream_class, JS_DupValue(ctx, ms_proto));
    JSValue ms_ctor = JS_NewCFunction2(ctx, media_stream_ctor, "MediaStream", 0, JS_CFUNC_constructor, 0);
    (void)JS_SetPropertyStr(ctx, ms_ctor, "fromId", JS_NewCFunction(ctx, media_stream_from_id, "fromId", 1));
    JS_SetConstructor(ctx, ms_ctor, ms_proto);

    /* SpeechSynthesis + SpeechSynthesisUtterance + SpeechRecognition */
    JSValue ut_proto = JS_NewObject(ctx);
    JS_SetClassProto(ctx, st->utterance_class, JS_DupValue(ctx, ut_proto));
    JSValue ut_ctor = JS_NewCFunction2(ctx, utterance_ctor, "SpeechSynthesisUtterance", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, ut_ctor, ut_proto);

    static const JSCFunctionListEntry sr_props[] = {
        JS_CFUNC_MAGIC_DEF("start", 0, speech_rec_op, 0),
        JS_CFUNC_MAGIC_DEF("stop", 0, speech_rec_op, 1),
        JS_CFUNC_MAGIC_DEF("abort", 0, speech_rec_op, 2),
    };
    JSValue sr_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, sr_proto, sr_props, sizeof(sr_props) / sizeof(*sr_props));
    JS_SetClassProto(ctx, st->speech_rec_class, JS_DupValue(ctx, sr_proto));
    JSValue sr_ctor = JS_NewCFunction2(ctx, speech_rec_ctor, "SpeechRecognition", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, sr_ctor, sr_proto);

    static const JSCFunctionListEntry synth_props[] = {
        JS_CFUNC_DEF("getVoices", 0, speech_get_voices),
        JS_CFUNC_DEF("speak", 1, speech_speak),
        JS_CFUNC_MAGIC_DEF("cancel", 0, speech_ctrl, 0),
        JS_CFUNC_MAGIC_DEF("pause", 0, speech_ctrl, 1),
        JS_CFUNC_MAGIC_DEF("resume", 0, speech_ctrl, 2),
        JS_CGETSET_MAGIC_DEF("speaking", speech_prop, NULL, 0),
        JS_CGETSET_MAGIC_DEF("pending", speech_prop, NULL, 1),
        JS_CGETSET_MAGIC_DEF("paused", speech_prop, NULL, 2),
    };
    JSValue synth = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, synth, synth_props, sizeof(synth_props) / sizeof(*synth_props));

    (void)JS_DefinePropertyValueStr(ctx, global, "AudioContext", JS_DupValue(ctx, ac_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "webkitAudioContext", ac_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "MediaStream", ms_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "MediaStreamTrack", mt_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "SpeechSynthesisUtterance", ut_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "SpeechRecognition", JS_DupValue(ctx, sr_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "webkitSpeechRecognition", sr_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "speechSynthesis", synth, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    /* Attach navigator.mediaDevices (inherits EventTarget) */
    JSValue nav = JS_GetPropertyStr(ctx, global, "navigator");
    if (JS_IsObject(nav)) {
        JSValue md = JS_NewObject(ctx);
        if (JS_IsObject(et_proto)) (void)JS_SetPrototype(ctx, md, et_proto);
        (void)JS_SetPropertyStr(ctx, md, "getUserMedia", JS_NewCFunction(ctx, get_user_media, "getUserMedia", 1));
        (void)JS_SetPropertyStr(ctx, md, "enumerateDevices", JS_NewCFunction(ctx, enumerate_devices, "enumerateDevices", 0));
        (void)JS_SetPropertyStr(ctx, md, "getSupportedConstraints", JS_NewCFunction(ctx, get_supported_constraints, "getSupportedConstraints", 0));
        (void)JS_SetPropertyStr(ctx, nav, "mediaDevices", md);
    }
    JS_FreeValue(ctx, nav);
    JS_FreeValue(ctx, et_proto);
    JS_FreeValue(ctx, mt_proto);
    JS_FreeValue(ctx, ms_proto);
    JS_FreeValue(ctx, ac_proto);
    JS_FreeValue(ctx, ut_proto);
    JS_FreeValue(ctx, sr_proto);
    JS_FreeValue(ctx, global);
    return 0;
}

void script_media_apis_destroy(AsterScript *s)
{
    MediaApisState *st = get_state(s);
    if (!st) return;
    if (st->listener_id) aster_media_remove_listener(s->owner, st->listener_id);
    JSRuntime *rt = s->runtime;
    for (uint32_t i = 0; i < MAX_ACTIVE_VOICES; ++i) {
        if (st->voices[i].active) {
            JS_FreeValueRT(rt, st->voices[i].source_obj);
            st->voices[i].active = false;
        }
    }
    for (uint32_t i = 0; i < MAX_ACTIVE_UTTERANCES; ++i) {
        if (st->utterances[i].active) {
            JS_FreeValueRT(rt, st->utterances[i].utt_obj);
            st->utterances[i].active = false;
        }
    }
    for (uint32_t i = 0; i < MAX_ACTIVE_ASR; ++i) {
        if (st->asrs[i].active) {
            JS_FreeValueRT(rt, st->asrs[i].asr_obj);
            st->asrs[i].active = false;
        }
    }
    s->media_binding = NULL;
    aster_free(s->owner, st);
}
