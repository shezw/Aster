/*
 * Aster | A S T E R
 * Web Media JS APIs: Practical Game Web Audio Subset, Web Speech API & MediaStream | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "script_internal.h"
#include "media_internal.h"
#include <math.h>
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
    JSClassID            audio_ctx_class;
    JSClassID            audio_buf_class;
    JSClassID            buf_src_class;
    JSClassID            gain_node_class;
    JSClassID            media_stream_class;
    JSClassID            utterance_class;
    JSClassID            speech_rec_class;
    bool                 speech_paused;
    ActiveVoiceEntry     voices[MAX_ACTIVE_VOICES];
    ActiveUtteranceEntry utterances[MAX_ACTIVE_UTTERANCES];
    ActiveAsrEntry       asrs[MAX_ACTIVE_ASR];
} MediaApisState;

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

typedef struct {
    AsterScript *script;
    char         uri[64];
    bool         has_video;
    bool         has_audio;
    bool         stopped;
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
 * C. Local Capture MediaStream (navigator.mediaDevices.getUserMedia)
 * ========================================================================= */

static void media_stream_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    JsMediaStream *ms = (JsMediaStream *)JS_GetOpaque(val, JS_GetClassID(val));
    if (ms) aster_free(ms->script->owner, ms);
}

static JSValue track_stop(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    (void)JS_SetPropertyStr(ctx, self, "readyState", JS_NewString(ctx, "ended"));
    return JS_UNDEFINED;
}

static JSValue media_stream_get_tracks(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JsMediaStream *ms = st ? (JsMediaStream *)JS_GetOpaque(self, st->media_stream_class) : NULL;
    JSValue arr = JS_NewArray(ctx);
    if (!ms || JS_IsException(arr)) return arr;
    uint32_t idx = 0;
    if (ms->has_video) {
        JSValue t = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, t, "kind", JS_NewString(ctx, "video"));
        (void)JS_SetPropertyStr(ctx, t, "readyState", JS_NewString(ctx, ms->stopped ? "ended" : "live"));
        (void)JS_SetPropertyStr(ctx, t, "stop", JS_NewCFunction(ctx, track_stop, "stop", 0));
        (void)JS_SetPropertyUint32(ctx, arr, idx++, t);
    }
    if (ms->has_audio) {
        JSValue t = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, t, "kind", JS_NewString(ctx, "audio"));
        (void)JS_SetPropertyStr(ctx, t, "readyState", JS_NewString(ctx, ms->stopped ? "ended" : "live"));
        (void)JS_SetPropertyStr(ctx, t, "stop", JS_NewCFunction(ctx, track_stop, "stop", 0));
        (void)JS_SetPropertyUint32(ctx, arr, idx++, t);
    }
    return arr;
}

static JSValue get_user_media(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    MediaApisState *st = get_state(s);
    JSValue funcs[2], prom = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(prom)) return prom;

    bool want_video = false, want_audio = false;
    if (argc > 0 && JS_IsObject(argv[0])) {
        JSValue vv = JS_GetPropertyStr(ctx, argv[0], "video");
        JSValue av = JS_GetPropertyStr(ctx, argv[0], "audio");
        want_video = JS_ToBool(ctx, vv) != 0;
        want_audio = JS_ToBool(ctx, av) != 0;
        JS_FreeValue(ctx, vv); JS_FreeValue(ctx, av);
    }
    const AsterMediaCamera *cam = aster_media_get_camera(s->owner);
    const AsterMediaAudioIn *ain = aster_media_get_audio_in(s->owner);
    bool ok_v = !want_video || (cam != NULL);
    bool ok_a = !want_audio || (ain != NULL);
    if ((!want_video && !want_audio) || !ok_v || !ok_a) {
        script_dom_error(ctx, "NotFoundError", "Requested capture device unavailable");
        JSValue err = JS_GetException(ctx);
        JSValue r = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err);
        JS_FreeValue(ctx, r); JS_FreeValue(ctx, err);
    } else {
        JSValue stream = JS_NewObjectClass(ctx, st->media_stream_class);
        JsMediaStream *ms = (JsMediaStream *)aster_allocate(s->owner, sizeof(*ms));
        if (!ms || JS_IsException(stream)) {
            if (ms) aster_free(s->owner, ms);
            JS_FreeValue(ctx, stream);
        } else {
            memset(ms, 0, sizeof(*ms));
            ms->script = s;
            ms->has_video = want_video;
            ms->has_audio = want_audio;
            strcpy(ms->uri, want_video ? "camera://0" : "mic://0");
            JS_SetOpaque(stream, ms);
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
    if (out_is_video) *out_is_video = ms->has_video;
    return ms->uri;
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

    static JSClassID s_audio_ctx_class, s_audio_buf_class, s_buf_src_class, s_gain_node_class;
    static JSClassID s_media_stream_class, s_utterance_class, s_speech_rec_class;
    st->audio_ctx_class    = JS_NewClassID(&s_audio_ctx_class);
    st->audio_buf_class    = JS_NewClassID(&s_audio_buf_class);
    st->buf_src_class      = JS_NewClassID(&s_buf_src_class);
    st->gain_node_class    = JS_NewClassID(&s_gain_node_class);
    st->media_stream_class = JS_NewClassID(&s_media_stream_class);
    st->utterance_class    = JS_NewClassID(&s_utterance_class);
    st->speech_rec_class   = JS_NewClassID(&s_speech_rec_class);

    JSClassDef ac_def = { .class_name = "AudioContext", .finalizer = audio_ctx_finalizer };
    JSClassDef ab_def = { .class_name = "AudioBuffer", .finalizer = audio_buf_finalizer };
    JSClassDef bs_def = { .class_name = "AudioBufferSourceNode", .finalizer = buf_src_finalizer, .gc_mark = buf_src_mark };
    JSClassDef gn_def = { .class_name = "GainNode", .finalizer = gain_node_finalizer };
    JSClassDef ms_def = { .class_name = "MediaStream", .finalizer = media_stream_finalizer };
    JSClassDef ut_def = { .class_name = "SpeechSynthesisUtterance" };
    JSClassDef sr_def = { .class_name = "SpeechRecognition", .finalizer = speech_rec_finalizer };

    if (script_ensure_class(rt, st->audio_ctx_class, &ac_def) < 0 ||
        script_ensure_class(rt, st->audio_buf_class, &ab_def) < 0 ||
        script_ensure_class(rt, st->buf_src_class, &bs_def) < 0 ||
        script_ensure_class(rt, st->gain_node_class, &gn_def) < 0 ||
        script_ensure_class(rt, st->media_stream_class, &ms_def) < 0 ||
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
    };
    JSValue gn_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, gn_proto, gn_props, sizeof(gn_props) / sizeof(*gn_props));
    JS_SetClassProto(ctx, st->gain_node_class, gn_proto);

    /* AudioBufferSourceNode prototype */
    static const JSCFunctionListEntry bs_props[] = {
        JS_CFUNC_DEF("connect", 1, buf_src_connect),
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

    /* MediaStream prototype */
    static const JSCFunctionListEntry ms_props[] = {
        JS_CFUNC_DEF("getTracks", 0, media_stream_get_tracks),
        JS_CFUNC_DEF("getVideoTracks", 0, media_stream_get_tracks),
        JS_CFUNC_DEF("getAudioTracks", 0, media_stream_get_tracks),
    };
    JSValue ms_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, ms_proto, ms_props, sizeof(ms_props) / sizeof(*ms_props));
    JS_SetClassProto(ctx, st->media_stream_class, ms_proto);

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

    JSValue global = JS_GetGlobalObject(ctx);
    (void)JS_DefinePropertyValueStr(ctx, global, "AudioContext", JS_DupValue(ctx, ac_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "webkitAudioContext", ac_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "SpeechSynthesisUtterance", ut_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "SpeechRecognition", JS_DupValue(ctx, sr_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "webkitSpeechRecognition", sr_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    (void)JS_DefinePropertyValueStr(ctx, global, "speechSynthesis", synth, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    /* Attach navigator.mediaDevices.getUserMedia */
    JSValue nav = JS_GetPropertyStr(ctx, global, "navigator");
    if (JS_IsObject(nav)) {
        JSValue md = JS_NewObject(ctx);
        (void)JS_SetPropertyStr(ctx, md, "getUserMedia", JS_NewCFunction(ctx, get_user_media, "getUserMedia", 1));
        (void)JS_SetPropertyStr(ctx, nav, "mediaDevices", md);
    }
    JS_FreeValue(ctx, nav);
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
