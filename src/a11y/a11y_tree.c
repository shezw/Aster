/* Aster | A S T E R | Bounded accessibility semantic tree builder & API | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "a11y_internal.h"

typedef struct {
    AsterNode *dom_node;
    AsterNode *next_child;
    uint32_t a11y_parent;
    uint32_t a11y_self;
    uint32_t dom_depth;
    uint32_t a11y_depth;
    bool visible;
    bool in_sectioning;
    bool in_disabled;
    bool skip_direct_text;
    AsterNode *consumed_legend;
} WalkFrame;

void aster_a11y_options_init(AsterA11yOptions *options)
{
    if (!options) return;
    *options = (AsterA11yOptions){
        .max_nodes = A11Y_DEFAULT_MAX_NODES,
        .max_depth = A11Y_DEFAULT_MAX_DEPTH,
        .max_dom_visits = A11Y_DEFAULT_MAX_DOM_VISITS,
        .max_bytes = A11Y_DEFAULT_MAX_BYTES,
        .max_text_bytes = A11Y_DEFAULT_MAX_TEXT_BYTES,
        .limit_policy = ASTER_A11Y_LIMIT_TRUNCATE,
        .include_bounds = false,
        .should_cancel = NULL,
        .cancel_context = NULL
    };
}

static AsterA11yTristate parse_tristate_attr(const AsterNode *node, const char *attr, bool allow_mixed)
{
    bool present = false;
    AsterStringView v = aster_node_attribute(node, attr, &present);
    if (!present || !v.length) return ASTER_A11Y_TRISTATE_NONE;
    size_t s = 0, e = v.length;
    while (s < e && html_space((unsigned char)v.data[s])) ++s;
    while (e > s && html_space((unsigned char)v.data[e - 1])) --e;
    AsterStringView t = { v.data + s, e - s };
    if (a11y_ascii_eq_ci(t, "true")) return ASTER_A11Y_TRISTATE_TRUE;
    if (a11y_ascii_eq_ci(t, "false")) return ASTER_A11Y_TRISTATE_FALSE;
    if (allow_mixed && a11y_ascii_eq_ci(t, "mixed")) return ASTER_A11Y_TRISTATE_MIXED;
    return ASTER_A11Y_TRISTATE_NONE;
}

static AsterA11yLive parse_live(const AsterNode *node, AsterA11yRole role)
{
    if (a11y_attr_eq_ci(node, "aria-live", "assertive")) return ASTER_A11Y_LIVE_ASSERTIVE;
    if (a11y_attr_eq_ci(node, "aria-live", "polite")) return ASTER_A11Y_LIVE_POLITE;
    if (a11y_attr_eq_ci(node, "aria-live", "off")) return ASTER_A11Y_LIVE_OFF;
    if (role == ASTER_A11Y_ROLE_ALERT) return ASTER_A11Y_LIVE_ASSERTIVE;
    if (role == ASTER_A11Y_ROLE_STATUS) return ASTER_A11Y_LIVE_POLITE;
    return ASTER_A11Y_LIVE_OFF;
}

static AsterA11yOrientation parse_orientation(const AsterNode *node, AsterA11yRole role)
{
    if (a11y_attr_eq_ci(node, "aria-orientation", "horizontal")) return ASTER_A11Y_ORIENTATION_HORIZONTAL;
    if (a11y_attr_eq_ci(node, "aria-orientation", "vertical")) return ASTER_A11Y_ORIENTATION_VERTICAL;
    switch (role) {
    case ASTER_A11Y_ROLE_SLIDER:
    case ASTER_A11Y_ROLE_TOOLBAR:
    case ASTER_A11Y_ROLE_TAB_LIST:
    case ASTER_A11Y_ROLE_MENU_BAR:
    case ASTER_A11Y_ROLE_SEPARATOR:
        return ASTER_A11Y_ORIENTATION_HORIZONTAL;
    case ASTER_A11Y_ROLE_LISTBOX:
    case ASTER_A11Y_ROLE_MENU:
    case ASTER_A11Y_ROLE_TREE:
        return ASTER_A11Y_ORIENTATION_VERTICAL;
    default:
        return ASTER_A11Y_ORIENTATION_NONE;
    }
}

static AsterA11yCurrent parse_current(const AsterNode *node)
{
    bool present = false;
    AsterStringView v = aster_node_attribute(node, "aria-current", &present);
    if (!present || !v.length) return ASTER_A11Y_CURRENT_NONE;
    size_t s = 0, e = v.length;
    while (s < e && html_space((unsigned char)v.data[s])) ++s;
    while (e > s && html_space((unsigned char)v.data[e - 1])) --e;
    AsterStringView t = { v.data + s, e - s };
    if (!t.length || a11y_ascii_eq_ci(t, "false")) return ASTER_A11Y_CURRENT_NONE;
    if (a11y_ascii_eq_ci(t, "page")) return ASTER_A11Y_CURRENT_PAGE;
    if (a11y_ascii_eq_ci(t, "step")) return ASTER_A11Y_CURRENT_STEP;
    if (a11y_ascii_eq_ci(t, "location")) return ASTER_A11Y_CURRENT_LOCATION;
    if (a11y_ascii_eq_ci(t, "date")) return ASTER_A11Y_CURRENT_DATE;
    if (a11y_ascii_eq_ci(t, "time")) return ASTER_A11Y_CURRENT_TIME;
    return ASTER_A11Y_CURRENT_TRUE;
}

static AsterStatus reserve_node_slot(A11yCtx *ctx)
{
    if (ctx->stats.node_count >= ctx->options.max_nodes) {
        ++ctx->stats.omitted_nodes;
        ctx->stop_tree = true;
        (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_NODES);
        return ASTER_LIMIT;
    }
    if (ctx->stats.node_count < ctx->node_cap) return ASTER_OK;

    uint32_t next_cap = ctx->node_cap ? ctx->node_cap * 2u : 16u;
    if (next_cap < ctx->node_cap || next_cap > ctx->options.max_nodes) next_cap = ctx->options.max_nodes;
    if (next_cap <= ctx->stats.node_count) next_cap = ctx->stats.node_count + 1u;

    size_t per_node = sizeof(AsterA11yNode) + sizeof(A11yNodeStrings) + sizeof(uint32_t);
    if ((size_t)next_cap > SIZE_MAX / per_node) {
        (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_BYTES);
        return ASTER_LIMIT;
    }
    /* Clamp growth if doubling would exceed max_bytes while a smaller increment fits. */
    size_t cur_bytes = (size_t)ctx->node_cap * per_node;
    size_t need_bytes = (size_t)next_cap * per_node;
    size_t avail = ctx->options.max_bytes > ctx->live_bytes ? (ctx->options.max_bytes - ctx->live_bytes) : 0u;
    if (need_bytes - cur_bytes > avail) {
        uint32_t add = (uint32_t)(avail / per_node);
        if (!add) {
            ++ctx->stats.omitted_nodes;
            ctx->stop_tree = true;
            (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_BYTES);
            return ASTER_LIMIT;
        }
        next_cap = ctx->node_cap + add;
        if (next_cap > ctx->options.max_nodes) next_cap = ctx->options.max_nodes;
    }

    size_t old_n = (size_t)ctx->node_cap * sizeof(AsterA11yNode);
    size_t new_n = (size_t)next_cap * sizeof(AsterA11yNode);
    size_t old_s = (size_t)ctx->node_cap * sizeof(A11yNodeStrings);
    size_t new_s = (size_t)next_cap * sizeof(A11yNodeStrings);
    size_t old_l = (size_t)ctx->node_cap * sizeof(uint32_t);
    size_t new_l = (size_t)next_cap * sizeof(uint32_t);

    void *p_nodes = NULL, *p_slots = NULL, *p_last = NULL;
    AsterStatus st = ctx->nodes ? a11y_realloc(ctx, ctx->nodes, old_n, new_n, &p_nodes)
                                : a11y_alloc(ctx, new_n, &p_nodes);
    if (st != ASTER_OK) { if (st == ASTER_LIMIT) { ++ctx->stats.omitted_nodes; ctx->stop_tree = true; } return st; }
    ctx->nodes = p_nodes;

    st = ctx->str_slots ? a11y_realloc(ctx, ctx->str_slots, old_s, new_s, &p_slots)
                        : a11y_alloc(ctx, new_s, &p_slots);
    if (st != ASTER_OK) {
        /* Keep node_cap consistent with the smallest valid array; shrink nodes if needed. */
        if (ctx->node_cap) {
            void *sh = NULL;
            if (a11y_realloc(ctx, ctx->nodes, new_n, old_n, &sh) == ASTER_OK) ctx->nodes = sh;
        } else {
            a11y_free(ctx, ctx->nodes, new_n);
            ctx->nodes = NULL;
        }
        if (st == ASTER_LIMIT) { ++ctx->stats.omitted_nodes; ctx->stop_tree = true; }
        return st;
    }
    ctx->str_slots = p_slots;

    st = ctx->last_child ? a11y_realloc(ctx, ctx->last_child, old_l, new_l, &p_last)
                         : a11y_alloc(ctx, new_l, &p_last);
    if (st != ASTER_OK) {
        if (ctx->node_cap) {
            void *sh = NULL;
            if (a11y_realloc(ctx, ctx->nodes, new_n, old_n, &sh) == ASTER_OK) ctx->nodes = sh;
            if (a11y_realloc(ctx, ctx->str_slots, new_s, old_s, &sh) == ASTER_OK) ctx->str_slots = sh;
        } else {
            a11y_free(ctx, ctx->nodes, new_n);
            a11y_free(ctx, ctx->str_slots, new_s);
            ctx->nodes = NULL;
            ctx->str_slots = NULL;
        }
        if (st == ASTER_LIMIT) { ++ctx->stats.omitted_nodes; ctx->stop_tree = true; }
        return st;
    }
    ctx->last_child = p_last;
    ctx->node_cap = next_cap;
    return ASTER_OK;
}

static AsterStatus emit_node(A11yCtx *ctx, uint32_t parent_idx, const AsterA11yNode *proto,
                             const A11yNodeStrings *strs, uint32_t *out_idx)
{
    uint32_t new_depth = (parent_idx == ASTER_A11Y_NO_NODE) ? 0u : (ctx->nodes[parent_idx].depth + 1u);
    if (new_depth > ctx->options.max_depth) {
        ++ctx->stats.omitted_nodes;
        (void)a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_DEPTH);
        return ASTER_LIMIT;
    }
    AsterStatus st = reserve_node_slot(ctx);
    if (st != ASTER_OK) return st;

    uint32_t idx = ctx->stats.node_count++;
    AsterA11yNode *n = &ctx->nodes[idx];
    *n = *proto;
    n->index = idx;
    n->parent = parent_idx;
    n->first_child = ASTER_A11Y_NO_NODE;
    n->next_sibling = ASTER_A11Y_NO_NODE;
    n->child_count = 0;
    n->depth = new_depth;
    if (n->depth > ctx->stats.max_depth_reached) ctx->stats.max_depth_reached = n->depth;
    ctx->str_slots[idx] = *strs;
    ctx->last_child[idx] = ASTER_A11Y_NO_NODE;

    if (parent_idx != ASTER_A11Y_NO_NODE) {
        if (ctx->nodes[parent_idx].first_child == ASTER_A11Y_NO_NODE)
            ctx->nodes[parent_idx].first_child = idx;
        else
            ctx->nodes[ctx->last_child[parent_idx]].next_sibling = idx;
        ctx->last_child[parent_idx] = idx;
        ++ctx->nodes[parent_idx].child_count;
    }
    if (out_idx) *out_idx = idx;
    return ASTER_OK;
}

static AsterStatus flush_pending_text(A11yCtx *ctx)
{
    a11y_buf_trim_end(&ctx->pending_text);
    if (!ctx->pending_text.length || ctx->pending_parent == ASTER_A11Y_NO_NODE) {
        ctx->pending_text.length = 0;
        ctx->pending_text.truncated = false;
        ctx->pending_text.need_space = false;
        return ASTER_OK;
    }
    if (ctx->stop_tree) {
        ctx->pending_text.length = 0;
        ctx->pending_text.truncated = false;
        ctx->pending_text.need_space = false;
        return ASTER_OK;
    }
    if (ctx->nodes[ctx->pending_parent].depth >= ctx->options.max_depth) {
        ctx->pending_text.length = 0;
        ctx->pending_text.truncated = false;
        ctx->pending_text.need_space = false;
        ++ctx->stats.omitted_nodes;
        return a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_DEPTH) ? ASTER_OK : ASTER_LIMIT;
    }
    A11yNodeStrings strs = { 0 };
    AsterStatus st = a11y_intern_string(ctx, ctx->pending_text.data, ctx->pending_text.length, &strs.name);
    ctx->pending_text.length = 0;
    ctx->pending_text.truncated = false;
    ctx->pending_text.need_space = false;
    if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE) {
        ++ctx->stats.omitted_nodes;
        ctx->stop_tree = true;
        return ASTER_OK;
    }
    if (st != ASTER_OK) return st;

    AsterA11yNode proto = { 0 };
    proto.role = ASTER_A11Y_ROLE_STATIC_TEXT;
    proto.name_source = ASTER_A11Y_NAME_CONTENTS;
    st = emit_node(ctx, ctx->pending_parent, &proto, &strs, NULL);
    if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE) return ASTER_OK;
    return st;
}

static bool is_wrapping_label(AsterNode *node)
{
    if (!dom_is(node, "label")) return false;
    AsterNode *ctrl = dom_label_control(node);
    if (!ctrl) return false;
    for (AsterNode *p = ctrl->parent; p; p = p->parent)
        if (p == node) return true;
    return false;
}

static bool has_semantic_descendant(A11yCtx *ctx, AsterNode *root, uint32_t depth)
{
    if (depth >= 8u) return false;
    for (AsterNode *c = dom_flat_first(root); c; c = dom_flat_next(c)) {
        if (c->type != ASTER_NODE_ELEMENT) continue;
        if (a11y_is_never_rendered_tag(c) || a11y_is_aria_hidden(c) ||
            a11y_node_is_inert(c) || dom_details_closed_content(c))
            continue;
        const CssComputed *st = NULL;
        if (a11y_style_for(ctx, c, &st) == ASTER_OK && st &&
            (st->values[CSS_DISPLAY].keyword == CSS_DISPLAY_NONE ||
             st->values[CSS_CONTENT_VISIBILITY].keyword == CSS_CONTENT_HIDDEN))
            continue;
        if (a11y_has_attr(c, "role") || a11y_element_is_focusable(c, st) || a11y_element_has_global_aria(c))
            return true;
        if (c->ns == ASTER_NS_HTML &&
            dom_name_in(c, "a area button input select textarea img svg h1 h2 h3 h4 h5 h6 ul ol li table tr td th form nav main aside article section details summary dialog progress meter output"))
            return true;
        if (has_semantic_descendant(ctx, c, depth + 1u)) return true;
    }
    return false;
}

static AsterStatus populate_states_and_value(A11yCtx *ctx, AsterNode *node,
                                             const CssComputed *style,
                                             const A11yRoleResolution *rr,
                                             bool in_disabled,
                                             AsterA11yNode *out_node,
                                             A11yBuf *val_buf)
{
    bool disabled = in_disabled || dom_control_disabled(node) || a11y_attr_eq_ci(node, "aria-disabled", "true");
    if (disabled) out_node->states |= ASTER_A11Y_STATE_DISABLED;
    if (rr->explicit_role) out_node->states |= ASTER_A11Y_STATE_EXPLICIT_ROLE;

    bool ro = a11y_attr_eq_ci(node, "aria-readonly", "true");
    if (!ro && (dom_is(node, "textarea") || (dom_is(node, "input") && dom_edit_text_field(node))) &&
        a11y_has_attr(node, "readonly"))
        ro = true;
    if (ro) out_node->states |= ASTER_A11Y_STATE_READONLY;

    if (a11y_attr_eq_ci(node, "aria-required", "true") ||
        (dom_name_in(node, "input select textarea") && a11y_has_attr(node, "required")))
        out_node->states |= ASTER_A11Y_STATE_REQUIRED;

    bool has_aria_inv = false;
    AsterStringView aria_inv = aster_node_attribute(node, "aria-invalid", &has_aria_inv);
    if (has_aria_inv && aria_inv.length) {
        if (!a11y_attr_eq_ci(node, "aria-invalid", "false"))
            out_node->states |= ASTER_A11Y_STATE_INVALID;
    } else if ((node->dom_flags & DOM_TAG_FORM_CONTROL) && ((const DomFormControl *)node)->error != NULL) {
        out_node->states |= ASTER_A11Y_STATE_INVALID;
    }

    if (a11y_element_is_focusable(node, style) && !disabled)
        out_node->states |= ASTER_A11Y_STATE_FOCUSABLE;
    if (ctx->active_node && ctx->active_node == node)
        out_node->states |= ASTER_A11Y_STATE_FOCUSED;
    if (a11y_attr_eq_ci(node, "aria-busy", "true"))
        out_node->states |= ASTER_A11Y_STATE_BUSY;
    if (dom_modal(node) || a11y_attr_eq_ci(node, "aria-modal", "true"))
        out_node->states |= ASTER_A11Y_STATE_MODAL;
    if (dom_is(node, "textarea") || dom_editing_host(node) || a11y_attr_eq_ci(node, "aria-multiline", "true"))
        out_node->states |= ASTER_A11Y_STATE_MULTILINE;
    if ((dom_is(node, "select") && dom_select_multiple(node)) ||
        a11y_attr_eq_ci(node, "aria-multiselectable", "true"))
        out_node->states |= ASTER_A11Y_STATE_MULTISELECTABLE;

    bool is_editable = dom_edit_text_field(node) || dom_editing_host(node) ||
                       rr->role == ASTER_A11Y_ROLE_TEXTBOX ||
                       rr->role == ASTER_A11Y_ROLE_SEARCHBOX ||
                       rr->role == ASTER_A11Y_ROLE_SPINBUTTON;
    if (is_editable && !disabled && !ro) out_node->states |= ASTER_A11Y_STATE_EDITABLE;

    bool has_popup_attr = false;
    AsterStringView hp = aster_node_attribute(node, "aria-haspopup", &has_popup_attr);
    if ((has_popup_attr && hp.length && !a11y_attr_eq_ci(node, "aria-haspopup", "false")) ||
        rr->role == ASTER_A11Y_ROLE_COMBOBOX || a11y_has_attr(node, "popovertarget"))
        out_node->states |= ASTER_A11Y_STATE_HAS_POPUP;

    /* Tristate properties: checked, pressed, expanded, selected. */
    out_node->checked = parse_tristate_attr(node, "aria-checked", true);
    if (out_node->checked == ASTER_A11Y_TRISTATE_NONE && dom_is(node, "input")) {
        DomInputType t = dom_input_type(node);
        if (t == DOM_INPUT_CHECKBOX)
            out_node->checked = node->indeterminate ? ASTER_A11Y_TRISTATE_MIXED
                                                    : (node->checked ? ASTER_A11Y_TRISTATE_TRUE : ASTER_A11Y_TRISTATE_FALSE);
        else if (t == DOM_INPUT_RADIO)
            out_node->checked = node->checked ? ASTER_A11Y_TRISTATE_TRUE : ASTER_A11Y_TRISTATE_FALSE;
    }

    out_node->pressed = parse_tristate_attr(node, "aria-pressed", true);

    out_node->expanded = parse_tristate_attr(node, "aria-expanded", false);
    if (out_node->expanded == ASTER_A11Y_TRISTATE_NONE) {
        AsterNode *det = dom_summary_owner(node);
        if (det) out_node->expanded = a11y_has_attr(det, "open") ? ASTER_A11Y_TRISTATE_TRUE : ASTER_A11Y_TRISTATE_FALSE;
        else if (dom_is(node, "details"))
            out_node->expanded = a11y_has_attr(node, "open") ? ASTER_A11Y_TRISTATE_TRUE : ASTER_A11Y_TRISTATE_FALSE;
    }

    out_node->selected = parse_tristate_attr(node, "aria-selected", false);
    if (out_node->selected == ASTER_A11Y_TRISTATE_NONE && dom_is(node, "option"))
        out_node->selected = node->selected ? ASTER_A11Y_TRISTATE_TRUE : ASTER_A11Y_TRISTATE_FALSE;

    out_node->live = parse_live(node, rr->role);
    out_node->orientation = parse_orientation(node, rr->role);
    out_node->current = parse_current(node);
    out_node->heading_level = rr->heading_level;

    /* Sensitive / password protection: NEVER export value or numeric range,
     * while still allowing non-value metadata such as bounds below. */
    if (a11y_is_sensitive_control(node)) {
        out_node->states |= ASTER_A11Y_STATE_PROTECTED;
        goto bounds_only;
    }

    /* Numeric ranges (ARIA or native range/number/progress/meter). */
    double dval = 0.0;
    if (a11y_parse_double(aster_node_attribute(node, "aria-valuemin", NULL), &dval)) {
        out_node->has_value_min = true; out_node->value_min = dval;
    }
    if (a11y_parse_double(aster_node_attribute(node, "aria-valuemax", NULL), &dval)) {
        out_node->has_value_max = true; out_node->value_max = dval;
    }
    if (a11y_parse_double(aster_node_attribute(node, "aria-valuenow", NULL), &dval)) {
        out_node->has_value_now = true; out_node->value_now = dval;
    }
    if (dom_is(node, "input")) {
        DomInputType t = dom_input_type(node);
        if (t == DOM_INPUT_RANGE || t == DOM_INPUT_NUMBER) {
            if (!out_node->has_value_min && a11y_parse_double(aster_node_attribute(node, "min", NULL), &dval)) {
                out_node->has_value_min = true; out_node->value_min = dval;
            } else if (!out_node->has_value_min && t == DOM_INPUT_RANGE) {
                out_node->has_value_min = true; out_node->value_min = 0.0;
            }
            if (!out_node->has_value_max && a11y_parse_double(aster_node_attribute(node, "max", NULL), &dval)) {
                out_node->has_value_max = true; out_node->value_max = dval;
            } else if (!out_node->has_value_max && t == DOM_INPUT_RANGE) {
                out_node->has_value_max = true; out_node->value_max = 100.0;
            }
            AsterStringView raw = { "", 0 };
            AsterStatus st = dom_edit_get(node, &raw);
            if (st != ASTER_OK) return st;
            if (!out_node->has_value_now && a11y_parse_double(raw, &dval)) {
                out_node->has_value_now = true; out_node->value_now = dval;
            }
        }
    } else if (dom_is(node, "progress") || dom_is(node, "meter")) {
        bool is_prog = dom_is(node, "progress");
        if (!out_node->has_value_min) {
            if (!is_prog && a11y_parse_double(aster_node_attribute(node, "min", NULL), &dval))
                out_node->value_min = dval;
            else
                out_node->value_min = 0.0;
            out_node->has_value_min = true;
        }
        if (!out_node->has_value_max) {
            if (a11y_parse_double(aster_node_attribute(node, "max", NULL), &dval) && (!is_prog || dval > 0.0))
                out_node->value_max = dval;
            else
                out_node->value_max = 1.0;
            out_node->has_value_max = true;
        }
        if (!out_node->has_value_now && a11y_parse_double(aster_node_attribute(node, "value", NULL), &dval)) {
            out_node->has_value_now = true; out_node->value_now = dval;
        }
    }

    /* Non-sensitive string value. */
    AsterStringView vtext = aster_node_attribute(node, "aria-valuetext", NULL);
    if (vtext.length) {
        AsterStatus st = a11y_buf_append_collapsed(ctx, val_buf, vtext.data, vtext.length);
        a11y_buf_trim_end(val_buf);
        if (st != ASTER_OK) return st;
    } else if (dom_is(node, "input")) {
        DomInputType t = dom_input_type(node);
        if (t != DOM_INPUT_HIDDEN && t != DOM_INPUT_CHECKBOX && t != DOM_INPUT_RADIO &&
            t != DOM_INPUT_SUBMIT && t != DOM_INPUT_RESET && t != DOM_INPUT_BUTTON &&
            t != DOM_INPUT_IMAGE && t != DOM_INPUT_FILE) {
            AsterStringView raw = { "", 0 };
            AsterStatus st = dom_edit_get(node, &raw);
            if (st != ASTER_OK) return st;
            if (raw.length) {
                st = a11y_buf_append_collapsed(ctx, val_buf, raw.data, raw.length);
                a11y_buf_trim_end(val_buf);
                if (st != ASTER_OK) return st;
            }
        }
    } else if (dom_is(node, "textarea")) {
        AsterStringView raw = { "", 0 };
        AsterStatus st = dom_edit_get(node, &raw);
        if (st != ASTER_OK) return st;
        if (raw.length) {
            st = a11y_buf_append_collapsed(ctx, val_buf, raw.data, raw.length);
            a11y_buf_trim_end(val_buf);
            if (st != ASTER_OK) return st;
        }
    } else if (dom_is(node, "select") && !dom_select_multiple(node)) {
        int32_t sel_idx = dom_select_index(node);
        AsterNode *opt = sel_idx >= 0 ? dom_select_item(node, (uint32_t)sel_idx) : NULL;
        if (opt) {
            HtmlBuffer label = { 0 };
            AsterStatus st = dom_option_string(opt, 3, &label);
            if (st == ASTER_OK && label.length) {
                st = a11y_buf_append_collapsed(ctx, val_buf, html_string(&label), label.length);
                a11y_buf_trim_end(val_buf);
            }
            html_buffer_free(ctx->owner, &label);
            if (st != ASTER_OK) return st;
        }
    }

bounds_only:
    if (ctx->options.include_bounds && ctx->document->view && ctx->document->view_rect_cached) {
        double r[4] = { 0 };
        if (ctx->document->view_rect_cached(ctx->document->view, node, r)) {
            out_node->bounds = (AsterA11yRect){ r[0], r[1], r[2], r[3] };
            out_node->states |= ASTER_A11Y_STATE_HAS_BOUNDS;
        }
    }
    return ASTER_OK;
}

static bool keep_generic_node(const AsterA11yNode *n, size_t name_len, size_t desc_len, size_t roledesc_len)
{
    if (name_len || desc_len || roledesc_len) return true;
    if (n->live != ASTER_A11Y_LIVE_OFF || n->current != ASTER_A11Y_CURRENT_NONE) return true;
    if (n->states & (ASTER_A11Y_STATE_FOCUSABLE | ASTER_A11Y_STATE_FOCUSED | ASTER_A11Y_STATE_EDITABLE |
                     ASTER_A11Y_STATE_BUSY | ASTER_A11Y_STATE_INVALID | ASTER_A11Y_STATE_MODAL |
                     ASTER_A11Y_STATE_PROTECTED | ASTER_A11Y_STATE_HAS_POPUP))
        return true;
    return false;
}

static bool is_sectioning_tag(const AsterNode *node)
{
    return node->ns == ASTER_NS_HTML && dom_name_in(node, "article aside main nav section");
}

static AsterStatus walk_document(A11yCtx *ctx, AsterNode *start_node)
{
    /* Emit root WebArea node (index 0). */
    A11yBuf title_buf;
    a11y_buf_init(&title_buf, ctx->options.max_text_bytes);
    AsterA11yNameSource root_src = ASTER_A11Y_NAME_NONE;
    AsterStatus st = a11y_compute_name(ctx, ctx->document->root, ASTER_A11Y_ROLE_ROOT_WEB_AREA, &title_buf, &root_src);
    if (st != ASTER_OK) { a11y_buf_free(ctx, &title_buf); return st; }

    A11yNodeStrings root_strs = { 0 };
    if (title_buf.length) {
        st = a11y_intern_string(ctx, title_buf.data, title_buf.length, &root_strs.name);
        if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE) {
            st = ASTER_OK;
            root_strs.name = (A11yStrRef){ 0, 0 };
        }
    }
    a11y_buf_free(ctx, &title_buf);
    if (st != ASTER_OK) return st;

    AsterA11yNode root_proto = { 0 };
    root_proto.role = ASTER_A11Y_ROLE_ROOT_WEB_AREA;
    root_proto.name_source = root_strs.name.length ? root_src : ASTER_A11Y_NAME_NONE;
    uint32_t root_idx = ASTER_A11Y_NO_NODE;
    st = emit_node(ctx, ASTER_A11Y_NO_NODE, &root_proto, &root_strs, &root_idx);
    if (st != ASTER_OK) return st;

    /* Bounded iterative traversal stack: small local buffer avoids upfront heap
     * pressure under tight max_bytes budgets; grows up to 512 on deep DOMs. */
    WalkFrame local_stack[16];
    WalkFrame *stack = local_stack;
    uint32_t stack_cap = 16u;
    const uint32_t hard_stack_max = 512u;
    uint32_t sp = 0;

    /* If a modal <dialog> is active, only that dialog's subtree is non-inert. */
    if (start_node != ctx->document->root) {
        stack[sp++] = (WalkFrame){
            .dom_node = ctx->document->root,
            .next_child = start_node,
            .a11y_parent = root_idx,
            .a11y_self = root_idx,
            .dom_depth = 0,
            .a11y_depth = 0,
            .visible = true
        };
    } else {
        stack[sp++] = (WalkFrame){
            .dom_node = ctx->document->root,
            .next_child = dom_flat_first(ctx->document->root),
            .a11y_parent = root_idx,
            .a11y_self = root_idx,
            .dom_depth = 0,
            .a11y_depth = 0,
            .visible = true
        };
    }

    while (sp > 0 && st == ASTER_OK && !ctx->stop_tree) {
        if (a11y_check_cancel(ctx)) { st = a11y_abort_status(ctx); break; }
        WalkFrame *f = &stack[sp - 1u];
        AsterNode *child = f->next_child;
        if (!child) {
            if (f->a11y_self != ASTER_A11Y_NO_NODE) st = flush_pending_text(ctx);
            --sp;
            continue;
        }
        /* For modal dialog synthetic root frame, visit only that single modal dialog. */
        f->next_child = (sp == 1u && start_node != ctx->document->root) ? NULL : dom_flat_next(child);

        if (!a11y_count_dom_visit(ctx)) {
            if (ctx->limit_aborted) st = ASTER_LIMIT;
            break;
        }

        if (child->type == ASTER_NODE_TEXT || child->type == ASTER_NODE_CDATA) {
            if (f->visible && !f->skip_direct_text && child->data.length) {
                if (ctx->pending_text.length && ctx->pending_parent != f->a11y_parent) {
                    st = flush_pending_text(ctx);
                    if (st != ASTER_OK || ctx->stop_tree) continue;
                }
                ctx->pending_parent = f->a11y_parent;
                st = a11y_buf_append_collapsed(ctx, &ctx->pending_text, html_string(&child->data), child->data.length);
            }
            continue;
        }
        if (child->type != ASTER_NODE_ELEMENT) continue;
        if (child == f->consumed_legend) continue;
        if (a11y_is_never_rendered_tag(child) || dom_details_closed_content(child)) continue;
        if (dom_is(child, "input") && dom_input_type(child) == DOM_INPUT_HIDDEN) continue;
        if (a11y_is_aria_hidden(child) || a11y_node_is_inert(child)) continue;

        const CssComputed *style = NULL;
        st = a11y_style_for(ctx, child, &style);
        if (st == ASTER_NOT_FOUND) { st = ASTER_OK; style = NULL; }
        if (st != ASTER_OK) break;

        bool child_visible = f->visible;
        bool block_elem = false;
        if (style) {
            unsigned disp = style->values[CSS_DISPLAY].keyword;
            if (disp == CSS_DISPLAY_NONE) continue;
            if (style->values[CSS_CONTENT_VISIBILITY].keyword == CSS_CONTENT_HIDDEN) continue;
            child_visible = css_computed_keyword(style, CSS_VISIBILITY, "visible");
            block_elem = (disp != CSS_DISPLAY_INLINE && disp != CSS_DISPLAY_CONTENTS);
        } else {
            if (a11y_has_attr(child, "hidden")) continue;
            if (dom_is(child, "dialog") && !dom_dialog_open(child)) continue;
            if (dom_popover_state(child) != DOM_POPOVER_NONE && !dom_popover_open(child) &&
                !(dom_is(child, "dialog") && dom_dialog_open(child)))
                continue;
        }

        if (dom_is(child, "br")) {
            if (child_visible && !f->skip_direct_text && ctx->pending_text.length &&
                ctx->pending_parent == f->a11y_parent)
                (void)a11y_buf_append_sep(ctx, &ctx->pending_text);
            continue;
        }

        /* Enforce hard DOM nesting bound; grow heap stack lazily when needed. */
        if (sp >= hard_stack_max) {
            ++ctx->stats.omitted_nodes;
            if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_DEPTH)) { st = ASTER_LIMIT; break; }
            continue;
        }
        if (sp == stack_cap) {
            uint32_t next_sc = stack_cap * 2u;
            if (next_sc > hard_stack_max) next_sc = hard_stack_max;
            size_t old_sb = (size_t)stack_cap * sizeof(WalkFrame);
            size_t new_sb = (size_t)next_sc * sizeof(WalkFrame);
            void *grown = NULL;
            if (stack == local_stack) {
                st = a11y_alloc(ctx, new_sb, &grown);
                if (st == ASTER_OK) memcpy(grown, local_stack, old_sb);
            } else {
                st = a11y_realloc(ctx, stack, old_sb, new_sb, &grown);
            }
            if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE) {
                ++ctx->stats.omitted_nodes;
                ctx->stop_tree = true;
                st = ASTER_OK;
                break;
            }
            if (st != ASTER_OK) break;
            stack = grown;
            stack_cap = next_sc;
            f = &stack[sp - 1u];
        }

        bool child_disabled = f->in_disabled || a11y_attr_eq_ci(child, "aria-disabled", "true");
        bool child_sectioning = f->in_sectioning || is_sectioning_tag(child);

        /* CSS visibility:hidden/collapse hides this element itself, but a descendant
         * with visibility:visible can still appear, so descend transparently. */
        if (!child_visible || dom_is(child, "slot")) {
            AsterNode *sub = dom_flat_first(child);
            if (sub) {
                stack[sp++] = (WalkFrame){
                    .dom_node = child,
                    .next_child = sub,
                    .a11y_parent = f->a11y_parent,
                    .a11y_self = ASTER_A11Y_NO_NODE,
                    .dom_depth = f->dom_depth + 1u,
                    .a11y_depth = f->a11y_depth,
                    .visible = child_visible,
                    .in_sectioning = child_sectioning,
                    .in_disabled = child_disabled,
                    .skip_direct_text = f->skip_direct_text
                };
            }
            continue;
        }

        if (block_elem && ctx->pending_text.length && ctx->pending_parent == f->a11y_parent) {
            st = flush_pending_text(ctx);
            if (st != ASTER_OK || ctx->stop_tree) continue;
        }

        bool focusable = a11y_element_is_focusable(child, style) && !child_disabled;
        bool has_global = a11y_element_has_global_aria(child);
        A11yRoleResolution rr = a11y_resolve_role(child, f->in_sectioning, focusable, has_global, false);

        /* Presentational elements (role=none/presentation without conflict, or decorative img alt="") */
        if (rr.presentational) {
            /* Never promote form-value or sensitive control children (e.g. <textarea> text). */
            if (dom_is(child, "img") || dom_is(child, "input") || dom_is(child, "textarea") ||
                a11y_is_sensitive_control(child))
                continue;
            AsterNode *sub = dom_flat_first(child);
            if (sub) {
                stack[sp++] = (WalkFrame){
                    .dom_node = child,
                    .next_child = sub,
                    .a11y_parent = f->a11y_parent,
                    .a11y_self = ASTER_A11Y_NO_NODE,
                    .dom_depth = f->dom_depth + 1u,
                    .a11y_depth = f->a11y_depth,
                    .visible = true,
                    .in_sectioning = child_sectioning,
                    .in_disabled = child_disabled,
                    .skip_direct_text = f->skip_direct_text
                };
            }
            continue;
        }

        /* Wrapping <label><input ...> Text</label> without explicit ARIA:
         * promote the control transparently and suppress duplicate label text. */
        if (!rr.explicit_role && !has_global && is_wrapping_label(child)) {
            AsterNode *sub = dom_flat_first(child);
            if (sub) {
                stack[sp++] = (WalkFrame){
                    .dom_node = child,
                    .next_child = sub,
                    .a11y_parent = f->a11y_parent,
                    .a11y_self = ASTER_A11Y_NO_NODE,
                    .dom_depth = f->dom_depth + 1u,
                    .a11y_depth = f->a11y_depth,
                    .visible = true,
                    .in_sectioning = child_sectioning,
                    .in_disabled = child_disabled,
                    .skip_direct_text = true
                };
            }
            continue;
        }

        A11yBuf name_buf, desc_buf, val_buf, roledesc_buf;
        a11y_buf_init(&name_buf, ctx->options.max_text_bytes);
        a11y_buf_init(&desc_buf, ctx->options.max_text_bytes);
        a11y_buf_init(&val_buf, ctx->options.max_text_bytes);
        a11y_buf_init(&roledesc_buf, ctx->options.max_text_bytes);
        AsterA11yNameSource name_src = ASTER_A11Y_NAME_NONE;

        st = a11y_compute_name(ctx, child, rr.role, &name_buf, &name_src);
        if (st == ASTER_OK && name_buf.length && !rr.explicit_role &&
            (dom_is(child, "section") || (child->ns == ASTER_NS_SVG && !strcmp(html_string(&child->name), "svg")))) {
            rr = a11y_resolve_role(child, f->in_sectioning, focusable, has_global, true);
        }
        if (st == ASTER_OK) {
            AsterStringView nv = { name_buf.data ? name_buf.data : "", name_buf.length };
            st = a11y_compute_description(ctx, child, name_src, nv, &desc_buf);
        }

        AsterA11yNode proto = { 0 };
        proto.role = rr.role;
        proto.name_source = name_src;
        if (st == ASTER_OK)
            st = populate_states_and_value(ctx, child, style, &rr, child_disabled, &proto, &val_buf);

        if (st == ASTER_OK) {
            AsterStringView rd = aster_node_attribute(child, "aria-roledescription", NULL);
            if (rd.length) {
                st = a11y_buf_append_collapsed(ctx, &roledesc_buf, rd.data, rd.length);
                a11y_buf_trim_end(&roledesc_buf);
            }
        }

        bool emit = (st == ASTER_OK) &&
                    (rr.role != ASTER_A11Y_ROLE_GENERIC ||
                     keep_generic_node(&proto, name_buf.length, desc_buf.length, roledesc_buf.length));

        uint32_t emitted_idx = ASTER_A11Y_NO_NODE;
        bool depth_skipped = false;
        if (st == ASTER_OK && emit) {
            st = flush_pending_text(ctx);
            if (st == ASTER_OK && !ctx->stop_tree) {
                if (f->a11y_depth + 1u > ctx->options.max_depth) {
                    ++ctx->stats.omitted_nodes;
                    depth_skipped = true;
                    if (!a11y_hit_limit(ctx, ASTER_A11Y_TRUNC_DEPTH)) st = ASTER_LIMIT;
                } else {
                    A11yNodeStrings strs = { 0 };
                    if (name_buf.length) st = a11y_intern_string(ctx, name_buf.data, name_buf.length, &strs.name);
                    if (st == ASTER_OK && desc_buf.length)
                        st = a11y_intern_string(ctx, desc_buf.data, desc_buf.length, &strs.description);
                    if (st == ASTER_OK && val_buf.length)
                        st = a11y_intern_string(ctx, val_buf.data, val_buf.length, &strs.value);
                    if (st == ASTER_OK && child->name.length)
                        st = a11y_intern_string(ctx, html_string(&child->name), child->name.length, &strs.tag);
                    if (st == ASTER_OK && roledesc_buf.length)
                        st = a11y_intern_string(ctx, roledesc_buf.data, roledesc_buf.length, &strs.role_description);

                    if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE) {
                        ++ctx->stats.omitted_nodes;
                        ctx->stop_tree = true;
                        st = ASTER_OK;
                    } else if (st == ASTER_OK) {
                        st = emit_node(ctx, f->a11y_parent, &proto, &strs, &emitted_idx);
                        if (st == ASTER_LIMIT && ctx->options.limit_policy == ASTER_A11Y_LIMIT_TRUNCATE)
                            st = ASTER_OK;
                    }
                }
            }
        }

        bool name_nonempty = name_buf.length > 0;
        a11y_buf_free(ctx, &name_buf);
        a11y_buf_free(ctx, &desc_buf);
        a11y_buf_free(ctx, &val_buf);
        a11y_buf_free(ctx, &roledesc_buf);
        if (st != ASTER_OK || ctx->stop_tree || depth_skipped) continue;

        /* Decide whether to descend into child's flat-tree children. */
        bool descend = true;
        unsigned rflags = a11y_role_flags(rr.role);
        if (dom_is(child, "input") || dom_is(child, "textarea") || a11y_is_sensitive_control(child)) {
            descend = false;
        } else if (emit && (rflags & A11Y_RF_PRESENTATIONAL_CHILDREN)) {
            descend = false;
        } else if (emit && (rflags & A11Y_RF_NAME_FROM_CONTENT)) {
            if (name_nonempty && !has_semantic_descendant(ctx, child, 0)) descend = false;
        }

        if (descend) {
            AsterNode *sub = dom_flat_first(child);
            if (sub) {
                AsterNode *consumed_legend = NULL;
                if (emit && dom_is(child, "fieldset") && name_src == ASTER_A11Y_NAME_HOST_LABEL) {
                    for (AsterNode *lg = child->first; lg; lg = lg->next) {
                        if (dom_is(lg, "legend")) {
                            if (!has_semantic_descendant(ctx, lg, 0)) consumed_legend = lg;
                            break;
                        }
                    }
                }
                stack[sp++] = (WalkFrame){
                    .dom_node = child,
                    .next_child = sub,
                    .a11y_parent = emit ? emitted_idx : f->a11y_parent,
                    .a11y_self = emit ? emitted_idx : ASTER_A11Y_NO_NODE,
                    .dom_depth = f->dom_depth + 1u,
                    .a11y_depth = emit ? (f->a11y_depth + 1u) : f->a11y_depth,
                    .visible = true,
                    .in_sectioning = child_sectioning,
                    .in_disabled = child_disabled,
                    .skip_direct_text = emit ? false : f->skip_direct_text,
                    .consumed_legend = consumed_legend
                };
            }
        }
    }

    if (st == ASTER_OK) st = flush_pending_text(ctx);
    if (stack != local_stack) a11y_free(ctx, stack, (size_t)stack_cap * sizeof(WalkFrame));
    return st;
}

static void cleanup_scratch(A11yCtx *ctx)
{
    a11y_buf_free(ctx, &ctx->pending_text);
    if (ctx->str_slots) {
        a11y_free(ctx, ctx->str_slots, (size_t)ctx->node_cap * sizeof(A11yNodeStrings));
        ctx->str_slots = NULL;
    }
    if (ctx->last_child) {
        a11y_free(ctx, ctx->last_child, (size_t)ctx->node_cap * sizeof(uint32_t));
        ctx->last_child = NULL;
    }
}

static void cleanup_all(A11yCtx *ctx)
{
    cleanup_scratch(ctx);
    if (ctx->nodes) {
        a11y_free(ctx, ctx->nodes, (size_t)ctx->node_cap * sizeof(AsterA11yNode));
        ctx->nodes = NULL;
    }
    if (ctx->strings) {
        a11y_free(ctx, ctx->strings, ctx->str_cap);
        ctx->strings = NULL;
    }
    ctx->node_cap = 0;
    ctx->str_cap = 0;
    ctx->str_len = 0;
}

static AsterStringView resolve_str(const char *pool, A11yStrRef ref)
{
    if (!ref.length || !pool) return (AsterStringView){ "", 0 };
    return (AsterStringView){ pool + ref.offset, ref.length };
}

AsterStatus aster_a11y_export(AsterDocument *document,
                              const AsterA11yOptions *options,
                              AsterA11yTree **out,
                              AsterA11yStats *stats)
{
    if (out) *out = NULL;
    if (stats) *stats = (AsterA11yStats){ 0 };
    if (!document || !out) {
        if (stats) stats->status = ASTER_INVALID;
        return ASTER_INVALID;
    }
    Aster *owner = document->owner;
    if (!owner || owner->closed || document->destroying) {
        if (stats) stats->status = ASTER_CLOSED;
        return ASTER_CLOSED;
    }
    if (document->a11y_busy) {
        if (stats) stats->status = ASTER_BUSY;
        return ASTER_BUSY;
    }

    AsterA11yOptions opt;
    aster_a11y_options_init(&opt);
    if (options) {
        if (options->max_nodes) opt.max_nodes = options->max_nodes;
        if (options->max_depth) opt.max_depth = options->max_depth;
        if (options->max_dom_visits) opt.max_dom_visits = options->max_dom_visits;
        if (options->max_bytes) opt.max_bytes = options->max_bytes;
        if (options->max_text_bytes) opt.max_text_bytes = options->max_text_bytes;
        opt.limit_policy = options->limit_policy;
        opt.include_bounds = options->include_bounds;
        opt.should_cancel = options->should_cancel;
        opt.cancel_context = options->cancel_context;
    }

    A11yCtx ctx = { 0 };
    ctx.owner = owner;
    ctx.document = document;
    ctx.options = opt;
    ctx.pending_parent = ASTER_A11Y_NO_NODE;
    ctx.stats.document_revision = document->revision;
    a11y_buf_init(&ctx.pending_text, opt.max_text_bytes);

    AsterA11yTree *tree = NULL;
    AsterStatus st = ASTER_OK;

    /* Hold callback_depth and a11y_busy for the entire export so any should_cancel
     * callback obeys Aster's deferred-close, non-destroy, and non-reentrancy rules. */
    document->a11y_busy = true;
    ++owner->callback_depth;

    if (opt.should_cancel) {
        bool req_cancel = opt.should_cancel(opt.cancel_context);
        if (owner->closed || document->destroying) {
            st = ASTER_CLOSED;
            goto fail_exit;
        }
        if (req_cancel) {
            st = ASTER_CANCELLED;
            goto fail_exit;
        }
    }

    /* Even the snapshot header itself must fit within max_bytes. */
    if (opt.max_bytes < sizeof(AsterA11yTree)) {
        ctx.stats.truncated = true;
        ctx.stats.truncation_flags = ASTER_A11Y_TRUNC_BYTES;
        st = ASTER_LIMIT;
        goto fail_exit;
    }

    /* Flush controls and styles (without forcing full layout unless bounds requested). */
    st = dom_controls_flush(document);
    if (st == ASTER_OK) {
        if (document->view && document->view_flush) {
            st = document->view_flush(document->view, opt.include_bounds);
            if (st == ASTER_OK) ctx.styles = document->style;
        } else {
            st = css_document_style_acquire(document, &ctx.styles);
            if (st == ASTER_OK) st = css_document_style_flush(ctx.styles);
        }
    }
    if (owner->closed || document->destroying) st = ASTER_CLOSED;
    if (st != ASTER_OK) goto fail_exit;

    ctx.stats.document_revision = document->revision;
    if (document->view && document->view_active)
        ctx.active_node = document->view_active(document->view);

    /* Reserve snapshot struct size in byte tracking upfront. */
    void *raw_tree = NULL;
    st = a11y_alloc(&ctx, sizeof(AsterA11yTree), &raw_tree);
    if (st != ASTER_OK) goto fail_exit;
    tree = raw_tree;
    *tree = (AsterA11yTree){ .owner = owner };

    AsterNode *start_node = document->root;
    if (document->top_modal && dom_tree_root(&document->top_modal->node, true) == document->root)
        start_node = &document->top_modal->node;

    st = walk_document(&ctx, start_node);

    {
        AsterStatus abort_st = a11y_abort_status(&ctx);
        if (abort_st != ASTER_OK) st = abort_st;
        else if (owner->closed || document->destroying) st = ASTER_CLOSED;
    }
    if (st != ASTER_OK) goto fail_exit;

    /* Resolve string offsets to pointers inside the finalized string pool. */
    for (uint32_t i = 0; i < ctx.stats.node_count; ++i) {
        AsterA11yNode *n = &ctx.nodes[i];
        const A11yNodeStrings *s = &ctx.str_slots[i];
        n->name = resolve_str(ctx.strings, s->name);
        n->description = resolve_str(ctx.strings, s->description);
        n->value = resolve_str(ctx.strings, s->value);
        n->tag = resolve_str(ctx.strings, s->tag);
        n->role_description = resolve_str(ctx.strings, s->role_description);
    }

    cleanup_scratch(&ctx);

    tree->nodes = ctx.nodes;
    tree->strings = ctx.strings;
    tree->node_bytes = (size_t)ctx.node_cap * sizeof(AsterA11yNode);
    tree->string_bytes = ctx.str_cap;
    ctx.stats.snapshot_bytes = sizeof(AsterA11yTree) + tree->node_bytes + tree->string_bytes;
    ctx.stats.status = ASTER_OK;
    tree->stats = ctx.stats;

    document->a11y_busy = false;
    --owner->callback_depth;

    *out = tree;
    if (stats) *stats = ctx.stats;
    return ASTER_OK;

fail_exit:
    cleanup_all(&ctx);
    if (tree) a11y_free(&ctx, tree, sizeof(AsterA11yTree));
    document->a11y_busy = false;
    --owner->callback_depth;
    /* Complete deferred shutdown only after releasing all temporary allocations
     * and clearing document->a11y_busy; do not dereference document afterwards. */
    if (owner->closed) aster_close(owner);
    ctx.stats.node_count = 0;
    ctx.stats.snapshot_bytes = 0;
    ctx.stats.status = st;
    if (stats) *stats = ctx.stats;
    return st;
}

void aster_a11y_tree_destroy(AsterA11yTree *tree)
{
    if (!tree) return;
    Aster *owner = tree->owner;
    aster_free(owner, tree->nodes);
    aster_free(owner, tree->strings);
    aster_free(owner, tree);
}

size_t aster_a11y_tree_node_count(const AsterA11yTree *tree)
{
    return tree ? tree->stats.node_count : 0u;
}

const AsterA11yNode *aster_a11y_tree_node(const AsterA11yTree *tree, uint32_t index)
{
    if (!tree || index >= tree->stats.node_count) return NULL;
    return &tree->nodes[index];
}

AsterA11yStats aster_a11y_tree_stats(const AsterA11yTree *tree)
{
    if (!tree) return (AsterA11yStats){ .status = ASTER_INVALID };
    return tree->stats;
}
