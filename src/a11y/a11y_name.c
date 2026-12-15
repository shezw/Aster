/* Aster | A S T E R | Accessible name & description computation | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "a11y_internal.h"

typedef struct {
    const AsterNode *visited[A11Y_MAX_VISITED_REFS];
    uint32_t visited_count;
    uint32_t depth;
    bool record_descendants;
    const AsterNode *skip_node;
} NameGuard;

static bool guard_seen(const NameGuard *g, const AsterNode *node)
{
    for (uint32_t i = 0; i < g->visited_count; ++i)
        if (g->visited[i] == node) return true;
    return false;
}

static bool guard_mark(A11yCtx *ctx, NameGuard *g, const AsterNode *node)
{
    if (guard_seen(g, node)) return false;
    if (g->visited_count >= A11Y_MAX_VISITED_REFS) {
        (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_REF_LIMIT);
        return false;
    }
    g->visited[g->visited_count++] = node;
    return true;
}

static bool is_block_display(unsigned display)
{
    return display != CSS_DISPLAY_INLINE && display != CSS_DISPLAY_CONTENTS;
}

static bool is_html_labelable(const AsterNode *node)
{
    if (!node || node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_HTML) return false;
    if (dom_is(node, "input")) return dom_input_type(node) != DOM_INPUT_HIDDEN;
    return dom_name_in(node, "button meter output progress select textarea");
}

static AsterStatus append_pseudo_content(A11yCtx *ctx, AsterNode *el, CssPseudo pseudo, A11yBuf *out)
{
    if (!ctx->styles || !el || el->type != ASTER_NODE_ELEMENT) return ASTER_OK;
    const CssComputed *ps = NULL;
    AsterStatus st = css_document_pseudo_get(ctx->styles, el, pseudo, false, &ps);
    if (st == ASTER_NOT_FOUND || !ps) return ASTER_OK;
    if (st != ASTER_OK) return st;
    if (ps->values[CSS_DISPLAY].keyword == CSS_DISPLAY_NONE) return ASTER_OK;
    if (!css_computed_keyword(ps, CSS_VISIBILITY, "visible")) return ASTER_OK;
    if (ps->values[CSS_CONTENT].kind != CSS_COMPUTED_TEXT) return ASTER_OK;
    AsterStringView text = css_computed_text(ps, CSS_CONTENT);
    if (!text.length) return ASTER_OK;
    return a11y_buf_append_collapsed(ctx, out, text.data, text.length);
}

static AsterStatus append_svg_title(A11yCtx *ctx, AsterNode *svg, A11yBuf *out)
{
    for (AsterNode *c = svg->first; c; c = c->next) {
        if (c->type == ASTER_NODE_ELEMENT && c->ns == ASTER_NS_SVG && !strcmp(html_string(&c->name), "title")) {
            for (AsterNode *t = c->first; t; t = t->next) {
                if ((t->type == ASTER_NODE_TEXT || t->type == ASTER_NODE_CDATA) && t->data.length) {
                    AsterStatus st = a11y_buf_append_collapsed(ctx, out, html_string(&t->data), t->data.length);
                    if (st != ASTER_OK) return st;
                }
            }
            return ASTER_OK;
        }
    }
    return ASTER_OK;
}

static AsterStatus append_embedded_control_value(A11yCtx *ctx, AsterNode *node, A11yBuf *out)
{
    /* Never expose password or sensitive control values in any name/description. */
    if (a11y_is_sensitive_control(node)) return ASTER_OK;
    if (dom_is(node, "input")) {
        DomInputType t = dom_input_type(node);
        if (t == DOM_INPUT_HIDDEN || t == DOM_INPUT_CHECKBOX || t == DOM_INPUT_RADIO || t == DOM_INPUT_FILE)
            return ASTER_OK;
        if (t == DOM_INPUT_IMAGE) {
            AsterStringView alt = aster_node_attribute(node, "alt", NULL);
            if (alt.length) return a11y_buf_append_collapsed(ctx, out, alt.data, alt.length);
            return ASTER_OK;
        }
        if (t == DOM_INPUT_SUBMIT || t == DOM_INPUT_RESET || t == DOM_INPUT_BUTTON) {
            AsterStringView v = aster_node_attribute(node, "value", NULL);
            if (v.length) return a11y_buf_append_collapsed(ctx, out, v.data, v.length);
            if (t == DOM_INPUT_SUBMIT) return a11y_buf_append_collapsed(ctx, out, "Submit", 6);
            if (t == DOM_INPUT_RESET) return a11y_buf_append_collapsed(ctx, out, "Reset", 5);
            return ASTER_OK;
        }
        AsterStringView val = { "", 0 };
        AsterStatus st = dom_edit_get(node, &val);
        if (st != ASTER_OK) return st;
        if (val.length) return a11y_buf_append_collapsed(ctx, out, val.data, val.length);
        return ASTER_OK;
    }
    if (dom_is(node, "textarea")) {
        AsterStringView val = { "", 0 };
        AsterStatus st = dom_edit_get(node, &val);
        if (st != ASTER_OK) return st;
        if (val.length) return a11y_buf_append_collapsed(ctx, out, val.data, val.length);
        return ASTER_OK;
    }
    if (dom_is(node, "select")) {
        int32_t idx = dom_select_index(node);
        AsterNode *opt = idx >= 0 ? dom_select_item(node, (uint32_t)idx) : NULL;
        if (!opt) return ASTER_OK;
        HtmlBuffer label = { 0 };
        AsterStatus st = dom_option_string(opt, 3, &label);
        if (st == ASTER_OK && label.length)
            st = a11y_buf_append_collapsed(ctx, out, html_string(&label), label.length);
        html_buffer_free(ctx->owner, &label);
        return st;
    }
    return ASTER_OK;
}

static AsterStatus collect_subtree(A11yCtx *ctx, AsterNode *root, bool from_ref,
                                   bool parent_visible, NameGuard *g, A11yBuf *out);

static AsterStatus collect_element_for_text(A11yCtx *ctx, AsterNode *el, bool from_ref,
                                            bool parent_visible, NameGuard *g, A11yBuf *out)
{
    if (a11y_check_cancel(ctx)) return a11y_abort_status(ctx);
    if (!a11y_count_dom_visit(ctx)) return ctx->limit_aborted ? ASTER_LIMIT : ASTER_OK;
    if (el == g->skip_node) return ASTER_OK;
    if (a11y_is_never_rendered_tag(el) || dom_details_closed_content(el)) return ASTER_OK;
    if (dom_is(el, "input") && dom_input_type(el) == DOM_INPUT_HIDDEN) return ASTER_OK;
    if (a11y_is_aria_hidden(el) || a11y_node_is_inert(el)) return ASTER_OK;

    const CssComputed *style = NULL;
    AsterStatus st = a11y_style_for(ctx, el, &style);
    if (st != ASTER_OK && st != ASTER_NOT_FOUND) return st;

    bool elem_visible = parent_visible;
    bool block = false;
    if (style) {
        unsigned disp = style->values[CSS_DISPLAY].keyword;
        if (disp == CSS_DISPLAY_NONE) return ASTER_OK;
        if (style->values[CSS_CONTENT_VISIBILITY].keyword == CSS_CONTENT_HIDDEN) return ASTER_OK;
        elem_visible = css_computed_keyword(style, CSS_VISIBILITY, "visible");
        block = is_block_display(disp);
    } else if (!from_ref) {
        if (a11y_has_attr(el, "hidden")) return ASTER_OK;
    } else {
        if (a11y_has_attr(el, "hidden")) return ASTER_OK;
        elem_visible = true;
    }

    if (dom_is(el, "br")) {
        return elem_visible ? a11y_buf_append_sep(ctx, out) : ASTER_OK;
    }

    if (g->record_descendants && !guard_mark(ctx, g, el)) return ctx->limit_aborted ? ASTER_LIMIT : ASTER_OK;
    if (!g->record_descendants && guard_seen(g, el)) return ASTER_OK;

    if (block && out->length) {
        st = a11y_buf_append_sep(ctx, out);
        if (st != ASTER_OK) return st;
    }

    if (elem_visible) {
        AsterStringView aria_label = aster_node_attribute(el, "aria-label", NULL);
        if (aria_label.length) {
            A11yBuf tmp;
            a11y_buf_init(&tmp, ctx->options.max_text_bytes);
            st = a11y_buf_append_collapsed(ctx, &tmp, aria_label.data, aria_label.length);
            a11y_buf_trim_end(&tmp);
            if (st == ASTER_OK && tmp.length) {
                st = a11y_buf_append_collapsed(ctx, out, tmp.data, tmp.length);
                a11y_buf_free(ctx, &tmp);
                if (st == ASTER_OK && block && out->length) st = a11y_buf_append_sep(ctx, out);
                return st;
            }
            a11y_buf_free(ctx, &tmp);
            if (st != ASTER_OK) return st;
        }
        if (dom_is(el, "img")) {
            AsterStringView alt = aster_node_attribute(el, "alt", NULL);
            if (alt.length) {
                st = a11y_buf_append_collapsed(ctx, out, alt.data, alt.length);
                if (st == ASTER_OK && block && out->length) st = a11y_buf_append_sep(ctx, out);
                return st;
            }
            return ASTER_OK;
        }
        if (dom_is(el, "input") || dom_is(el, "textarea") || dom_is(el, "select") ||
            a11y_is_sensitive_control(el)) {
            st = append_embedded_control_value(ctx, el, out);
            if (st == ASTER_OK && block && out->length) st = a11y_buf_append_sep(ctx, out);
            return st;
        }
        if (el->ns == ASTER_NS_SVG && !strcmp(html_string(&el->name), "svg")) {
            size_t before_len = out->length;
            st = append_svg_title(ctx, el, out);
            if (st != ASTER_OK) return st;
            if (out->length > before_len) {
                if (block) st = a11y_buf_append_sep(ctx, out);
                return st;
            }
        }
        st = append_pseudo_content(ctx, el, CSS_PSEUDO_BEFORE, out);
        if (st != ASTER_OK) return st;
    }

    /* Never descend into sensitive or form-value controls even if hidden/visible toggle occurs. */
    if (dom_is(el, "input") || dom_is(el, "textarea") || dom_is(el, "select") ||
        a11y_is_sensitive_control(el))
        return ASTER_OK;

    if (g->depth + 1u >= A11Y_MAX_NAME_DEPTH) {
        if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_REF_LIMIT)) return ASTER_LIMIT;
        return ASTER_OK;
    }
    ++g->depth;
    st = collect_subtree(ctx, el, from_ref, elem_visible, g, out);
    --g->depth;
    if (st != ASTER_OK) return st;

    if (elem_visible) {
        st = append_pseudo_content(ctx, el, CSS_PSEUDO_AFTER, out);
        if (st != ASTER_OK) return st;
    }
    if (block && out->length) st = a11y_buf_append_sep(ctx, out);
    return st;
}

static AsterStatus collect_subtree(A11yCtx *ctx, AsterNode *root, bool from_ref,
                                   bool parent_visible, NameGuard *g, A11yBuf *out)
{
    for (AsterNode *child = dom_flat_first(root); child; child = dom_flat_next(child)) {
        if (a11y_check_cancel(ctx)) return a11y_abort_status(ctx);
        if (out->truncated) return ASTER_OK;
        if (child == g->skip_node) continue;
        if (child->type == ASTER_NODE_TEXT || child->type == ASTER_NODE_CDATA) {
            if (!a11y_count_dom_visit(ctx)) return ctx->limit_aborted ? ASTER_LIMIT : ASTER_OK;
            if (parent_visible && child->data.length) {
                AsterStatus st = a11y_buf_append_collapsed(ctx, out, html_string(&child->data), child->data.length);
                if (st != ASTER_OK) return st;
            }
            continue;
        }
        if (child->type == ASTER_NODE_ELEMENT) {
            AsterStatus st = collect_element_for_text(ctx, child, from_ref, parent_visible, g, out);
            if (st != ASTER_OK) return st;
        }
    }
    return ASTER_OK;
}

static AsterStatus collect_ref_target(A11yCtx *ctx, AsterNode *target, NameGuard *g, A11yBuf *out)
{
    if (!target || target->type != ASTER_NODE_ELEMENT) return ASTER_OK;
    if (a11y_is_never_rendered_tag(target)) return ASTER_OK;
    if (dom_is(target, "input") && dom_input_type(target) == DOM_INPUT_HIDDEN) return ASTER_OK;
    if (!guard_mark(ctx, g, target)) return ctx->limit_aborted ? ASTER_LIMIT : ASTER_OK;

    if (g->depth + 1u >= A11Y_MAX_NAME_DEPTH) {
        if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_REF_LIMIT)) return ASTER_LIMIT;
        return ASTER_OK;
    }

    AsterStatus st = ASTER_OK;
    A11yBuf part;
    a11y_buf_init(&part, ctx->options.max_text_bytes);

    AsterStringView aria_label = aster_node_attribute(target, "aria-label", NULL);
    if (aria_label.length) {
        st = a11y_buf_append_collapsed(ctx, &part, aria_label.data, aria_label.length);
        a11y_buf_trim_end(&part);
    }
    if (st == ASTER_OK && !part.length && dom_is(target, "img")) {
        AsterStringView alt = aster_node_attribute(target, "alt", NULL);
        if (alt.length) {
            st = a11y_buf_append_collapsed(ctx, &part, alt.data, alt.length);
            a11y_buf_trim_end(&part);
        }
    }
    bool is_form_value_control = dom_is(target, "input") || dom_is(target, "textarea") ||
                                 dom_is(target, "select") || a11y_is_sensitive_control(target);
    if (st == ASTER_OK && !part.length && is_form_value_control) {
        st = append_embedded_control_value(ctx, target, &part);
        a11y_buf_trim_end(&part);
    }
    if (st == ASTER_OK && !part.length && target->ns == ASTER_NS_SVG && !strcmp(html_string(&target->name), "svg")) {
        st = append_svg_title(ctx, target, &part);
        a11y_buf_trim_end(&part);
    }
    /* Never fall through to DOM subtree text for input/textarea/select or sensitive
     * controls: a <textarea>'s child text nodes are its control value, not a label. */
    if (st == ASTER_OK && !part.length && !is_form_value_control) {
        bool prev_rec = g->record_descendants;
        g->record_descendants = true;
        ++g->depth;
        st = append_pseudo_content(ctx, target, CSS_PSEUDO_BEFORE, &part);
        if (st == ASTER_OK) st = collect_subtree(ctx, target, true, true, g, &part);
        if (st == ASTER_OK) st = append_pseudo_content(ctx, target, CSS_PSEUDO_AFTER, &part);
        --g->depth;
        g->record_descendants = prev_rec;
        a11y_buf_trim_end(&part);
    }
    if (st == ASTER_OK && !part.length) {
        AsterStringView title = aster_node_attribute(target, "title", NULL);
        if (title.length) {
            st = a11y_buf_append_collapsed(ctx, &part, title.data, title.length);
            a11y_buf_trim_end(&part);
        }
    }

    if (st == ASTER_OK && part.length) {
        if (out->length) st = a11y_buf_append_sep(ctx, out);
        if (st == ASTER_OK) st = a11y_buf_append_collapsed(ctx, out, part.data, part.length);
    }
    if (part.truncated) out->truncated = true;
    a11y_buf_free(ctx, &part);
    return st;
}

static AsterStatus resolve_idref_list(A11yCtx *ctx, AsterNode *node, const char *attr_name, A11yBuf *out)
{
    bool present = false;
    AsterStringView list = aster_node_attribute(node, attr_name, &present);
    if (!present || !list.length) return ASTER_OK;

    AsterNode *scope = dom_tree_root(node, false);
    NameGuard g = { 0 };
    g.record_descendants = true;

    uint32_t tokens = 0;
    size_t i = 0;
    while (i < list.length) {
        if (a11y_check_cancel(ctx)) return a11y_abort_status(ctx);
        while (i < list.length && html_space((unsigned char)list.data[i])) ++i;
        size_t start = i;
        while (i < list.length && !html_space((unsigned char)list.data[i])) ++i;
        size_t len = i - start;
        if (!len) continue;
        if (tokens >= A11Y_MAX_REF_TOKENS) {
            if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_REF_LIMIT)) return ASTER_LIMIT;
            break;
        }
        ++tokens;
        AsterStringView tok = { list.data + start, len };
        AsterNode *target = a11y_find_by_id(ctx, scope, tok);
        AsterStatus abort_st = a11y_abort_status(ctx);
        if (abort_st != ASTER_OK) return abort_st;
        if (!target) continue;
        AsterStatus st = collect_ref_target(ctx, target, &g, out);
        if (st != ASTER_OK) return st;
        if (out->truncated) break;
    }
    a11y_buf_trim_end(out);
    return ASTER_OK;
}

AsterStatus a11y_collect_node_text(A11yCtx *ctx, AsterNode *root, bool from_ref,
                                   const AsterNode *skip_node, A11yBuf *out)
{
    if (!root || dom_is(root, "input") || dom_is(root, "textarea") || a11y_is_sensitive_control(root))
        return ASTER_OK;
    NameGuard g = { 0 };
    g.skip_node = skip_node;
    AsterStatus st = append_pseudo_content(ctx, root, CSS_PSEUDO_BEFORE, out);
    if (st == ASTER_OK) st = collect_subtree(ctx, root, from_ref, true, &g, out);
    if (st == ASTER_OK) st = append_pseudo_content(ctx, root, CSS_PSEUDO_AFTER, out);
    a11y_buf_trim_end(out);
    return st;
}

AsterStatus a11y_compute_label_text_for_control(A11yCtx *ctx, AsterNode *label,
                                                const AsterNode *skip_control,
                                                A11yBuf *out)
{
    return a11y_collect_node_text(ctx, label, false, skip_control, out);
}

static AsterStatus collect_html_labels(A11yCtx *ctx, AsterNode *control, A11yBuf *out)
{
    if (!is_html_labelable(control)) return ASTER_OK;
    AsterStringView id = aster_node_attribute(control, "id", NULL);

    /* Fast path: without an id, only an enclosing <label> can label this control. */
    if (!id.length) {
        for (AsterNode *p = control->parent; p; p = p->parent) {
            if (dom_is(p, "label")) {
                if (dom_label_control(p) == control)
                    return a11y_compute_label_text_for_control(ctx, p, control, out);
                break;
            }
        }
        return ASTER_OK;
    }

    AsterNode *scope = dom_tree_root(control, false);
    for (AsterNode *n = scope; n; n = dom_subtree_next(n, scope)) {
        if (a11y_check_cancel(ctx)) return a11y_abort_status(ctx);
        if (!a11y_count_dom_visit(ctx)) return ctx->limit_aborted ? ASTER_LIMIT : ASTER_OK;
        if (!dom_is(n, "label")) continue;
        if (dom_label_control(n) != control) continue;
        A11yBuf part;
        a11y_buf_init(&part, ctx->options.max_text_bytes);
        AsterStatus st = a11y_compute_label_text_for_control(ctx, n, control, &part);
        if (st == ASTER_OK && part.length) {
            if (out->length) st = a11y_buf_append_sep(ctx, out);
            if (st == ASTER_OK) st = a11y_buf_append_collapsed(ctx, out, part.data, part.length);
        }
        if (part.truncated) out->truncated = true;
        a11y_buf_free(ctx, &part);
        if (st != ASTER_OK) return st;
        if (out->truncated) break;
    }
    a11y_buf_trim_end(out);
    return ASTER_OK;
}

static AsterStatus collect_document_title(A11yCtx *ctx, AsterDocument *doc, A11yBuf *out)
{
    AsterNode *root = doc->root;
    for (AsterNode *n = root; n; n = dom_subtree_next(n, root)) {
        if (a11y_check_cancel(ctx)) return a11y_abort_status(ctx);
        if (!a11y_count_dom_visit(ctx)) return ctx->limit_aborted ? ASTER_LIMIT : ASTER_OK;
        if (!dom_is(n, "title")) continue;
        for (AsterNode *t = n->first; t; t = t->next) {
            if ((t->type == ASTER_NODE_TEXT || t->type == ASTER_NODE_CDATA) && t->data.length) {
                AsterStatus st = a11y_buf_append_collapsed(ctx, out, html_string(&t->data), t->data.length);
                if (st != ASTER_OK) return st;
            }
        }
        a11y_buf_trim_end(out);
        return ASTER_OK;
    }
    return ASTER_OK;
}

static AsterNode *first_direct_child_tag(AsterNode *parent, const char *tag)
{
    for (AsterNode *c = parent->first; c; c = c->next)
        if (dom_is(c, tag)) return c;
    return NULL;
}

AsterStatus a11y_compute_name(A11yCtx *ctx, AsterNode *node, AsterA11yRole role,
                              A11yBuf *out, AsterA11yNameSource *out_source)
{
    *out_source = ASTER_A11Y_NAME_NONE;
    if (!node) return ASTER_OK;
    if (node->type == ASTER_NODE_DOCUMENT) {
        AsterStatus st = collect_document_title(ctx, node->document, out);
        if (st == ASTER_OK && out->length) *out_source = ASTER_A11Y_NAME_HOST_LABEL;
        return st;
    }
    if (node->type != ASTER_NODE_ELEMENT) return ASTER_OK;

    AsterStatus st = ASTER_OK;

    /* 1. aria-labelledby (highest priority). */
    st = resolve_idref_list(ctx, node, "aria-labelledby", out);
    if (st != ASTER_OK) return st;
    if (out->length) { *out_source = ASTER_A11Y_NAME_ARIA_LABELLEDBY; return ASTER_OK; }

    /* 2. aria-label. */
    AsterStringView aria_label = aster_node_attribute(node, "aria-label", NULL);
    if (aria_label.length) {
        st = a11y_buf_append_collapsed(ctx, out, aria_label.data, aria_label.length);
        a11y_buf_trim_end(out);
        if (st != ASTER_OK) return st;
        if (out->length) { *out_source = ASTER_A11Y_NAME_ARIA_LABEL; return ASTER_OK; }
    }

    /* 3. Host-language native labeling. */
    if (node->ns == ASTER_NS_HTML) {
        if (is_html_labelable(node)) {
            st = collect_html_labels(ctx, node, out);
            if (st != ASTER_OK) return st;
            if (out->length) { *out_source = ASTER_A11Y_NAME_HOST_LABEL; return ASTER_OK; }
        }
        if (dom_is(node, "img") || (dom_is(node, "input") && dom_input_type(node) == DOM_INPUT_IMAGE)) {
            AsterStringView alt = aster_node_attribute(node, "alt", NULL);
            if (alt.length) {
                st = a11y_buf_append_collapsed(ctx, out, alt.data, alt.length);
                a11y_buf_trim_end(out);
                if (st != ASTER_OK) return st;
                if (out->length) { *out_source = ASTER_A11Y_NAME_ALT; return ASTER_OK; }
            }
        }
        if (dom_is(node, "input") && !a11y_is_sensitive_control(node)) {
            DomInputType t = dom_input_type(node);
            if (t == DOM_INPUT_SUBMIT || t == DOM_INPUT_RESET || t == DOM_INPUT_BUTTON) {
                AsterStringView v = aster_node_attribute(node, "value", NULL);
                if (v.length) {
                    st = a11y_buf_append_collapsed(ctx, out, v.data, v.length);
                    a11y_buf_trim_end(out);
                    if (st != ASTER_OK) return st;
                    if (out->length) { *out_source = ASTER_A11Y_NAME_VALUE; return ASTER_OK; }
                } else if (t == DOM_INPUT_SUBMIT) {
                    st = a11y_buf_append_collapsed(ctx, out, "Submit", 6);
                    if (st != ASTER_OK) return st;
                    *out_source = ASTER_A11Y_NAME_VALUE;
                    return ASTER_OK;
                } else if (t == DOM_INPUT_RESET) {
                    st = a11y_buf_append_collapsed(ctx, out, "Reset", 5);
                    if (st != ASTER_OK) return st;
                    *out_source = ASTER_A11Y_NAME_VALUE;
                    return ASTER_OK;
                }
            }
        }
        if (dom_is(node, "fieldset")) {
            AsterNode *legend = first_direct_child_tag(node, "legend");
            if (legend) {
                st = a11y_collect_node_text(ctx, legend, false, NULL, out);
                if (st != ASTER_OK) return st;
                if (out->length) { *out_source = ASTER_A11Y_NAME_HOST_LABEL; return ASTER_OK; }
            }
        }
        if (dom_is(node, "table")) {
            AsterNode *caption = first_direct_child_tag(node, "caption");
            if (caption) {
                st = a11y_collect_node_text(ctx, caption, false, NULL, out);
                if (st != ASTER_OK) return st;
                if (out->length) { *out_source = ASTER_A11Y_NAME_HOST_LABEL; return ASTER_OK; }
            }
        }
        if (dom_is(node, "figure")) {
            AsterNode *fc = first_direct_child_tag(node, "figcaption");
            if (fc) {
                st = a11y_collect_node_text(ctx, fc, false, NULL, out);
                if (st != ASTER_OK) return st;
                if (out->length) { *out_source = ASTER_A11Y_NAME_HOST_LABEL; return ASTER_OK; }
            }
        }
        if (dom_is(node, "optgroup")) {
            AsterStringView lbl = aster_node_attribute(node, "label", NULL);
            if (lbl.length) {
                st = a11y_buf_append_collapsed(ctx, out, lbl.data, lbl.length);
                a11y_buf_trim_end(out);
                if (st != ASTER_OK) return st;
                if (out->length) { *out_source = ASTER_A11Y_NAME_HOST_LABEL; return ASTER_OK; }
            }
        }
        if (dom_is(node, "option")) {
            HtmlBuffer opt = { 0 };
            st = dom_option_string(node, 3, &opt);
            if (st == ASTER_OK && opt.length) {
                st = a11y_buf_append_collapsed(ctx, out, html_string(&opt), opt.length);
                a11y_buf_trim_end(out);
            }
            html_buffer_free(ctx->owner, &opt);
            if (st != ASTER_OK) return st;
            if (out->length) {
                bool has_lbl = false;
                AsterStringView lbl = aster_node_attribute(node, "label", &has_lbl);
                *out_source = (has_lbl && lbl.length) ? ASTER_A11Y_NAME_HOST_LABEL : ASTER_A11Y_NAME_CONTENTS;
                return ASTER_OK;
            }
        }
    } else if (node->ns == ASTER_NS_SVG && !strcmp(html_string(&node->name), "svg")) {
        st = append_svg_title(ctx, node, out);
        a11y_buf_trim_end(out);
        if (st != ASTER_OK) return st;
        if (out->length) { *out_source = ASTER_A11Y_NAME_HOST_LABEL; return ASTER_OK; }
    }

    /* 4. Name from contents (only for roles allowing name-from-content; never form/sensitive values). */
    if ((a11y_role_flags(role) & A11Y_RF_NAME_FROM_CONTENT) && !dom_is(node, "input") &&
        !dom_is(node, "textarea") && !dom_is(node, "select") && !a11y_is_sensitive_control(node)) {
        st = a11y_collect_node_text(ctx, node, false, NULL, out);
        if (st != ASTER_OK) return st;
        if (out->length) { *out_source = ASTER_A11Y_NAME_CONTENTS; return ASTER_OK; }
    }

    /* 5. Placeholder fallback for text-entry controls. */
    if (dom_has_placeholder(node)) {
        AsterStringView ph = aster_node_attribute(node, "placeholder", NULL);
        if (ph.length) {
            st = a11y_buf_append_collapsed(ctx, out, ph.data, ph.length);
            a11y_buf_trim_end(out);
            if (st != ASTER_OK) return st;
            if (out->length) { *out_source = ASTER_A11Y_NAME_PLACEHOLDER; return ASTER_OK; }
        }
    }

    /* 6. title attribute fallback. */
    AsterStringView title = aster_node_attribute(node, "title", NULL);
    if (title.length) {
        st = a11y_buf_append_collapsed(ctx, out, title.data, title.length);
        a11y_buf_trim_end(out);
        if (st != ASTER_OK) return st;
        if (out->length) { *out_source = ASTER_A11Y_NAME_TITLE; return ASTER_OK; }
    }

    /* 7. Image input final fallback ("Submit"). */
    if (dom_is(node, "input") && dom_input_type(node) == DOM_INPUT_IMAGE) {
        st = a11y_buf_append_collapsed(ctx, out, "Submit", 6);
        if (st != ASTER_OK) return st;
        *out_source = ASTER_A11Y_NAME_VALUE;
        return ASTER_OK;
    }

    return ASTER_OK;
}

static bool equals_view(const A11yBuf *b, AsterStringView v)
{
    return b->length == v.length && (!b->length || !memcmp(b->data, v.data, b->length));
}

AsterStatus a11y_compute_description(A11yCtx *ctx, AsterNode *node,
                                     AsterA11yNameSource name_source,
                                     AsterStringView computed_name,
                                     A11yBuf *out)
{
    if (!node || node->type != ASTER_NODE_ELEMENT) return ASTER_OK;

    /* 1. aria-describedby (deduplicated against accessible name). */
    AsterStatus st = resolve_idref_list(ctx, node, "aria-describedby", out);
    if (st != ASTER_OK) return st;
    if (out->length) {
        if (equals_view(out, computed_name)) out->length = 0;
        else return ASTER_OK;
    }

    /* 2. title attribute (only if not already consumed as name and not identical). */
    if (name_source != ASTER_A11Y_NAME_TITLE) {
        AsterStringView title = aster_node_attribute(node, "title", NULL);
        if (title.length) {
            st = a11y_buf_append_collapsed(ctx, out, title.data, title.length);
            a11y_buf_trim_end(out);
            if (st != ASTER_OK) return st;
            if (out->length) {
                if (equals_view(out, computed_name)) out->length = 0;
                else return ASTER_OK;
            }
        }
    }

    /* 3. placeholder (only if not already used as name and not identical). */
    if (name_source != ASTER_A11Y_NAME_PLACEHOLDER && dom_has_placeholder(node)) {
        AsterStringView ph = aster_node_attribute(node, "placeholder", NULL);
        if (ph.length) {
            st = a11y_buf_append_collapsed(ctx, out, ph.data, ph.length);
            a11y_buf_trim_end(out);
            if (st != ASTER_OK) return st;
            if (out->length && equals_view(out, computed_name)) out->length = 0;
        }
    }
    return ASTER_OK;
}
