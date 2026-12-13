/* Aster | A S T E R | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * Selector invalidation sets derived automatically from parsed stylesheets. */
#ifndef ASTER_CSS_INVALIDATION_H
#define ASTER_CSS_INVALIDATION_H
#include "sheet.h"
#include "selector_internal.h"
enum {
    CSS_INV_SELF        = 1u << 0,
    CSS_INV_DESCENDANTS = 1u << 1,
    CSS_INV_SIBLINGS    = 1u << 2,
    CSS_INV_DESC_ANY    = 1u << 3,
    CSS_INV_WHOLE_DOC   = 1u << 4,
    CSS_INV_STYLE_ONLY  = 1u << 5,
    CSS_INV_STATE_SLOTS = 6
};
typedef struct {
    uint64_t key;           /* 0 = empty slot; top 8 bits = SelKind, low 56 bits = FNV-1a | 1. */
    uint64_t desc_features; /* OR of subject required_features for descendant/sibling targets. */
    uint8_t  flags;
} CssInvEntry;
enum { CSS_INV_MAX_HAS_RULES = 256 };
typedef struct {
    uint64_t subj_feat;
    uint64_t inner_feat;
    uint32_t subj_key;  /* Exact 32-bit lowercase hash of best subject ID/class/attr/tag (0 if none). */
    bool lateral;
    bool has_empty;
} CssHasEntry;
typedef struct CssInvalidationSet {
    CssInvEntry *entries;
    size_t capacity,count;
    CssInvEntry states[CSS_INV_STATE_SLOTS];
    CssHasEntry *has_entries;
    uint16_t has_entry_count,has_entry_capacity;
    bool has_entries_overflow;
    bool has_rel_empty;
    bool has_class_attr_selector;
    bool has_style_attr_selector;
    bool has_rel_style_attr;
    bool has_has_selector;
    bool has_tree_structural_selector;
    bool borrowed;
} CssInvalidationSet;
typedef struct {
    uint64_t desc_features;
    uint8_t  flags;
} CssInvResult;
uint64_t css_invalidation_key(SelKind kind,AsterStringView name);
CssInvalidationSet *css_sheet_invalidation(CssSheet *sheet);
void css_invalidation_destroy(Aster *owner,CssInvalidationSet *set);
void css_invalidation_query_key(const CssInvalidationSet *set,uint64_t key,CssInvResult *out);
void css_invalidation_query_state(const CssInvalidationSet *set,unsigned state_mask,CssInvResult *out);
#endif
