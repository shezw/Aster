/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "document_style.h"
#include "serialize.h"
#include "grid_definition.h"
#include "supports.h"
#include "capabilities.h"
#include <string.h>

/* Indexed by the same product-specific enum as the CSS parser. */
static const char *const cssom_aliases[CSS_PROPERTY_COUNT] = {
#include "cssom_aliases.inc"
};

enum { STYLE_LENGTH,STYLE_ITEM,STYLE_VALUE,STYLE_PRIORITY,STYLE_TEXT,STYLE_SET,STYLE_REMOVE,STYLE_REPLACE };
typedef enum { STYLE_INLINE = 0, STYLE_COMPUTED = 1, STYLE_RULE = 2 } StyleKind;
typedef struct {
    StyleKind kind;
    int32_t pseudo;
    AsterNode *node;
    JSValue owner;
    JSValue rule_access;
} StyleObject;

typedef struct { AsterNode *node; const CssComputed *style; bool layout,min_auto_zero; CssPseudo pseudo; } ResolvedContext;

static JSClassID style_class;
static CssProperty sorted_longhands[CSS_LONGHAND_COUNT];
static uint32_t sorted_longhand_count;
static size_t prop_name_len[CSS_PROPERTY_COUNT];
static bool cssom_tables_ready;

static void init_cssom_tables(void)
{
    if (cssom_tables_ready) return;
    uint32_t count = 0;
    for (CssProperty p = 0; p < CSS_PROPERTY_COUNT; ++p) {
        const char *name = css_property_name(p);
        prop_name_len[p] = name ? strlen(name) : 0;
        if (p < CSS_LONGHAND_COUNT && css_property_supported(p)) {
            uint32_t pos = count;
            while (pos > 0 && strcmp(css_property_name(sorted_longhands[pos - 1]), name) > 0) {
                sorted_longhands[pos] = sorted_longhands[pos - 1];
                --pos;
            }
            sorted_longhands[pos] = p;
            ++count;
        }
    }
    sorted_longhand_count = count;
    cssom_tables_ready = true;
}

static bool ascii_ieq_important(const char *s, size_t len)
{
    if (len != 9) return false;
    static const char ref[] = "important";
    for (size_t i = 0; i < 9; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c != (unsigned char)ref[i]) return false;
    }
    return true;
}

static StyleObject *style_receiver(JSContext *ctx, JSValueConst self)
{
    StyleObject *so = JS_GetOpaque2(ctx, self, style_class);
    if (!so) return NULL;
    return so;
}

static void style_finalize(JSRuntime *rt, JSValue val)
{
    StyleObject *so = JS_GetOpaque(val, style_class);
    if (!so) return;
    JS_FreeValueRT(rt, so->owner);
    JS_FreeValueRT(rt, so->rule_access);
    js_free_rt(rt, so);
}

static void style_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    StyleObject *so = JS_GetOpaque(val, style_class);
    if (!so) return;
    JS_MarkValue(rt, so->owner, mark);
    JS_MarkValue(rt, so->rule_access, mark);
}

static JSValue create_style_object(JSContext *ctx, StyleKind kind, int32_t pseudo,
                                   JSValueConst owner, JSValueConst rule_access)
{
    JSValue obj = JS_NewObjectClass(ctx, style_class);
    if (JS_IsException(obj)) return obj;
    StyleObject *so = js_malloc(ctx, sizeof(*so));
    if (!so) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    so->kind = kind;
    so->pseudo = pseudo;
    so->node = kind != STYLE_RULE ? script_node(ctx, owner) : NULL;
    so->owner = JS_DupValue(ctx, owner);
    so->rule_access = JS_DupValue(ctx, rule_access);
    JS_SetOpaque(obj, so);
    return obj;
}

static bool resolve_value(void *context, CssProperty p, double *out)
{
    ResolvedContext *resolved = context; AsterNode *node = resolved->node; AsterDocument *d = node->document;
    if ((p == CSS_MIN_WIDTH || p == CSS_MIN_HEIGHT) && resolved->min_auto_zero && css_computed_keyword(resolved->style, p, "auto")) { *out = 0; return true; }
    if (resolved->pseudo) return resolved->layout && d->view_pseudo_used_value && d->view_pseudo_used_value(d->view, node, resolved->pseudo, (unsigned)p, out);
    return resolved->layout && d->view_used_value && d->view_used_value(d->view, node, (unsigned)p, out);
}

static AsterStatus resolve_grid_track(void *context, CssProperty property, HtmlBuffer *out)
{
    ResolvedContext *resolved = context;
    AsterDocument *doc = resolved->node->document;
    if (!doc->view_grid_used_value) return ASTER_NOT_FOUND;
    return doc->view_grid_used_value(doc->view, resolved->node, (unsigned)resolved->pseudo, (unsigned)property, out);
}

static AsterStatus parse_computed_pseudo(Aster *owner, const char *source, size_t length, int32_t *out)
{
    int32_t pseudo = CSS_PSEUDO_NONE;
    AsterStatus status = ASTER_OK;
    if (length && source[0] == ':') {
        pseudo = -1;
        CssSyntax syntax = {0};
        status = css_tokenize(owner, source, length, false, &syntax);
        if (status == ASTER_OK) {
            uint32_t end = (uint32_t)syntax.count - 1, i = 1;
            if (i < end && syntax.tokens[i].kind == CSS_COLON) ++i;
            if (i < end && syntax.tokens[i].kind == CSS_IDENT && i + 1 == end) {
                if (css_equal(&syntax, syntax.tokens[i].text, "before", true)) pseudo = CSS_PSEUDO_BEFORE;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "placeholder", true)) pseudo = CSS_PSEUDO_PLACEHOLDER;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "-webkit-inner-spin-button", true)) pseudo = CSS_PSEUDO_SPIN_BUTTON;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "file-selector-button", true)) pseudo = CSS_PSEUDO_FILE_BUTTON;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "backdrop", true)) pseudo = CSS_PSEUDO_BACKDROP;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "details-content", true)) pseudo = CSS_PSEUDO_DETAILS_CONTENT;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "marker", true)) pseudo = CSS_PSEUDO_MARKER;
                else if (i == 2 && css_equal(&syntax, syntax.tokens[i].text, "selection", true)) pseudo = CSS_PSEUDO_SELECTION;
                else if (css_equal(&syntax, syntax.tokens[i].text, "after", true)) pseudo = CSS_PSEUDO_AFTER;
            }
        }
        css_syntax_destroy(&syntax);
    }
    *out = pseudo;
    return status;
}

static AsterStatus acquire_computed(AsterScript *script, AsterNode *node, int32_t pseudo,
                                    bool layout, CssDocumentStyle **styles_out, const CssComputed **style_out)
{
    *styles_out = NULL;
    *style_out = NULL;
    AsterDocument *d = node->document;
    AsterStatus status = ASTER_OK;
    AsterNode *root = node;
    for (AsterNode *p; (p = dom_flat_parent(root));) root = p;
    if (pseudo >= CSS_PSEUDO_NONE && pseudo <= CSS_PSEUDO_SELECTION && d == script->document && root == d->root) {
        if (d->view_flush) status = d->view_flush(d->view, layout);
        if (status == ASTER_OK && d->view_query_node) status = d->view_query_node(d->view, node);
        if (status == ASTER_OK) status = css_document_style_acquire(d, styles_out);
        if (status == ASTER_OK && pseudo) {
            status = css_document_pseudo_get(*styles_out, node, (CssPseudo)pseudo, true, style_out);
            if (status == ASTER_OK && d->view_flush) {
                status = d->view_flush(d->view, layout);
                if (status == ASTER_OK) status = css_document_pseudo_get(*styles_out, node, (CssPseudo)pseudo, false, style_out);
            }
        } else if (status == ASTER_OK) {
            status = css_document_style_get(*styles_out, node, style_out);
        }
        if (status == ASTER_NOT_FOUND) status = ASTER_OK;
    }
    return status;
}

static JSValue computed_value_direct(JSContext *ctx, AsterNode *node, int32_t pseudo,
                                     CssProperty property, AsterStringView key)
{
    AsterScript *script = script_context(ctx);
    bool layout = css_computed_needs_layout(property);
    CssDocumentStyle *styles = NULL;
    const CssComputed *style = NULL;
    AsterStatus status = acquire_computed(script, node, pseudo, layout, &styles, &style);
    HtmlBuffer text = {0};
    JSValue result = JS_UNDEFINED;
    ResolvedContext resolved = {.node = node, .style = style, .layout = layout, .min_auto_zero = true, .pseudo = (CssPseudo)pseudo};
    if (status == ASTER_OK && style && (property == CSS_MIN_WIDTH || property == CSS_MIN_HEIGHT) && css_computed_keyword(style, property, "auto")) {
        bool hidden = css_computed_keyword(style, CSS_DISPLAY, "none"), flex = false;
        for (AsterNode *parent = pseudo ? node : node->parent; parent && parent->type == ASTER_NODE_ELEMENT && !hidden; parent = parent->parent) {
            const CssComputed *ancestor = NULL; status = css_document_style_get(styles, parent, &ancestor); if (status != ASTER_OK) break;
            if (parent == (pseudo ? node : node->parent))
                flex = css_computed_keyword(ancestor, CSS_DISPLAY, "flex") || css_computed_keyword(ancestor, CSS_DISPLAY, "inline-flex") ||
                       css_computed_keyword(ancestor, CSS_DISPLAY, "grid") || css_computed_keyword(ancestor, CSS_DISPLAY, "inline-grid");
            hidden = css_computed_keyword(ancestor, CSS_DISPLAY, "none");
        }
        resolved.min_auto_zero = hidden || !flex || css_computed_keyword(style, CSS_POSITION, "absolute") || css_computed_keyword(style, CSS_POSITION, "fixed");
    }
    if (status == ASTER_OK) {
        if (style && css_property_supported(property)) {
            status = ASTER_NOT_FOUND;
            if (property == CSS_GRID_TEMPLATE_COLUMNS || property == CSS_GRID_TEMPLATE_ROWS)
                status = resolve_grid_track(&resolved, property, &text);
            else if (property == CSS_GRID_TEMPLATE || property == CSS_GRID)
                status = css_grid_definition_resolved(style, property, resolve_grid_track, &resolved, &text);
            if (status == ASTER_NOT_FOUND)
                status = css_computed_serialize(style, key, resolve_value, &resolved, &text);
        }
        if (status == ASTER_OK) result = JS_NewStringLen(ctx, html_string(&text), text.length);
    }
    if (status != ASTER_OK) result = script_status(ctx, status);
    html_buffer_free(script->owner, &text);
    return result;
}

static JSValue rule_call(JSContext *ctx, StyleObject *so, int op, int extra_argc, JSValueConst *extra_argv)
{
    JSValue argv[5];
    argv[0] = so->owner;
    argv[1] = JS_NewInt32(ctx, op);
    for (int i = 0; i < extra_argc; ++i) argv[2 + i] = extra_argv[i];
    return JS_Call(ctx, so->rule_access, JS_UNDEFINED, 2 + extra_argc, argv);
}

static int style_get_length(JSContext *ctx, StyleObject *so, uint32_t *out)
{
    if (so->kind == STYLE_RULE) {
        JSValue r = rule_call(ctx, so, STYLE_LENGTH, 0, NULL);
        if (JS_IsException(r)) return -1;
        int ok = JS_ToUint32(ctx, out, r);
        JS_FreeValue(ctx, r);
        return ok < 0 ? -1 : 0;
    }
    AsterNode *node = script_node(ctx, so->owner);
    if (!node) return -1;
    if (so->kind == STYLE_COMPUTED) {
        CssDocumentStyle *styles = NULL;
        const CssComputed *style = NULL;
        AsterStatus status = acquire_computed(script_context(ctx), node, so->pseudo, false, &styles, &style);
        if (status != ASTER_OK) { script_status(ctx, status); return -1; }
        *out = style ? (uint32_t)(sorted_longhand_count + css_variables_count(style->variables)) : 0;
        return 0;
    }
    CssDocumentStyle *styles = NULL;
    const CssDeclarationBlock *block = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_document_inline(styles, node, &block);
    if (status != ASTER_OK) { script_status(ctx, status); return -1; }
    *out = (uint32_t)css_block_length(block);
    return 0;
}

static JSValue style_get_item(JSContext *ctx, StyleObject *so, uint32_t index)
{
    if (so->kind == STYLE_RULE) {
        JSValue arg = JS_NewUint32(ctx, index);
        return rule_call(ctx, so, STYLE_ITEM, 1, &arg);
    }
    AsterNode *node = script_node(ctx, so->owner);
    if (!node) return JS_EXCEPTION;
    if (so->kind == STYLE_COMPUTED) {
        CssDocumentStyle *styles = NULL;
        const CssComputed *style = NULL;
        AsterStatus status = acquire_computed(script_context(ctx), node, so->pseudo, false, &styles, &style);
        if (status != ASTER_OK) return script_status(ctx, status);
        if (!style) return JS_NewString(ctx, "");
        if (index < sorted_longhand_count) {
            CssProperty p = sorted_longhands[index];
            return JS_NewStringLen(ctx, css_property_name(p), prop_name_len[p]);
        }
        AsterStringView item = css_variables_item(style->variables, index - sorted_longhand_count);
        return JS_NewStringLen(ctx, item.data, item.length);
    }
    CssDocumentStyle *styles = NULL;
    const CssDeclarationBlock *block = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_document_inline(styles, node, &block);
    if (status != ASTER_OK) return script_status(ctx, status);
    AsterStringView text = css_block_item(block, index);
    return JS_NewStringLen(ctx, text.data, text.length);
}

static JSValue style_inline_set_prop(JSContext *ctx, AsterNode *node, CssProperty prop, AsterStringView key,
                                     AsterStringView val, bool important)
{
    AsterScript *script = script_context(ctx);
    uint64_t hp0 = script->hotpath_enabled ? aster_now_ns(script->owner) : 0;
    CssDocumentStyle *styles = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) {
        bool fast_used = false;
        status = css_document_inline_set_prop(styles, node, prop, key, val, important, &fast_used);
        if (!fast_used && status == ASTER_OK) {
            const CssDeclarationBlock *block = NULL;
            status = css_document_inline(styles, node, &block);
            CssDeclarationBlock *replacement = NULL;
            if (status == ASTER_OK) status = css_block_clone(block, &replacement);
            bool changed = false;
            if (status == ASTER_OK) status = css_block_set_prop(replacement, prop, key, val, important, &changed);
            if (status == ASTER_OK && changed) {
                status = css_document_inline_commit(styles, node, replacement);
                if (status == ASTER_OK) replacement = NULL;
            }
            css_block_destroy(replacement);
        }
    }
    if (script->custom_head) script_custom_flush(script);
    if (hp0) {
        ++script->hotpath.set_style_cnt;
        script->hotpath.set_style_ns += aster_now_ns(script->owner) - hp0;
        script->hotpath.str_bytes_in += key.length + val.length;
        if (key.length >= 2 && key.data[0] == '-' && key.data[1] == '-') ++script->hotpath.set_style_var_cnt;
    }
    return status == ASTER_OK ? JS_UNDEFINED : script_status(ctx, status);
}

static JSValue style_inline_set_direct(JSContext *ctx, AsterNode *node, AsterStringView key,
                                       AsterStringView val, bool important)
{
    return style_inline_set_prop(ctx, node, css_property_find(key), key, val, important);
}

static JSValue style_inline_get_direct(JSContext *ctx, AsterNode *node, AsterStringView key)
{
    AsterScript *script = script_context(ctx);
    CssDocumentStyle *styles = NULL;
    const CssDeclarationBlock *block = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_document_inline(styles, node, &block);
    if (status != ASTER_OK) return script_status(ctx, status);
    HtmlBuffer text = {0};
    status = css_block_value(block, key, &text);
    JSValue result = status == ASTER_OK ? JS_NewStringLen(ctx, html_string(&text), text.length) : script_status(ctx, status);
    html_buffer_free(script->owner, &text);
    return result;
}

static JSValue style_prop_get(JSContext *ctx, JSValueConst self, int magic)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    CssProperty p = (CssProperty)magic;
    const char *name = css_property_name(p);
    size_t len = prop_name_len[p];
    if (so->kind == STYLE_INLINE) {
        AsterNode *node = so->node;
        if (!node) return JS_EXCEPTION;
        return style_inline_get_direct(ctx, node, (AsterStringView){name, len});
    }
    if (so->kind == STYLE_COMPUTED) {
        AsterNode *node = so->node;
        if (!node) return JS_EXCEPTION;
        return computed_value_direct(ctx, node, so->pseudo, p, (AsterStringView){name, len});
    }
    JSValue key = JS_NewStringLen(ctx, name, len);
    if (JS_IsException(key)) return key;
    JSValue res = rule_call(ctx, so, STYLE_VALUE, 1, &key);
    JS_FreeValue(ctx, key);
    return res;
}

static JSValue style_prop_set(JSContext *ctx, JSValueConst self, JSValueConst value, int magic)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    const char *val_str = "";
    size_t val_len = 0;
    bool free_val = false;
    if (!JS_IsNull(value)) {
        if (!aster_qjs_ascii_view(value, &val_str, &val_len)) {
            val_str = JS_ToCStringLen(ctx, &val_len, value);
            if (!val_str) return JS_EXCEPTION;
            free_val = true;
        }
    }
    if (so->kind == STYLE_COMPUTED) {
        if (free_val) JS_FreeCString(ctx, val_str);
        return script_dom_error(ctx, "NoModificationAllowedError", "Computed style is read-only");
    }
    CssProperty p = (CssProperty)magic;
    const char *name = css_property_name(p);
    size_t name_len = prop_name_len[p];
    if (so->kind == STYLE_INLINE) {
        AsterNode *node = so->node;
        JSValue res = node ? style_inline_set_prop(ctx, node, p, (AsterStringView){name, name_len},
                                                   (AsterStringView){val_str, val_len}, false) : JS_EXCEPTION;
        if (free_val) JS_FreeCString(ctx, val_str);
        return res;
    }
    JSValue args[3] = { JS_NewStringLen(ctx, name, name_len), JS_NewStringLen(ctx, val_str, val_len), JS_FALSE };
    if (free_val) JS_FreeCString(ctx, val_str);
    JSValue res = (JS_IsException(args[0]) || JS_IsException(args[1])) ? JS_EXCEPTION : rule_call(ctx, so, STYLE_SET, 3, args);
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, args[1]);
    return res;
}

static JSValue style_css_text_get(JSContext *ctx, JSValueConst self)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    if (so->kind == STYLE_COMPUTED) return JS_NewString(ctx, "");
    if (so->kind == STYLE_RULE) return rule_call(ctx, so, STYLE_TEXT, 0, NULL);
    AsterNode *node = script_node(ctx, so->owner);
    if (!node) return JS_EXCEPTION;
    AsterScript *script = script_context(ctx);
    CssDocumentStyle *styles = NULL;
    const CssDeclarationBlock *block = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_document_inline(styles, node, &block);
    if (status != ASTER_OK) return script_status(ctx, status);
    HtmlBuffer text = {0};
    status = css_block_serialize(block, &text);
    JSValue res = status == ASTER_OK ? JS_NewStringLen(ctx, html_string(&text), text.length) : script_status(ctx, status);
    html_buffer_free(script->owner, &text);
    return res;
}

static JSValue style_css_text_set(JSContext *ctx, JSValueConst self, JSValueConst value)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, value);
    if (!text) return JS_EXCEPTION;
    if (so->kind == STYLE_COMPUTED) {
        JS_FreeCString(ctx, text);
        return script_dom_error(ctx, "NoModificationAllowedError", "Computed style is read-only");
    }
    if (so->kind == STYLE_RULE) {
        JSValue arg = JS_NewStringLen(ctx, text, len);
        JS_FreeCString(ctx, text);
        if (JS_IsException(arg)) return arg;
        JSValue res = rule_call(ctx, so, STYLE_REPLACE, 1, &arg);
        JS_FreeValue(ctx, arg);
        return res;
    }
    AsterNode *node = script_node(ctx, so->owner);
    if (!node) { JS_FreeCString(ctx, text); return JS_EXCEPTION; }
    AsterScript *script = script_context(ctx);
    uint64_t hp0 = script->hotpath_enabled ? aster_now_ns(script->owner) : 0;
    size_t hp_len = len;
    CssDocumentStyle *styles = NULL;
    CssDeclarationBlock *replacement = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_block_parse(script->owner, text, len, &replacement);
    JS_FreeCString(ctx, text);
    if (status == ASTER_OK && replacement) {
        status = css_document_inline_commit(styles, node, replacement);
        if (status == ASTER_OK) replacement = NULL;
    }
    css_block_destroy(replacement);
    if (script->custom_head) script_custom_flush(script);
    if (hp0) {
        ++script->hotpath.set_style_cnt;
        script->hotpath.set_style_ns += aster_now_ns(script->owner) - hp0;
        script->hotpath.str_bytes_in += hp_len;
    }
    return status == ASTER_OK ? JS_UNDEFINED : script_status(ctx, status);
}

static JSValue style_length_get(JSContext *ctx, JSValueConst self)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    uint32_t len = 0;
    if (style_get_length(ctx, so, &len) < 0) return JS_EXCEPTION;
    return JS_NewUint32(ctx, len);
}

static JSValue style_parent_rule_get(JSContext *ctx, JSValueConst self)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    return so->kind == STYLE_RULE ? JS_DupValue(ctx, so->owner) : JS_NULL;
}

static JSValue style_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Index required");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    return style_get_item(ctx, so, idx);
}

static JSValue style_get_property_value(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Property required");
    size_t len = 0;
    const char *name = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!name) return JS_EXCEPTION;
    if (so->kind == STYLE_RULE) {
        JSValue arg = JS_NewStringLen(ctx, name, len);
        JS_FreeCString(ctx, name);
        if (JS_IsException(arg)) return arg;
        JSValue res = rule_call(ctx, so, STYLE_VALUE, 1, &arg);
        JS_FreeValue(ctx, arg);
        return res;
    }
    AsterNode *node = script_node(ctx, so->owner);
    JSValue res = JS_EXCEPTION;
    if (node) {
        AsterStringView key = {name, len};
        if (so->kind == STYLE_INLINE) res = style_inline_get_direct(ctx, node, key);
        else res = computed_value_direct(ctx, node, so->pseudo, css_property_find(key), key);
    }
    JS_FreeCString(ctx, name);
    return res;
}

static JSValue style_get_property_priority(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Property required");
    size_t len = 0;
    const char *name = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!name) return JS_EXCEPTION;
    if (so->kind == STYLE_COMPUTED) {
        JS_FreeCString(ctx, name);
        return JS_NewString(ctx, "");
    }
    if (so->kind == STYLE_RULE) {
        JSValue arg = JS_NewStringLen(ctx, name, len);
        JS_FreeCString(ctx, name);
        if (JS_IsException(arg)) return arg;
        JSValue res = rule_call(ctx, so, STYLE_PRIORITY, 1, &arg);
        JS_FreeValue(ctx, arg);
        return res;
    }
    AsterNode *node = script_node(ctx, so->owner);
    if (!node) { JS_FreeCString(ctx, name); return JS_EXCEPTION; }
    CssDocumentStyle *styles = NULL;
    const CssDeclarationBlock *block = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_document_inline(styles, node, &block);
    bool imp = status == ASTER_OK && css_block_priority(block, (AsterStringView){name, len});
    JS_FreeCString(ctx, name);
    return status == ASTER_OK ? JS_NewString(ctx, imp ? "important" : "") : script_status(ctx, status);
}

static JSValue style_set_property(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Property and value required");
    size_t name_len = 0, val_len = 0, prio_len = 0;
    const char *name = JS_ToCStringLen(ctx, &name_len, argv[0]);
    if (!name) return JS_EXCEPTION;
    const char *val = "";
    bool free_val = false;
    if (!JS_IsNull(argv[1])) {
        val = JS_ToCStringLen(ctx, &val_len, argv[1]);
        if (!val) { JS_FreeCString(ctx, name); return JS_EXCEPTION; }
        free_val = true;
    }
    const char *prio = "";
    bool free_prio = false;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && !JS_IsNull(argv[2])) {
        prio = JS_ToCStringLen(ctx, &prio_len, argv[2]);
        if (!prio) {
            JS_FreeCString(ctx, name);
            if (free_val) JS_FreeCString(ctx, val);
            return JS_EXCEPTION;
        }
        free_prio = true;
    }
    JSValue res = JS_UNDEFINED;
    if (so->kind == STYLE_COMPUTED) {
        res = script_dom_error(ctx, "NoModificationAllowedError", "Computed style is read-only");
        goto done;
    }
    bool important = false;
    if (val_len > 0) {
        if (prio_len > 0) {
            if (!ascii_ieq_important(prio, prio_len)) goto done;
            important = true;
        }
    }
    if (so->kind == STYLE_INLINE) {
        AsterNode *node = script_node(ctx, so->owner);
        res = node ? style_inline_set_direct(ctx, node, (AsterStringView){name, name_len},
                                             (AsterStringView){val, val_len}, important) : JS_EXCEPTION;
    } else {
        JSValue args[3] = { JS_NewStringLen(ctx, name, name_len), JS_NewStringLen(ctx, val, val_len), JS_NewBool(ctx, important) };
        res = (JS_IsException(args[0]) || JS_IsException(args[1])) ? JS_EXCEPTION : rule_call(ctx, so, STYLE_SET, 3, args);
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
done:
    JS_FreeCString(ctx, name);
    if (free_val) JS_FreeCString(ctx, val);
    if (free_prio) JS_FreeCString(ctx, prio);
    return res;
}

static JSValue style_remove_property(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    StyleObject *so = style_receiver(ctx, self);
    if (!so) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Property required");
    size_t len = 0;
    const char *name = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!name) return JS_EXCEPTION;
    if (so->kind == STYLE_COMPUTED) {
        JS_FreeCString(ctx, name);
        return script_dom_error(ctx, "NoModificationAllowedError", "Computed style is read-only");
    }
    if (so->kind == STYLE_RULE) {
        JSValue arg = JS_NewStringLen(ctx, name, len);
        JS_FreeCString(ctx, name);
        if (JS_IsException(arg)) return arg;
        JSValue res = rule_call(ctx, so, STYLE_REMOVE, 1, &arg);
        JS_FreeValue(ctx, arg);
        return res;
    }
    AsterNode *node = script_node(ctx, so->owner);
    if (!node) { JS_FreeCString(ctx, name); return JS_EXCEPTION; }
    AsterScript *script = script_context(ctx);
    CssDocumentStyle *styles = NULL;
    const CssDeclarationBlock *block = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status == ASTER_OK) status = css_document_inline(styles, node, &block);
    HtmlBuffer text = {0};
    CssDeclarationBlock *replacement = NULL;
    JSValue result = JS_UNDEFINED;
    AsterStringView key = {name, len};
    if (status == ASTER_OK) status = css_block_value(block, key, &text);
    if (status == ASTER_OK) status = css_block_clone(block, &replacement);
    if (status == ASTER_OK) {
        bool changed = css_block_remove(replacement, key);
        if (!changed) { css_block_destroy(replacement); replacement = NULL; }
    }
    if (status == ASTER_OK) {
        result = JS_NewStringLen(ctx, html_string(&text), text.length);
        if (!JS_IsException(result) && replacement) {
            status = css_document_inline_commit(styles, node, replacement);
            if (status == ASTER_OK) replacement = NULL;
        }
    }
    if (status != ASTER_OK) { JS_FreeValue(ctx, result); result = script_status(ctx, status); }
    css_block_destroy(replacement);
    html_buffer_free(script->owner, &text);
    if (script->custom_head) script_custom_flush(script);
    JS_FreeCString(ctx, name);
    return result;
}

static JSValue style_iterator(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                              int magic, JSValue *data)
{
    (void)argc; (void)argv; (void)magic;
    if (!style_receiver(ctx, self)) return JS_EXCEPTION;
    return JS_Call(ctx, data[0], self, 0, NULL);
}

static int style_exotic_get_own(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx <= 0) return is_idx;
    StyleObject *so = JS_GetOpaque(obj, style_class);
    if (!so) return 0;
    uint32_t len = 0;
    if (style_get_length(ctx, so, &len) < 0) return -1;
    if (idx >= len) return 0;
    if (desc) {
        JSValue val = style_get_item(ctx, so, idx);
        if (JS_IsException(val)) return -1;
        *desc = (JSPropertyDescriptor){
            .flags = JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE,
            .value = val, .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
        };
    }
    return 1;
}

static int style_exotic_own_names(JSContext *ctx, JSPropertyEnum **out, uint32_t *plen, JSValueConst obj)
{
    *out = NULL; *plen = 0;
    StyleObject *so = JS_GetOpaque(obj, style_class);
    if (!so) return 0;
    uint32_t len = 0;
    if (style_get_length(ctx, so, &len) < 0) return -1;
    if (!len) return 0;
    JSPropertyEnum *tab = js_malloc(ctx, (size_t)len * sizeof(*tab));
    if (!tab) return -1;
    for (uint32_t i = 0; i < len; ++i) {
        tab[i] = (JSPropertyEnum){.is_enumerable = true, .atom = JS_NewAtomUInt32(ctx, i)};
        if (tab[i].atom == JS_ATOM_NULL) {
            for (uint32_t j = 0; j < i; ++j) JS_FreeAtom(ctx, tab[j].atom);
            js_free(ctx, tab);
            return -1;
        }
    }
    *out = tab;
    *plen = len;
    return 0;
}

static int style_exotic_define(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst val,
                               JSValueConst getter, JSValueConst setter, int flags)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) return aster_qjs_readonly_property(ctx, flags, prop);
    return JS_DefineProperty(ctx, obj, prop, val, getter, setter, flags | JS_PROP_NO_EXOTIC);
}

static int style_exotic_delete(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx <= 0) return is_idx < 0 ? -1 : 1;
    StyleObject *so = JS_GetOpaque(obj, style_class);
    if (!so) return 1;
    uint32_t len = 0;
    if (style_get_length(ctx, so, &len) < 0) return -1;
    return idx >= len;
}

static int style_exotic_prevent_extensions(JSContext *ctx, JSValueConst obj)
{
    (void)ctx; (void)obj;
    return 0;
}

static JSClassExoticMethods style_exotic = {
    .get_own_property = style_exotic_get_own,
    .get_own_property_names = style_exotic_own_names,
    .define_own_property = style_exotic_define,
    .delete_property = style_exotic_delete,
    .prevent_extensions = style_exotic_prevent_extensions
};

static JSValue element_style_get(JSContext *ctx, JSValueConst self)
{
    ScriptNode *b = script_binding2(ctx, self);
    if (!b || b->node->type != ASTER_NODE_ELEMENT ||
        !(b->node->ns == ASTER_NS_HTML || b->node->ns == ASTER_NS_SVG || b->node->ns == ASTER_NS_MATHML))
        return JS_ThrowTypeError(ctx, "Element required");
    if (!JS_IsUndefined(b->style)) return JS_DupValue(ctx, b->style);
    JSValue style = create_style_object(ctx, STYLE_INLINE, 0, self, JS_UNDEFINED);
    if (JS_IsException(style)) return style;
    b->style = style;
    return JS_DupValue(ctx, style);
}

static JSValue element_style_set(JSContext *ctx, JSValueConst self, JSValueConst value)
{
    JSValue style = JS_GetPropertyStr(ctx, self, "style");
    if (JS_IsException(style)) return style;
    int res = JS_SetPropertyStr(ctx, style, "cssText", JS_DupValue(ctx, value));
    JS_FreeValue(ctx, style);
    return res < 0 ? JS_EXCEPTION : JS_UNDEFINED;
}

static JSValue get_computed_style(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (!argc) return JS_ThrowTypeError(ctx, "Element required");
    AsterNode *node = script_node(ctx, argv[0]);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    int32_t pseudo = CSS_PSEUDO_NONE;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && !JS_IsNull(argv[1])) {
        size_t len = 0;
        const char *text = JS_ToCStringLen(ctx, &len, argv[1]);
        if (!text) return JS_EXCEPTION;
        AsterStatus status = parse_computed_pseudo(script_context(ctx)->owner, text, len, &pseudo);
        JS_FreeCString(ctx, text);
        if (status != ASTER_OK) return script_status(ctx, status);
    }
    return create_style_object(ctx, STYLE_COMPUTED, pseudo, argv[0], JS_UNDEFINED);
}

static JSValue create_rule_style(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Rule and accessor required");
    return create_style_object(ctx, STYLE_RULE, 0, argv[0], argv[1]);
}

static JSValue illegal_constructor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static JSValue escape_identifier(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; if (!argc) return JS_ThrowTypeError(ctx, "Identifier required");
    size_t length; const char *source = JS_ToCStringLen(ctx, &length, argv[0]); if (!source) return JS_EXCEPTION;
    HtmlBuffer text = {0}; Aster *owner = script_context(ctx)->owner;
    AsterStatus status = css_serialize_identifier(owner, (AsterStringView){source, length}, &text);
    JS_FreeCString(ctx, source);
    JSValue result = status == ASTER_OK ? JS_NewStringLen(ctx, html_string(&text), text.length) : script_status(ctx, status);
    html_buffer_free(owner, &text);
    return result;
}

static JSValue supports(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; if (!argc) return JS_ThrowTypeError(ctx, "Condition required");
    size_t length = 0, value_length = 0;
    const char *first = JS_ToCStringLen(ctx, &length, argv[0]); if (!first) return JS_EXCEPTION;
    Aster *owner = script_context(ctx)->owner; AsterStatus status; bool matches = false;
    if (argc > 1) {
        const char *value = JS_ToCStringLen(ctx, &value_length, argv[1]);
        if (!value) { JS_FreeCString(ctx, first); return JS_EXCEPTION; }
        status = css_supports_property(owner, (AsterStringView){first, length}, (AsterStringView){value, value_length}, &matches);
        JS_FreeCString(ctx, value);
    } else {
        CssSyntax syntax; status = css_tokenize(owner, first, length, false, &syntax); bool valid = false;
        if (status == ASTER_OK) status = css_supports_condition(&syntax, (CssRange){0, (uint32_t)syntax.count - 1}, true, &valid, &matches);
        css_syntax_destroy(&syntax);
    }
    JS_FreeCString(ctx, first);
    return status == ASTER_OK ? JS_NewBool(ctx, matches) : script_status(ctx, status);
}

static int define_css_prop(JSContext *ctx, JSValueConst proto, const char *key, CssProperty p)
{
    JSCFunctionListEntry entry = {
        key, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, (int16_t)p,
        .u.getset = {.get.getter_magic = style_prop_get, .set.setter_magic = style_prop_set}
    };
    return JS_SetPropertyFunctionList(ctx, proto, &entry, 1);
}

int script_cssom_init(AsterScript *script, JSValueConst node_state)
{
    init_cssom_tables();
    JSContext *ctx = script->context;
    JS_NewClassID(&style_class);
    JSClassDef cls = {
        .class_name = "CSSStyleProperties",
        .finalizer = style_finalize,
        .gc_mark = style_mark,
        .exotic = &style_exotic
    };
    if (script_ensure_class(script->runtime, style_class, &cls) < 0) return -1;
    aster_qjs_set_index_only_exotic(script->runtime, style_class);

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue decl_proto = JS_NewObject(ctx);
    JSValue decl_ctor = JS_NewCFunction2(ctx, illegal_constructor, "CSSStyleDeclaration", 0, JS_CFUNC_constructor, 0);
    JSValue props_proto = JS_IsException(decl_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, decl_proto);
    JSValue props_ctor = JS_NewCFunction2(ctx, illegal_constructor, "CSSStyleProperties", 0, JS_CFUNC_constructor, 0);
    JSValue array_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Array");
    JSValue array_proto = JS_IsException(array_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, array_ctor, "prototype");
    JSValue array_values = JS_IsException(array_proto) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, array_proto, "values");
    JSValue css_obj = JS_NewObject(ctx);
    JSValue make_rule_style = JS_NewCFunction(ctx, create_rule_style, "createRuleStyle", 2);
    int error = -1;

    if (JS_IsException(global) || JS_IsException(decl_proto) || JS_IsException(decl_ctor) ||
        JS_IsException(props_proto) || JS_IsException(props_ctor) || JS_IsException(array_values) ||
        JS_IsException(css_obj) || JS_IsException(make_rule_style))
        goto done;

    static const JSCFunctionListEntry decl_members[] = {
        {"cssText", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = style_css_text_get, .set.setter = style_css_text_set}},
        {"length", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = style_length_get, .set.setter = NULL}},
        {"parentRule", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = style_parent_rule_get, .set.setter = NULL}},
        {"item", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = style_item}}},
        {"getPropertyValue", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = style_get_property_value}}},
        {"getPropertyPriority", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = style_get_property_priority}}},
        {"setProperty", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {2, JS_CFUNC_generic, {.generic = style_set_property}}},
        {"removeProperty", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = style_remove_property}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CSSStyleDeclaration", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, decl_proto, decl_members, sizeof(decl_members) / sizeof(*decl_members)) < 0)
        goto done;

    {
        JSValue sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
        JSValue sym_iter = JS_IsException(sym_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym_ctor, "iterator");
        JS_FreeValue(ctx, sym_ctor);
        JSAtom iter_atom = JS_IsException(sym_iter) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, sym_iter);
        JS_FreeValue(ctx, sym_iter);
        JSValue iter = iter_atom == JS_ATOM_NULL ? JS_EXCEPTION : JS_NewCFunctionData(ctx, style_iterator, 0, 0, 1, &array_values);
        int def_ok = (iter_atom == JS_ATOM_NULL || JS_IsException(iter)) ? -1 :
            JS_DefinePropertyValue(ctx, decl_proto, iter_atom, iter, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        if (iter_atom != JS_ATOM_NULL) JS_FreeAtom(ctx, iter_atom);
        if (def_ok < 0) goto done;
    }

    if (define_css_prop(ctx, props_proto, "cssFloat", CSS_FLOAT) < 0) goto done;
    for (CssProperty p = 0; p < CSS_PROPERTY_COUNT; ++p) {
        if (!css_property_supported(p)) continue;
        if (define_css_prop(ctx, props_proto, css_property_name(p), p) < 0) goto done;
        if (cssom_aliases[p] && define_css_prop(ctx, props_proto, cssom_aliases[p], p) < 0) goto done;
    }
    for (const CssPropertyAlias *a = css_property_aliases; a->css_name; ++a) {
        if (!css_property_supported(a->property)) continue;
        if (define_css_prop(ctx, props_proto, a->css_name, a->property) < 0 ||
            define_css_prop(ctx, props_proto, a->idl_name, a->property) < 0) goto done;
    }
    {
        static const JSCFunctionListEntry props_tag[] = {
            JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CSSStyleProperties", JS_PROP_CONFIGURABLE)
        };
        if (JS_SetPropertyFunctionList(ctx, props_proto, props_tag, 1) < 0) goto done;
    }

    if (JS_SetConstructor(ctx, decl_ctor, decl_proto) < 0 ||
        JS_SetConstructor(ctx, props_ctor, props_proto) < 0 ||
        JS_SetPrototype(ctx, props_ctor, decl_ctor) < 0)
        goto done;
    JS_SetClassProto(ctx, style_class, JS_DupValue(ctx, props_proto));

    static const JSCFunctionListEntry elem_style[] = {
        {"style", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = element_style_get, .set.setter = element_style_set}}
    };
    const unsigned style_protos[3] = {4, 5, 6};
    for (size_t i = 0; i < 3; ++i)
        if (JS_SetPropertyFunctionList(ctx, script->prototypes[style_protos[i]], elem_style, 1) < 0)
            goto done;

    static const JSCFunctionListEntry css_members[] = {
        {"escape", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = escape_identifier}}},
        {"supports", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = supports}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CSS", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, css_obj, css_members, sizeof(css_members) / sizeof(*css_members)) < 0)
        goto done;

    JSValue gcs = JS_NewCFunction(ctx, get_computed_style, "getComputedStyle", 1);
    if (JS_IsException(gcs) ||
        JS_DefinePropertyValueStr(ctx, global, "getComputedStyle", gcs, JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "CSSStyleDeclaration", JS_DupValue(ctx, decl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "CSSStyleProperties", JS_DupValue(ctx, props_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "CSS", JS_DupValue(ctx, css_obj), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    error = script_stylesheets_init(script, node_state, make_rule_style);

done:
    JS_FreeValue(ctx, make_rule_style);
    JS_FreeValue(ctx, css_obj);
    JS_FreeValue(ctx, array_values);
    JS_FreeValue(ctx, array_proto);
    JS_FreeValue(ctx, array_ctor);
    JS_FreeValue(ctx, props_ctor);
    JS_FreeValue(ctx, props_proto);
    JS_FreeValue(ctx, decl_ctor);
    JS_FreeValue(ctx, decl_proto);
    JS_FreeValue(ctx, global);
    return error;
}
