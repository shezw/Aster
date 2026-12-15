/* Aster | A S T E R | Accessibility allocator, UTF-8 buffer & visibility helpers | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "a11y_internal.h"
#include <math.h>

static void note_peak(A11yCtx *ctx)
{
    if (ctx->live_bytes > ctx->stats.peak_bytes) ctx->stats.peak_bytes = ctx->live_bytes;
}

AsterStatus a11y_abort_status(const A11yCtx *ctx)
{
    if (ctx->closed) return ASTER_CLOSED;
    if (ctx->mutated) return ASTER_BUSY;
    if (ctx->cancelled) return ASTER_CANCELLED;
    if (ctx->oom) return ASTER_NOMEM;
    if (ctx->limit_aborted) return ASTER_LIMIT;
    return ASTER_OK;
}

bool a11y_check_cancel(A11yCtx *ctx)
{
    if (ctx->closed || ctx->mutated || ctx->cancelled) return true;
    if (ctx->owner->closed || ctx->document->destroying) {
        ctx->closed = true;
        return true;
    }
    if (!ctx->options.should_cancel) return false;
    if ((ctx->cancel_ticks++ & (A11Y_CANCEL_STRIDE - 1u)) != 0u) return false;
    uint64_t rev = ctx->document->revision;
    bool req_cancel = ctx->options.should_cancel(ctx->options.cancel_context);
    if (ctx->owner->closed || ctx->document->destroying) {
        ctx->closed = true;
        return true;
    }
    if (ctx->document->revision != rev) {
        ctx->mutated = true;
        return true;
    }
    if (req_cancel) {
        ctx->cancelled = true;
        return true;
    }
    return false;
}

/* Returns true to continue (truncated mode), false to abort immediately (fail mode). */
bool a11y_hit_limit(A11yCtx *ctx, uint32_t flag)
{
    ctx->stats.truncated = true;
    ctx->stats.truncation_flags |= flag;
    if (ctx->options.limit_policy == ASTER_A11Y_LIMIT_FAIL) {
        ctx->limit_aborted = true;
        return false;
    }
    return true;
}

bool a11y_count_dom_visit(A11yCtx *ctx)
{
    if (ctx->stats.dom_visited >= ctx->options.max_dom_visits) {
        ctx->stop_tree = true;
        return a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_DOM_VISITS);
    }
    ++ctx->stats.dom_visited;
    return true;
}

AsterStatus a11y_alloc(A11yCtx *ctx, size_t bytes, void **out)
{
    *out = NULL;
    if (!bytes) return ASTER_OK;
    if (bytes > ctx->options.max_bytes || ctx->live_bytes > ctx->options.max_bytes - bytes) {
        (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_BYTES);
        return ASTER_LIMIT;
    }
    void *p = aster_allocate(ctx->owner, bytes);
    if (!p) {
        ctx->oom = true;
        return ASTER_NOMEM;
    }
    ctx->live_bytes += bytes;
    note_peak(ctx);
    *out = p;
    return ASTER_OK;
}

AsterStatus a11y_realloc(A11yCtx *ctx, void *ptr, size_t old_bytes, size_t new_bytes, void **out)
{
    *out = ptr;
    if (!new_bytes) {
        a11y_free(ctx, ptr, old_bytes);
        *out = NULL;
        return ASTER_OK;
    }
    if (new_bytes > old_bytes) {
        size_t delta = new_bytes - old_bytes;
        if (delta > ctx->options.max_bytes || ctx->live_bytes > ctx->options.max_bytes - delta) {
            (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_BYTES);
            return ASTER_LIMIT;
        }
    }
    void *p = aster_reallocate(ctx->owner, ptr, new_bytes);
    if (!p) {
        ctx->oom = true;
        return ASTER_NOMEM;
    }
    if (new_bytes >= old_bytes) ctx->live_bytes += (new_bytes - old_bytes);
    else if (ctx->live_bytes >= old_bytes - new_bytes) ctx->live_bytes -= (old_bytes - new_bytes);
    else ctx->live_bytes = 0;
    note_peak(ctx);
    *out = p;
    return ASTER_OK;
}

void a11y_free(A11yCtx *ctx, void *ptr, size_t bytes)
{
    if (!ptr) return;
    aster_free(ctx->owner, ptr);
    if (ctx->live_bytes >= bytes) ctx->live_bytes -= bytes;
    else ctx->live_bytes = 0;
}

bool a11y_ascii_eq_ci(AsterStringView v, const char *lit)
{
    size_t len = strlen(lit);
    if (v.length != len) return false;
    for (size_t i = 0; i < len; ++i)
        if (html_lower((unsigned char)v.data[i]) != (unsigned char)lit[i]) return false;
    return true;
}

bool a11y_has_attr(const AsterNode *node, const char *name)
{
    bool present = false;
    (void)aster_node_attribute(node, name, &present);
    return present;
}

bool a11y_attr_eq_ci(const AsterNode *node, const char *name, const char *lit)
{
    bool present = false;
    AsterStringView v = aster_node_attribute(node, name, &present);
    if (!present) return false;
    size_t start = 0, end = v.length;
    while (start < end && html_space((unsigned char)v.data[start])) ++start;
    while (end > start && html_space((unsigned char)v.data[end - 1])) --end;
    return a11y_ascii_eq_ci((AsterStringView){ v.data + start, end - start }, lit);
}

bool a11y_attr_has_token_ci(const AsterNode *node, const char *name, const char *token)
{
    bool present = false;
    AsterStringView v = aster_node_attribute(node, name, &present);
    if (!present || !v.length) return false;
    size_t i = 0;
    while (i < v.length) {
        while (i < v.length && html_space((unsigned char)v.data[i])) ++i;
        size_t start = i;
        while (i < v.length && !html_space((unsigned char)v.data[i])) ++i;
        if (i > start && a11y_ascii_eq_ci((AsterStringView){ v.data + start, i - start }, token))
            return true;
    }
    return false;
}

bool a11y_parse_double(AsterStringView s, double *out)
{
    size_t i = 0, end = s.length;
    while (i < end && html_space((unsigned char)s.data[i])) ++i;
    while (end > i && html_space((unsigned char)s.data[end - 1])) --end;
    if (i >= end) return false;

    bool neg = false;
    if (s.data[i] == '-') { neg = true; ++i; }
    else if (s.data[i] == '+') { ++i; }

    double val = 0.0;
    bool any_digit = false;
    while (i < end && html_digit((unsigned char)s.data[i])) {
        any_digit = true;
        val = val * 10.0 + (double)(s.data[i++] - '0');
    }
    if (i < end && s.data[i] == '.') {
        ++i;
        double place = 0.1;
        while (i < end && html_digit((unsigned char)s.data[i])) {
            any_digit = true;
            val += (double)(s.data[i++] - '0') * place;
            place *= 0.1;
        }
    }
    if (!any_digit) return false;

    if (i < end && (s.data[i] == 'e' || s.data[i] == 'E')) {
        ++i;
        bool exp_neg = false;
        if (i < end && s.data[i] == '-') { exp_neg = true; ++i; }
        else if (i < end && s.data[i] == '+') { ++i; }
        if (i >= end || !html_digit((unsigned char)s.data[i])) return false;
        int exp = 0;
        while (i < end && html_digit((unsigned char)s.data[i])) {
            if (exp < 1000) exp = exp * 10 + (int)(s.data[i] - '0');
            ++i;
        }
        val *= pow(10.0, exp_neg ? -exp : exp);
    }
    if (i != end || !isfinite(val)) return false;
    *out = neg ? -val : val;
    return true;
}

bool a11y_parse_positive_level(AsterStringView s, uint8_t *out)
{
    size_t i = 0, end = s.length;
    while (i < end && html_space((unsigned char)s.data[i])) ++i;
    while (end > i && html_space((unsigned char)s.data[end - 1])) --end;
    if (i >= end) return false;
    if (s.data[i] == '+') ++i;
    if (i >= end || !html_digit((unsigned char)s.data[i])) return false;
    uint32_t v = 0;
    while (i < end) {
        if (!html_digit((unsigned char)s.data[i])) return false;
        if (v < 255u) v = v * 10u + (uint32_t)(s.data[i] - '0');
        ++i;
    }
    if (v == 0u) return false;
    *out = (uint8_t)(v > 255u ? 255u : v);
    return true;
}

size_t a11y_utf8_clamp_len(const char *s, size_t len, size_t max_bytes)
{
    if (len <= max_bytes) return len;
    size_t cut = max_bytes;
    while (cut > 0 && ((unsigned char)s[cut] & 0xC0u) == 0x80u) --cut;
    if (cut > 0) {
        size_t start = cut - 1;
        while (start > 0 && ((unsigned char)s[start] & 0xC0u) == 0x80u) --start;
        unsigned char lead = (unsigned char)s[start];
        size_t seq = (lead < 0x80u) ? 1u :
                     (lead < 0xC0u) ? 1u :
                     (lead < 0xE0u) ? 2u :
                     (lead < 0xF0u) ? 3u : 4u;
        if (start + seq > max_bytes) cut = start;
    }
    return cut;
}

void a11y_buf_init(A11yBuf *b, size_t limit)
{
    *b = (A11yBuf){ .limit = limit };
}

void a11y_buf_free(A11yCtx *ctx, A11yBuf *b)
{
    if (b->data) a11y_free(ctx, b->data, b->capacity);
    *b = (A11yBuf){ 0 };
}

static AsterStatus buf_reserve(A11yCtx *ctx, A11yBuf *b, size_t need)
{
    if (need <= b->capacity) return ASTER_OK;
    size_t cap = b->capacity ? b->capacity : 64u;
    while (cap < need) {
        if (cap > SIZE_MAX / 2u) { cap = need; break; }
        cap *= 2u;
    }
    size_t hard = b->limit + 1u;
    if (cap > hard) cap = hard;
    if (cap < need) cap = need;
    void *next = NULL;
    AsterStatus st = b->data ? a11y_realloc(ctx, b->data, b->capacity, cap, &next)
                             : a11y_alloc(ctx, cap, &next);
    if (st != ASTER_OK) return st;
    b->data = next;
    b->capacity = cap;
    return ASTER_OK;
}

static size_t utf8_seq_len(const char *s, size_t len, size_t pos)
{
    unsigned char c = (unsigned char)s[pos];
    if (c < 0x80u) return 1u;
    size_t want = (c < 0xC0u) ? 1u :
                  (c < 0xE0u) ? 2u :
                  (c < 0xF0u) ? 3u : 4u;
    if (pos + want > len) return len - pos;
    for (size_t k = 1u; k < want; ++k)
        if (((unsigned char)s[pos + k] & 0xC0u) != 0x80u) return k;
    return want;
}

AsterStatus a11y_buf_append_sep(A11yCtx *ctx, A11yBuf *b)
{
    (void)ctx;
    if (b->length > 0 && !b->truncated) b->need_space = true;
    return ASTER_OK;
}

AsterStatus a11y_buf_append_collapsed(A11yCtx *ctx, A11yBuf *b, const char *s, size_t len)
{
    if (!s || !len || b->truncated) return ASTER_OK;
    size_t i = 0;
    while (i < len) {
        unsigned char c = (unsigned char)s[i];
        if (html_space(c)) {
            if (b->length > 0) b->need_space = true;
            ++i;
            continue;
        }
        size_t seq = utf8_seq_len(s, len, i);
        size_t extra = (b->need_space && b->length > 0) ? 1u : 0u;
        if (b->length + extra + seq > b->limit) {
            b->truncated = true;
            b->need_space = false;
            if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_TEXT)) return ASTER_LIMIT;
            return ASTER_OK;
        }
        AsterStatus st = buf_reserve(ctx, b, b->length + extra + seq + 1u);
        if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE) {
            b->truncated = true;
            b->need_space = false;
            return ASTER_OK;
        }
        if (st != ASTER_OK) return st;
        if (extra) {
            b->data[b->length++] = ' ';
            b->need_space = false;
        }
        memcpy(b->data + b->length, s + i, seq);
        b->length += seq;
        b->data[b->length] = '\0';
        i += seq;
    }
    return ASTER_OK;
}

void a11y_buf_trim_end(A11yBuf *b)
{
    b->need_space = false;
    while (b->length > 0 && html_space((unsigned char)b->data[b->length - 1])) --b->length;
    if (b->data) b->data[b->length] = '\0';
}

AsterStatus a11y_intern_string(A11yCtx *ctx, const char *s, size_t len, A11yStrRef *out)
{
    *out = (A11yStrRef){ 0, 0 };
    if (!s || !len) return ASTER_OK;
    size_t clamped = a11y_utf8_clamp_len(s, len, ctx->options.max_text_bytes);
    if (clamped < len) {
        if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_TEXT)) return ASTER_LIMIT;
        len = clamped;
    }
    if (!len) return ASTER_OK;
    size_t base_off = ctx->str_len ? ctx->str_len : 1u;
    if (len > SIZE_MAX - base_off - 1u || base_off > UINT32_MAX || len > UINT32_MAX) {
        (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_BYTES);
        return ASTER_LIMIT;
    }
    size_t need = base_off + len + 1u;
    if (need > ctx->str_cap) {
        size_t cap = ctx->str_cap ? ctx->str_cap : 256u;
        while (cap < need) {
            if (cap > SIZE_MAX / 2u) { cap = need; break; }
            cap *= 2u;
        }
        size_t max_avail = ctx->options.max_bytes > ctx->live_bytes
                         ? ctx->str_cap + (ctx->options.max_bytes - ctx->live_bytes)
                         : ctx->str_cap;
        if (cap > max_avail && max_avail >= need) cap = max_avail;
        void *next = NULL;
        AsterStatus st = ctx->strings ? a11y_realloc(ctx, ctx->strings, ctx->str_cap, cap, &next)
                                      : a11y_alloc(ctx, cap, &next);
        if (st != ASTER_OK) return st;
        ctx->strings = next;
        ctx->str_cap = cap;
        if (ctx->str_len == 0u) {
            ctx->strings[0] = '\0';
            ctx->str_len = 1u;
        }
    }
    size_t off = ctx->str_len;
    memcpy(ctx->strings + off, s, len);
    ctx->strings[off + len] = '\0';
    ctx->str_len = off + len + 1u;
    out->offset = (uint32_t)off;
    out->length = (uint32_t)len;
    return ASTER_OK;
}

AsterStatus a11y_style_for(A11yCtx *ctx, AsterNode *node, const CssComputed **out)
{
    *out = NULL;
    if (!ctx->styles || !node) return ASTER_NOT_FOUND;
    NodeStyle *data = node->style_data;
    if (data && data->generation == ctx->styles->generation) {
        *out = data->computed;
        return ASTER_OK;
    }
    return css_document_style_get(ctx->styles, node, out);
}

bool a11y_is_never_rendered_tag(const AsterNode *node)
{
    if (!node || node->type != ASTER_NODE_ELEMENT) return false;
    if (node->ns == ASTER_NS_HTML)
        return dom_name_in(node, "head style script template meta link title base param source track datalist rp");
    if (node->ns == ASTER_NS_SVG) {
        const char *name = html_string(&node->name);
        return !strcmp(name, "defs") || !strcmp(name, "script") || !strcmp(name, "style") ||
               !strcmp(name, "metadata") || !strcmp(name, "clipPath") || !strcmp(name, "mask") ||
               !strcmp(name, "linearGradient") || !strcmp(name, "radialGradient") ||
               !strcmp(name, "pattern") || !strcmp(name, "filter") || !strcmp(name, "marker") ||
               !strcmp(name, "symbol") || !strcmp(name, "desc") || !strcmp(name, "title");
    }
    return false;
}

static bool is_sensitive_element(const AsterNode *node)
{
    if (!node || node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_HTML) return false;
    if (dom_is(node, "input") && dom_input_type(node) == DOM_INPUT_PASSWORD) return true;
    if (dom_is(node, "input") || dom_is(node, "textarea") || dom_content_editable(node) ||
        a11y_attr_has_token_ci(node, "role", "textbox") ||
        a11y_attr_has_token_ci(node, "role", "searchbox") ||
        a11y_attr_has_token_ci(node, "role", "combobox") ||
        a11y_attr_has_token_ci(node, "role", "spinbutton")) {
        if (a11y_attr_has_token_ci(node, "autocomplete", "current-password") ||
            a11y_attr_has_token_ci(node, "autocomplete", "new-password") ||
            a11y_attr_has_token_ci(node, "autocomplete", "one-time-code") ||
            a11y_attr_has_token_ci(node, "autocomplete", "cc-number") ||
            a11y_attr_has_token_ci(node, "autocomplete", "cc-csc"))
            return true;
    }
    return false;
}

bool a11y_is_sensitive_control(const AsterNode *node)
{
    for (const AsterNode *p = node; p; p = p->parent ? p->parent : dom_shadow_host(p))
        if (is_sensitive_element(p)) return true;
    return false;
}

bool a11y_is_aria_hidden(const AsterNode *node)
{
    return node && node->type == ASTER_NODE_ELEMENT && a11y_attr_eq_ci(node, "aria-hidden", "true");
}

bool a11y_node_is_inert(const AsterNode *node)
{
    return node && node->type == ASTER_NODE_ELEMENT && node->ns == ASTER_NS_HTML && a11y_has_attr(node, "inert");
}

bool a11y_element_is_focusable(const AsterNode *node, const CssComputed *style)
{
    if (!node || node->type != ASTER_NODE_ELEMENT) return false;
    if (dom_control_disabled(node) || a11y_node_is_inert(node)) return false;
    if (dom_is(node, "input") && dom_input_type(node) == DOM_INPUT_HIDDEN) return false;
    if (style) {
        if (style->values[CSS_DISPLAY].keyword == CSS_DISPLAY_NONE) return false;
        if (!css_computed_keyword(style, CSS_VISIBILITY, "visible")) return false;
    }
    int32_t tab = 0;
    if (dom_tab_attribute(node, &tab)) return true;
    if (dom_default_focus(node) || dom_editing_host(node)) return true;
    if (dom_is(node, "dialog") && a11y_has_attr(node, "open")) return true;
    return false;
}

bool a11y_element_has_global_aria(const AsterNode *node)
{
    if (!node || node->type != ASTER_NODE_ELEMENT) return false;
    for (size_t i = 0; i < node->attribute_count; ++i) {
        const DomAttribute *a = &node->attributes[i];
        if (a->ns != ASTER_NS_NONE || a->prefix.length) continue;
        const char *name = html_string(&a->name);
        if (a->name.length > 5 && !memcmp(name, "aria-", 5) && strcmp(name, "aria-hidden") != 0)
            return true;
    }
    return false;
}

AsterNode *a11y_find_by_id(A11yCtx *ctx, AsterNode *scope_root, AsterStringView id)
{
    if (!scope_root || !id.length) return NULL;
    for (AsterNode *n = scope_root; n; n = dom_subtree_next(n, scope_root)) {
        if (a11y_check_cancel(ctx)) return NULL;
        if (!a11y_count_dom_visit(ctx)) return NULL;
        if (n->type != ASTER_NODE_ELEMENT || !n->attribute_count) continue;
        bool present = false;
        AsterStringView val = aster_node_attribute(n, "id", &present);
        if (present && val.length == id.length && !memcmp(val.data, id.data, id.length))
            return n;
    }
    return NULL;
}
