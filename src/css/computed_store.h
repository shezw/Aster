/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_COMPUTED_STORE_H
#define ASTER_CSS_COMPUTED_STORE_H
#include "computed.h"
enum { CSS_VALUE_POOL_BUCKETS=128 };
enum {
    CSS_VAL_GROUP_BOX       = 0,
    CSS_VAL_GROUP_INHERITED = 1,
    CSS_VAL_GROUP_VISUAL    = 2,
    CSS_VAL_GROUP_RARE      = 3,
    CSS_VAL_GROUP_COUNT     = 4,
    CSS_VAL_GROUP_ALL_MASK  = 0x0Fu
};
typedef struct CssValuePool {
    Aster *owner;
    CssValueBlock *buckets[CSS_VALUE_POOL_BUCKETS];
    size_t count;
} CssValuePool;
/* The pool is a weak index. Tables own values; styles own table references.
 * Clearing a pool unlinks survivors, without invalidating their values. */
AsterStatus css_computed_values_create(CssComputed *);
/* Duplicate node-local state while retaining immutable values and motion lists. */
AsterStatus css_computed_copy_html(const CssComputed *,CssComputed **);
void css_computed_values_release(CssComputed *);
void css_computed_intern(CssComputed *,CssValuePool *);
void css_value_pool_clear(CssValuePool *);
/* On allocation failure neither the table nor its pool membership changes. */
AsterStatus css_computed_make_writable(CssComputed *);
AsterStatus css_computed_make_writable_groups(CssComputed *,uint8_t dirty_groups);
AsterStatus css_computed_set_vis_pe(CssComputed *,CssValuePool *,bool ch_vis,CssComputedValue vis,bool ch_pe,CssComputedValue pe,bool allow_intern);
void css_computed_mark_dirty_groups(CssComputed *,uint8_t dirty_groups);
void css_computed_seed_groups(CssComputed *dst,const CssComputed *src,uint8_t clean_mask);
void css_computed_finalize_groups(CssComputed *);
void css_computed_sync_non_scalar(CssComputed *);
bool css_computed_non_scalar_mask(const CssComputed *,uint64_t out[2]);
uint8_t css_property_value_group(CssProperty);
const uint8_t *css_group_properties(unsigned group,uint8_t *count);
CssComputedValue *css_computed_mutable_values(CssComputed *);
bool css_computed_value_equal(const CssComputedValue *,const CssComputedValue *);
#endif
