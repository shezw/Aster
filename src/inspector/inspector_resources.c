/* Aster | A S T E R | Remote Inspector Network & Resources domains | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "resource_internal.h"
#include "image.h"
#include "base64.h"
#include <stdlib.h>
#include <string.h>

static const char *infer_mime_from_path(const char *path, bool *is_text)
{
    *is_text = false;
    if (!path) return "application/octet-stream";
    const char *dot = strrchr(path, '.');
    if (!dot || strchr(dot, '/')) return "application/octet-stream";
    ++dot;
    if (strcmp(dot, "html") == 0 || strcmp(dot, "htm") == 0) { *is_text = true; return "text/html"; }
    if (strcmp(dot, "css") == 0)  { *is_text = true; return "text/css"; }
    if (strcmp(dot, "js") == 0 || strcmp(dot, "mjs") == 0) { *is_text = true; return "application/javascript"; }
    if (strcmp(dot, "json") == 0) { *is_text = true; return "application/json"; }
    if (strcmp(dot, "svg") == 0)  { *is_text = true; return "image/svg+xml"; }
    if (strcmp(dot, "xml") == 0)  { *is_text = true; return "application/xml"; }
    if (strcmp(dot, "txt") == 0 || strcmp(dot, "md") == 0 || strcmp(dot, "csv") == 0) { *is_text = true; return "text/plain"; }
    if (strcmp(dot, "png") == 0)  return "image/png";
    if (strcmp(dot, "jpg") == 0 || strcmp(dot, "jpeg") == 0) return "image/jpeg";
    if (strcmp(dot, "webp") == 0) return "image/webp";
    if (strcmp(dot, "gif") == 0)  return "image/gif";
    if (strcmp(dot, "woff2") == 0) return "font/woff2";
    if (strcmp(dot, "woff") == 0)  return "font/woff";
    if (strcmp(dot, "ttf") == 0)   return "font/ttf";
    if (strcmp(dot, "otf") == 0)   return "font/otf";
    return "application/octet-stream";
}

void ins_write_net_record(InsJsonWriter *w, const AsterNetRecord *r)
{
    double dur_ms = (r->end_ns >= r->start_ns) ? (double)(r->end_ns - r->start_ns) / 1e6 : 0.0;
    bool is_ok = !r->finished ||
                 (r->status == ASTER_OK && (r->http_status == 0u || (r->http_status >= 200u && r->http_status < 400u)));
    ins_jw_obj_begin(w);
    ins_jw_key(w, "id"); ins_jw_u64(w, r->id);
    ins_jw_key(w, "url"); ins_jw_str(w, r->url);
    ins_jw_key(w, "method"); ins_jw_str(w, r->method[0] ? r->method : "GET");
    ins_jw_key(w, "kind"); ins_jw_str(w, r->kind[0] ? r->kind : "resource");
    ins_jw_key(w, "remote"); ins_jw_bool(w, r->remote);
    ins_jw_key(w, "finished"); ins_jw_bool(w, r->finished);
    ins_jw_key(w, "phase"); ins_jw_str(w, aster_prof_net_phase_name(r->phase));
    ins_jw_key(w, "httpStatus"); ins_jw_u64(w, r->http_status);
    ins_jw_key(w, "status"); ins_jw_str(w, r->finished ? aster_status_string(r->status) : aster_prof_net_phase_name(r->phase));
    ins_jw_key(w, "ok"); ins_jw_bool(w, is_ok);
    ins_jw_key(w, "contentType"); ins_jw_str(w, r->content_type);
    ins_jw_key(w, "bytes"); ins_jw_u64(w, r->bytes);
    ins_jw_key(w, "encodedBytes"); ins_jw_u64(w, r->encoded_bytes);
    ins_jw_key(w, "expectedBytes"); ins_jw_u64(w, r->expected_bytes);
    ins_jw_key(w, "cached"); ins_jw_bool(w, r->cached);
    ins_jw_key(w, "validated"); ins_jw_bool(w, r->validated);
    ins_jw_key(w, "redirects"); ins_jw_u64(w, r->redirects);
    ins_jw_key(w, "startNs"); ins_jw_u64(w, r->start_ns);
    ins_jw_key(w, "endNs"); ins_jw_u64(w, r->end_ns);
    ins_jw_key(w, "durationMs"); ins_jw_f64(w, dur_ms);
    ins_jw_key(w, "timings");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "connectMs"); ins_jw_f64(w, (double)r->connect_ns / 1e6);
    ins_jw_key(w, "tlsMs"); ins_jw_f64(w, (double)r->tls_ns / 1e6);
    ins_jw_key(w, "ttfbMs"); ins_jw_f64(w, (double)r->ttfb_ns / 1e6);
    ins_jw_key(w, "downloadMs"); ins_jw_f64(w, (double)r->download_ns / 1e6);
    ins_jw_obj_end(w);
    ins_jw_obj_end(w);
}

static bool handle_network_get_log(AsterInspector *ins, const InsJsonVal *params, InsJsonWriter *w)
{
    int64_t limit = ASTER_NET_RING_SIZE;
    int64_t since_id = 0;
    if (params) {
        (void)ins_jp_i64(ins_jp_get(params, "limit"), &limit);
        (void)ins_jp_i64(ins_jp_get(params, "sinceId"), &since_id);
    }
    if (limit < 1) limit = 1;
    if (limit > ASTER_NET_RING_SIZE) limit = ASTER_NET_RING_SIZE;

    uint32_t count = ins->prof.net_count;
    uint32_t cap = ins->prof.net_cap;
    uint32_t start = (count < cap) ? 0u : ins->prof.net_head;
    uint32_t emitted = 0u;

    ins_jw_obj_begin(w);
    ins_jw_key(w, "totalRecorded"); ins_jw_u64(w, ins->prof.net_next_id);
    ins_jw_key(w, "buffered"); ins_jw_u64(w, count);
    ins_jw_key(w, "entries");
    ins_jw_arr_begin(w);
    if (ins->prof.net_ring && cap > 0) {
        uint64_t now_ns = (ins->view && ins->view->owner) ? aster_now_ns(ins->view->owner) : 0u;
        for (uint32_t i = 0; i < count && emitted < (uint32_t)limit; ++i) {
            uint32_t idx = (start + i) % cap;
            AsterNetRecord rec = ins->prof.net_ring[idx];
            if (since_id > 0 && rec.id <= (uint64_t)since_id) continue;
            if (!rec.finished && now_ns > rec.end_ns) rec.end_ns = now_ns;
            ins_write_net_record(w, &rec);
            ++emitted;
        }
    }
    ins_jw_arr_end(w);
    ins_jw_key(w, "count"); ins_jw_u64(w, emitted);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_network_clear(AsterInspector *ins, InsJsonWriter *w)
{
    ins->prof.net_head = 0u;
    ins->prof.net_count = 0u;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "cleared"); ins_jw_bool(w, true);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_network_get_policy(AsterInspector *ins, InsJsonWriter *w)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "netCompiled"); ins_jw_bool(w, NET_ENABLE != 0);
    ins_jw_key(w, "httpCompiled"); ins_jw_bool(w, HTTP_ENABLE != 0);
    ins_jw_key(w, "tlsCompiled"); ins_jw_bool(w, TLS_ENABLE != 0);
    ins_jw_key(w, "websocketCompiled"); ins_jw_bool(w, WEBSOCKET_ENABLE != 0);
    ins_jw_key(w, "networkAllowed"); ins_jw_bool(w, a ? a->config.policy.network : false);
    ins_jw_key(w, "remoteResourcesAllowed"); ins_jw_bool(w, a ? a->config.policy.remote_resources : false);
    ins_jw_key(w, "localFilesAllowed"); ins_jw_bool(w, a ? a->config.policy.local_files : false);
    ins_jw_key(w, "remoteToLocalAllowed"); ins_jw_bool(w, a ? a->config.policy.remote_to_local : false);
    ins_jw_key(w, "resourceLimitBytes"); ins_jw_u64(w, a ? a->config.resource_limit_bytes : 0u);
    ins_jw_key(w, "cacheDirectory"); ins_jw_str(w, (a && a->config.network_cache_directory) ? a->config.network_cache_directory : "");
    ins_jw_obj_end(w);
    return true;
}

typedef struct {
    const Aster *owner;
    InsJsonWriter *w;
    uint32_t count;
    uint32_t max_entries;
    char **seen;
    size_t seen_count;
    size_t seen_cap;
} FileListCtx;

static void file_list_mark_seen(FileListCtx *fc, const char *rel_path)
{
    if (fc->seen_count == fc->seen_cap) {
        size_t ncap = fc->seen_cap ? fc->seen_cap * 2u : 64u;
        char **ns = (char **)realloc(fc->seen, ncap * sizeof(*ns));
        if (!ns) return;
        fc->seen = ns;
        fc->seen_cap = ncap;
    }
    size_t n = strlen(rel_path);
    char *cp = (char *)malloc(n + 1u);
    if (!cp) return;
    memcpy(cp, rel_path, n + 1u);
    fc->seen[fc->seen_count++] = cp;
}

static bool file_list_was_seen(const FileListCtx *fc, const char *rel_path)
{
    for (size_t i = 0u; i < fc->seen_count; ++i) {
        if (strcmp(fc->seen[i], rel_path) == 0) return true;
    }
    return false;
}

static void file_list_emit(FileListCtx *fc, const char *rel_path, uint64_t size,
                           bool is_dir, bool overlaid)
{
    if (!rel_path || !rel_path[0] || fc->count >= fc->max_entries) return;
    bool is_text = false;
    const char *mime = is_dir ? "inode/directory" : infer_mime_from_path(rel_path, &is_text);
    ins_jw_obj_begin(fc->w);
    ins_jw_key(fc->w, "path"); ins_jw_str(fc->w, rel_path);
    ins_jw_key(fc->w, "size"); ins_jw_u64(fc->w, size);
    ins_jw_key(fc->w, "isDir"); ins_jw_bool(fc->w, is_dir);
    ins_jw_key(fc->w, "overlaid"); ins_jw_bool(fc->w, overlaid);
    ins_jw_key(fc->w, "kind"); ins_jw_str(fc->w, is_dir ? "dir" : aster_prof_infer_kind(rel_path, mime));
    ins_jw_key(fc->w, "mime"); ins_jw_str(fc->w, mime);
    ins_jw_obj_end(fc->w);
    ++fc->count;
}

static void file_list_visitor(void *ctx, const char *rel_path, uint64_t size, bool is_dir)
{
    FileListCtx *fc = ctx;
    if (!rel_path || !rel_path[0] || fc->count >= fc->max_entries) return;
    bool overlaid = false;
    if (!is_dir && fc->owner) {
        bool deleted = false;
        uint64_t ov_size = 0u;
        if (resource_overlay_lookup(fc->owner, rel_path, &deleted, &ov_size)) {
            file_list_mark_seen(fc, rel_path);
            if (deleted) return;
            size = ov_size;
            overlaid = true;
        }
    }
    file_list_emit(fc, rel_path, size, is_dir, overlaid);
}

static void overlay_extra_visitor(void *ctx, const AsterOverlayEntry *entry)
{
    FileListCtx *fc = ctx;
    if (!entry || entry->deleted || !entry->path) return;
    if (file_list_was_seen(fc, entry->path)) return;
    file_list_emit(fc, entry->path, (uint64_t)entry->size, false, true);
}

static void collect_dom_assets(AsterInspector *ins, AsterNode *node, InsJsonWriter *w, uint32_t *count)
{
    if (!node || *count >= 256u) return;
    if (aster_node_type(node) == ASTER_NODE_ELEMENT && aster_node_name(node)) {
        const char *tag = aster_node_name(node);
        if (strcmp(tag, "img") == 0) {
            bool has_src = false;
            AsterStringView src = aster_node_attribute(node, "src", &has_src);
            AsterBitmap *bm = dom_image_bitmap(node);
            AsterImageSize bsz = bm ? aster_bitmap_natural_size(bm) : (AsterImageSize){0, 0};
            ins_jw_obj_begin(w);
            ins_jw_key(w, "kind"); ins_jw_str(w, "image");
            ins_jw_key(w, "tag"); ins_jw_str(w, "img");
            ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
            ins_jw_key(w, "url"); ins_jw_strn(w, has_src ? src.data : "", has_src ? src.length : 0u);
            ins_jw_key(w, "complete"); ins_jw_bool(w, dom_image_complete(node));
            ins_jw_key(w, "broken"); ins_jw_bool(w, dom_image_broken(node));
            ins_jw_key(w, "width"); ins_jw_u64(w, bsz.width);
            ins_jw_key(w, "height"); ins_jw_u64(w, bsz.height);
            ins_jw_obj_end(w);
            ++(*count);
        } else if (strcmp(tag, "link") == 0) {
            bool has_href = false, has_rel = false;
            AsterStringView href = aster_node_attribute(node, "href", &has_href);
            AsterStringView rel = aster_node_attribute(node, "rel", &has_rel);
            ins_jw_obj_begin(w);
            ins_jw_key(w, "kind"); ins_jw_str(w, "stylesheet");
            ins_jw_key(w, "tag"); ins_jw_str(w, "link");
            ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
            ins_jw_key(w, "rel"); ins_jw_strn(w, has_rel ? rel.data : "", has_rel ? rel.length : 0u);
            ins_jw_key(w, "url"); ins_jw_strn(w, has_href ? href.data : "", has_href ? href.length : 0u);
            ins_jw_obj_end(w);
            ++(*count);
        } else if (strcmp(tag, "style") == 0) {
            size_t len = 0;
            for (AsterNode *ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) {
                if (aster_node_type(ch) == ASTER_NODE_TEXT) len += aster_node_data(ch).length;
            }
            ins_jw_obj_begin(w);
            ins_jw_key(w, "kind"); ins_jw_str(w, "inline-style");
            ins_jw_key(w, "tag"); ins_jw_str(w, "style");
            ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
            ins_jw_key(w, "url"); ins_jw_str(w, "<inline style>");
            ins_jw_key(w, "bytes"); ins_jw_u64(w, len);
            ins_jw_obj_end(w);
            ++(*count);
        } else if (strcmp(tag, "script") == 0) {
            bool has_src = false;
            AsterStringView src = aster_node_attribute(node, "src", &has_src);
            size_t inline_len = 0;
            if (!has_src) {
                for (AsterNode *ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) {
                    if (aster_node_type(ch) == ASTER_NODE_TEXT) inline_len += aster_node_data(ch).length;
                }
            }
            ins_jw_obj_begin(w);
            ins_jw_key(w, "kind"); ins_jw_str(w, "script");
            ins_jw_key(w, "tag"); ins_jw_str(w, "script");
            ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
            ins_jw_key(w, "url");
            if (has_src) ins_jw_strn(w, src.data, src.length);
            else ins_jw_str(w, "<inline script>");
            if (!has_src) { ins_jw_key(w, "bytes"); ins_jw_u64(w, inline_len); }
            ins_jw_obj_end(w);
            ++(*count);
        } else if (strcmp(tag, "canvas") == 0) {
            ins_jw_obj_begin(w);
            ins_jw_key(w, "kind"); ins_jw_str(w, "canvas");
            ins_jw_key(w, "tag"); ins_jw_str(w, "canvas");
            ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
            ins_jw_key(w, "url"); ins_write_node_hint(w, node);
            ins_jw_obj_end(w);
            ++(*count);
        }
    }
    for (AsterNode *ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) {
        collect_dom_assets(ins, ch, w, count);
    }
}

static bool handle_resources_list(AsterInspector *ins, InsJsonWriter *w)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    const char *mounted = a ? aster_mounted_path(a) : NULL;
    bool is_archive = a ? resource_mounted_archive(a) : false;

    ins_jw_obj_begin(w);
    ins_jw_key(w, "mountedPath"); ins_jw_str(w, mounted ? mounted : "");
    ins_jw_key(w, "isArchive"); ins_jw_bool(w, is_archive);

    FileListCtx fc = { .owner = a, .w = w, .count = 0, .max_entries = 512u, .seen = NULL, .seen_count = 0u, .seen_cap = 0u };
    ins_jw_key(w, "files");
    ins_jw_arr_begin(w);
    if (a && mounted && mounted[0]) {
        if (is_archive) {
            (void)resource_list_archive(a, file_list_visitor, &fc);
        } else if (ins->transport.list_files) {
            (void)ins->transport.list_files(ins->transport.context, mounted, file_list_visitor, &fc);
        }
        (void)aster_overlay_list(a, overlay_extra_visitor, &fc);
    }
    ins_jw_arr_end(w);
    for (size_t i = 0u; i < fc.seen_count; ++i) free(fc.seen[i]);
    free(fc.seen);
    ins_jw_key(w, "fileCount"); ins_jw_u64(w, fc.count);
    ins_jw_key(w, "overlayCount"); ins_jw_u64(w, a ? aster_overlay_count(a) : 0u);

    uint32_t asset_count = 0;
    ins_jw_key(w, "assets");
    ins_jw_arr_begin(w);
    if (ins->view && ins->view->document) {
        collect_dom_assets(ins, aster_document_node(ins->view->document), w, &asset_count);
    }
    ins_jw_arr_end(w);
    ins_jw_key(w, "assetCount"); ins_jw_u64(w, asset_count);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_resources_read_file(AsterInspector *ins, const InsJsonVal *params,
                                       InsJsonWriter *w, int *err_code, const char **err_msg)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    if (!a) { *err_code = -32001; *err_msg = "no active runtime"; return true; }
    const char *path = NULL;
    size_t plen = 0;
    if (!ins_jp_str(ins_jp_get(params, "path"), &path, &plen) || !plen) {
        *err_code = -32602; *err_msg = "path string required"; return true;
    }
    int64_t max_bytes = 65536;
    (void)ins_jp_i64(ins_jp_get(params, "maxBytes"), &max_bytes);
    if (max_bytes < 1) max_bytes = 1;
    if (max_bytes > 524288) max_bytes = 524288;

    unsigned char *data = NULL;
    size_t size = 0;
    ins->prof.suppress_net = true;
    AsterStatus st = aster_resource_read_all(a, path, (size_t)max_bytes, &data, &size);
    ins->prof.suppress_net = false;
    if (st != ASTER_OK) {
        *err_code = (st == ASTER_NOT_FOUND) ? -32004 : -32000;
        *err_msg = aster_status_string(st);
        return true;
    }

    bool is_text = false;
    const char *mime = infer_mime_from_path(path, &is_text);
    if (is_text && data && memchr(data, 0, size) != NULL) {
        is_text = false;
    }

    ins_jw_obj_begin(w);
    ins_jw_key(w, "path"); ins_jw_strn(w, path, plen);
    ins_jw_key(w, "size"); ins_jw_u64(w, size);
    ins_jw_key(w, "mime"); ins_jw_str(w, mime);
    if (is_text) {
        ins_jw_key(w, "encoding"); ins_jw_str(w, "utf8");
        ins_jw_key(w, "text"); ins_jw_strn(w, data ? (const char *)data : "", size);
    } else {
        size_t b64_len = ((size + 2u) / 3u) * 4u;
        char *b64 = malloc(b64_len + 1u);
        if (!b64) {
            if (data) aster_free(a, data);
            *err_code = -32002; *err_msg = "out of memory"; return true;
        }
        if (size && data) aster_base64_encode((const uint8_t *)data, size, (uint8_t *)b64);
        b64[b64_len] = '\0';
        ins_jw_key(w, "encoding"); ins_jw_str(w, "base64");
        ins_jw_key(w, "dataBase64"); ins_jw_strn(w, b64, b64_len);
        free(b64);
    }
    ins_jw_obj_end(w);
    if (data) aster_free(a, data);
    return true;
}

bool ins_handle_resources_network(AsterInspector *ins, const char *method, const InsJsonVal *params,
                                  InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (strcmp(method, "Network.getLog") == 0) return handle_network_get_log(ins, params, w);
    if (strcmp(method, "Network.clear") == 0) return handle_network_clear(ins, w);
    if (strcmp(method, "Network.getPolicy") == 0) return handle_network_get_policy(ins, w);
    if (strcmp(method, "Resources.listFiles") == 0) return handle_resources_list(ins, w);
    if (strcmp(method, "Resources.readFile") == 0) return handle_resources_read_file(ins, params, w, err_code, err_msg);
    return false;
}
