/*
 * Aster | A S T E R
 * QuickJS Native Bridge for WebRTC 1.0 Control Plane (ASTER_RTC_ENABLE=1) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "script_internal.h"
#include "rtc_internal.h"
#include "webrtc_bytecode.inc"
#include <stdio.h>
#include <string.h>

typedef struct ScriptRtc StateRtc;
typedef struct ScriptRtcPeer ScriptRtcPeer;
typedef struct ScriptRtcDc ScriptRtcDc;

struct ScriptRtcPeer {
    ScriptRtcPeer *next;
    StateRtc      *state;
    Aster         *owner;
    uint64_t       peer_id;
    AsterRtcPeer  *native;
    JSValue        on_event;
    bool           closed;
};

struct ScriptRtcDc {
    ScriptRtcDc         *next;
    StateRtc            *state;
    Aster               *owner;
    uint64_t             dc_id;
    AsterRtcDataChannel *native;
};

struct ScriptRtc {
    AsterScript   *script;
    uint64_t       listener_id;
    JSClassID      peer_class;
    JSClassID      dc_class;
    ScriptRtcPeer *peers;
    ScriptRtcDc   *dcs;
};

static StateRtc *get_rtc_state(AsterScript *s)
{
    return s ? (StateRtc *)s->rtc_binding : NULL;
}

static void unlink_peer(ScriptRtcPeer *p)
{
    ScriptRtcPeer **pp = &p->state->peers;
    while (*pp) {
        if (*pp == p) { *pp = p->next; return; }
        pp = &(*pp)->next;
    }
}

static void unlink_dc(ScriptRtcDc *d)
{
    ScriptRtcDc **pp = &d->state->dcs;
    while (*pp) {
        if (*pp == d) { *pp = d->next; return; }
        pp = &(*pp)->next;
    }
}

static void peer_finalizer(JSRuntime *rt, JSValue val)
{
    ScriptRtcPeer *p = (ScriptRtcPeer *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!p) return;
    if (p->state) {
        unlink_peer(p);
        if (p->native) {
            const AsterRtcEngine *eng = aster_rtc_get_engine(p->owner);
            if (eng) {
                if (!p->closed && eng->peer_close) eng->peer_close(eng->context, p->native);
                if (eng->peer_destroy) eng->peer_destroy(eng->context, p->native);
            }
            p->native = NULL;
        }
        p->state = NULL;
    }
    JS_FreeValueRT(rt, p->on_event);
    aster_free(p->owner, p);
}

static void peer_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    ScriptRtcPeer *p = (ScriptRtcPeer *)JS_GetOpaque(val, JS_GetClassID(val));
    if (p) JS_MarkValue(rt, p->on_event, mark_func);
}

static void dc_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    ScriptRtcDc *d = (ScriptRtcDc *)JS_GetOpaque(val, JS_GetClassID(val));
    if (!d) return;
    if (d->state) {
        unlink_dc(d);
        if (d->native) {
            const AsterRtcEngine *eng = aster_rtc_get_engine(d->owner);
            if (eng && eng->dc_destroy) eng->dc_destroy(eng->context, d->native);
            d->native = NULL;
        }
        d->state = NULL;
    }
    aster_free(d->owner, d);
}

static JSValue wrap_dc_handle(StateRtc *st, uint64_t dc_id, AsterRtcDataChannel *native_dc)
{
    JSContext *ctx = st->script->context;
    JSValue obj = JS_NewObjectClass(ctx, st->dc_class);
    if (JS_IsException(obj)) return obj;
    ScriptRtcDc *d = (ScriptRtcDc *)aster_allocate(st->script->owner, sizeof(*d));
    if (!d) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *d = (ScriptRtcDc){ .next = st->dcs, .state = st, .owner = st->script->owner, .dc_id = dc_id, .native = native_dc };
    st->dcs = d;
    JS_SetOpaque(obj, d);
    return obj;
}

static void on_rtc_event(void *opaque, const AsterRtcEvent *ev)
{
    StateRtc *st = (StateRtc *)opaque;
    if (!st || !ev || !st->script || st->script->owner->closed) return;

    ScriptRtcPeer *target = NULL;
    for (ScriptRtcPeer *p = st->peers; p; p = p->next) {
        if (p->peer_id == ev->peer_id) { target = p; break; }
    }
    if (!target || !JS_IsFunction(st->script->context, target->on_event)) return;

    AsterScript *s = st->script;
    JSContext *ctx = s->context;
    JSValue cb = JS_DupValue(ctx, target->on_event);
    script_enter(s);

    JSValue obj = JS_NewObject(ctx);
    if (!JS_IsException(obj)) {
        (void)JS_SetPropertyStr(ctx, obj, "kind", JS_NewInt32(ctx, (int32_t)ev->kind));
        (void)JS_SetPropertyStr(ctx, obj, "reqId", JS_NewFloat64(ctx, (double)ev->req_id));
        (void)JS_SetPropertyStr(ctx, obj, "dcId", JS_NewFloat64(ctx, (double)ev->dc_id));
        (void)JS_SetPropertyStr(ctx, obj, "status", JS_NewInt32(ctx, (int32_t)ev->status));
        (void)JS_SetPropertyStr(ctx, obj, "state", JS_NewInt32(ctx, ev->state));
        (void)JS_SetPropertyStr(ctx, obj, "flag", JS_NewBool(ctx, ev->flag));
        if (ev->str1) (void)JS_SetPropertyStr(ctx, obj, "str1", JS_NewStringLen(ctx, ev->str1, ev->str1_len));
        if (ev->str2) (void)JS_SetPropertyStr(ctx, obj, "str2", JS_NewStringLen(ctx, ev->str2, ev->str2_len));
        if (ev->str3) (void)JS_SetPropertyStr(ctx, obj, "str3", JS_NewStringLen(ctx, ev->str3, ev->str3_len));
        if (ev->str4) (void)JS_SetPropertyStr(ctx, obj, "str4", JS_NewStringLen(ctx, ev->str4, ev->str4_len));
        if (ev->bytes && ev->bytes_len > 0u) {
            JSValue ab = JS_NewArrayBufferCopy(ctx, ev->bytes, ev->bytes_len);
            (void)JS_SetPropertyStr(ctx, obj, "data", ab);
        }
        if (ev->kind == ASTER_RTC_EVT_DATA_CHANNEL && ev->dc_handle) {
            JSValue dch = wrap_dc_handle(st, ev->dc_id, ev->dc_handle);
            (void)JS_SetPropertyStr(ctx, obj, "dcHandle", dch);
        }
        JSValue r = JS_Call(ctx, cb, JS_UNDEFINED, 1, &obj);
        if (JS_IsException(r)) script_report_exception(s);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, obj);
    }

    JS_FreeValue(ctx, cb);
    script_leave(s);
}

static AsterRtcSdpType parse_sdp_type(const char *s)
{
    if (!s) return ASTER_RTC_SDP_OFFER;
    if (strcmp(s, "answer") == 0) return ASTER_RTC_SDP_ANSWER;
    if (strcmp(s, "pranswer") == 0) return ASTER_RTC_SDP_PRANSWER;
    if (strcmp(s, "rollback") == 0) return ASTER_RTC_SDP_ROLLBACK;
    return ASTER_RTC_SDP_OFFER;
}

static AsterRtcDirection parse_direction(const char *s)
{
    if (!s) return ASTER_RTC_DIR_SENDRECV;
    if (strcmp(s, "sendonly") == 0) return ASTER_RTC_DIR_SENDONLY;
    if (strcmp(s, "recvonly") == 0) return ASTER_RTC_DIR_RECVONLY;
    if (strcmp(s, "inactive") == 0) return ASTER_RTC_DIR_INACTIVE;
    if (strcmp(s, "stopped") == 0) return ASTER_RTC_DIR_STOPPED;
    return ASTER_RTC_DIR_SENDRECV;
}

static JSValue rtc_has_engine(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    return JS_NewBool(ctx, aster_rtc_get_engine(s->owner) != NULL);
}

static JSValue rtc_get_capabilities(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    const char *kind = (argc > 0) ? JS_ToCString(ctx, argv[0]) : NULL;
    bool is_sender = (argc > 1) ? (JS_ToBool(ctx, argv[1]) != 0) : true;
    JSValue res = JS_NewObject(ctx);
    JSValue codecs = JS_NewArray(ctx);
    JSValue exts = JS_NewArray(ctx);
    const AsterRtcEngine *eng = aster_rtc_get_engine(s->owner);
    if (eng && eng->get_capabilities && kind) {
        AsterRtcCodecCapability caps[16];
        size_t n = eng->get_capabilities(eng->context, kind, is_sender, caps, 16u);
        for (size_t i = 0; i < n; ++i) {
            JSValue c = JS_NewObject(ctx);
            (void)JS_SetPropertyStr(ctx, c, "mimeType", JS_NewString(ctx, caps[i].mime_type ? caps[i].mime_type : ""));
            (void)JS_SetPropertyStr(ctx, c, "clockRate", JS_NewUint32(ctx, caps[i].clock_rate));
            if (caps[i].channels > 0u) (void)JS_SetPropertyStr(ctx, c, "channels", JS_NewUint32(ctx, caps[i].channels));
            if (caps[i].sdp_fmtp_line && *caps[i].sdp_fmtp_line) {
                (void)JS_SetPropertyStr(ctx, c, "sdpFmtpLine", JS_NewString(ctx, caps[i].sdp_fmtp_line));
            }
            (void)JS_SetPropertyUint32(ctx, codecs, (uint32_t)i, c);
        }
    }
    if (kind) JS_FreeCString(ctx, kind);
    (void)JS_SetPropertyStr(ctx, res, "codecs", codecs);
    (void)JS_SetPropertyStr(ctx, res, "headerExtensions", exts);
    return res;
}

static JSValue rtc_peer_create(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    StateRtc *st = get_rtc_state(s);
    const AsterRtcEngine *eng = aster_rtc_get_engine(s->owner);
    if (!eng || !eng->peer_create) {
        return script_dom_error(ctx, "NotSupportedError", "No AsterRtcEngine registered");
    }
    if (argc < 2 || !JS_IsFunction(ctx, argv[1])) {
        return JS_ThrowTypeError(ctx, "Peer event callback required");
    }

    AsterRtcPeerConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    AsterRtcIceServer servers[8];
    const char *url_ptrs[8][4];
    const char *user_ptrs[8] = {0};
    const char *cred_ptrs[8] = {0};
    size_t server_count = 0u;
    size_t url_counts[8] = {0};
    const char *bundle_p = NULL, *mux_p = NULL, *trans_p = NULL;

    if (JS_IsObject(argv[0])) {
        JSValue bp = JS_GetPropertyStr(ctx, argv[0], "bundlePolicy");
        if (JS_IsString(bp)) bundle_p = JS_ToCString(ctx, bp);
        JS_FreeValue(ctx, bp);
        JSValue mp = JS_GetPropertyStr(ctx, argv[0], "rtcpMuxPolicy");
        if (JS_IsString(mp)) mux_p = JS_ToCString(ctx, mp);
        JS_FreeValue(ctx, mp);
        JSValue tp = JS_GetPropertyStr(ctx, argv[0], "iceTransportPolicy");
        if (JS_IsString(tp)) trans_p = JS_ToCString(ctx, tp);
        JS_FreeValue(ctx, tp);

        JSValue arr = JS_GetPropertyStr(ctx, argv[0], "iceServers");
        if (JS_IsArray(ctx, arr)) {
            JSValue lv = JS_GetPropertyStr(ctx, arr, "length");
            uint32_t len = 0u;
            (void)JS_ToUint32(ctx, &len, lv);
            JS_FreeValue(ctx, lv);
            for (uint32_t i = 0; i < len && server_count < 8u; ++i) {
                JSValue item = JS_GetPropertyUint32(ctx, arr, i);
                if (JS_IsObject(item)) {
                    memset(&servers[server_count], 0, sizeof(servers[server_count]));
                    JSValue uv = JS_GetPropertyStr(ctx, item, "urls");
                    if (JS_IsString(uv)) {
                        url_ptrs[server_count][0] = JS_ToCString(ctx, uv);
                        if (url_ptrs[server_count][0]) url_counts[server_count] = 1u;
                    } else if (JS_IsArray(ctx, uv)) {
                        JSValue ulv = JS_GetPropertyStr(ctx, uv, "length");
                        uint32_t ulen = 0u;
                        (void)JS_ToUint32(ctx, &ulen, ulv);
                        JS_FreeValue(ctx, ulv);
                        for (uint32_t j = 0; j < ulen && url_counts[server_count] < 4u; ++j) {
                            JSValue uitem = JS_GetPropertyUint32(ctx, uv, j);
                            if (JS_IsString(uitem)) {
                                const char *us = JS_ToCString(ctx, uitem);
                                if (us) url_ptrs[server_count][url_counts[server_count]++] = us;
                            }
                            JS_FreeValue(ctx, uitem);
                        }
                    }
                    JS_FreeValue(ctx, uv);
                    JSValue un = JS_GetPropertyStr(ctx, item, "username");
                    if (JS_IsString(un)) user_ptrs[server_count] = JS_ToCString(ctx, un);
                    JS_FreeValue(ctx, un);
                    JSValue cr = JS_GetPropertyStr(ctx, item, "credential");
                    if (JS_IsString(cr)) cred_ptrs[server_count] = JS_ToCString(ctx, cr);
                    JS_FreeValue(ctx, cr);
                    servers[server_count].urls = url_ptrs[server_count];
                    servers[server_count].url_count = url_counts[server_count];
                    servers[server_count].username = user_ptrs[server_count];
                    servers[server_count].credential = cred_ptrs[server_count];
                    ++server_count;
                }
                JS_FreeValue(ctx, item);
            }
        }
        JS_FreeValue(ctx, arr);
    }
    cfg.ice_servers = server_count ? servers : NULL;
    cfg.ice_server_count = server_count;
    cfg.bundle_policy = bundle_p;
    cfg.rtcp_mux_policy = mux_p;
    cfg.ice_transport_policy = trans_p;

    uint64_t peer_id = aster_rtc_next_id(s->owner);
    AsterRtcPeer *native_peer = NULL;
    AsterStatus status = eng->peer_create(eng->context, peer_id, &cfg, &native_peer);

    if (bundle_p) JS_FreeCString(ctx, bundle_p);
    if (mux_p) JS_FreeCString(ctx, mux_p);
    if (trans_p) JS_FreeCString(ctx, trans_p);
    for (size_t i = 0; i < server_count; ++i) {
        for (size_t j = 0; j < url_counts[i]; ++j) JS_FreeCString(ctx, url_ptrs[i][j]);
        if (user_ptrs[i]) JS_FreeCString(ctx, user_ptrs[i]);
        if (cred_ptrs[i]) JS_FreeCString(ctx, cred_ptrs[i]);
    }

    if (status != ASTER_OK || !native_peer) {
        return script_status(ctx, status == ASTER_OK ? ASTER_INVALID : status);
    }

    JSValue obj = JS_NewObjectClass(ctx, st->peer_class);
    if (JS_IsException(obj)) {
        if (eng->peer_destroy) eng->peer_destroy(eng->context, native_peer);
        return obj;
    }
    ScriptRtcPeer *p = (ScriptRtcPeer *)aster_allocate(s->owner, sizeof(*p));
    if (!p) {
        JS_FreeValue(ctx, obj);
        if (eng->peer_destroy) eng->peer_destroy(eng->context, native_peer);
        return JS_ThrowOutOfMemory(ctx);
    }
    *p = (ScriptRtcPeer){
        .next = st->peers,
        .state = st,
        .owner = s->owner,
        .peer_id = peer_id,
        .native = native_peer,
        .on_event = JS_DupValue(ctx, argv[1]),
        .closed = false
    };
    st->peers = p;
    JS_SetOpaque(obj, p);
    return obj;
}

static ScriptRtcPeer *get_peer(JSContext *ctx, JSValueConst val)
{
    AsterScript *s = script_context(ctx);
    StateRtc *st = get_rtc_state(s);
    ScriptRtcPeer *p = st ? (ScriptRtcPeer *)JS_GetOpaque(val, st->peer_class) : NULL;
    if (!p) JS_ThrowTypeError(ctx, "Invalid RTC peer handle");
    return p;
}

static JSValue rtc_peer_close(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_UNDEFINED;
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    if (!p->closed && p->native) {
        p->closed = true;
        const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
        if (eng && eng->peer_close) eng->peer_close(eng->context, p->native);
    }
    return JS_UNDEFINED;
}

static JSValue rtc_create_offer(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_ThrowTypeError(ctx, "peer required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    bool ice_restart = (argc > 1) ? (JS_ToBool(ctx, argv[1]) != 0) : false;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    if (!eng || !eng->create_offer) return script_dom_error(ctx, "NotSupportedError", "createOffer unsupported");
    uint64_t req_id = aster_rtc_next_id(p->state->script->owner);
    AsterStatus st = eng->create_offer(eng->context, p->native, req_id, ice_restart);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewFloat64(ctx, (double)req_id);
}

static JSValue rtc_create_answer(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_ThrowTypeError(ctx, "peer required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    if (!eng || !eng->create_answer) return script_dom_error(ctx, "NotSupportedError", "createAnswer unsupported");
    uint64_t req_id = aster_rtc_next_id(p->state->script->owner);
    AsterStatus st = eng->create_answer(eng->context, p->native, req_id);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewFloat64(ctx, (double)req_id);
}

static JSValue rtc_set_desc(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_remote)
{
    (void)self;
    if (argc < 3) return JS_ThrowTypeError(ctx, "peer, type, sdp required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    if (!eng) return script_dom_error(ctx, "NotSupportedError", "No RTC engine");
    const char *tstr = JS_ToCString(ctx, argv[1]);
    size_t slen = 0u;
    const char *sstr = JS_ToCStringLen(ctx, &slen, argv[2]);
    if (!tstr || !sstr) {
        if (tstr) JS_FreeCString(ctx, tstr);
        if (sstr) JS_FreeCString(ctx, sstr);
        return JS_EXCEPTION;
    }
    AsterRtcSdp desc = { .type = parse_sdp_type(tstr), .sdp = sstr, .sdp_len = slen };
    uint64_t req_id = aster_rtc_next_id(p->state->script->owner);
    AsterStatus st = ASTER_UNSUPPORTED;
    if (is_remote && eng->set_remote_description) {
        st = eng->set_remote_description(eng->context, p->native, req_id, &desc);
    } else if (!is_remote && eng->set_local_description) {
        st = eng->set_local_description(eng->context, p->native, req_id, &desc);
    }
    JS_FreeCString(ctx, tstr);
    JS_FreeCString(ctx, sstr);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewFloat64(ctx, (double)req_id);
}

static JSValue rtc_add_ice_candidate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 5) return JS_ThrowTypeError(ctx, "5 args required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    if (!eng || !eng->add_ice_candidate) return script_dom_error(ctx, "NotSupportedError", "addIceCandidate unsupported");
    const char *cand = JS_ToCString(ctx, argv[1]);
    const char *mid = JS_ToCString(ctx, argv[2]);
    int32_t mline = -1;
    (void)JS_ToInt32(ctx, &mline, argv[3]);
    const char *ufrag = JS_ToCString(ctx, argv[4]);
    AsterRtcIceCandidate c = {
        .candidate = cand ? cand : "",
        .sdp_mid = (mid && *mid) ? mid : NULL,
        .sdp_mline_index = mline,
        .username_fragment = (ufrag && *ufrag) ? ufrag : NULL
    };
    uint64_t req_id = aster_rtc_next_id(p->state->script->owner);
    AsterStatus st = eng->add_ice_candidate(eng->context, p->native, req_id, &c);
    if (cand) JS_FreeCString(ctx, cand);
    if (mid) JS_FreeCString(ctx, mid);
    if (ufrag) JS_FreeCString(ctx, ufrag);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewFloat64(ctx, (double)req_id);
}

static JSValue rtc_restart_ice(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_FALSE;
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    if (eng && eng->restart_ice) (void)eng->restart_ice(eng->context, p->native);
    return JS_TRUE;
}

static JSValue rtc_add_track(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 4) return JS_ThrowTypeError(ctx, "4 args required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    const char *tid = JS_ToCString(ctx, argv[1]);
    const char *sid = JS_ToCString(ctx, argv[2]);
    const char *kind = JS_ToCString(ctx, argv[3]);
    char mid[32] = {0};
    if (eng && eng->add_track && tid && kind) {
        (void)eng->add_track(eng->context, p->native, tid, (sid && *sid) ? sid : NULL, kind, mid, sizeof(mid));
    }
    if (tid) JS_FreeCString(ctx, tid);
    if (sid) JS_FreeCString(ctx, sid);
    if (kind) JS_FreeCString(ctx, kind);
    return JS_NewString(ctx, mid);
}

static JSValue rtc_remove_track(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 2) return JS_FALSE;
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    const char *tid = JS_ToCString(ctx, argv[1]);
    if (eng && eng->remove_track && tid) (void)eng->remove_track(eng->context, p->native, tid);
    if (tid) JS_FreeCString(ctx, tid);
    return JS_TRUE;
}

static JSValue rtc_replace_track(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 4) return JS_FALSE;
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    const char *old_id = JS_ToCString(ctx, argv[1]);
    const char *new_id = JS_ToCString(ctx, argv[2]);
    const char *new_sid = JS_ToCString(ctx, argv[3]);
    if (eng && eng->replace_track) {
        (void)eng->replace_track(eng->context, p->native,
                                 (old_id && *old_id) ? old_id : NULL,
                                 (new_id && *new_id) ? new_id : NULL,
                                 (new_sid && *new_sid) ? new_sid : NULL);
    }
    if (old_id) JS_FreeCString(ctx, old_id);
    if (new_id) JS_FreeCString(ctx, new_id);
    if (new_sid) JS_FreeCString(ctx, new_sid);
    return JS_TRUE;
}

static JSValue rtc_add_transceiver(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 5) return JS_ThrowTypeError(ctx, "5 args required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    const char *kind = JS_ToCString(ctx, argv[1]);
    const char *dir = JS_ToCString(ctx, argv[2]);
    const char *tid = JS_ToCString(ctx, argv[3]);
    const char *sid = JS_ToCString(ctx, argv[4]);
    char mid[32] = {0};
    if (eng && eng->add_transceiver && kind) {
        (void)eng->add_transceiver(eng->context, p->native, kind, parse_direction(dir),
                                   (tid && *tid) ? tid : NULL,
                                   (sid && *sid) ? sid : NULL,
                                   mid, sizeof(mid));
    }
    if (kind) JS_FreeCString(ctx, kind);
    if (dir) JS_FreeCString(ctx, dir);
    if (tid) JS_FreeCString(ctx, tid);
    if (sid) JS_FreeCString(ctx, sid);
    return JS_NewString(ctx, mid);
}

static JSValue rtc_set_transceiver_dir(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 3) return JS_FALSE;
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    const char *mid = JS_ToCString(ctx, argv[1]);
    const char *dir = JS_ToCString(ctx, argv[2]);
    if (eng && eng->set_transceiver_direction && mid) {
        (void)eng->set_transceiver_direction(eng->context, p->native, mid, parse_direction(dir));
    }
    if (mid) JS_FreeCString(ctx, mid);
    if (dir) JS_FreeCString(ctx, dir);
    return JS_TRUE;
}

static JSValue rtc_get_stats(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 2) return JS_ThrowTypeError(ctx, "2 args required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    const char *tid = JS_ToCString(ctx, argv[1]);
    uint64_t req_id = aster_rtc_next_id(p->state->script->owner);
    if (eng && eng->get_stats) {
        AsterStatus st = eng->get_stats(eng->context, p->native, req_id, (tid && *tid) ? tid : NULL);
        if (tid) JS_FreeCString(ctx, tid);
        if (st != ASTER_OK) return script_status(ctx, st);
        return JS_NewFloat64(ctx, (double)req_id);
    }
    if (tid) JS_FreeCString(ctx, tid);
    /* Emit empty stats array synchronously if provider doesn't implement get_stats. */
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    ev.peer_id = p->peer_id;
    ev.req_id = req_id;
    ev.status = ASTER_OK;
    ev.str1 = "[]";
    ev.str1_len = 2u;
    on_rtc_event(p->state, &ev);
    return JS_NewFloat64(ctx, (double)req_id);
}

static JSValue rtc_dc_create(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 8) return JS_ThrowTypeError(ctx, "8 args required");
    ScriptRtcPeer *p = get_peer(ctx, argv[0]);
    if (!p) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(p->state->script->owner);
    if (!eng || !eng->dc_create) return script_dom_error(ctx, "NotSupportedError", "DataChannel unsupported");

    const char *label = JS_ToCString(ctx, argv[1]);
    const char *proto = JS_ToCString(ctx, argv[2]);
    bool ordered = JS_ToBool(ctx, argv[3]) != 0;
    int32_t mlt = -1, mr = -1, id = -1;
    (void)JS_ToInt32(ctx, &mlt, argv[4]);
    (void)JS_ToInt32(ctx, &mr, argv[5]);
    bool negotiated = JS_ToBool(ctx, argv[6]) != 0;
    (void)JS_ToInt32(ctx, &id, argv[7]);

    AsterRtcDataChannelInit init = {
        .label = label ? label : "",
        .protocol = proto ? proto : "",
        .ordered = ordered,
        .negotiated = negotiated,
        .max_packet_life_time = mlt,
        .max_retransmits = mr,
        .id = id
    };
    uint64_t dc_id = aster_rtc_next_id(p->state->script->owner);
    AsterRtcDataChannel *native_dc = NULL;
    AsterStatus st = eng->dc_create(eng->context, p->native, dc_id, &init, &native_dc);
    if (label) JS_FreeCString(ctx, label);
    if (proto) JS_FreeCString(ctx, proto);
    if (st != ASTER_OK || !native_dc) {
        return script_status(ctx, st == ASTER_OK ? ASTER_INVALID : st);
    }

    JSValue handle = wrap_dc_handle(p->state, dc_id, native_dc);
    if (JS_IsException(handle)) {
        if (eng->dc_destroy) eng->dc_destroy(eng->context, native_dc);
        return handle;
    }
    JSValue res = JS_NewObject(ctx);
    (void)JS_SetPropertyStr(ctx, res, "dcId", JS_NewFloat64(ctx, (double)dc_id));
    (void)JS_SetPropertyStr(ctx, res, "handle", handle);
    return res;
}

static ScriptRtcDc *get_dc(JSContext *ctx, JSValueConst val)
{
    AsterScript *s = script_context(ctx);
    StateRtc *st = get_rtc_state(s);
    ScriptRtcDc *d = st ? (ScriptRtcDc *)JS_GetOpaque(val, st->dc_class) : NULL;
    if (!d) JS_ThrowTypeError(ctx, "Invalid RTCDataChannel handle");
    return d;
}

static JSValue rtc_dc_send(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 3) return JS_FALSE;
    ScriptRtcDc *d = get_dc(ctx, argv[0]);
    if (!d) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(d->state->script->owner);
    if (!eng || !eng->dc_send || !d->native) return JS_FALSE;
    bool binary = JS_ToBool(ctx, argv[1]) != 0;
    AsterStatus st = ASTER_INVALID;
    if (binary) {
        size_t len = 0u;
        const uint8_t *buf = JS_GetArrayBuffer(ctx, &len, argv[2]);
        if (!buf && JS_HasException(ctx)) return JS_EXCEPTION;
        st = eng->dc_send(eng->context, d->native, true, buf, len);
    } else {
        size_t len = 0u;
        const char *str = JS_ToCStringLen(ctx, &len, argv[2]);
        if (!str) return JS_EXCEPTION;
        st = eng->dc_send(eng->context, d->native, false, (const uint8_t *)str, len);
        JS_FreeCString(ctx, str);
    }
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_TRUE;
}

static JSValue rtc_dc_close(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_UNDEFINED;
    ScriptRtcDc *d = get_dc(ctx, argv[0]);
    if (!d) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(d->state->script->owner);
    if (eng && eng->dc_close && d->native) (void)eng->dc_close(eng->context, d->native);
    return JS_UNDEFINED;
}

static JSValue rtc_dc_buffered(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_NewUint32(ctx, 0u);
    ScriptRtcDc *d = get_dc(ctx, argv[0]);
    if (!d) return JS_EXCEPTION;
    const AsterRtcEngine *eng = aster_rtc_get_engine(d->state->script->owner);
    size_t amt = (eng && eng->dc_buffered_amount && d->native)
        ? eng->dc_buffered_amount(eng->context, d->native) : 0u;
    return JS_NewFloat64(ctx, (double)amt);
}

static JSValue rtc_create_remote_track(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 4) return JS_ThrowTypeError(ctx, "4 args required");
    AsterScript *s = script_context(ctx);
    const char *tid = JS_ToCString(ctx, argv[0]);
    const char *sid = JS_ToCString(ctx, argv[1]);
    const char *kind = JS_ToCString(ctx, argv[2]);
    const char *label = JS_ToCString(ctx, argv[3]);
    JSValue tr = script_media_create_track(s, tid, sid, kind ? kind : "video", label, NULL, 0u, 0u);
    if (tid) JS_FreeCString(ctx, tid);
    if (sid) JS_FreeCString(ctx, sid);
    if (kind) JS_FreeCString(ctx, kind);
    if (label) JS_FreeCString(ctx, label);
    return tr;
}

static JSValue rtc_create_remote_stream(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_ThrowTypeError(ctx, "streamId required");
    AsterScript *s = script_context(ctx);
    const char *sid = JS_ToCString(ctx, argv[0]);
    char uri[96];
    snprintf(uri, sizeof(uri), "aster-stream://%s", sid ? sid : "");
    JSValue ms = script_media_create_stream(s, sid, uri, false, false);
    if (sid) JS_FreeCString(ctx, sid);
    return ms;
}

static JSValue rtc_add_track_to_stream(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 2) return JS_FALSE;
    AsterScript *s = script_context(ctx);
    return JS_NewBool(ctx, script_media_stream_add_track_js(s, argv[0], argv[1]));
}

static JSValue rtc_track_info(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1) return JS_NULL;
    AsterScript *s = script_context(ctx);
    const char *id = NULL, *sid = NULL, *kind = NULL;
    if (!script_media_track_info(s, argv[0], &id, &sid, &kind)) return JS_NULL;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    (void)JS_SetPropertyStr(ctx, o, "id", JS_NewString(ctx, id ? id : ""));
    (void)JS_SetPropertyStr(ctx, o, "streamId", sid ? JS_NewString(ctx, sid) : JS_NULL);
    (void)JS_SetPropertyStr(ctx, o, "kind", JS_NewString(ctx, kind ? kind : ""));
    return o;
}

int script_rtc_init(AsterScript *s)
{
    (void)s;
    return 0;
}

int script_rtc_materialize(AsterScript *s)
{
    if (s->rtc_binding) return 0;
    JSContext *ctx = s->context;
    JSRuntime *rt = s->runtime;
    StateRtc *st = (StateRtc *)aster_allocate(s->owner, sizeof(*st));
    if (!st) return -1;
    memset(st, 0, sizeof(*st));
    st->script = s;
    s->rtc_binding = st;

    st->listener_id = aster_rtc_add_listener(s->owner, on_rtc_event, st);

    static JSClassID s_peer_class, s_dc_class;
    st->peer_class = JS_NewClassID(&s_peer_class);
    st->dc_class = JS_NewClassID(&s_dc_class);

    JSClassDef pdef = { .class_name = "AsterRtcPeer", .finalizer = peer_finalizer, .gc_mark = peer_mark };
    JSClassDef ddef = { .class_name = "AsterRtcDataChannel", .finalizer = dc_finalizer };
    if (script_ensure_class(rt, st->peer_class, &pdef) < 0 ||
        script_ensure_class(rt, st->dc_class, &ddef) < 0) {
        script_rtc_destroy(s);
        return -1;
    }

    static const JSCFunctionListEntry native_funcs[] = {
        JS_CFUNC_DEF("hasEngine", 0, rtc_has_engine),
        JS_CFUNC_DEF("getCapabilities", 2, rtc_get_capabilities),
        JS_CFUNC_DEF("peerCreate", 2, rtc_peer_create),
        JS_CFUNC_DEF("peerClose", 1, rtc_peer_close),
        JS_CFUNC_DEF("createOffer", 2, rtc_create_offer),
        JS_CFUNC_DEF("createAnswer", 1, rtc_create_answer),
        JS_CFUNC_MAGIC_DEF("setLocalDescription", 3, rtc_set_desc, 0),
        JS_CFUNC_MAGIC_DEF("setRemoteDescription", 3, rtc_set_desc, 1),
        JS_CFUNC_DEF("addIceCandidate", 5, rtc_add_ice_candidate),
        JS_CFUNC_DEF("restartIce", 1, rtc_restart_ice),
        JS_CFUNC_DEF("addTrack", 4, rtc_add_track),
        JS_CFUNC_DEF("removeTrack", 2, rtc_remove_track),
        JS_CFUNC_DEF("replaceTrack", 4, rtc_replace_track),
        JS_CFUNC_DEF("addTransceiver", 5, rtc_add_transceiver),
        JS_CFUNC_DEF("setTransceiverDirection", 3, rtc_set_transceiver_dir),
        JS_CFUNC_DEF("getStats", 2, rtc_get_stats),
        JS_CFUNC_DEF("dcCreate", 8, rtc_dc_create),
        JS_CFUNC_DEF("dcSend", 3, rtc_dc_send),
        JS_CFUNC_DEF("dcClose", 1, rtc_dc_close),
        JS_CFUNC_DEF("dcBufferedAmount", 1, rtc_dc_buffered),
        JS_CFUNC_DEF("createRemoteTrack", 4, rtc_create_remote_track),
        JS_CFUNC_DEF("createRemoteStream", 1, rtc_create_remote_stream),
        JS_CFUNC_DEF("addTrackToStream", 2, rtc_add_track_to_stream),
        JS_CFUNC_DEF("trackInfo", 1, rtc_track_info),
    };

    JSValue native = JS_NewObject(ctx);
    if (JS_IsException(native)) { script_rtc_destroy(s); return -1; }
    if (JS_SetPropertyFunctionList(ctx, native, native_funcs, sizeof(native_funcs) / sizeof(*native_funcs)) < 0) {
        JS_FreeValue(ctx, native);
        script_rtc_destroy(s);
        return -1;
    }

    JSValue fn = script_eval_builtin(ctx, webrtc_bytecode, sizeof(webrtc_bytecode));
    if (JS_IsException(fn)) {
        JS_FreeValue(ctx, native);
        script_rtc_destroy(s);
        return -1;
    }
    JSValue args[2] = { native, s->helpers };
    JSValue res = JS_Call(ctx, fn, JS_UNDEFINED, 2, args);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, native);
    if (JS_IsException(res)) { script_rtc_destroy(s); return -1; }
    JS_FreeValue(ctx, res);
    return 0;
}

void script_rtc_destroy(AsterScript *s)
{
    StateRtc *st = get_rtc_state(s);
    if (!st) return;
    if (st->listener_id) aster_rtc_remove_listener(s->owner, st->listener_id);
    const AsterRtcEngine *eng = aster_rtc_get_engine(s->owner);
    while (st->dcs) {
        ScriptRtcDc *d = st->dcs;
        st->dcs = d->next;
        d->next = NULL;
        if (d->native && eng && eng->dc_destroy) eng->dc_destroy(eng->context, d->native);
        d->native = NULL;
        d->state = NULL;
    }
    while (st->peers) {
        ScriptRtcPeer *p = st->peers;
        st->peers = p->next;
        p->next = NULL;
        if (p->native && eng) {
            if (!p->closed && eng->peer_close) eng->peer_close(eng->context, p->native);
            if (eng->peer_destroy) eng->peer_destroy(eng->context, p->native);
        }
        p->native = NULL;
        p->closed = true;
        p->state = NULL;
    }
    s->rtc_binding = NULL;
    aster_free(s->owner, st);
}
