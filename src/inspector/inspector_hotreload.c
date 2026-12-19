/* Aster | A S T E R | Remote Inspector file-level HotReload domain | 2026-12-14
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "resource_internal.h"
#include "pbt_format.h"
#include "base64.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    HOT_MAX_UPLOAD_BYTES = 16 * 1024 * 1024
};

typedef enum {
    HOT_APPLY_AUTO = 0,
    HOT_APPLY_CSS,
    HOT_APPLY_RELOAD,
    HOT_APPLY_NONE
} HotApplyMode;

static void sha256_to_hex(const uint8_t digest[32], char out[65])
{
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < 32u; ++i) {
        out[i * 2u] = hex[(digest[i] >> 4) & 0x0Fu];
        out[i * 2u + 1u] = hex[digest[i] & 0x0Fu];
    }
    out[64] = '\0';
}

static bool hex_eq_ci(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    }
    return true;
}

static bool is_valid_sha256_hex(const char *s, size_t n)
{
    if (!s || n != 64u) return false;
    for (size_t i = 0; i < 64u; ++i) {
        if (!isxdigit((unsigned char)s[i])) return false;
    }
    return true;
}

static AsterStatus normalize_rel_path(const char *path, size_t len, char **out)
{
    *out = NULL;
    if (!path || !len || path[0] == '/') return ASTER_INVALID;
    for (size_t i = 0; i < len; ++i) {
        if (path[i] == '\0' || path[i] == '\\') return ASTER_INVALID;
    }
    char *tmp = (char *)malloc(len + 1u);
    if (!tmp) return ASTER_NOMEM;
    memcpy(tmp, path, len);
    tmp[len] = '\0';
    if (strstr(tmp, "://")) {
        free(tmp);
        return ASTER_UNSUPPORTED;
    }
    char *s = (char *)malloc(len + 1u);
    if (!s) {
        free(tmp);
        return ASTER_NOMEM;
    }
    size_t used = 0u;
    for (size_t i = 0u; i < len;) {
        while (i < len && tmp[i] == '/') ++i;
        size_t first = i;
        while (i < len && tmp[i] != '/') ++i;
        size_t n = i - first;
        if (!n || (n == 1u && tmp[first] == '.')) continue;
        if (n == 2u && tmp[first] == '.' && tmp[first + 1u] == '.') {
            if (!used) {
                free(tmp);
                free(s);
                return ASTER_DENIED;
            }
            while (used && s[used - 1u] != '/') --used;
            if (used) --used;
            continue;
        }
        if (used) s[used++] = '/';
        memcpy(s + used, tmp + first, n);
        used += n;
    }
    free(tmp);
    s[used] = '\0';
    if (!used) {
        free(s);
        return ASTER_INVALID;
    }
    *out = s;
    return ASTER_OK;
}

static bool has_ci_suffix(const char *path, const char *suffix)
{
    if (!path || !suffix) return false;
    size_t plen = strlen(path), slen = strlen(suffix);
    if (plen < slen) return false;
    const char *tail = path + (plen - slen);
    for (size_t i = 0; i < slen; ++i) {
        if (tolower((unsigned char)tail[i]) != tolower((unsigned char)suffix[i])) return false;
    }
    return true;
}

static bool is_css_path(const char *path)
{
    return has_ci_suffix(path, ".css");
}

static bool parse_apply_mode(const InsJsonVal *v, HotApplyMode def_mode, HotApplyMode *out)
{
    *out = def_mode;
    if (!v) return true;
    const char *s = NULL;
    size_t n = 0u;
    if (!ins_jp_str(v, &s, &n)) return false;
    if (n == 4u && memcmp(s, "auto", 4u) == 0) { *out = HOT_APPLY_AUTO; return true; }
    if (n == 3u && memcmp(s, "css", 3u) == 0) { *out = HOT_APPLY_CSS; return true; }
    if (n == 6u && memcmp(s, "reload", 6u) == 0) { *out = HOT_APPLY_RELOAD; return true; }
    if (n == 4u && memcmp(s, "none", 4u) == 0) { *out = HOT_APPLY_NONE; return true; }
    return false;
}

static bool decode_base64_host(const char *src, size_t src_len, uint8_t **out_data, size_t *out_len)
{
    *out_data = NULL;
    *out_len = 0u;
    size_t cap = (src_len / 4u) * 3u + 4u;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf) return false;
    AsterBase64Decoder dec = {0};
    size_t len = 0u;
    for (size_t i = 0u; i < src_len; ++i) {
        int v = aster_base64_feed(&dec, (unsigned char)src[i]);
        if (v == ASTER_BASE64_INVALID) {
            free(buf);
            return false;
        }
        if (v >= 0) {
            if (len + 1u >= cap) {
                size_t ncap = cap * 2u;
                uint8_t *nb = (uint8_t *)realloc(buf, ncap);
                if (!nb) {
                    free(buf);
                    return false;
                }
                buf = nb;
                cap = ncap;
            }
            buf[len++] = (uint8_t)v;
        }
    }
    if (!aster_base64_finished(&dec)) {
        free(buf);
        return false;
    }
    buf[len] = 0u;
    *out_data = buf;
    *out_len = len;
    return true;
}

static bool extract_payload(const InsJsonVal *params, uint8_t **out_data, size_t *out_len,
                            int *err_code, const char **err_msg)
{
    *out_data = NULL;
    *out_len = 0u;
    const InsJsonVal *b64_v = ins_jp_get(params, "dataBase64");
    const InsJsonVal *txt_v = ins_jp_get(params, "text");
    if (b64_v) {
        const char *b64 = NULL;
        size_t b64_len = 0u;
        if (!ins_jp_str(b64_v, &b64, &b64_len)) {
            *err_code = -32602;
            *err_msg = "dataBase64 must be a string";
            return false;
        }
        if (!decode_base64_host(b64, b64_len, out_data, out_len)) {
            *err_code = -32602;
            *err_msg = "invalid base64 payload";
            return false;
        }
        return true;
    }
    if (txt_v) {
        const char *txt = NULL;
        size_t txt_len = 0u;
        if (!ins_jp_str(txt_v, &txt, &txt_len)) {
            *err_code = -32602;
            *err_msg = "text must be a string";
            return false;
        }
        uint8_t *buf = (uint8_t *)malloc(txt_len + 1u);
        if (!buf) {
            *err_code = -32002;
            *err_msg = "out of memory";
            return false;
        }
        if (txt_len) memcpy(buf, txt, txt_len);
        buf[txt_len] = 0u;
        *out_data = buf;
        *out_len = txt_len;
        return true;
    }
    *err_code = -32602;
    *err_msg = "either text or dataBase64 is required";
    return false;
}

static bool attr_has_ci_word(AsterStringView v, const char *word)
{
    size_t wl = strlen(word);
    size_t i = 0u;
    while (i < v.length) {
        while (i < v.length && isspace((unsigned char)v.data[i])) ++i;
        size_t start = i;
        while (i < v.length && !isspace((unsigned char)v.data[i])) ++i;
        if (i - start == wl && hex_eq_ci(v.data + start, word, wl)) return true;
    }
    return false;
}

static AsterNode *find_head_or_root(AsterDocument *doc)
{
    if (!doc) return NULL;
    AsterNode *html_n = NULL;
    for (AsterNode *n = doc->nodes; n; n = n->all_next) {
        if (aster_node_type(n) != ASTER_NODE_ELEMENT || !aster_node_name(n)) continue;
        if (strcmp(aster_node_name(n), "head") == 0) return n;
        if (!html_n && strcmp(aster_node_name(n), "html") == 0) html_n = n;
    }
    return html_n ? html_n : aster_document_node(doc);
}

static bool link_matches_path(Aster *a, AsterDocument *doc, AsterStringView href, const char *norm_path)
{
    if (!href.data || !href.length || !norm_path) return false;
    size_t clean_len = href.length;
    for (size_t i = 0u; i < href.length; ++i) {
        if (href.data[i] == '?' || href.data[i] == '#') {
            clean_len = i;
            break;
        }
    }
    if (!clean_len) return false;

    char *href_z = (char *)malloc(clean_len + 1u);
    if (!href_z) return false;
    memcpy(href_z, href.data, clean_len);
    href_z[clean_len] = '\0';

    bool matched = false;
    char *doc_url = NULL;
    if (a && doc && aster_document_current_url(doc, &doc_url) == ASTER_OK && doc_url) {
        char *resolved = NULL;
        bool remote = false;
        if (aster_resource_resolve(a, doc_url, href_z, &resolved, &remote) == ASTER_OK && resolved) {
            if (!remote) {
                char *local = NULL;
                if (resource_local_path(a, resolved, &local) == ASTER_OK && local) {
                    char *lnorm = NULL;
                    if (normalize_rel_path(local, strlen(local), &lnorm) == ASTER_OK && lnorm) {
                        matched = (strcmp(lnorm, norm_path) == 0);
                        free(lnorm);
                    }
                    aster_free(a, local);
                }
            }
            aster_free(a, resolved);
        }
        aster_free(a, doc_url);
    }

    if (!matched) {
        const char *p = href_z;
        while (*p == '/') ++p;
        char *hnorm = NULL;
        if (normalize_rel_path(p, strlen(p), &hnorm) == ASTER_OK && hnorm) {
            matched = (strcmp(hnorm, norm_path) == 0);
            free(hnorm);
        }
    }
    free(href_z);
    return matched;
}

static AsterStatus set_style_text(AsterDocument *doc, AsterNode *style_node,
                                  const char *css_text, size_t css_len)
{
    AsterNode *ch = aster_node_first_child(style_node);
    if (ch && aster_node_type(ch) == ASTER_NODE_TEXT && !aster_node_next_sibling(ch)) {
        return aster_node_set_data(ch, css_text, css_len);
    }
    while ((ch = aster_node_first_child(style_node)) != NULL) {
        (void)aster_node_remove(ch);
    }
    AsterNode *tn = NULL;
    AsterStatus st = aster_node_create(doc, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL,
                                       css_text, css_len, &tn);
    if (st != ASTER_OK || !tn) return st != ASTER_OK ? st : ASTER_NOMEM;
    st = aster_node_insert(style_node, tn, NULL);
    aster_node_release(tn);
    return st;
}

static AsterStatus hot_swap_css_live(AsterView *v, const char *norm_path,
                                     const char *css_text, size_t css_len,
                                     bool force_inject, uint32_t *out_matched)
{
    *out_matched = 0u;
    if (!v || !v->document || !norm_path) return ASTER_INVALID;
    AsterDocument *doc = v->document;
    size_t path_len = strlen(norm_path);
    AsterStatus st = ASTER_OK;

    /* Collect matching <link rel="stylesheet"> nodes first to avoid mutating while walking. */
    AsterNode *links[32];
    uint32_t link_count = 0u;
    for (AsterNode *n = doc->nodes; n && link_count < 32u; n = n->all_next) {
        if (aster_node_type(n) != ASTER_NODE_ELEMENT || !aster_node_name(n)) continue;
        if (strcmp(aster_node_name(n), "link") != 0) continue;
        bool has_rel = false, has_href = false;
        AsterStringView rel = aster_node_attribute(n, "rel", &has_rel);
        AsterStringView href = aster_node_attribute(n, "href", &has_href);
        if (!has_rel || !has_href || !attr_has_ci_word(rel, "stylesheet")) continue;
        if (link_matches_path(v->owner, doc, href, norm_path)) {
            links[link_count++] = n;
        }
    }

    for (uint32_t i = 0u; i < link_count; ++i) {
        AsterNode *link = links[i];
        (void)aster_node_set_attribute(link, "disabled", "", 0u);
        (void)aster_node_set_attribute(link, "data-aster-hotreload-disabled", norm_path, path_len);

        AsterNode *style = NULL;
        AsterNode *next = aster_node_next_sibling(link);
        if (next && aster_node_type(next) == ASTER_NODE_ELEMENT && aster_node_name(next) &&
            strcmp(aster_node_name(next), "style") == 0) {
            bool has_hr = false;
            AsterStringView hr = aster_node_attribute(next, "data-aster-hotreload", &has_hr);
            if (has_hr && hr.length == path_len && memcmp(hr.data, norm_path, path_len) == 0) {
                style = next;
            }
        }
        if (!style) {
            st = aster_node_create(doc, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "style", NULL, 0u, &style);
            if (st != ASTER_OK || !style) return st != ASTER_OK ? st : ASTER_NOMEM;
            (void)aster_node_set_attribute(style, "data-aster-hotreload", norm_path, path_len);
            AsterNode *parent = aster_node_parent(link);
            st = aster_node_insert(parent ? parent : find_head_or_root(doc), style, aster_node_next_sibling(link));
            aster_node_release(style);
            if (st != ASTER_OK) return st;
        }
        st = set_style_text(doc, style, css_text, css_len);
        if (st != ASTER_OK) return st;
        ++(*out_matched);
    }

    /* Also update any standalone <style data-aster-hotreload="<norm_path>"> or inject if forced. */
    if (*out_matched == 0u) {
        AsterNode *existing = NULL;
        for (AsterNode *n = doc->nodes; n; n = n->all_next) {
            if (aster_node_type(n) != ASTER_NODE_ELEMENT || !aster_node_name(n)) continue;
            if (strcmp(aster_node_name(n), "style") != 0) continue;
            bool has_hr = false;
            AsterStringView hr = aster_node_attribute(n, "data-aster-hotreload", &has_hr);
            if (has_hr && hr.length == path_len && memcmp(hr.data, norm_path, path_len) == 0) {
                existing = n;
                break;
            }
        }
        if (existing) {
            st = set_style_text(doc, existing, css_text, css_len);
            if (st != ASTER_OK) return st;
            *out_matched = 1u;
        } else if (force_inject) {
            AsterNode *style = NULL;
            st = aster_node_create(doc, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "style", NULL, 0u, &style);
            if (st != ASTER_OK || !style) return st != ASTER_OK ? st : ASTER_NOMEM;
            (void)aster_node_set_attribute(style, "data-aster-hotreload", norm_path, path_len);
            st = aster_node_insert(find_head_or_root(doc), style, NULL);
            aster_node_release(style);
            if (st != ASTER_OK) return st;
            st = set_style_text(doc, style, css_text, css_len);
            if (st != ASTER_OK) return st;
            *out_matched = 1u;
        }
    }

    if (*out_matched > 0u) {
        (void)css_document_resources_update(doc);
        css_document_style_invalidate(v->styles);
        v->dirty = true;
        (void)aster_view_update(v);
    }
    return ASTER_OK;
}

static uint32_t revert_css_live(AsterView *v, const char *norm_path, bool tombstone)
{
    if (!v || !v->document) return 0u;
    AsterDocument *doc = v->document;
    size_t path_len = norm_path ? strlen(norm_path) : 0u;
    uint32_t touched = 0u;

    AsterNode *remove_list[32];
    uint32_t remove_count = 0u;
    for (AsterNode *n = doc->nodes; n; n = n->all_next) {
        if (aster_node_type(n) != ASTER_NODE_ELEMENT || !aster_node_name(n)) continue;
        const char *tag = aster_node_name(n);
        if (strcmp(tag, "style") == 0) {
            bool has_hr = false;
            AsterStringView hr = aster_node_attribute(n, "data-aster-hotreload", &has_hr);
            if (has_hr && (!norm_path || (hr.length == path_len && memcmp(hr.data, norm_path, path_len) == 0))) {
                if (remove_count < 32u) remove_list[remove_count++] = n;
            }
        } else if (strcmp(tag, "link") == 0) {
            bool has_dis = false;
            AsterStringView hr = aster_node_attribute(n, "data-aster-hotreload-disabled", &has_dis);
            if (has_dis && (!norm_path || (hr.length == path_len && memcmp(hr.data, norm_path, path_len) == 0))) {
                if (!tombstone) {
                    (void)aster_node_remove_attribute(n, "disabled");
                    (void)aster_node_remove_attribute(n, "data-aster-hotreload-disabled");
                }
                ++touched;
            } else if (tombstone && norm_path) {
                bool has_rel = false, has_href = false;
                AsterStringView rel = aster_node_attribute(n, "rel", &has_rel);
                AsterStringView href = aster_node_attribute(n, "href", &has_href);
                if (has_rel && has_href && attr_has_ci_word(rel, "stylesheet") &&
                    link_matches_path(v->owner, doc, href, norm_path)) {
                    (void)aster_node_set_attribute(n, "disabled", "", 0u);
                    (void)aster_node_set_attribute(n, "data-aster-hotreload-disabled", norm_path, path_len);
                    ++touched;
                }
            }
        }
    }

    for (uint32_t i = 0u; i < remove_count; ++i) {
        (void)aster_node_remove(remove_list[i]);
        ++touched;
    }

    if (touched > 0u) {
        (void)css_document_resources_update(doc);
        css_document_style_invalidate(v->styles);
        v->dirty = true;
        (void)aster_view_update(v);
    }
    return touched;
}

typedef struct {
    const char *op;
    const char *path;
    size_t size;
    const char *sha256;
    const char *action;
    bool reloaded;
    bool persisted;
} HotEventInfo;

static void write_hot_event(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    const HotEventInfo *ev = (const HotEventInfo *)user;
    Aster *a = ins->view ? ins->view->owner : NULL;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "op"); ins_jw_str(w, ev->op ? ev->op : "put");
    if (ev->path) { ins_jw_key(w, "path"); ins_jw_str(w, ev->path); }
    ins_jw_key(w, "size"); ins_jw_u64(w, ev->size);
    if (ev->sha256 && ev->sha256[0]) { ins_jw_key(w, "sha256"); ins_jw_str(w, ev->sha256); }
    ins_jw_key(w, "action"); ins_jw_str(w, ev->action ? ev->action : "none");
    ins_jw_key(w, "reloaded"); ins_jw_bool(w, ev->reloaded);
    ins_jw_key(w, "persisted"); ins_jw_bool(w, ev->persisted);
    ins_jw_key(w, "overlayCount"); ins_jw_u64(w, a ? aster_overlay_count(a) : 0u);
    ins_jw_key(w, "overlayBytes"); ins_jw_u64(w, a ? aster_overlay_bytes(a) : 0u);
    ins_jw_obj_end(w);
}

static bool commit_put_file(AsterInspector *ins, const char *norm_path,
                            const uint8_t *data, size_t size,
                            const char *expected_sha256, bool persist,
                            HotApplyMode apply_mode, InsJsonWriter *w,
                            int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    Aster *a = v ? v->owner : NULL;
    if (!v || !a) {
        *err_code = -32001;
        *err_msg = "no active runtime";
        return true;
    }

    uint8_t digest[32];
    char hex[65];
    pbt_sha256(size ? (const void *)data : (const void *)"", size, digest);
    sha256_to_hex(digest, hex);
    if (expected_sha256 && expected_sha256[0]) {
        if (!is_valid_sha256_hex(expected_sha256, strlen(expected_sha256)) ||
            !hex_eq_ci(expected_sha256, hex, 64u)) {
            *err_code = -32005;
            *err_msg = "sha256 mismatch";
            return true;
        }
    }

    AsterStatus st = aster_overlay_put(a, norm_path, data, size);
    if (st != ASTER_OK) {
        *err_code = (st == ASTER_DENIED) ? -32003 : -32000;
        *err_msg = aster_status_string(st);
        return true;
    }

    bool persisted = false;
    if (persist && !resource_mounted_archive(a) && ins->transport.write_file) {
        const char *root = aster_mounted_path(a);
        if (root && root[0]) {
            AsterStatus wst = ins->transport.write_file(ins->transport.context, root, norm_path, data, size);
            if (wst == ASTER_OK) persisted = true;
            else {
                *err_code = (wst == ASTER_DENIED) ? -32003 : -32000;
                *err_msg = aster_status_string(wst);
                return true;
            }
        }
    }

    const char *action = "staged";
    bool reloaded = false;
    uint32_t matched_sheets = 0u;

    if (apply_mode == HOT_APPLY_CSS || (apply_mode == HOT_APPLY_AUTO && is_css_path(norm_path))) {
        bool force_inject = (apply_mode == HOT_APPLY_CSS);
        AsterStatus cst = hot_swap_css_live(v, norm_path, (const char *)data, size, force_inject, &matched_sheets);
        if (cst != ASTER_OK) {
            *err_code = -32000;
            *err_msg = aster_status_string(cst);
            return true;
        }
        if (matched_sheets > 0u) {
            action = "css-hot-swap";
        } else if (apply_mode == HOT_APPLY_AUTO && v->document) {
            /* CSS not directly linked (e.g. @import): reload cleanly so it takes effect. */
            AsterStatus rst = dom_location_write(v->document, LOC_RELOAD, "");
            if (rst == ASTER_OK || rst == ASTER_UNSUPPORTED) {
                action = "page-reload";
                reloaded = true;
            }
        }
    } else if (apply_mode == HOT_APPLY_RELOAD || apply_mode == HOT_APPLY_AUTO) {
        if (v->document) {
            AsterStatus rst = dom_location_write(v->document, LOC_RELOAD, "");
            if (rst != ASTER_OK && rst != ASTER_UNSUPPORTED) {
                *err_code = -32000;
                *err_msg = aster_status_string(rst);
                return true;
            }
            action = "page-reload";
            reloaded = true;
        }
    }

    HotEventInfo ev = {
        .op = "put",
        .path = norm_path,
        .size = size,
        .sha256 = hex,
        .action = action,
        .reloaded = reloaded,
        .persisted = persisted
    };
    ins_send_event(ins, INS_SUB_PAGE | INS_SUB_HOTRELOAD, "HotReload.updated", write_hot_event, &ev);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "path"); ins_jw_str(w, norm_path);
    ins_jw_key(w, "size"); ins_jw_u64(w, size);
    ins_jw_key(w, "sha256"); ins_jw_str(w, hex);
    ins_jw_key(w, "persisted"); ins_jw_bool(w, persisted);
    ins_jw_key(w, "action"); ins_jw_str(w, action);
    ins_jw_key(w, "reloaded"); ins_jw_bool(w, reloaded);
    ins_jw_key(w, "matchedSheets"); ins_jw_u64(w, matched_sheets);
    ins_jw_key(w, "overlayCount"); ins_jw_u64(w, aster_overlay_count(a));
    ins_jw_key(w, "overlayBytes"); ins_jw_u64(w, aster_overlay_bytes(a));
    ins_jw_obj_end(w);
    return true;
}

static bool handle_hot_put_file(AsterInspector *ins, const InsJsonVal *params,
                                InsJsonWriter *w, int *err_code, const char **err_msg)
{
    const char *raw_path = NULL;
    size_t plen = 0u;
    if (!ins_jp_str(ins_jp_get(params, "path"), &raw_path, &plen) || !plen) {
        *err_code = -32602;
        *err_msg = "path string required";
        return true;
    }
    char *norm = NULL;
    AsterStatus nst = normalize_rel_path(raw_path, plen, &norm);
    if (nst != ASTER_OK) {
        *err_code = (nst == ASTER_DENIED) ? -32003 : -32602;
        *err_msg = "invalid or unsafe relative path";
        return true;
    }

    uint8_t *data = NULL;
    size_t size = 0u;
    if (!extract_payload(params, &data, &size, err_code, err_msg)) {
        free(norm);
        return true;
    }

    const char *sha = NULL;
    size_t sha_len = 0u;
    char sha_buf[65] = {0};
    if (ins_jp_str(ins_jp_get(params, "sha256"), &sha, &sha_len) && sha_len > 0u) {
        if (!is_valid_sha256_hex(sha, sha_len)) {
            free(data);
            free(norm);
            *err_code = -32602;
            *err_msg = "sha256 must be 64 hex characters";
            return true;
        }
        memcpy(sha_buf, sha, 64u);
        sha_buf[64] = '\0';
    }

    bool persist = false;
    (void)ins_jp_bool(ins_jp_get(params, "persist"), &persist);

    HotApplyMode apply_mode = HOT_APPLY_AUTO;
    if (!parse_apply_mode(ins_jp_get(params, "apply"), HOT_APPLY_AUTO, &apply_mode)) {
        free(data);
        free(norm);
        *err_code = -32602;
        *err_msg = "apply must be auto|css|reload|none";
        return true;
    }

    bool ok = commit_put_file(ins, norm, data, size, sha_buf[0] ? sha_buf : NULL,
                              persist, apply_mode, w, err_code, err_msg);
    free(data);
    free(norm);
    return ok;
}

static void upload_reset(InsHotUpload *u)
{
    if (!u) return;
    free(u->path);
    free(u->data);
    memset(u, 0, sizeof(*u));
}

static InsHotUpload *upload_find(AsterInspector *ins, uint32_t id)
{
    if (!ins || !id) return NULL;
    for (size_t i = 0u; i < INS_MAX_HOT_UPLOADS; ++i) {
        if (ins->uploads[i].active && ins->uploads[i].id == id) return &ins->uploads[i];
    }
    return NULL;
}

static bool handle_hot_begin_file(AsterInspector *ins, const InsJsonVal *params,
                                  InsJsonWriter *w, int *err_code, const char **err_msg)
{
    const char *raw_path = NULL;
    size_t plen = 0u;
    if (!ins_jp_str(ins_jp_get(params, "path"), &raw_path, &plen) || !plen) {
        *err_code = -32602;
        *err_msg = "path string required";
        return true;
    }
    char *norm = NULL;
    AsterStatus nst = normalize_rel_path(raw_path, plen, &norm);
    if (nst != ASTER_OK) {
        *err_code = (nst == ASTER_DENIED) ? -32003 : -32602;
        *err_msg = "invalid or unsafe relative path";
        return true;
    }

    InsHotUpload *slot = NULL;
    for (size_t i = 0u; i < INS_MAX_HOT_UPLOADS; ++i) {
        if (!ins->uploads[i].active) { slot = &ins->uploads[i]; break; }
    }
    if (!slot) {
        free(norm);
        *err_code = -32000;
        *err_msg = "too many concurrent hot-reload uploads";
        return true;
    }

    int64_t total_bytes = -1;
    if (ins_jp_i64(ins_jp_get(params, "totalBytes"), &total_bytes)) {
        if (total_bytes < 0 || total_bytes > HOT_MAX_UPLOAD_BYTES) {
            free(norm);
            *err_code = -32602;
            *err_msg = "totalBytes out of range (0..16 MiB)";
            return true;
        }
    }

    const char *sha = NULL;
    size_t sha_len = 0u;
    if (ins_jp_str(ins_jp_get(params, "sha256"), &sha, &sha_len) && sha_len > 0u) {
        if (!is_valid_sha256_hex(sha, sha_len)) {
            free(norm);
            *err_code = -32602;
            *err_msg = "sha256 must be 64 hex characters";
            return true;
        }
        memcpy(slot->sha256_hex, sha, 64u);
        slot->sha256_hex[64] = '\0';
        slot->has_sha256 = true;
    }

    uint32_t id = ++ins->next_upload_id;
    if (!id) id = ++ins->next_upload_id;
    slot->active = true;
    slot->id = id;
    slot->path = norm;
    if (total_bytes >= 0) {
        slot->has_expected_bytes = true;
        slot->expected_bytes = (uint64_t)total_bytes;
        if (total_bytes > 0) {
            slot->data = (uint8_t *)malloc((size_t)total_bytes + 1u);
            if (slot->data) slot->cap = (size_t)total_bytes + 1u;
        }
    }

    ins_jw_obj_begin(w);
    ins_jw_key(w, "uploadId"); ins_jw_u64(w, id);
    ins_jw_key(w, "path"); ins_jw_str(w, norm);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_hot_write_chunk(AsterInspector *ins, const InsJsonVal *params,
                                   InsJsonWriter *w, int *err_code, const char **err_msg)
{
    int64_t uid = 0;
    if (!ins_jp_i64(ins_jp_get(params, "uploadId"), &uid) || uid <= 0) {
        *err_code = -32602;
        *err_msg = "valid uploadId required";
        return true;
    }
    InsHotUpload *slot = upload_find(ins, (uint32_t)uid);
    if (!slot) {
        *err_code = -32004;
        *err_msg = "uploadId not found";
        return true;
    }

    uint8_t *chunk = NULL;
    size_t clen = 0u;
    if (!extract_payload(params, &chunk, &clen, err_code, err_msg)) return true;

    if (clen > (size_t)HOT_MAX_UPLOAD_BYTES || slot->len > (size_t)HOT_MAX_UPLOAD_BYTES - clen) {
        free(chunk);
        *err_code = -32000;
        *err_msg = "upload exceeds 16 MiB limit";
        return true;
    }
    size_t need = slot->len + clen + 1u;
    if (need > slot->cap) {
        size_t ncap = slot->cap ? slot->cap * 2u : 4096u;
        while (ncap < need) ncap *= 2u;
        uint8_t *nb = (uint8_t *)realloc(slot->data, ncap);
        if (!nb) {
            free(chunk);
            *err_code = -32002;
            *err_msg = "out of memory";
            return true;
        }
        slot->data = nb;
        slot->cap = ncap;
    }
    if (clen) memcpy(slot->data + slot->len, chunk, clen);
    slot->len += clen;
    slot->data[slot->len] = 0u;
    free(chunk);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "uploadId"); ins_jw_u64(w, slot->id);
    ins_jw_key(w, "receivedBytes"); ins_jw_u64(w, slot->len);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_hot_commit_file(AsterInspector *ins, const InsJsonVal *params,
                                   InsJsonWriter *w, int *err_code, const char **err_msg)
{
    int64_t uid = 0;
    if (!ins_jp_i64(ins_jp_get(params, "uploadId"), &uid) || uid <= 0) {
        *err_code = -32602;
        *err_msg = "valid uploadId required";
        return true;
    }
    InsHotUpload *slot = upload_find(ins, (uint32_t)uid);
    if (!slot) {
        *err_code = -32004;
        *err_msg = "uploadId not found";
        return true;
    }
    if (slot->has_expected_bytes && slot->len != slot->expected_bytes) {
        upload_reset(slot);
        *err_code = -32005;
        *err_msg = "received byte count does not match totalBytes";
        return true;
    }

    bool persist = false;
    (void)ins_jp_bool(ins_jp_get(params, "persist"), &persist);
    HotApplyMode apply_mode = HOT_APPLY_AUTO;
    if (!parse_apply_mode(ins_jp_get(params, "apply"), HOT_APPLY_AUTO, &apply_mode)) {
        *err_code = -32602;
        *err_msg = "apply must be auto|css|reload|none";
        return true;
    }

    const uint8_t empty = 0u;
    bool ok = commit_put_file(ins, slot->path, slot->data ? slot->data : &empty, slot->len,
                              slot->has_sha256 ? slot->sha256_hex : NULL,
                              persist, apply_mode, w, err_code, err_msg);
    upload_reset(slot);
    return ok;
}

static bool handle_hot_abort_file(AsterInspector *ins, const InsJsonVal *params,
                                  InsJsonWriter *w, int *err_code, const char **err_msg)
{
    int64_t uid = 0;
    if (!ins_jp_i64(ins_jp_get(params, "uploadId"), &uid) || uid <= 0) {
        *err_code = -32602;
        *err_msg = "valid uploadId required";
        return true;
    }
    InsHotUpload *slot = upload_find(ins, (uint32_t)uid);
    bool aborted = false;
    if (slot) {
        upload_reset(slot);
        aborted = true;
    }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "aborted"); ins_jw_bool(w, aborted);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_hot_delete_file(AsterInspector *ins, const InsJsonVal *params,
                                   InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    Aster *a = v ? v->owner : NULL;
    if (!v || !a) {
        *err_code = -32001;
        *err_msg = "no active runtime";
        return true;
    }
    const char *raw_path = NULL;
    size_t plen = 0u;
    if (!ins_jp_str(ins_jp_get(params, "path"), &raw_path, &plen) || !plen) {
        *err_code = -32602;
        *err_msg = "path string required";
        return true;
    }
    char *norm = NULL;
    AsterStatus nst = normalize_rel_path(raw_path, plen, &norm);
    if (nst != ASTER_OK) {
        *err_code = (nst == ASTER_DENIED) ? -32003 : -32602;
        *err_msg = "invalid or unsafe relative path";
        return true;
    }

    bool tombstone = false, persist = false;
    (void)ins_jp_bool(ins_jp_get(params, "tombstone"), &tombstone);
    (void)ins_jp_bool(ins_jp_get(params, "persist"), &persist);
    HotApplyMode apply_mode = HOT_APPLY_AUTO;
    if (!parse_apply_mode(ins_jp_get(params, "apply"), HOT_APPLY_AUTO, &apply_mode)) {
        free(norm);
        *err_code = -32602;
        *err_msg = "apply must be auto|css|reload|none";
        return true;
    }

    AsterStatus st = aster_overlay_delete(a, norm, tombstone);
    bool existed = (st == ASTER_OK);
    if (st != ASTER_OK && st != ASTER_NOT_FOUND) {
        free(norm);
        *err_code = (st == ASTER_DENIED) ? -32003 : -32000;
        *err_msg = aster_status_string(st);
        return true;
    }

    bool persisted = false;
    if (persist && tombstone && !resource_mounted_archive(a) && ins->transport.delete_file) {
        const char *root = aster_mounted_path(a);
        if (root && root[0]) {
            AsterStatus dst = ins->transport.delete_file(ins->transport.context, root, norm);
            if (dst == ASTER_OK) persisted = true;
            else if (dst != ASTER_NOT_FOUND) {
                free(norm);
                *err_code = (dst == ASTER_DENIED) ? -32003 : -32000;
                *err_msg = aster_status_string(dst);
                return true;
            }
        }
    }

    const char *action = "none";
    bool reloaded = false;
    if (apply_mode == HOT_APPLY_CSS || (apply_mode == HOT_APPLY_AUTO && is_css_path(norm))) {
        uint32_t touched = revert_css_live(v, norm, tombstone);
        if (touched > 0u) {
            action = tombstone ? "css-disabled" : "css-reverted";
        } else if (apply_mode == HOT_APPLY_AUTO && v->document && (existed || tombstone)) {
            AsterStatus rst = dom_location_write(v->document, LOC_RELOAD, "");
            if (rst == ASTER_OK || rst == ASTER_UNSUPPORTED) {
                action = "page-reload";
                reloaded = true;
            }
        }
    } else if (apply_mode == HOT_APPLY_RELOAD || (apply_mode == HOT_APPLY_AUTO && (existed || tombstone))) {
        if (v->document) {
            AsterStatus rst = dom_location_write(v->document, LOC_RELOAD, "");
            if (rst == ASTER_OK || rst == ASTER_UNSUPPORTED) {
                action = "page-reload";
                reloaded = true;
            }
        }
    }

    HotEventInfo ev = {
        .op = tombstone ? "delete" : "revert",
        .path = norm,
        .size = 0u,
        .sha256 = NULL,
        .action = action,
        .reloaded = reloaded,
        .persisted = persisted
    };
    ins_send_event(ins, INS_SUB_PAGE | INS_SUB_HOTRELOAD, "HotReload.updated", write_hot_event, &ev);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "path"); ins_jw_str(w, norm);
    ins_jw_key(w, "existed"); ins_jw_bool(w, existed);
    ins_jw_key(w, "tombstone"); ins_jw_bool(w, tombstone);
    ins_jw_key(w, "persisted"); ins_jw_bool(w, persisted);
    ins_jw_key(w, "action"); ins_jw_str(w, action);
    ins_jw_key(w, "reloaded"); ins_jw_bool(w, reloaded);
    ins_jw_key(w, "overlayCount"); ins_jw_u64(w, aster_overlay_count(a));
    ins_jw_key(w, "overlayBytes"); ins_jw_u64(w, aster_overlay_bytes(a));
    ins_jw_obj_end(w);
    free(norm);
    return true;
}

static void list_overlay_cb(void *ctx, const AsterOverlayEntry *entry)
{
    InsJsonWriter *w = (InsJsonWriter *)ctx;
    char hex[65];
    sha256_to_hex(entry->sha256, hex);
    ins_jw_obj_begin(w);
    ins_jw_key(w, "path"); ins_jw_str(w, entry->path);
    ins_jw_key(w, "size"); ins_jw_u64(w, entry->size);
    ins_jw_key(w, "deleted"); ins_jw_bool(w, entry->deleted);
    ins_jw_key(w, "sha256"); ins_jw_str(w, entry->deleted ? "" : hex);
    ins_jw_obj_end(w);
}

static bool handle_hot_list(AsterInspector *ins, InsJsonWriter *w)
{
    Aster *a = ins->view ? ins->view->owner : NULL;
    const char *mounted = a ? aster_mounted_path(a) : NULL;
    bool is_archive = a ? resource_mounted_archive(a) : false;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "mountedPath"); ins_jw_str(w, mounted ? mounted : "");
    ins_jw_key(w, "isArchive"); ins_jw_bool(w, is_archive);
    ins_jw_key(w, "persistSupported"); ins_jw_bool(w, !is_archive && ins->transport.write_file != NULL);
    ins_jw_key(w, "count"); ins_jw_u64(w, a ? aster_overlay_count(a) : 0u);
    ins_jw_key(w, "bytes"); ins_jw_u64(w, a ? aster_overlay_bytes(a) : 0u);
    ins_jw_key(w, "entries");
    ins_jw_arr_begin(w);
    if (a) (void)aster_overlay_list(a, list_overlay_cb, w);
    ins_jw_arr_end(w);
    ins_jw_obj_end(w);
    return true;
}

typedef struct {
    bool has_non_css;
    bool has_any;
} ClearScan;

static void clear_scan_cb(void *ctx, const AsterOverlayEntry *entry)
{
    ClearScan *cs = (ClearScan *)ctx;
    cs->has_any = true;
    if (!is_css_path(entry->path)) cs->has_non_css = true;
}

static bool handle_hot_clear(AsterInspector *ins, const InsJsonVal *params,
                             InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    Aster *a = v ? v->owner : NULL;
    if (!v || !a) {
        *err_code = -32001;
        *err_msg = "no active runtime";
        return true;
    }
    HotApplyMode apply_mode = HOT_APPLY_AUTO;
    if (!parse_apply_mode(ins_jp_get(params, "apply"), HOT_APPLY_AUTO, &apply_mode)) {
        *err_code = -32602;
        *err_msg = "apply must be auto|css|reload|none";
        return true;
    }

    ClearScan cs = {0};
    (void)aster_overlay_list(a, clear_scan_cb, &cs);
    size_t cleared_count = aster_overlay_count(a);
    aster_overlay_clear(a);

    const char *action = "none";
    bool reloaded = false;
    if (apply_mode == HOT_APPLY_CSS || (apply_mode == HOT_APPLY_AUTO && !cs.has_non_css)) {
        uint32_t touched = revert_css_live(v, NULL, false);
        if (touched > 0u) action = "css-reverted";
    } else if (apply_mode == HOT_APPLY_RELOAD || (apply_mode == HOT_APPLY_AUTO && cs.has_any)) {
        (void)revert_css_live(v, NULL, false);
        if (v->document) {
            AsterStatus rst = dom_location_write(v->document, LOC_RELOAD, "");
            if (rst == ASTER_OK || rst == ASTER_UNSUPPORTED) {
                action = "page-reload";
                reloaded = true;
            }
        }
    }

    HotEventInfo ev = {
        .op = "clear",
        .path = NULL,
        .size = 0u,
        .sha256 = NULL,
        .action = action,
        .reloaded = reloaded,
        .persisted = false
    };
    ins_send_event(ins, INS_SUB_PAGE | INS_SUB_HOTRELOAD, "HotReload.updated", write_hot_event, &ev);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "clearedCount"); ins_jw_u64(w, cleared_count);
    ins_jw_key(w, "action"); ins_jw_str(w, action);
    ins_jw_key(w, "reloaded"); ins_jw_bool(w, reloaded);
    ins_jw_obj_end(w);
    return true;
}

typedef struct {
    AsterView *v;
    bool need_reload;
    uint32_t matched_sheets;
} ApplyBatchCtx;

static void apply_single_path(AsterInspector *ins, ApplyBatchCtx *bc, const char *norm_path,
                              HotApplyMode mode)
{
    Aster *a = bc->v->owner;
    bool deleted = false;
    uint64_t sz = 0u;
    bool has_ov = resource_overlay_lookup(a, norm_path, &deleted, &sz);
    if (mode == HOT_APPLY_RELOAD) {
        bc->need_reload = true;
        return;
    }
    if (mode == HOT_APPLY_CSS || (mode == HOT_APPLY_AUTO && is_css_path(norm_path))) {
        if (has_ov && deleted) {
            uint32_t t = revert_css_live(bc->v, norm_path, true);
            if (t > 0u) bc->matched_sheets += t;
            else if (mode == HOT_APPLY_AUTO) bc->need_reload = true;
            return;
        }
        unsigned char *data = NULL;
        size_t len = 0u;
        ins->prof.suppress_net = true;
        AsterStatus st = aster_resource_read_all(a, norm_path, 2u * 1024u * 1024u, &data, &len);
        ins->prof.suppress_net = false;
        if (st == ASTER_OK && data) {
            uint32_t m = 0u;
            if (hot_swap_css_live(bc->v, norm_path, (const char *)data, len,
                                  mode == HOT_APPLY_CSS, &m) == ASTER_OK && m > 0u) {
                bc->matched_sheets += m;
            } else if (mode == HOT_APPLY_AUTO) {
                bc->need_reload = true;
            }
            aster_free(a, data);
            return;
        }
        if (data) aster_free(a, data);
    }
    if (mode == HOT_APPLY_AUTO) bc->need_reload = true;
}

typedef struct {
    AsterInspector *ins;
    ApplyBatchCtx *bc;
    HotApplyMode mode;
} ApplyOverlayVisitorCtx;

static void apply_all_overlay_cb(void *ctx, const AsterOverlayEntry *entry)
{
    ApplyOverlayVisitorCtx *ac = (ApplyOverlayVisitorCtx *)ctx;
    if (ac->bc->need_reload) return;
    apply_single_path(ac->ins, ac->bc, entry->path, ac->mode);
}

static bool handle_hot_apply(AsterInspector *ins, const InsJsonVal *params,
                             InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    Aster *a = v ? v->owner : NULL;
    if (!v || !a) {
        *err_code = -32001;
        *err_msg = "no active runtime";
        return true;
    }
    HotApplyMode mode = HOT_APPLY_AUTO;
    if (!parse_apply_mode(ins_jp_get(params, "mode"), HOT_APPLY_AUTO, &mode)) {
        *err_code = -32602;
        *err_msg = "mode must be auto|css|reload|none";
        return true;
    }

    ApplyBatchCtx bc = { .v = v, .need_reload = false, .matched_sheets = 0u };
    const InsJsonVal *paths = ins_jp_get(params, "paths");
    if (mode != HOT_APPLY_NONE) {
        if (paths && paths->kind == INS_JV_ARRAY) {
            for (size_t i = 0u; i < paths->count && !bc.need_reload; ++i) {
                const char *ps = NULL;
                size_t pl = 0u;
                if (!ins_jp_str(paths->items[i], &ps, &pl) || !pl) continue;
                char *norm = NULL;
                if (normalize_rel_path(ps, pl, &norm) == ASTER_OK && norm) {
                    apply_single_path(ins, &bc, norm, mode);
                    free(norm);
                }
            }
        } else {
            ApplyOverlayVisitorCtx ac = { .ins = ins, .bc = &bc, .mode = mode };
            (void)aster_overlay_list(a, apply_all_overlay_cb, &ac);
        }
    }

    const char *action = "none";
    bool reloaded = false;
    if (bc.need_reload && v->document) {
        AsterStatus rst = dom_location_write(v->document, LOC_RELOAD, "");
        if (rst != ASTER_OK && rst != ASTER_UNSUPPORTED) {
            *err_code = -32000;
            *err_msg = aster_status_string(rst);
            return true;
        }
        action = "page-reload";
        reloaded = true;
    } else if (bc.matched_sheets > 0u) {
        action = "css-hot-swap";
    }

    HotEventInfo ev = {
        .op = "apply",
        .path = NULL,
        .size = 0u,
        .sha256 = NULL,
        .action = action,
        .reloaded = reloaded,
        .persisted = false
    };
    ins_send_event(ins, INS_SUB_PAGE | INS_SUB_HOTRELOAD, "HotReload.updated", write_hot_event, &ev);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "action"); ins_jw_str(w, action);
    ins_jw_key(w, "reloaded"); ins_jw_bool(w, reloaded);
    ins_jw_key(w, "matchedSheets"); ins_jw_u64(w, bc.matched_sheets);
    ins_jw_obj_end(w);
    return true;
}

void ins_hotreload_shutdown(AsterInspector *ins)
{
    if (!ins) return;
    for (size_t i = 0u; i < INS_MAX_HOT_UPLOADS; ++i) {
        upload_reset(&ins->uploads[i]);
    }
}

bool ins_handle_hotreload(AsterInspector *ins, const char *method, const InsJsonVal *params,
                          InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (strcmp(method, "HotReload.putFile") == 0) return handle_hot_put_file(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.beginFile") == 0) return handle_hot_begin_file(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.writeChunk") == 0) return handle_hot_write_chunk(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.commitFile") == 0) return handle_hot_commit_file(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.abortFile") == 0) return handle_hot_abort_file(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.deleteFile") == 0) return handle_hot_delete_file(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.list") == 0) return handle_hot_list(ins, w);
    if (strcmp(method, "HotReload.clear") == 0) return handle_hot_clear(ins, params, w, err_code, err_msg);
    if (strcmp(method, "HotReload.apply") == 0) return handle_hot_apply(ins, params, w, err_code, err_msg);
    return false;
}
