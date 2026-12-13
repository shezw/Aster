/* Aster | A S T E R | Remote Inspector Application, Storage & Background Services domain | 2026-12-13
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "resource_internal.h"
#include "script_internal.h"
#if NET_ENABLE && HTTP_ENABLE
#include "cookies.h"
#include "aster/net.h"
#endif
#include <stdlib.h>
#include <string.h>

typedef struct {
    InsJsonWriter *w;
    uint32_t count;
} AppListCtx;

static void write_storage_area(void *ctx, const ScriptStorageAreaInfo *info)
{
    AppListCtx *ac = ctx;
    if (!ac || !info || ac->count >= 128u) return;
    ins_jw_obj_begin(ac->w);
    ins_jw_key(ac->w, "origin"); ins_jw_strn(ac->w, info->origin ? info->origin : "", info->origin_len);
    ins_jw_key(ac->w, "type"); ins_jw_str(ac->w, info->session ? "session" : "local");
    ins_jw_key(ac->w, "mounted"); ins_jw_bool(ac->w, info->mounted);
    ins_jw_key(ac->w, "count"); ins_jw_u64(ac->w, info->count);
    ins_jw_key(ac->w, "bytes"); ins_jw_u64(ac->w, info->bytes);
    ins_jw_key(ac->w, "quota"); ins_jw_u64(ac->w, info->quota);
    ins_jw_obj_end(ac->w);
    ++ac->count;
}

#if NET_ENABLE && HTTP_ENABLE
static void count_cookie_cb(void *ctx, const NetCookieInfo *c)
{
    (void)c;
    uint32_t *n = ctx;
    ++(*n);
}

static void write_cookie_cb(void *ctx, const NetCookieInfo *c)
{
    AppListCtx *ac = ctx;
    if (!ac || !c || ac->count >= 256u) return;
    ins_jw_obj_begin(ac->w);
    ins_jw_key(ac->w, "name"); ins_jw_strn(ac->w, c->name ? c->name : "", c->name_len);
    ins_jw_key(ac->w, "value"); ins_jw_strn(ac->w, c->value ? c->value : "", c->value_len);
    ins_jw_key(ac->w, "domain"); ins_jw_strn(ac->w, c->domain ? c->domain : "", c->domain_len);
    ins_jw_key(ac->w, "path"); ins_jw_strn(ac->w, c->path ? c->path : "/", c->path_len);
    ins_jw_key(ac->w, "expires"); ins_jw_u64(ac->w, c->expiry);
    ins_jw_key(ac->w, "size"); ins_jw_u64(ac->w, c->name_len + c->value_len);
    ins_jw_key(ac->w, "httpOnly"); ins_jw_bool(ac->w, c->http_only);
    ins_jw_key(ac->w, "secure"); ins_jw_bool(ac->w, c->secure);
    ins_jw_key(ac->w, "hostOnly"); ins_jw_bool(ac->w, c->host_only);
    ins_jw_key(ac->w, "sameSite"); ins_jw_str(ac->w, c->same_site ? c->same_site : "Lax");
    ins_jw_obj_end(ac->w);
    ++ac->count;
}
#endif

static const char *doc_mode_name(AsterDocumentMode m)
{
    switch (m) {
    case ASTER_LIMITED_QUIRKS: return "limited-quirks";
    case ASTER_QUIRKS: return "quirks";
    default: return "no-quirks";
    }
}

static bool handle_application_overview(AsterInspector *ins, InsJsonWriter *w)
{
    AsterView *v = ins->view;
    Aster *a = v ? v->owner : NULL;
    AsterDocument *doc = v ? v->document : NULL;

    char *url = NULL;
    if (doc && aster_document_current_url(doc, &url) != ASTER_OK) url = NULL;

    const char *title_ptr = "";
    size_t title_len = 0;
    const char *manifest_ptr = "";
    size_t manifest_len = 0;
    const char *charset_ptr = "UTF-8";
    size_t charset_len = 5;
    uint32_t stylesheets = 0, scripts = 0, images = 0, canvases = 0, shadow_roots = 0, iframes = 0;

    if (doc && doc->root) {
        for (AsterNode *n = doc->nodes; n; n = n->all_next) {
            if (dom_shadow_root(n)) ++shadow_roots;
            if (aster_node_type(n) != ASTER_NODE_ELEMENT || !aster_node_name(n)) continue;
            const char *tag = aster_node_name(n);
            if (!title_len && strcmp(tag, "title") == 0) {
                AsterNode *t = aster_node_first_child(n);
                if (t && aster_node_type(t) == ASTER_NODE_TEXT) {
                    AsterStringView sv = aster_node_data(t);
                    title_ptr = sv.data ? sv.data : "";
                    title_len = sv.length;
                }
            } else if (strcmp(tag, "link") == 0) {
                bool has_rel = false, has_href = false;
                AsterStringView rel = aster_node_attribute(n, "rel", &has_rel);
                AsterStringView href = aster_node_attribute(n, "href", &has_href);
                if (has_rel && rel.data) {
                    if (rel.length == 10 && memcmp(rel.data, "stylesheet", 10) == 0) ++stylesheets;
                    else if (!manifest_len && rel.length == 8 && memcmp(rel.data, "manifest", 8) == 0 && has_href && href.data) {
                        manifest_ptr = href.data;
                        manifest_len = href.length;
                    }
                }
            } else if (strcmp(tag, "style") == 0) {
                ++stylesheets;
            } else if (strcmp(tag, "script") == 0) {
                ++scripts;
            } else if (strcmp(tag, "img") == 0) {
                ++images;
            } else if (strcmp(tag, "canvas") == 0) {
                ++canvases;
            } else if (strcmp(tag, "iframe") == 0) {
                ++iframes;
            } else if (strcmp(tag, "meta") == 0) {
                bool has_cs = false;
                AsterStringView cs = aster_node_attribute(n, "charset", &has_cs);
                if (has_cs && cs.data && cs.length) {
                    charset_ptr = cs.data;
                    charset_len = cs.length;
                }
            }
        }
    }

    uint32_t cookie_count = 0;
#if NET_ENABLE && HTTP_ENABLE
    if (a) net_cookie_inspect(a, count_cookie_cb, &cookie_count);
    AsterNetStats nstats = a ? aster_network_stats(a) : (AsterNetStats){0};
    uint64_t val_hits = a ? aster_network_validated_cache_hits(a) : 0u;
#else
    uint64_t val_hits = 0u;
#endif

    uint32_t deferred_cnt = 0;
    if (a) {
        for (AsterDeferred *d = a->deferred_head; d && deferred_cnt < 1024u; d = d->next) ++deferred_cnt;
    }

    ins_jw_obj_begin(w);

    /* 1. Application / Page & Manifest */
    ins_jw_key(w, "page");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "url"); ins_jw_str(w, url ? url : "");
    ins_jw_key(w, "title"); ins_jw_strn(w, title_ptr, title_len);
    ins_jw_key(w, "charset"); ins_jw_strn(w, charset_ptr, charset_len);
    ins_jw_key(w, "mode"); ins_jw_str(w, doc ? doc_mode_name(aster_document_mode(doc)) : "unknown");
    ins_jw_key(w, "visible"); ins_jw_bool(w, doc ? aster_document_visible(doc) : false);
    ins_jw_key(w, "loading"); ins_jw_bool(w, doc ? aster_document_loading(doc) : false);
    ins_jw_key(w, "manifestHref"); ins_jw_strn(w, manifest_ptr, manifest_len);
    ins_jw_key(w, "mountedPath"); ins_jw_str(w, (a && aster_mounted_path(a)) ? aster_mounted_path(a) : "");
    ins_jw_key(w, "isArchive"); ins_jw_bool(w, a ? resource_mounted_archive(a) : false);
    ins_jw_key(w, "userAgent"); ins_jw_str(w, a ? a->user_agent : "");
    ins_jw_key(w, "viewportWidth"); ins_jw_u64(w, v ? v->width : 0u);
    ins_jw_key(w, "viewportHeight"); ins_jw_u64(w, v ? v->height : 0u);
    ins_jw_key(w, "dpr"); ins_jw_f64(w, v ? v->pixel_ratio : 1.0);
    ins_jw_key(w, "domNodes"); ins_jw_u64(w, doc ? aster_document_node_count(doc) : 0u);
    ins_jw_key(w, "viewNodes"); ins_jw_u64(w, v ? v->count : 0u);
    ins_jw_key(w, "stylesheets"); ins_jw_u64(w, stylesheets);
    ins_jw_key(w, "scripts"); ins_jw_u64(w, scripts);
    ins_jw_key(w, "images"); ins_jw_u64(w, images);
    ins_jw_key(w, "canvases"); ins_jw_u64(w, canvases);
    ins_jw_key(w, "shadowRoots"); ins_jw_u64(w, shadow_roots);
    ins_jw_key(w, "iframes"); ins_jw_u64(w, iframes);
    ins_jw_obj_end(w);

    /* 2. Storage & Cache */
    ins_jw_key(w, "storage");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "quotaPerOrigin"); ins_jw_u64(w, 5u * 1024u * 1024u);
    ins_jw_key(w, "cookieCount"); ins_jw_u64(w, cookie_count);
    ins_jw_key(w, "cacheDirectory"); ins_jw_str(w, (a && a->config.network_cache_directory) ? a->config.network_cache_directory : "");
    ins_jw_key(w, "validatedCacheHits"); ins_jw_u64(w, val_hits);
#if NET_ENABLE && HTTP_ENABLE
    ins_jw_key(w, "fileCacheHits"); ins_jw_u64(w, nstats.file_cache_hits);
    ins_jw_key(w, "fileCacheBodyBytes"); ins_jw_u64(w, nstats.file_cache_body_bytes);
#else
    ins_jw_key(w, "fileCacheHits"); ins_jw_u64(w, 0u);
    ins_jw_key(w, "fileCacheBodyBytes"); ins_jw_u64(w, 0u);
#endif
    ins_jw_key(w, "areas");
    ins_jw_arr_begin(w);
    AppListCtx sc = { .w = w, .count = 0u };
    if (a) script_storage_inspect(a, write_storage_area, &sc);
    ins_jw_arr_end(w);
    ins_jw_obj_end(w);

    /* 3. Background Services (Timers, Queues, Network & Subsystems) */
    ins_jw_key(w, "background");
    ins_jw_obj_begin(w);
    uint64_t now_ns = a ? aster_now_ns(a) : 0u;
    ins_jw_key(w, "timers");
    ins_jw_arr_begin(w);
    uint32_t timer_cnt = 0;
    if (a) {
        for (AsterTimer *t = a->timers; t && timer_cnt < 128u; t = t->next) {
            if (t->cancelled) continue;
            double due_ms = (t->due > now_ns) ? (double)(t->due - now_ns) / 1e6 : 0.0;
            ins_jw_obj_begin(w);
            ins_jw_key(w, "id"); ins_jw_u64(w, t->id);
            ins_jw_key(w, "kind"); ins_jw_str(w, t->interval ? "interval" : "timeout");
            ins_jw_key(w, "intervalMs"); ins_jw_f64(w, (double)t->interval / 1e6);
            ins_jw_key(w, "dueInMs"); ins_jw_f64(w, due_ms);
            ins_jw_obj_end(w);
            ++timer_cnt;
        }
    }
    ins_jw_arr_end(w);
    ins_jw_key(w, "timerCount"); ins_jw_u64(w, timer_cnt);
    ins_jw_key(w, "deferredCount"); ins_jw_u64(w, deferred_cnt);
    ins_jw_key(w, "inputQueueDepth"); ins_jw_u64(w, a ? a->input_count : 0u);
    ins_jw_key(w, "loadActive"); ins_jw_u64(w, a ? a->load_active : 0u);
    ins_jw_key(w, "loadStarted"); ins_jw_u64(w, a ? a->load_started : 0u);
    ins_jw_key(w, "loadCompleted"); ins_jw_u64(w, a ? a->load_completed : 0u);
#if NET_ENABLE && HTTP_ENABLE
    ins_jw_key(w, "activeHttpRequests"); ins_jw_u64(w, nstats.requests);
    ins_jw_key(w, "activeConnections"); ins_jw_u64(w, nstats.connections);
    ins_jw_key(w, "sentBytes"); ins_jw_u64(w, nstats.sent_bytes);
    ins_jw_key(w, "receivedBytes"); ins_jw_u64(w, nstats.received_bytes);
#else
    ins_jw_key(w, "activeHttpRequests"); ins_jw_u64(w, 0u);
    ins_jw_key(w, "activeConnections"); ins_jw_u64(w, 0u);
    ins_jw_key(w, "sentBytes"); ins_jw_u64(w, 0u);
    ins_jw_key(w, "receivedBytes"); ins_jw_u64(w, 0u);
#endif
    ins_jw_key(w, "subsystems");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "script"); ins_jw_bool(w, a && a->script != NULL);
    ins_jw_key(w, "network"); ins_jw_bool(w, a && a->network != NULL);
    ins_jw_key(w, "http"); ins_jw_bool(w, HTTP_ENABLE != 0);
    ins_jw_key(w, "tls"); ins_jw_bool(w, TLS_ENABLE != 0);
    ins_jw_key(w, "websocket"); ins_jw_bool(w, WEBSOCKET_ENABLE != 0);
    ins_jw_key(w, "acc2d"); ins_jw_bool(w, a && a->acc2d_state != NULL);
    ins_jw_key(w, "media"); ins_jw_bool(w, a && a->media != NULL);
    ins_jw_key(w, "emb"); ins_jw_bool(w, a && a->emb != NULL);
    ins_jw_key(w, "serviceWorkers"); ins_jw_bool(w, false);
    ins_jw_obj_end(w);
    ins_jw_obj_end(w);

    ins_jw_obj_end(w);
    if (url && a) aster_free(a, url);
    return true;
}

static bool handle_application_get_cookies(AsterInspector *ins, InsJsonWriter *w)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "cookies");
    ins_jw_arr_begin(w);
    AppListCtx cc = { .w = w, .count = 0u };
#if NET_ENABLE && HTTP_ENABLE
    if (a) net_cookie_inspect(a, write_cookie_cb, &cc);
#else
    (void)a;
#endif
    ins_jw_arr_end(w);
    ins_jw_key(w, "count"); ins_jw_u64(w, cc.count);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_application_set_cookie(AsterInspector *ins, const InsJsonVal *params,
                                          InsJsonWriter *w, int *err_code, const char **err_msg)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    AsterDocument *doc = ins->view ? ins->view->document : NULL;
    if (!a || !doc) { *err_code = -32001; *err_msg = "no active document"; return true; }
    const char *header = NULL;
    size_t hlen = 0;
    if (!ins_jp_str(ins_jp_get(params, "cookie"), &header, &hlen) || !hlen) {
        *err_code = -32602; *err_msg = "cookie string required"; return true;
    }
    const char *url_override = NULL;
    size_t ulen = 0;
    (void)ins_jp_str(ins_jp_get(params, "url"), &url_override, &ulen);
#if NET_ENABLE && HTTP_ENABLE
    char *doc_url = NULL;
    const char *use_url = (url_override && ulen) ? url_override : NULL;
    if (!use_url && aster_document_current_url(doc, &doc_url) == ASTER_OK && doc_url) {
        use_url = doc_url;
    }
    AsterStatus st = use_url ? net_cookie_document_set(a, use_url, header, hlen) : ASTER_INVALID;
    if (doc_url) aster_free(a, doc_url);
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "ok"); ins_jw_bool(w, true);
    ins_jw_obj_end(w);
#else
    (void)w;
    *err_code = -32005; *err_msg = "HTTP/cookies not compiled";
#endif
    return true;
}

static bool handle_application_delete_cookie(AsterInspector *ins, const InsJsonVal *params,
                                             InsJsonWriter *w, int *err_code, const char **err_msg)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    if (!a) { *err_code = -32001; *err_msg = "no active runtime"; return true; }
    const char *name = NULL, *domain = NULL, *path = NULL;
    size_t nlen = 0, dlen = 0, plen = 0;
    if (!ins_jp_str(ins_jp_get(params, "name"), &name, &nlen) || !nlen) {
        *err_code = -32602; *err_msg = "cookie name required"; return true;
    }
    (void)ins_jp_str(ins_jp_get(params, "domain"), &domain, &dlen);
    (void)ins_jp_str(ins_jp_get(params, "path"), &path, &plen);
    bool removed = false;
#if NET_ENABLE && HTTP_ENABLE
    removed = net_cookie_delete_one(a, name, dlen ? domain : NULL, plen ? path : NULL);
#endif
    ins_jw_obj_begin(w);
    ins_jw_key(w, "removed"); ins_jw_bool(w, removed);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_application_clear_cookies(AsterInspector *ins, const InsJsonVal *params, InsJsonWriter *w)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    const char *domain = NULL;
    size_t dlen = 0;
    if (params) (void)ins_jp_str(ins_jp_get(params, "domain"), &domain, &dlen);
    uint32_t removed = 0;
#if NET_ENABLE && HTTP_ENABLE
    if (a) removed = net_cookie_clear_all(a, dlen ? domain : NULL);
#else
    (void)a;
#endif
    ins_jw_obj_begin(w);
    ins_jw_key(w, "removed"); ins_jw_u64(w, removed);
    ins_jw_obj_end(w);
    return true;
}

bool ins_handle_application(AsterInspector *ins, const char *method, const InsJsonVal *params,
                            InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (strcmp(method, "Application.getOverview") == 0)
        return handle_application_overview(ins, w);
    if (strcmp(method, "Application.getCookies") == 0)
        return handle_application_get_cookies(ins, w);
    if (strcmp(method, "Application.setCookie") == 0)
        return handle_application_set_cookie(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Application.deleteCookie") == 0)
        return handle_application_delete_cookie(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Application.clearCookies") == 0)
        return handle_application_clear_cookies(ins, params, w);
    return false;
}
