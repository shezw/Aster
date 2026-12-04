/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TREE_INTERNAL_H
#define ASTER_TREE_INTERNAL_H
#include "dom_internal.h"
typedef enum {
    HM_INITIAL, HM_BEFORE_HTML, HM_BEFORE_HEAD, HM_HEAD, HM_HEAD_NOSCRIPT, HM_AFTER_HEAD,
    HM_BODY, HM_TEXT, HM_TABLE, HM_TABLE_TEXT, HM_CAPTION, HM_COLGROUP, HM_TABLE_BODY,
    HM_ROW, HM_CELL, HM_TEMPLATE, HM_AFTER_BODY, HM_FRAMESET, HM_AFTER_FRAMESET,
    HM_AFTER_AFTER_BODY, HM_AFTER_AFTER_FRAMESET
} HtmlInsertionMode;
typedef struct { AsterNode **items; size_t count, capacity; } HtmlNodes;
/* The original token attributes survive script mutations of the live node. */
typedef struct { AsterNode *node; HtmlToken *token; } HtmlFormattingEntry;
typedef struct { HtmlFormattingEntry *items; size_t count, capacity; } HtmlFormatting;
typedef struct { HtmlInsertionMode mode; AsterNode *element, *shadow; } HtmlTemplateEntry;
typedef struct HtmlWriteFrame { size_t position; struct HtmlWriteFrame *prev; } HtmlWriteFrame;
struct AsterHTMLParser {
    AsterDocument *document;
    AsterHTMLParser *next, *prev;
    HtmlTokenizer tokenizer;
    AsterHTMLOptions options;
    HtmlNodes open;
    HtmlFormatting formatting;
    HtmlInsertionMode mode, original_mode;
    HtmlTemplateEntry *templates;
    size_t template_count, template_capacity, inert_template_count;
    AsterNode *context, *result, *head, *form;
    AsterNode *pending_script;
    uint32_t script_line_offset,script_column_offset;
    HtmlWriteFrame *script_frames, *write_bounds;
    void *blocked_context,*progress_context;
    AsterStatus (*blocked_run)(void *,AsterHTMLParser *);
    void (*blocked_drop)(void *);
    AsterStatus (*progress)(void *,AsterStatus);
    HtmlBuffer pending_text;
    bool runnable_fragment_scripts, allow_declarative_shadow;
    bool frameset_ok, foster, skip_newline, acknowledged, complete, started, document_completed, feeding;
    size_t errors;
    AsterStatus status;
};
typedef enum { HS_NORMAL, HS_BUTTON, HS_LIST, HS_TABLE } HtmlScope;
typedef struct { AsterNode *parent, *before; } HtmlLocation;
static inline AsterNode *current(AsterHTMLParser *p) { return p->open.count ? p->open.items[p->open.count-1] : NULL; }
static inline bool token_is(const HtmlToken *t, const char *name) { return !strcmp(html_string(&t->name),name); }
bool token_in(const HtmlToken *, const char *names);
void tree_error(AsterHTMLParser *, const char *);
bool nodes_push(AsterHTMLParser *, HtmlNodes *, AsterNode *);
ptrdiff_t nodes_index(HtmlNodes *, AsterNode *);
void nodes_remove(HtmlNodes *, size_t);
void tree_pop(AsterHTMLParser *);
void tree_pop_until(AsterHTMLParser *, const char *);
bool tree_scope(AsterHTMLParser *, const char *, AsterNode *, HtmlScope);
bool tree_special(const AsterNode *);
void tree_implied(AsterHTMLParser *, const char *except, bool thorough);
HtmlLocation tree_location(AsterHTMLParser *, AsterNode *override);
AsterNode *tree_insert(AsterHTMLParser *, const HtmlToken *, AsterNamespace, const char *name_override);
void tree_merge_attributes(AsterHTMLParser *, AsterNode *, const HtmlToken *, bool foreign);
void tree_character(AsterHTMLParser *, uint32_t);
void tree_comment(AsterHTMLParser *, const HtmlToken *, AsterNode *override);
void tree_reconstruct(AsterHTMLParser *);
void tree_format_push(AsterHTMLParser *, AsterNode *, const HtmlToken *);
void tree_format_clear(AsterHTMLParser *);
ptrdiff_t tree_format_index(AsterHTMLParser *, AsterNode *);
void tree_format_remove(AsterHTMLParser *, size_t);
void tree_adoption(AsterHTMLParser *, const HtmlToken *);
void tree_generic_end(AsterHTMLParser *, const HtmlToken *);
void tree_reset_mode(AsterHTMLParser *);
bool tree_template_push(AsterHTMLParser *, HtmlInsertionMode, AsterNode *element, AsterNode *shadow);
void tree_template_pop(AsterHTMLParser *);
bool tree_html(AsterHTMLParser *, const HtmlToken *, HtmlInsertionMode);
bool tree_body(AsterHTMLParser *, const HtmlToken *);
bool tree_table(AsterHTMLParser *, const HtmlToken *, HtmlInsertionMode);
bool tree_foreign(AsterHTMLParser *, const HtmlToken *);
bool tree_use_html(AsterHTMLParser *, const HtmlToken *);
const char *tree_svg_name(const char *);
AsterDocumentMode tree_doctype_mode(const HtmlToken *);
AsterStatus html_parser_write(AsterHTMLParser *, const char *, size_t);
#endif
