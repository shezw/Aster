/* Aster | A S T E R | HTML iframe browsing context lifecycle & security | 2026-12-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "iframe.h"
#if ENABLE_IFRAME
#include "../resource/resource_internal.h"
#include "../resource/web_url.h"
#include "../resource/data_url.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool ascii_ci_eq(const char *a, size_t alen, const char *b)
{
    size_t blen = strlen(b);
    if (alen != blen) return false;
    for (size_t i = 0; i < alen; ++i) {
        if (html_lower((unsigned char)a[i]) != html_lower((unsigned char)b[i])) return false;
    }
    return true;
}

static bool ascii_ci_str_eq(const char *a, const char *b)
{
    if (!a || !b) return false;
    return ascii_ci_eq(a, strlen(a), b);
}

static void trim_ascii_ws(const char **p, size_t *len)
{
    while (*len && html_space((unsigned char)(*p)[0])) { ++(*p); --(*len); }
    while (*len && html_space((unsigned char)(*p)[*len - 1])) { --(*len); }
}

static bool url_is_http(const char *url)
{
    return url && (!strncmp(url, "http://", 7) || !strncmp(url, "https://", 8));
}

static uint16_t default_port_for_scheme(const char *scheme, size_t len)
{
    if (ascii_ci_eq(scheme, len, "https")) return 443;
    if (ascii_ci_eq(scheme, len, "http")) return 80;
    return 0;
}

typedef struct {
    bool valid;
    const char *scheme;
    size_t scheme_len;
    const char *host;
    size_t host_len;
    uint16_t port;
} ParsedOrigin;

static ParsedOrigin parse_origin(const char *url)
{
    ParsedOrigin out = {0};
    if (!url_is_http(url)) return out;
    const char *sep = strstr(url, "://");
    if (!sep) return out;
    out.scheme = url;
    out.scheme_len = (size_t)(sep - url);
    const char *auth = sep + 3;
    const char *end = auth + strcspn(auth, "/?#");
    const char *at = memchr(auth, '@', (size_t)(end - auth));
    const char *host_start = at ? at + 1 : auth;
    const char *host_end = end;
    uint16_t port = default_port_for_scheme(out.scheme, out.scheme_len);
    if (host_start < end && *host_start == '[') {
        const char *rb = memchr(host_start, ']', (size_t)(end - host_start));
        if (!rb) return out;
        host_end = rb + 1;
        if (host_end < end && *host_end == ':') {
            unsigned long p = strtoul(host_end + 1, NULL, 10);
            if (p > 0 && p <= 65535) port = (uint16_t)p;
        }
    } else {
        const char *colon = memchr(host_start, ':', (size_t)(end - host_start));
        if (colon) {
            host_end = colon;
            unsigned long p = strtoul(colon + 1, NULL, 10);
            if (p > 0 && p <= 65535) port = (uint16_t)p;
        }
    }
    if (host_end <= host_start) return out;
    out.host = host_start;
    out.host_len = (size_t)(host_end - host_start);
    out.port = port;
    out.valid = true;
    return out;
}

static bool origins_equal(ParsedOrigin oa, ParsedOrigin ob)
{
    if (!oa.valid || !ob.valid) return false;
    if (oa.port != ob.port || oa.scheme_len != ob.scheme_len || oa.host_len != ob.host_len) return false;
    for (size_t i = 0; i < oa.scheme_len; ++i)
        if (html_lower((unsigned char)oa.scheme[i]) != html_lower((unsigned char)ob.scheme[i])) return false;
    for (size_t i = 0; i < oa.host_len; ++i)
        if (html_lower((unsigned char)oa.host[i]) != html_lower((unsigned char)ob.host[i])) return false;
    return true;
}

bool dom_iframe_urls_same_origin(const char *a, const char *b)
{
    if (!a || !b) return false;
    ParsedOrigin oa = parse_origin(a), ob = parse_origin(b);
    if (oa.valid || ob.valid) return origins_equal(oa, ob);
    /* Local file / app resources share local origin when neither is remote/data/opaque. */
    bool a_local = !url_is_http(a) && strncmp(a, "data:", 5) != 0 && strcmp(a, "about:blank") != 0;
    bool b_local = !url_is_http(b) && strncmp(b, "data:", 5) != 0 && strcmp(b, "about:blank") != 0;
    return a_local && b_local;
}

static const char *effective_doc_url(const AsterDocument *d)
{
    if (!d) return "";
    if (d->address && d->address[0]) return d->address;
    return dom_resource_path(d);
}

bool dom_iframe_document_same_origin(const AsterDocument *a, const AsterDocument *b)
{
    if (!a || !b) return false;
    if (a == b) return true;
    if (a->iframe_opaque_origin || b->iframe_opaque_origin) return false;
    const char *ua = effective_doc_url(a), *ub = effective_doc_url(b);
    if (a->host_iframe && (!ua[0] || !strcmp(ua, "about:blank") || !strcmp(ua, "about:srcdoc"))) {
        if (a->host_iframe->opaque_origin) return false;
        return dom_iframe_document_same_origin(a->host_iframe->parent_doc, b);
    }
    if (b->host_iframe && (!ub[0] || !strcmp(ub, "about:blank") || !strcmp(ub, "about:srcdoc"))) {
        if (b->host_iframe->opaque_origin) return false;
        return dom_iframe_document_same_origin(a, b->host_iframe->parent_doc);
    }
    ParsedOrigin oa = parse_origin(ua), ob = parse_origin(ub);
    if (oa.valid || ob.valid) return origins_equal(oa, ob);
    /* Non-HTTP local documents: check origin_host if present. */
    if (a->origin_host && b->origin_host) return strcmp(a->origin_host, b->origin_host) == 0;
    return !a->origin_host && !b->origin_host;
}

AsterStatus dom_iframe_document_origin(const AsterDocument *d, HtmlBuffer *out)
{
    if (!d || !out) return ASTER_INVALID;
    if (d->iframe_opaque_origin) {
        return html_buffer_append(d->owner, out, "null", 4) ? ASTER_OK : ASTER_NOMEM;
    }
    const char *u = effective_doc_url(d);
    if (d->host_iframe && (!u[0] || !strcmp(u, "about:blank") || !strcmp(u, "about:srcdoc"))) {
        if (d->host_iframe->opaque_origin)
            return html_buffer_append(d->owner, out, "null", 4) ? ASTER_OK : ASTER_NOMEM;
        return dom_iframe_document_origin(d->host_iframe->parent_doc, out);
    }
    ParsedOrigin o = parse_origin(u);
    if (!o.valid) {
        return html_buffer_append(d->owner, out, "null", 4) ? ASTER_OK : ASTER_NOMEM;
    }
    char port_buf[16];
    uint16_t def = default_port_for_scheme(o.scheme, o.scheme_len);
    bool ok = html_buffer_append(d->owner, out, o.scheme, o.scheme_len) &&
              html_buffer_append(d->owner, out, "://", 3) &&
              html_buffer_append(d->owner, out, o.host, o.host_len);
    if (ok && o.port && o.port != def) {
        int n = snprintf(port_buf, sizeof(port_buf), ":%u", (unsigned)o.port);
        if (n > 0) ok = html_buffer_append(d->owner, out, port_buf, (size_t)n);
    }
    return ok ? ASTER_OK : ASTER_NOMEM;
}

static uint32_t parse_sandbox_attr(const AsterNode *el)
{
    bool present = false;
    AsterStringView val = aster_node_attribute(el, "sandbox", &present);
    if (!present) return 0u;
    uint32_t flags = DOM_SANDBOX_ACTIVE;
    size_t i = 0;
    while (i < val.length) {
        while (i < val.length && html_space((unsigned char)val.data[i])) ++i;
        size_t start = i;
        while (i < val.length && !html_space((unsigned char)val.data[i])) ++i;
        size_t len = i - start;
        if (!len) continue;
        const char *tok = val.data + start;
        if (ascii_ci_eq(tok, len, "allow-scripts")) flags |= DOM_SANDBOX_ALLOW_SCRIPTS;
        else if (ascii_ci_eq(tok, len, "allow-same-origin")) flags |= DOM_SANDBOX_ALLOW_SAME_ORIGIN;
        else if (ascii_ci_eq(tok, len, "allow-forms")) flags |= DOM_SANDBOX_ALLOW_FORMS;
        else if (ascii_ci_eq(tok, len, "allow-popups")) flags |= DOM_SANDBOX_ALLOW_POPUPS;
        else if (ascii_ci_eq(tok, len, "allow-top-navigation")) flags |= DOM_SANDBOX_ALLOW_TOP_NAV;
        else if (ascii_ci_eq(tok, len, "allow-top-navigation-by-user-activation"))
            flags |= DOM_SANDBOX_ALLOW_TOP_NAV_USER_ACT;
    }
    return flags;
}

bool dom_iframe_sandbox_allows(const AsterDocument *d, uint32_t flag)
{
    if (!d) return true;
    for (const AsterDocument *cur = d; cur && cur->host_iframe; cur = cur->host_iframe->parent_doc) {
        uint32_t sb = cur->host_iframe->sandbox_flags;
        if ((sb & DOM_SANDBOX_ACTIVE) && !(sb & flag)) return false;
    }
    return true;
}

AsterDocument *dom_iframe_top_document(AsterDocument *doc)
{
    AsterDocument *cur = doc;
    while (cur && cur->host_iframe && cur->host_iframe->parent_doc)
        cur = cur->host_iframe->parent_doc;
    return cur;
}

AsterDocument *dom_iframe_parent_document(AsterDocument *doc)
{
    if (!doc) return NULL;
    return doc->host_iframe ? doc->host_iframe->parent_doc : doc;
}

uint32_t dom_iframe_count(const AsterDocument *doc)
{
    uint32_t n = 0;
    if (!doc) return 0;
    for (const DomIframe *f = doc->iframes; f; f = f->next) {
        if (!f->detaching) ++n;
    }
    return n;
}

DomIframe *dom_iframe_at(const AsterDocument *doc, uint32_t index)
{
    if (!doc) return NULL;
    uint32_t i = 0;
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching) continue;
        if (i++ == index) return f;
    }
    return NULL;
}

DomIframe *dom_iframe_named_child(const AsterDocument *doc, AsterStringView name)
{
    if (!doc || !name.length) return NULL;
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching || !f->element) continue;
        AsterStringView attr = dom_control_attr(f->element, "name", NULL);
        if (attr.length == name.length && !memcmp(attr.data, name.data, name.length)) return f;
    }
    return NULL;
}

static DomIframe *find_by_id_rec(AsterDocument *doc, uint32_t frame_id)
{
    if (!doc) return NULL;
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->frame_id == frame_id) return f;
        if (f->child_doc) {
            DomIframe *hit = find_by_id_rec(f->child_doc, frame_id);
            if (hit) return hit;
        }
    }
    return NULL;
}

DomIframe *dom_iframe_find_by_id(AsterDocument *any_doc, uint32_t frame_id)
{
    if (!any_doc || !frame_id) return NULL;
    return find_by_id_rec(dom_iframe_top_document(any_doc), frame_id);
}

static DomIframe *find_by_name_rec(AsterDocument *doc, AsterStringView name)
{
    if (!doc) return NULL;
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching || !f->element) continue;
        AsterStringView attr = dom_control_attr(f->element, "name", NULL);
        if (attr.length == name.length && !memcmp(attr.data, name.data, name.length)) return f;
    }
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching || !f->child_doc) continue;
        DomIframe *hit = find_by_name_rec(f->child_doc, name);
        if (hit) return hit;
    }
    return NULL;
}

DomIframe *dom_iframe_find_by_name(AsterDocument *from_doc, AsterStringView name)
{
    if (!from_doc || !name.length) return NULL;
    /* Check own children first, then search from top document down. */
    DomIframe *hit = dom_iframe_named_child(from_doc, name);
    if (hit) return hit;
    return find_by_name_rec(dom_iframe_top_document(from_doc), name);
}

/* ---------------- Security headers: X-Frame-Options & CSP frame-ancestors ---------------- */

#if NET_ENABLE && HTTP_ENABLE
static bool host_matches_pattern(const char *host, size_t host_len, const char *pat, size_t pat_len)
{
    if (pat_len == 1 && pat[0] == '*') return true;
    if (pat_len > 2 && pat[0] == '*' && pat[1] == '.') {
        const char *suffix = pat + 2;
        size_t slen = pat_len - 2;
        if (host_len <= slen) return false;
        if (host[host_len - slen - 1] != '.') return false;
        for (size_t i = 0; i < slen; ++i) {
            if (html_lower((unsigned char)host[host_len - slen + i]) != html_lower((unsigned char)suffix[i]))
                return false;
        }
        return true;
    }
    if (host_len != pat_len) return false;
    for (size_t i = 0; i < host_len; ++i) {
        if (html_lower((unsigned char)host[i]) != html_lower((unsigned char)pat[i])) return false;
    }
    return true;
}

static bool csp_source_matches(const char *src, size_t len, ParsedOrigin anc, ParsedOrigin target)
{
    trim_ascii_ws(&src, &len);
    if (!len) return false;
    if (ascii_ci_eq(src, len, "'none'")) return false;
    if (len == 1 && src[0] == '*') {
        return anc.valid && (ascii_ci_eq(anc.scheme, anc.scheme_len, "http") ||
                             ascii_ci_eq(anc.scheme, anc.scheme_len, "https"));
    }
    if (ascii_ci_eq(src, len, "'self'")) {
        return origins_equal(anc, target);
    }
    /* Scheme source: e.g. "https:" or "http:" */
    if (src[len - 1] == ':') {
        if (!anc.valid) return false;
        size_t slen = len - 1;
        if (anc.scheme_len != slen) return false;
        for (size_t i = 0; i < slen; ++i)
            if (html_lower((unsigned char)anc.scheme[i]) != html_lower((unsigned char)src[i])) return false;
        return true;
    }
    if (!anc.valid) return false;
    const char *p = src;
    size_t rem = len;
    /* Optional scheme:// */
    const char *scheme_sep = NULL;
    for (size_t i = 0; i + 2 < rem; ++i) {
        if (p[i] == ':' && p[i + 1] == '/' && p[i + 2] == '/') { scheme_sep = p + i; break; }
    }
    if (scheme_sep) {
        size_t slen = (size_t)(scheme_sep - p);
        if (anc.scheme_len != slen) return false;
        for (size_t i = 0; i < slen; ++i)
            if (html_lower((unsigned char)anc.scheme[i]) != html_lower((unsigned char)p[i])) return false;
        rem -= slen + 3;
        p = scheme_sep + 3;
    } else if (target.valid) {
        /* Host source without scheme allows matching target scheme or https upgrade. */
        bool same_scheme = (anc.scheme_len == target.scheme_len &&
                            ascii_ci_eq(anc.scheme, anc.scheme_len, target.scheme_len == 5 ? "https" : "http"));
        bool upgraded = ascii_ci_eq(anc.scheme, anc.scheme_len, "https");
        if (!same_scheme && !upgraded) return false;
    }
    /* Strip path if any */
    const char *slash = memchr(p, '/', rem);
    size_t hostport_len = slash ? (size_t)(slash - p) : rem;
    const char *colon = memchr(p, ':', hostport_len);
    size_t host_pat_len = colon ? (size_t)(colon - p) : hostport_len;
    if (!host_matches_pattern(anc.host, anc.host_len, p, host_pat_len)) return false;
    if (colon) {
        const char *port_str = colon + 1;
        size_t port_len = hostport_len - host_pat_len - 1;
        if (!(port_len == 1 && port_str[0] == '*')) {
            unsigned long want = strtoul(port_str, NULL, 10);
            if (want != (unsigned long)anc.port) return false;
        }
    }
    return true;
}

static bool eval_csp_frame_ancestors(const char *csp_val, const DomIframe *f, ParsedOrigin target, bool *saw_directive)
{
    const char *p = csp_val;
    bool allowed = true;
    while (p && *p) {
        const char *semi = strchr(p, ';');
        size_t dlen = semi ? (size_t)(semi - p) : strlen(p);
        const char *d = p;
        trim_ascii_ws(&d, &dlen);
        if (dlen >= 15 && ascii_ci_eq(d, 15, "frame-ancestors") &&
            (dlen == 15 || html_space((unsigned char)d[15]))) {
            *saw_directive = true;
            const char *list = d + 15;
            size_t llen = dlen - 15;
            trim_ascii_ws(&list, &llen);
            /* Every ancestor document must match at least one source expression. */
            for (const AsterDocument *anc_doc = f->parent_doc; anc_doc;
                 anc_doc = anc_doc->host_iframe ? anc_doc->host_iframe->parent_doc : NULL) {
                ParsedOrigin ao = parse_origin(effective_doc_url(anc_doc));
                if (anc_doc->iframe_opaque_origin) ao.valid = false;
                bool anc_ok = false;
                size_t pos = 0;
                while (pos < llen) {
                    while (pos < llen && html_space((unsigned char)list[pos])) ++pos;
                    size_t st = pos;
                    while (pos < llen && !html_space((unsigned char)list[pos])) ++pos;
                    if (pos > st && csp_source_matches(list + st, pos - st, ao, target)) {
                        anc_ok = true;
                        break;
                    }
                }
                if (!anc_ok) { allowed = false; break; }
            }
        }
        p = semi ? semi + 1 : NULL;
    }
    return allowed;
}

bool dom_iframe_check_frame_headers(const DomIframe *f, const char *final_url,
                                    const AsterHttpHeader *headers, size_t header_count)
{
    if (!f || !headers) return true;
    ParsedOrigin target = parse_origin(final_url);

    /* 1. CSP frame-ancestors takes precedence over X-Frame-Options when present. */
    bool saw_csp_fa = false;
    for (size_t i = 0; i < header_count; ++i) {
        if (ascii_ci_str_eq(headers[i].name, "content-security-policy") && headers[i].value) {
            bool this_fa = false;
            bool ok = eval_csp_frame_ancestors(headers[i].value, f, target, &this_fa);
            if (this_fa) {
                saw_csp_fa = true;
                if (!ok) return false;
            }
        }
    }
    if (saw_csp_fa) return true;

    /* 2. X-Frame-Options: DENY | SAMEORIGIN (multiple/conflicting fail closed). */
    int xfo_mode = 0; /* 0=none, 1=sameorigin, 2=deny */
    for (size_t i = 0; i < header_count; ++i) {
        if (!ascii_ci_str_eq(headers[i].name, "x-frame-options") || !headers[i].value) continue;
        const char *val = headers[i].value;
        /* Handle comma-separated combined header values */
        const char *p = val;
        while (*p) {
            const char *comma = strchr(p, ',');
            size_t len = comma ? (size_t)(comma - p) : strlen(p);
            const char *tok = p;
            trim_ascii_ws(&tok, &len);
            if (len) {
                int m = 0;
                if (ascii_ci_eq(tok, len, "deny")) m = 2;
                else if (ascii_ci_eq(tok, len, "sameorigin")) m = 1;
                else m = 2; /* Invalid/conflicting value fails closed */
                if (m == 2 || (xfo_mode && xfo_mode != m)) return false;
                xfo_mode = m;
            }
            p = comma ? comma + 1 : p + strlen(p);
        }
    }
    if (xfo_mode == 2) return false;
    if (xfo_mode == 1) {
        for (const AsterDocument *anc_doc = f->parent_doc; anc_doc;
             anc_doc = anc_doc->host_iframe ? anc_doc->host_iframe->parent_doc : NULL) {
            if (anc_doc->iframe_opaque_origin) return false;
            ParsedOrigin ao = parse_origin(effective_doc_url(anc_doc));
            if (!origins_equal(ao, target)) return false;
        }
    }
    return true;
}

static bool frame_headers_check(void *ctx, const char *final_url, const AsterHttpHeader *headers, size_t header_count)
{
    return dom_iframe_check_frame_headers((const DomIframe *)ctx, final_url, headers, header_count);
}
#endif

/* ---------------- Cycle detection ---------------- */

static bool url_matches_no_fragment(const char *a, const char *b)
{
    if (!a || !b) return false;
    size_t la = strcspn(a, "#"), lb = strcspn(b, "#");
    return la == lb && la > 0 && !memcmp(a, b, la);
}

static bool has_ancestor_cycle(const DomIframe *f, const char *target_url)
{
    if (!target_url || !target_url[0] || !strcmp(target_url, "about:blank") || !strcmp(target_url, "about:srcdoc"))
        return false;
    for (const AsterDocument *anc = f->parent_doc; anc;
         anc = anc->host_iframe ? anc->host_iframe->parent_doc : NULL) {
        const char *au = effective_doc_url(anc);
        if (url_matches_no_fragment(au, target_url)) return true;
    }
    return false;
}

/* ---------------- Child Aster instance allocator / wake ---------------- */

static void *iframe_child_alloc(void *context, size_t bytes)
{
    Aster *top_owner = context;
    return aster_allocate(top_owner, bytes);
}

static void iframe_child_free(void *context, void *data)
{
    Aster *top_owner = context;
    aster_free(top_owner, data);
}

static uint64_t iframe_child_now_ns(void *context)
{
    Aster *top_owner = context;
    return top_owner->config.platform.now_ns(top_owner->config.platform.context);
}

static void iframe_child_wake(void *context)
{
    Aster *top_owner = context;
    aster_wake(top_owner);
}

static AsterStatus iframe_child_file_open(void *context, const char *path, void **file, uint64_t *size)
{
    Aster *top_owner = context;
    return top_owner->config.platform.file_open(top_owner->config.platform.context, path, file, size);
}

static AsterStatus iframe_child_file_read_at(void *context, void *file, uint64_t offset, void *buf, size_t cap, size_t *read)
{
    Aster *top_owner = context;
    return top_owner->config.platform.file_read_at(top_owner->config.platform.context, file, offset, buf, cap, read);
}

static void iframe_child_file_close(void *context, void *file)
{
    Aster *top_owner = context;
    top_owner->config.platform.file_close(top_owner->config.platform.context, file);
}

static int64_t iframe_child_wall_time_ms(void *context)
{
    Aster *top_owner = context;
    return top_owner->config.platform.wall_time_ms(top_owner->config.platform.context);
}

static int iframe_child_tz_offset(void *context, int64_t utc_ms)
{
    Aster *top_owner = context;
    return top_owner->config.platform.timezone_offset_minutes(top_owner->config.platform.context, utc_ms);
}

static AsterStatus iframe_child_random(void *context, void *buf, size_t len)
{
    Aster *top_owner = context;
    return top_owner->config.platform.random_bytes(top_owner->config.platform.context, buf, len);
}

static bool teardown_child_instance(DomIframe *f)
{
    if (!f) return true;
    if (f->fetch_load) {
        aster_resource_load_release(f->fetch_load);
        f->fetch_load = NULL;
    }
    if (f->parent_doc && f->parent_doc->view_detach_iframe && f->view_state) {
        f->parent_doc->view_detach_iframe(f->parent_doc->view, f);
        f->view_state = NULL;
    }
    if (f->child_doc) {
        /* Recursively tear down grandchildren first before closing child script/runtime! */
        dom_iframe_destroy_document(f->child_doc);
        f->child_doc->host_iframe = NULL;
    }
    if (f->child_script && f->parent_doc && f->parent_doc->script_destroy_iframe) {
        if (f->parent_doc->script_destroy_iframe(f->child_script) == ASTER_BUSY) return false;
        f->child_script = NULL;
    }
    if (f->child_aster) {
        /* child_doc is owned by child_aster and destroyed inside aster_destroy. */
        Aster *ca = f->child_aster;
        f->child_aster = NULL;
        f->child_doc = NULL;
        f->child_script = NULL;
        (void)aster_destroy(ca);
    }
    f->child_doc = NULL;
    f->child_script = NULL;
    f->loading = false;
    return true;
}

/* ---------------- Child navigation & window_host bridge ---------------- */

static void run_child_nav(Aster *owner, void *context)
{
    (void)owner;
    DomIframe *f = context;
    if (!f || f->detaching || !f->child_nav_pending) return;
    f->child_nav_pending = false;
    HtmlBuffer url = f->child_nav_url;
    f->child_nav_url = (HtmlBuffer){0};
    bool replace = f->child_nav_replace;
    if (url.length) {
        (void)dom_iframe_navigate(f, html_string(&url), false, NULL, 0, replace);
    }
    html_buffer_free(f->parent_doc->owner, &url);
}

static AsterStatus child_nav_requested(void *context, const AsterResourceLoadOptions *source)
{
    DomIframe *f = context;
    if (!f || f->detaching || !source || !source->url) return ASTER_OK;
    Aster *parent_owner = f->parent_doc->owner;
    html_buffer_clear(&f->child_nav_url);
    if (!html_buffer_append(parent_owner, &f->child_nav_url, source->url, strlen(source->url)))
        return ASTER_NOMEM;
    f->child_nav_replace = f->child_doc ? f->child_doc->replace_navigation : false;
    f->child_nav_pending = true;
    return aster_defer(parent_owner, &f->child_nav_defer, run_child_nav, f);
}

static AsterStatus child_nav_host_open(void *context, const AsterTargetNavigation *req)
{
    DomIframe *f = context;
    if (!f || f->detaching || !req) return ASTER_OK;
    if (f->child_doc && !dom_iframe_sandbox_allows(f->child_doc, DOM_SANDBOX_ALLOW_POPUPS))
        return ASTER_DENIED;
    AsterDocument *top = dom_iframe_top_document(f->parent_doc);
    if (top && top->navigation_host.open)
        return top->navigation_host.open(top->navigation_host.context, req);
    return ASTER_OK;
}

static AsterStatus child_win_host_open(void *context, const AsterTargetNavigation *req, uint32_t *id)
{
    DomIframe *f = context;
    if (id) *id = 0;
    if (!f || f->detaching || !req) return ASTER_OK;
    if (f->child_doc && !dom_iframe_sandbox_allows(f->child_doc, DOM_SANDBOX_ALLOW_POPUPS))
        return ASTER_DENIED;
    AsterDocument *top = dom_iframe_top_document(f->parent_doc);
    if (top && top->window_host.open)
        return top->window_host.open(top->window_host.context, req, id);
    return ASTER_OK;
}

/* ---------------- Pumping child iframes from parent event loop ---------------- */

static AsterStatus pump_iframes_doc(void *opaque, size_t max_tasks)
{
    AsterDocument *doc = opaque;
    if (!doc) return ASTER_OK;
    AsterStatus out = ASTER_OK;
    /* Iterate carefully: JS inside a child iframe might detach sibling/self iframes. */
    DomIframe *f = doc->iframes;
    while (f) {
        DomIframe *next = f->next;
        if (!f->detaching && f->child_aster && !f->child_aster->closed && !f->child_aster->pumping) {
            AsterStatus st = aster_pump(f->child_aster, max_tasks > 16 ? 16 : max_tasks, NULL);
            if (st != ASTER_OK && st != ASTER_INVALID && st != ASTER_CLOSED && out == ASTER_OK)
                out = st;
        }
        /* Re-verify next is still valid? Because detaching unlinks immediately, check if doc->iframes emptied */
        if (!doc->iframes) break;
        bool next_alive = false;
        for (DomIframe *q = doc->iframes; q; q = q->next) {
            if (q == next) { next_alive = true; break; }
        }
        f = next_alive ? next : NULL;
    }
    return out;
}

static uint64_t delay_iframes_doc(void *opaque)
{
    AsterDocument *doc = opaque;
    uint64_t best = UINT64_MAX;
    if (!doc) return best;
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching || !f->child_aster || f->child_aster->closed) continue;
        Aster *ca = f->child_aster;
        uint64_t d = UINT64_MAX;
        uint64_t now = ca->config.platform.now_ns(ca->config.platform.context);
        if (ca->deferred_head || ca->input_head || ca->rendering) d = 0;
        else if (ca->script_checkpoint_pending && ca->script_checkpoint_pending(ca->script)) d = 0;
        else {
            if (ca->timers) {
                uint64_t td = ca->timers->due > now ? ca->timers->due - now : 0;
                if (td < d) d = td;
            }
            if (ca->view_delay) {
                uint64_t vd = ca->view_delay(ca->view);
                if (vd < d) d = vd;
            }
            if (ca->script_frame_delay) {
                uint64_t sd = ca->script_frame_delay(ca->script);
                if (sd < d) d = sd;
            }
            if (ca->iframe_delay) {
                uint64_t fd = ca->iframe_delay(ca->iframe_doc);
                if (fd < d) d = fd;
            }
        }
        if (d < best) best = d;
        if (best == 0) break;
    }
    return best;
}

static uint32_t activity_iframes_doc(const void *opaque)
{
    const AsterDocument *doc = opaque;
    uint32_t flags = ASTER_ACTIVITY_NONE;
    if (!doc) return flags;
    for (const DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching || !f->child_aster || f->child_aster->closed) continue;
        flags |= aster_frame_metrics(f->child_aster).flags;
    }
    return flags;
}

static void close_iframes_doc(void *opaque)
{
    AsterDocument *doc = opaque;
    if (doc) dom_iframe_destroy_document(doc);
}

static void install_parent_pump_hooks(AsterDocument *parent_doc)
{
    Aster *a = parent_doc->owner;
    if (!a->iframe_doc) {
        a->iframe_doc = parent_doc;
        a->iframe_close = close_iframes_doc;
        a->iframe_pump = pump_iframes_doc;
        a->iframe_delay = delay_iframes_doc;
        a->iframe_activity = activity_iframes_doc;
    }
}

/* ---------------- Firing load event on parent <iframe> element ---------------- */

static void dispatch_iframe_load_task(Aster *owner, void *context)
{
    (void)owner;
    DomIframe *f = context;
    if (!f || f->detaching || !f->element || !f->parent_doc) return;
    f->loading = false;
    f->loaded = true;
    dom_iframe_notify_view_dirty(f);
    if (f->parent_doc->script_event) {
        (void)f->parent_doc->script_event(f->parent_doc->script, f->element, "load", false);
    }
}

void dom_iframe_fire_load(DomIframe *f)
{
    if (!f || f->detaching || !f->parent_doc) return;
    (void)aster_defer(f->parent_doc->owner, &f->event_defer, dispatch_iframe_load_task, f);
}

void dom_iframe_notify_view_dirty(DomIframe *f)
{
    if (!f || f->detaching || !f->parent_doc || !f->element) return;
    if (f->parent_doc->view_iframe_dirty && f->parent_doc->view)
        f->parent_doc->view_iframe_dirty(f->parent_doc->view, f->element);
    /* Propagate up to ancestor views if nested! */
    if (f->parent_doc->host_iframe)
        dom_iframe_notify_view_dirty(f->parent_doc->host_iframe);
}

static void on_child_doc_parsed(AsterDocument *child_doc, AsterStatus status, void *context)
{
    DomIframe *f = context;
    if (!f || f->detaching) return;
    (void)status;
    dom_iframe_notify_view_dirty(f);
    /* If scripting is disabled (or sandboxed without allow-scripts), ready_state
     * won't be driven by script loading.c, so fire iframe load right here. */
    if (!child_doc->script) {
        child_doc->ready_state = 2;
        dom_iframe_fire_load(f);
    }
}

/* ---------------- Commit & parse child document ---------------- */

static AsterStatus commit_child_document(DomIframe *f, const char *final_url, const char *referrer,
                                         AsterReferrerPolicy incoming_policy, AsterReferrerPolicy outgoing_policy,
                                         const char *fragment, const char *bytes, size_t length, bool plain_text,
                                         bool is_about_blank, bool is_srcdoc)
{
    if (!f || f->detaching || !f->parent_doc) return ASTER_CANCELLED;
    AsterDocument *parent_doc = f->parent_doc;
    AsterDocument *top_doc = dom_iframe_top_document(parent_doc);
    Aster *top_owner = top_doc->owner;

    teardown_child_instance(f);

    /* Re-read sandbox flags at navigation commit time. */
    f->sandbox_flags = f->element ? parse_sandbox_attr(f->element) : 0u;
    bool sandboxed = (f->sandbox_flags & DOM_SANDBOX_ACTIVE) != 0;
    bool allow_same_origin = !sandboxed || ((f->sandbox_flags & DOM_SANDBOX_ALLOW_SAME_ORIGIN) != 0);
    bool allow_scripts = !sandboxed || ((f->sandbox_flags & DOM_SANDBOX_ALLOW_SCRIPTS) != 0);
    bool is_data = final_url && strncmp(final_url, "data:", 5) == 0;

    f->opaque_origin = !allow_same_origin || is_data;
    if (f->opaque_origin) {
        f->same_origin = false;
    } else if (is_about_blank || is_srcdoc) {
        f->same_origin = !parent_doc->iframe_opaque_origin;
    } else {
        f->same_origin = !parent_doc->iframe_opaque_origin &&
                         dom_iframe_urls_same_origin(effective_doc_url(parent_doc), final_url);
    }

    /* Configure child Aster instance with conservative budget sharing top_owner arena. */
    AsterConfig cfg = top_owner->config;
    cfg.platform.context = top_owner;
    cfg.platform.allocate = iframe_child_alloc;
    cfg.platform.deallocate = iframe_child_free;
    cfg.platform.now_ns = iframe_child_now_ns;
    cfg.platform.wake = iframe_child_wake;
    if (top_owner->config.platform.file_open) cfg.platform.file_open = iframe_child_file_open;
    if (top_owner->config.platform.file_read_at) cfg.platform.file_read_at = iframe_child_file_read_at;
    if (top_owner->config.platform.file_close) cfg.platform.file_close = iframe_child_file_close;
    if (top_owner->config.platform.wall_time_ms) cfg.platform.wall_time_ms = iframe_child_wall_time_ms;
    if (top_owner->config.platform.timezone_offset_minutes) cfg.platform.timezone_offset_minutes = iframe_child_tz_offset;
    if (top_owner->config.platform.random_bytes) cfg.platform.random_bytes = iframe_child_random;
    cfg.platform.clipboard_write_text = NULL;
    cfg.platform.clipboard_read_text = NULL;
    cfg.platform.parallel_workers = 0; /* Keep child iframes lightweight on owner thread. */
    /* Keep child memory bounded conservatively within top_owner's arena. */
    if (cfg.memory_limit == SIZE_MAX) {
        cfg.memory_limit = (size_t)64u * 1024u * 1024u;
    }

    Aster *child_aster = NULL;
    AsterStatus st = aster_create(&cfg, &child_aster);
    if (st != ASTER_OK) return st;

    /* Preserve top_owner user agent and share presentation/storage/network domain. */
    memcpy(child_aster->user_agent, top_owner->user_agent, sizeof(child_aster->user_agent));
    child_aster->presentation_owner = top_owner;
    child_aster->storage_parent = top_owner;

    /* Mount same local app root if parent had one (for local relative iframes & tests). */
    const char *mounted = aster_mounted_path(top_owner);
    if (mounted && mounted[0]) {
        (void)aster_mount(child_aster, mounted);
    }

    AsterDocument *child_doc = NULL;
    st = aster_document_create(child_aster, &child_doc);
    if (st != ASTER_OK) {
        (void)aster_destroy(child_aster);
        return st;
    }

    child_doc->host_iframe = f;
    child_doc->iframe_opaque_origin = f->opaque_origin;
    child_doc->visible = parent_doc->visible;
    child_doc->visibility_set = true;
    /* Inherit secure context only if parent is secure and target URL is trustworthy/blank/srcdoc. */
    bool target_secure = is_about_blank || is_srcdoc ||
                         (final_url && strncmp(final_url, "https://", 8) == 0);
    child_doc->secure_context = parent_doc->secure_context && target_secure;

    /* Wire child navigation & popup host hooks. */
    aster_document_set_navigation_handler(child_doc, child_nav_requested, f);
    AsterNavigationHost nav_host = { .context = f, .open = child_nav_host_open, .close = NULL };
    aster_document_set_navigation_host(child_doc, &nav_host);
    AsterWindowHost win_host = { .context = f, .self = f->frame_id, .open = child_win_host_open };
    aster_document_set_window_host(child_doc, &win_host);

    /* Copy script/view factory hooks down so nested iframes work up to depth 4! */
    child_doc->script_attach_iframe = parent_doc->script_attach_iframe;
    child_doc->script_destroy_iframe = parent_doc->script_destroy_iframe;
    child_doc->script_post_message = parent_doc->script_post_message;
    child_doc->view_attach_iframe = parent_doc->view_attach_iframe;
    child_doc->view_detach_iframe = parent_doc->view_detach_iframe;
    child_doc->view_iframe_dirty = parent_doc->view_iframe_dirty;

    f->child_aster = child_aster;
    f->child_doc = child_doc;
    f->loading = true;

    /* Install address/origin BEFORE attaching script so location & origin are immediately valid! */
    const char *commit_url = (final_url && final_url[0]) ? final_url : "about:blank";
    if (is_about_blank || is_srcdoc) {
        const char *pbase = effective_doc_url(parent_doc);
        if (!f->opaque_origin && pbase && pbase[0]) {
            (void)html_buffer_append(child_aster, &child_doc->source_path, pbase, strlen(pbase));
            (void)dom_inherit_origin(child_doc, parent_doc);
        }
        (void)dom_address_install(child_doc, is_srcdoc ? "about:srcdoc" : "about:blank", fragment);
    } else {
        (void)html_buffer_append(child_aster, &child_doc->source_path, commit_url, strlen(commit_url));
        (void)dom_address_install(child_doc, commit_url, fragment);
    }

    /* Attach child AsterScript (Scheme 2 Hybrid A+B: share JSRuntime if same_origin, else isolated!). */
    if (allow_scripts && parent_doc->script_attach_iframe && parent_doc->script) {
        st = parent_doc->script_attach_iframe(parent_doc->script, child_doc, f->same_origin, &f->child_script);
        if (st != ASTER_OK) {
            teardown_child_instance(f);
            return st;
        }
    }

    /* Parse HTML content into child_doc. */
    AsterHTMLOptions html_opts = { .scripting = f->child_script != NULL };
    if (is_about_blank && (!bytes || !length)) {
        const char *blank_html = "<!DOCTYPE html><html><head></head><body></body></html>";
        st = dom_document_load_buffer(child_doc, "about:blank", referrer, incoming_policy, outgoing_policy,
                                      fragment, blank_html, strlen(blank_html), false,
                                      &html_opts, on_child_doc_parsed, f);
    } else {
        st = dom_document_load_buffer(child_doc, commit_url, referrer, incoming_policy, outgoing_policy,
                                      fragment, bytes ? bytes : "", length, plain_text,
                                      &html_opts, on_child_doc_parsed, f);
    }

    if (st != ASTER_OK) {
        teardown_child_instance(f);
        return st;
    }

    dom_iframe_notify_view_dirty(f);
    return ASTER_OK;
}

/* ---------------- Network / resource fetch completion ---------------- */

static void on_fetch_complete(Aster *owner, const AsterResourceLoadResult *result, void *context)
{
    (void)owner;
    DomIframe *f = context;
    if (!f || f->detaching || !f->fetch_load) return;
    AsterResourceLoad *load = f->fetch_load;
    f->fetch_load = NULL;

    if (result->status != ASTER_OK) {
        /* Blocked by XFO/CSP, network error, 204/attachment, etc.: clear child safely. */
        teardown_child_instance(f);
        f->loading = false;
        f->loaded = true;
        dom_iframe_notify_view_dirty(f);
        /* Still fire load event on blocked/error frames per mainstream behavior when not cancelled. */
        if (result->status != ASTER_CANCELLED)
            dom_iframe_fire_load(f);
        aster_resource_load_release(load);
        return;
    }

    const char *final_url = result->url ? result->url : "";
    if (has_ancestor_cycle(f, final_url)) {
        teardown_child_instance(f);
        f->loading = false;
        aster_resource_load_release(load);
        return;
    }

    bool plain_text = false;
    if (result->remote && result->content_type && result->content_type[0]) {
        AsterStringView mime = web_mime_essence(result->content_type, strlen(result->content_type));
        plain_text = web_mime_is(mime, "text/plain");
    }

    const char *frag = resource_navigation_fragment(load);
    AsterReferrerPolicy in_pol = resource_request_policy(load);
    AsterReferrerPolicy out_pol = resource_response_policy(load);
    char *ref = resource_take_referrer(load);

    (void)commit_child_document(f, final_url, ref, in_pol, out_pol, frag,
                                (const char *)result->data, result->length, plain_text,
                                false, false);

    aster_free(f->parent_doc->owner, ref);
    aster_resource_load_release(load);
}

/* ---------------- Deferred load execution ---------------- */

static void execute_pending_load(Aster *owner, void *context)
{
    (void)owner;
    DomIframe *f = context;
    if (!f || f->detaching || !f->load_queued) return;
    f->load_queued = false;

    if (f->srcdoc_mode) {
        (void)commit_child_document(f, "about:srcdoc", effective_doc_url(f->parent_doc),
                                    f->parent_doc->outgoing_policy, ASTER_REFERRER_DEFAULT, NULL,
                                    html_string(&f->pending_srcdoc), f->pending_srcdoc.length,
                                    false, false, true);
        return;
    }

    const char *raw_url = html_string(&f->pending_url);
    if (!raw_url || !raw_url[0] || !strcmp(raw_url, "about:blank")) {
        (void)commit_child_document(f, "about:blank", effective_doc_url(f->parent_doc),
                                    f->parent_doc->outgoing_policy, ASTER_REFERRER_DEFAULT, NULL,
                                    NULL, 0, false, true, false);
        return;
    }

    /* Handle data: URLs directly without network round-trip. */
    if (!strncmp(raw_url, "data:", 5)) {
        HtmlBuffer decoded = {0};
        AsterStringView mime = {0};
        AsterStatus dst = web_data_url_decode(f->parent_doc->owner, raw_url, &decoded, &mime);
        if (dst == ASTER_OK) {
            bool plain = web_mime_is(mime, "text/plain");
            (void)commit_child_document(f, raw_url, NULL, ASTER_REFERRER_NONE, ASTER_REFERRER_DEFAULT, NULL,
                                        html_string(&decoded), decoded.length, plain, false, false);
            html_buffer_free(f->parent_doc->owner, &decoded);
        } else {
            f->loading = false;
            dom_iframe_fire_load(f);
        }
        return;
    }

    /* Resolve URL against parent document base URL. */
    HtmlBuffer base_buf = {0};
    const char *base_str = effective_doc_url(f->parent_doc);
    if (f->parent_doc->base_element || f->parent_doc->clone_base) {
        if (dom_address_base(f->parent_doc, &base_buf) == ASTER_OK && base_buf.length)
            base_str = html_string(&base_buf);
    }
    char *resolved = NULL;
    bool remote = false;
    AsterStatus st = aster_resource_resolve(f->parent_doc->owner,
                                            (base_str && base_str[0]) ? base_str : NULL,
                                            raw_url, &resolved, &remote);
    html_buffer_free(f->parent_doc->owner, &base_buf);
    if (st != ASTER_OK || !resolved) {
        aster_free(f->parent_doc->owner, resolved);
        f->loading = false;
        dom_iframe_fire_load(f);
        return;
    }

    if (has_ancestor_cycle(f, resolved)) {
        aster_free(f->parent_doc->owner, resolved);
        f->loading = false;
        return;
    }

    /* Cancel any prior in-flight fetch. */
    if (f->fetch_load) {
        aster_resource_load_release(f->fetch_load);
        f->fetch_load = NULL;
    }

    AsterResourceLoadOptions opts = {
        .url = resolved,
        .base = (base_str && base_str[0]) ? base_str : NULL,
        .referrer = effective_doc_url(f->parent_doc),
        .referrer_policy = f->parent_doc->outgoing_policy,
        .remote_initiator = url_is_http(effective_doc_url(f->parent_doc))
    };
    /* Respect iframe referrerpolicy attribute if set. */
    if (f->element) {
        AsterStringView rp = dom_control_attr(f->element, "referrerpolicy", NULL);
        if (rp.length) {
            AsterReferrerPolicy p = resource_referrer_policy(rp.data, rp.length);
            if (p != ASTER_REFERRER_DEFAULT) opts.referrer_policy = p;
        }
    }

    f->loading = true;
    AsterResourceLoad *load = NULL;
    st = resource_document_load(f->parent_doc->owner, &opts, effective_doc_url(f->parent_doc),
                                true, on_fetch_complete, f, &load);
    if (st == ASTER_OK && load) {
        (void)resource_track_navigation_fragment(load, resolved);
#if NET_ENABLE && HTTP_ENABLE
        resource_set_frame_check(load, frame_headers_check, f);
#endif
        f->fetch_load = load;
    } else {
        f->loading = false;
        dom_iframe_fire_load(f);
    }
    aster_free(f->parent_doc->owner, resolved);
}

AsterStatus dom_iframe_navigate(DomIframe *f, const char *url, bool is_srcdoc,
                                const char *srcdoc, size_t srcdoc_len, bool replace)
{
    if (!f || f->detaching || !f->parent_doc) return ASTER_INVALID;
    Aster *owner = f->parent_doc->owner;
    f->srcdoc_mode = is_srcdoc;
    f->pending_replace = replace;
    html_buffer_clear(&f->pending_url);
    html_buffer_clear(&f->pending_srcdoc);
    if (is_srcdoc) {
        if (srcdoc && srcdoc_len && !html_buffer_append(owner, &f->pending_srcdoc, srcdoc, srcdoc_len))
            return ASTER_NOMEM;
    } else if (url && url[0]) {
        if (!html_buffer_append(owner, &f->pending_url, url, strlen(url)))
            return ASTER_NOMEM;
    }
    f->load_queued = true;
    return aster_defer(owner, &f->load_defer, execute_pending_load, f);
}

static DomIframe *create_iframe_record(AsterNode *node)
{
    if (!node || !dom_is(node, "iframe") || !node->document) return NULL;
    AsterDocument *parent_doc = node->document;
    if (parent_doc->inert_template || parent_doc->destroying || parent_doc->owner->closed) return NULL;
    if (node->iframe) return node->iframe;

    uint8_t depth = parent_doc->host_iframe ? (uint8_t)(parent_doc->host_iframe->depth + 1u) : 1u;
    if (depth > DOM_IFRAME_MAX_DEPTH) return NULL;

    AsterDocument *top_doc = dom_iframe_top_document(parent_doc);
    if (top_doc->iframe_total_count >= DOM_IFRAME_MAX_ACTIVE) return NULL;

    DomIframe *f = aster_allocate(parent_doc->owner, sizeof(*f));
    if (!f) return NULL;
    *f = (DomIframe){
        .element = node,
        .parent_doc = parent_doc,
        .frame_id = ++top_doc->iframe_next_id,
        .depth = depth,
        .sandbox_flags = parse_sandbox_attr(node)
    };
    /* Link into parent_doc->iframes tail to preserve DOM order for window.frames[i]. */
    if (!parent_doc->iframes) {
        parent_doc->iframes = f;
    } else {
        DomIframe *tail = parent_doc->iframes;
        while (tail->next) tail = tail->next;
        tail->next = f;
        f->prev = tail;
    }
    ++top_doc->iframe_total_count;
    node->iframe = f;
    install_parent_pump_hooks(parent_doc);
    return f;
}

static void schedule_from_attributes(DomIframe *f)
{
    if (!f || !f->element) return;
    bool has_srcdoc = false, has_src = false;
    AsterStringView srcdoc = aster_node_attribute(f->element, "srcdoc", &has_srcdoc);
    AsterStringView src = aster_node_attribute(f->element, "src", &has_src);
    if (has_srcdoc) {
        (void)dom_iframe_navigate(f, NULL, true, srcdoc.data, srcdoc.length, true);
    } else if (has_src) {
        const char *p = src.data;
        size_t len = src.length;
        trim_ascii_ws(&p, &len);
        HtmlBuffer copy = {0};
        if (len && html_buffer_append(f->parent_doc->owner, &copy, p, len)) {
            (void)dom_iframe_navigate(f, html_string(&copy), false, NULL, 0, true);
            html_buffer_free(f->parent_doc->owner, &copy);
        } else {
            (void)dom_iframe_navigate(f, "about:blank", false, NULL, 0, true);
        }
    } else {
        (void)dom_iframe_navigate(f, "about:blank", false, NULL, 0, true);
    }
}

DomIframe *dom_iframe_ensure_record(AsterNode *node)
{
    if (!node || !dom_is(node, "iframe") || !node->document) return NULL;
    if (dom_tree_root(node, true) != node->document->root) return NULL;
    return node->iframe ? node->iframe : create_iframe_record(node);
}

bool dom_iframe_is_pending_cross_origin(const DomIframe *f)
{
    if (!f || !f->parent_doc) return false;
    uint32_t sb = f->element ? parse_sandbox_attr(f->element) : f->sandbox_flags;
    if ((sb & DOM_SANDBOX_ACTIVE) && !(sb & DOM_SANDBOX_ALLOW_SAME_ORIGIN)) return true;
    if ((!f->load_queued && !f->loading) || f->srcdoc_mode) return false;
    const char *raw = html_string(&f->pending_url);
    if (!raw || !raw[0] || !strcmp(raw, "about:blank")) return false;
    if (!strncmp(raw, "data:", 5)) return true;
    const char *parent_url = effective_doc_url(f->parent_doc);
    if (url_is_http(raw)) return !dom_iframe_urls_same_origin(parent_url, raw);
    char *resolved = NULL;
    bool remote = false;
    bool xorigin = false;
    if (aster_resource_resolve(f->parent_doc->owner,
                               (parent_url && parent_url[0]) ? parent_url : NULL,
                               raw, &resolved, &remote) == ASTER_OK && resolved) {
        xorigin = !dom_iframe_urls_same_origin(parent_url, resolved);
    }
    aster_free(f->parent_doc->owner, resolved);
    return xorigin;
}

DomIframe *dom_iframe_ensure(AsterNode *node)
{
    DomIframe *f = dom_iframe_ensure_record(node);
    if (!f) return NULL;
    if (!f->child_doc && !f->loading && !dom_iframe_is_pending_cross_origin(f)) {
        /* Synchronously establish initial about:blank browsing context so
         * same-origin iframe.contentWindow / iframe.contentDocument work immediately! */
        (void)commit_child_document(f, "about:blank", effective_doc_url(f->parent_doc),
                                    f->parent_doc->outgoing_policy, ASTER_REFERRER_DEFAULT, NULL,
                                    NULL, 0, false, true, false);
    }
    return f;
}

void dom_iframe_connect_subtree(AsterNode *root)
{
    if (!root || !root->document || root->document->inert_template) return;
    if (dom_tree_root(root, true) != root->document->root) return;
    for (AsterNode *n = root; n; n = dom_subtree_next(n, root)) {
        if (dom_is(n, "iframe")) {
            DomIframe *f = create_iframe_record(n);
            if (f) schedule_from_attributes(f);
        }
    }
}

static void free_iframe_record(Aster *parent_owner, DomIframe *f)
{
    html_buffer_free(parent_owner, &f->pending_url);
    html_buffer_free(parent_owner, &f->pending_srcdoc);
    html_buffer_free(parent_owner, &f->child_nav_url);
    aster_free(parent_owner, f);
}

static void deferred_teardown_iframe(Aster *owner, void *context)
{
    DomIframe *f = context;
    if (!f) return;
    AsterDocument *parent_doc = f->parent_doc;
    if (!teardown_child_instance(f)) {
        (void)aster_defer(owner, &f->teardown_defer, deferred_teardown_iframe, f);
        return;
    }
    if (parent_doc) {
        if (f->prev) f->prev->next = f->next;
        else if (parent_doc->iframe_zombies == f) parent_doc->iframe_zombies = f->next;
        if (f->next) f->next->prev = f->prev;
    }
    free_iframe_record(owner, f);
}

static void destroy_iframe_record(DomIframe *f)
{
    if (!f || f->detaching) return;
    f->detaching = true;
    AsterDocument *parent_doc = f->parent_doc;
    Aster *parent_owner = parent_doc->owner;

    aster_deferred_cancel(parent_owner, &f->load_defer);
    aster_deferred_cancel(parent_owner, &f->event_defer);
    aster_deferred_cancel(parent_owner, &f->child_nav_defer);

    if (f->element && f->element->iframe == f) f->element->iframe = NULL;
    f->element = NULL;
    if (f->prev) f->prev->next = f->next;
    else parent_doc->iframes = f->next;
    if (f->next) f->next->prev = f->prev;
    f->prev = f->next = NULL;

    AsterDocument *top_doc = dom_iframe_top_document(parent_doc);
    if (top_doc && top_doc->iframe_total_count > 0) --top_doc->iframe_total_count;

    if (!teardown_child_instance(f)) {
        /* Child JS is currently executing on stack; defer child destruction until stack unwinds. */
        f->next = parent_doc->iframe_zombies;
        if (f->next) f->next->prev = f;
        parent_doc->iframe_zombies = f;
        (void)aster_defer(parent_owner, &f->teardown_defer, deferred_teardown_iframe, f);
        return;
    }

    free_iframe_record(parent_owner, f);
}

void dom_iframe_detach_subtree(AsterNode *root)
{
    if (!root || !root->document || !root->document->iframes) return;
    for (AsterNode *n = root; n; n = dom_subtree_next(n, root)) {
        if (n->iframe) destroy_iframe_record(n->iframe);
    }
}

void dom_iframe_destroy_node(AsterNode *node)
{
    if (node && node->iframe) destroy_iframe_record(node->iframe);
}

void dom_iframe_destroy_document(AsterDocument *doc)
{
    if (!doc) return;
    while (doc->iframes) {
        destroy_iframe_record(doc->iframes);
    }
    while (doc->iframe_zombies) {
        DomIframe *z = doc->iframe_zombies;
        doc->iframe_zombies = z->next;
        if (doc->iframe_zombies) doc->iframe_zombies->prev = NULL;
        z->prev = z->next = NULL;
        aster_deferred_cancel(doc->owner, &z->teardown_defer);
        (void)teardown_child_instance(z);
        free_iframe_record(doc->owner, z);
    }
    if (doc->owner && doc->owner->iframe_doc == doc) {
        doc->owner->iframe_doc = NULL;
        doc->owner->iframe_close = NULL;
        doc->owner->iframe_pump = NULL;
        doc->owner->iframe_delay = NULL;
        doc->owner->iframe_activity = NULL;
    }
}

void dom_iframe_attribute(AsterNode *node, AsterNamespace ns, const char *name)
{
    if (!node || ns != ASTER_NS_NONE || !name || !dom_is(node, "iframe")) return;
    if (!node->document || node->document->inert_template) return;
    if (dom_tree_root(node, true) != node->document->root) return;
    if (!strcmp(name, "sandbox")) {
        if (node->iframe) node->iframe->sandbox_flags = parse_sandbox_attr(node);
        return;
    }
    if (!strcmp(name, "src") || !strcmp(name, "srcdoc")) {
        DomIframe *f = node->iframe ? node->iframe : create_iframe_record(node);
        if (f) schedule_from_attributes(f);
    }
}

/* ---------------- L2 target navigation routing (_top, _parent, named iframe) ---------------- */

bool dom_iframe_route_navigation(AsterDocument *d, const char *url, bool remote,
                                 AsterStringView target, AsterNode *element,
                                 bool noreferrer, AsterStatus *out_status)
{
    (void)remote; (void)element; (void)noreferrer;
    if (!d || !url) return false;
    /* Sandbox form submission check */
    if (element && dom_is(element, "form") && !dom_iframe_sandbox_allows(d, DOM_SANDBOX_ALLOW_FORMS)) {
        if (out_status) *out_status = ASTER_DENIED;
        return true;
    }

    bool is_top = target.length == 4 && ascii_ci_eq(target.data, 4, "_top");
    bool is_parent = target.length == 7 && ascii_ci_eq(target.data, 7, "_parent");
    bool is_self = !target.length || (target.length == 5 && ascii_ci_eq(target.data, 5, "_self"));

    if (is_self) {
        if (!d->host_iframe) return false; /* Top-level: let standard navigation.c handle it */
        AsterStatus st = dom_iframe_navigate(d->host_iframe, url, false, NULL, 0, d->replace_navigation);
        if (out_status) *out_status = st;
        return true;
    }
    if (is_parent) {
        if (!d->host_iframe) return false; /* Already top-level */
        AsterDocument *pdoc = d->host_iframe->parent_doc;
        if (pdoc->host_iframe) {
            AsterStatus st = dom_iframe_navigate(pdoc->host_iframe, url, false, NULL, 0, false);
            if (out_status) *out_status = st;
            return true;
        }
        /* Parent IS top-level: fall through to top navigation check! */
        is_top = true;
    }
    if (is_top) {
        if (!d->host_iframe) return false; /* Already top-level */
        bool allowed = dom_iframe_sandbox_allows(d, DOM_SANDBOX_ALLOW_TOP_NAV) ||
                       (dom_iframe_sandbox_allows(d, DOM_SANDBOX_ALLOW_TOP_NAV_USER_ACT) &&
                        dom_transient_activation(d));
        if (!allowed) {
            if (out_status) *out_status = ASTER_DENIED;
            return true;
        }
        AsterDocument *top = dom_iframe_top_document(d);
        if (top && top->navigation) {
            AsterResourceLoadOptions src = {0};
            AsterStatus st = dom_navigation_source(top, url, url_is_http(url), &src);
            if (st == ASTER_OK) st = top->navigation(top->navigation_context, &src);
            if (out_status) *out_status = st;
            return true;
        }
        if (out_status) *out_status = ASTER_OK;
        return true;
    }

    /* Named target (e.g. <a target="frameName"> or <form target="frameName">):
     * ignore reserved keywords like _blank. */
    if (target.length && target.data[0] != '_') {
        DomIframe *dest = dom_iframe_find_by_name(d, target);
        if (dest) {
            AsterStatus st = dom_iframe_navigate(dest, url, false, NULL, 0, false);
            if (out_status) *out_status = st;
            return true;
        }
    }
    return false;
}

#endif
