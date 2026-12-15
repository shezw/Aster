/* Aster | A S T E R | Internal accessibility tree builder contract | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_A11Y_INTERNAL_H
#define ASTER_A11Y_INTERNAL_H
#include "aster/accessibility.h"
#include "document_style_internal.h"
#include "dom_internal.h"
#include "edit.h"
#include "select.h"
#include "validation.h"

enum {
    A11Y_DEFAULT_MAX_NODES      = 4096u,
    A11Y_DEFAULT_MAX_DEPTH      = 64u,
    A11Y_DEFAULT_MAX_DOM_VISITS = 32768u,
    A11Y_DEFAULT_MAX_BYTES      = 256u * 1024u,
    A11Y_DEFAULT_MAX_TEXT_BYTES = 1024u,
    A11Y_MAX_REF_TOKENS         = 32u,
    A11Y_MAX_NAME_DEPTH         = 16u,
    A11Y_MAX_VISITED_REFS       = 64u,
    A11Y_CANCEL_STRIDE          = 16u
};

enum {
    A11Y_RF_NONE                    = 0,
    A11Y_RF_NAME_FROM_CONTENT       = 1u << 0,
    A11Y_RF_PRESENTATIONAL_CHILDREN = 1u << 1,
    A11Y_RF_RANGE                   = 1u << 2,
    A11Y_RF_CHECKABLE               = 1u << 3,
    A11Y_RF_SELECTABLE              = 1u << 4,
    A11Y_RF_INTERACTIVE             = 1u << 5,
    A11Y_RF_LANDMARK                = 1u << 6,
    A11Y_RF_TEXT_INPUT              = 1u << 7
};

typedef struct {
    uint32_t offset;
    uint32_t length;
} A11yStrRef;

typedef struct {
    A11yStrRef name;
    A11yStrRef description;
    A11yStrRef value;
    A11yStrRef tag;
    A11yStrRef role_description;
} A11yNodeStrings;

struct AsterA11yTree {
    Aster *owner;
    AsterA11yNode *nodes;
    char *strings;
    size_t node_bytes;
    size_t string_bytes;
    AsterA11yStats stats;
};

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
    size_t limit;
    bool truncated;
    bool need_space;
} A11yBuf;

typedef struct {
    Aster *owner;
    AsterDocument *document;
    CssDocumentStyle *styles;
    AsterA11yOptions options;
    AsterA11yStats stats;
    AsterNode *active_node;
    AsterA11yNode *nodes;
    A11yNodeStrings *str_slots;
    uint32_t *last_child;
    uint32_t node_cap;
    char *strings;
    size_t str_len;
    size_t str_cap;
    A11yBuf pending_text;
    uint32_t pending_parent;
    size_t live_bytes;
    uint32_t cancel_ticks;
    bool cancelled;
    bool closed;
    bool mutated;
    bool limit_aborted;
    bool oom;
    bool stop_tree;
} A11yCtx;

typedef struct {
    AsterA11yRole role;
    bool explicit_role;
    bool presentational;
    uint8_t heading_level;
} A11yRoleResolution;

/* Tracked allocations obeying both Aster instance budget and per-export max_bytes. */
AsterStatus a11y_alloc(A11yCtx *ctx, size_t bytes, void **out);
AsterStatus a11y_realloc(A11yCtx *ctx, void *ptr, size_t old_bytes, size_t new_bytes, void **out);
void a11y_free(A11yCtx *ctx, void *ptr, size_t bytes);

/* Cancellation and limit helpers. */
bool a11y_check_cancel(A11yCtx *ctx);
AsterStatus a11y_abort_status(const A11yCtx *ctx);
bool a11y_hit_limit(A11yCtx *ctx, uint32_t flag);
bool a11y_count_dom_visit(A11yCtx *ctx);

/* String & UTF-8 helpers. */
bool a11y_ascii_eq_ci(AsterStringView v, const char *lit);
bool a11y_has_attr(const AsterNode *node, const char *name);
bool a11y_attr_eq_ci(const AsterNode *node, const char *name, const char *lit);
bool a11y_attr_has_token_ci(const AsterNode *node, const char *name, const char *token);
bool a11y_parse_double(AsterStringView s, double *out);
bool a11y_parse_positive_level(AsterStringView s, uint8_t *out);
size_t a11y_utf8_clamp_len(const char *s, size_t len, size_t max_bytes);

void a11y_buf_init(A11yBuf *b, size_t limit);
void a11y_buf_free(A11yCtx *ctx, A11yBuf *b);
AsterStatus a11y_buf_append_collapsed(A11yCtx *ctx, A11yBuf *b, const char *s, size_t len);
AsterStatus a11y_buf_append_sep(A11yCtx *ctx, A11yBuf *b);
void a11y_buf_trim_end(A11yBuf *b);
AsterStatus a11y_intern_string(A11yCtx *ctx, const char *s, size_t len, A11yStrRef *out);

/* Visibility & sensitivity helpers (defined in a11y_tree.c). */
AsterStatus a11y_style_for(A11yCtx *ctx, AsterNode *node, const CssComputed **out);
bool a11y_is_never_rendered_tag(const AsterNode *node);
bool a11y_is_sensitive_control(const AsterNode *node);
bool a11y_is_aria_hidden(const AsterNode *node);
bool a11y_node_is_inert(const AsterNode *node);
bool a11y_element_is_focusable(const AsterNode *node, const CssComputed *style);
bool a11y_element_has_global_aria(const AsterNode *node);
AsterNode *a11y_find_by_id(A11yCtx *ctx, AsterNode *scope_root, AsterStringView id);

/* Role resolution (defined in a11y_roles.c). */
unsigned a11y_role_flags(AsterA11yRole role);
bool a11y_parse_explicit_role(const AsterNode *node, AsterA11yRole *out_role, bool *out_presentational);
A11yRoleResolution a11y_resolve_role(const AsterNode *node, bool in_sectioning,
                                     bool focusable, bool has_global_aria,
                                     bool has_accessible_name);

/* Accessible name & description (defined in a11y_name.c). */
AsterStatus a11y_compute_name(A11yCtx *ctx, AsterNode *node, AsterA11yRole role,
                              A11yBuf *out, AsterA11yNameSource *out_source);
AsterStatus a11y_compute_description(A11yCtx *ctx, AsterNode *node,
                                     AsterA11yNameSource name_source,
                                     AsterStringView computed_name,
                                     A11yBuf *out);
AsterStatus a11y_compute_label_text_for_control(A11yCtx *ctx, AsterNode *label,
                                                const AsterNode *skip_control,
                                                A11yBuf *out);
AsterStatus a11y_collect_node_text(A11yCtx *ctx, AsterNode *root, bool from_ref,
                                   const AsterNode *skip_node, A11yBuf *out);

#endif
