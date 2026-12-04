/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SELECTOR_INTERNAL_H
#define ASTER_SELECTOR_INTERNAL_H
#include "aster/selector.h"
#include "syntax.h"
#include "pseudo.h"
#define SEL_NONE UINT32_MAX
typedef enum {
    SEL_TYPE,SEL_UNIVERSAL,SEL_ID,SEL_CLASS,SEL_ATTRIBUTE,SEL_NOT,SEL_IS,SEL_WHERE,SEL_HAS,
    SEL_ROOT,SEL_SCOPE,SEL_EMPTY,SEL_FIRST_CHILD,SEL_LAST_CHILD,SEL_ONLY_CHILD,
    SEL_FIRST_TYPE,SEL_LAST_TYPE,SEL_ONLY_TYPE,SEL_NTH_CHILD,SEL_NTH_LAST_CHILD,
    SEL_NTH_TYPE,SEL_NTH_LAST_TYPE,SEL_HOVER,SEL_ACTIVE,SEL_FOCUS,SEL_FOCUS_VISIBLE,
    SEL_FOCUS_WITHIN,SEL_ENABLED,SEL_DISABLED,SEL_CHECKED,SEL_INDETERMINATE,
    SEL_VALID,SEL_INVALID,SEL_USER_VALID,SEL_USER_INVALID,SEL_IN_RANGE,SEL_OUT_OF_RANGE,
    SEL_OPEN,SEL_POPOVER_OPEN,SEL_DEFAULT,SEL_PAUSED,SEL_PLAYING,SEL_PLACEHOLDER_SHOWN,SEL_REQUIRED,SEL_OPTIONAL,
    SEL_READ_ONLY,SEL_READ_WRITE,SEL_LINK,SEL_VISITED,
    SEL_HOST,SEL_DEFINED,SEL_MODAL,SEL_LANG,SEL_DIR,SEL_STATE,SEL_TARGET,SEL_PART,SEL_PSEUDO_ELEMENT
} SelKind;
typedef struct {
    SelKind kind;
    uint32_t next,sublist;
    CssSpan name,value;
    int32_t a,b;
    unsigned char op,fold,ns;
} SelTest;
typedef struct { uint32_t first,previous,depth; unsigned char relation; uint64_t specificity; } SelCompound;
typedef struct {
    uint32_t last,next,depth;
    unsigned char axis; /* Leading combinator for a relative branch, zero otherwise. */
    bool targets_part;
    bool following,subtree; /* Visit later sibling roots or descend below roots. */
    /* A nonzero bit identifies a mandatory class on a strict ancestor. */
    uint8_t ancestor_class;
    uint64_t specificity,required_features;
} SelBranch;
typedef struct { uint32_t first,depth; uint64_t specificity; } SelList;
struct AsterSelector {
    Aster *owner;
    HtmlBuffer strings;
    SelTest *tests;
    SelCompound *compounds;
    SelBranch *branches;
    SelList *lists;
    size_t test_count,test_capacity,compound_count,compound_capacity;
    size_t branch_count,branch_capacity,list_count,list_capacity;
    uint32_t root;
    unsigned pseudo_mask;
    bool interaction_sensitive,style_attribute_siblings,sibling_dependency;
    bool needs_ancestor_class,has_parts,tree_static_unsafe,uses_pointer_state;
    uint64_t relational_attributes,observed_attributes;
    uint8_t subject_states,related_states;
};
/* Observed by a computed element and its generated pseudo-elements. */
typedef struct {
    uint8_t own, values, external;
} CssInputReads;
struct CssSelectorTree;
struct DomValidityMemo;
AsterStatus css_selector_test(const AsterSelector *,const AsterNode *,const AsterSelectorContext *,struct DomValidityMemo *,bool *);
typedef struct {
    const AsterNode *origin,*element;
    AsterStringView names;
} CssPartTarget;
bool css_part_specificity(const AsterSelector *,const CssPartTarget *,const AsterSelectorContext *,
                          const AsterNode *scope_host,CssPseudo,struct DomValidityMemo *,CssInputReads *,
                          uint64_t *,AsterStatus *);
bool css_rule_specificity(const AsterSelector *,const AsterNode *,const AsterSelectorContext *,
                          const AsterNode *host,const struct CssSelectorTree *,CssPseudo,struct DomValidityMemo *,CssInputReads *,uint64_t *,AsterStatus *);
/* Zero-initialized for one rule application to one subject. A set bit only
 * permits a full match; different class names may share it. */
typedef struct {
    uint64_t classes[4];
    bool ready;
} CssAncestorFilter;
uint8_t css_ancestor_class_bit(AsterStringView);
bool css_selector_may_match_ancestors(const AsterSelector *,const AsterNode *,CssAncestorFilter *);
uint64_t css_selector_feature(SelKind,AsterStringView);
uint64_t css_selector_node_features(const AsterNode *);
static inline bool css_selector_candidate(const AsterSelector *s,uint64_t features)
{
    uint32_t i=s->lists[s->root].first;
    if(i!=SEL_NONE && s->branches[i].next==SEL_NONE)
        return (s->branches[i].required_features&features)==s->branches[i].required_features;
    for(;i!=SEL_NONE;i=s->branches[i].next)
        if((s->branches[i].required_features&features)==s->branches[i].required_features)return true;
    return false;
}
#if SVG_ENABLE
/* Private virtual SVG instance tree. Source nodes/attributes are shared;
 * selectors cannot walk past root. Inherited lang/dir may cross to host in
 * the parent instance tree. This does not expose or mutate a JS shadow DOM. */
typedef struct CssSelectorTree {
    const AsterNode *root,*host;
    const struct CssSelectorTree *parent;
    bool children; /* Clone root's children as siblings (paint-server template). */
} CssSelectorTree;
#endif
/* Feature queries must reject unsupported branches even inside :is/:where. */
AsterStatus css_selector_compile_strict(Aster *,const char *,size_t,AsterSelector **);
static inline AsterStringView sel_text(const AsterSelector *s,CssSpan span)
{ return (AsterStringView){html_string(&s->strings)+span.offset,span.length}; }
static inline uint64_t sel_add_specificity(uint64_t a,uint64_t b)
{
    uint64_t out=0;
    for (unsigned shift=0;shift<=32;shift+=16) {
        uint64_t part=((a>>shift)&65535)+((b>>shift)&65535);
        out|=(part>65535 ? 65535 : part)<<shift;
    }
    return out;
}
static inline void css_selector_compute_static_flags(AsterSelector *s)
{
    bool unsafe=s->sibling_dependency || s->has_parts;
    bool ptr_state=false;
    for(size_t i=0;i<s->test_count;++i){
        SelKind k=s->tests[i].kind;
        if(k>=SEL_HOVER && k<=SEL_FOCUS_WITHIN){
            ptr_state=true;
            continue;
        }
        /* SEL_POPOVER_OPEN only matches elements with the popover attribute
         * (which are excluded from static peer caching). */
        if(k==SEL_POPOVER_OPEN)continue;
        if(k==SEL_HAS || (k>=SEL_ROOT && k<=SEL_NTH_LAST_TYPE) ||
           (k>SEL_FOCUS_WITHIN && k!=SEL_PSEUDO_ELEMENT)){
            unsafe=true;
            break;
        }
    }
    if(!unsafe){
        for(size_t i=0;i<s->compound_count;++i){
            unsigned char rel=s->compounds[i].relation;
            if(rel=='+' || rel=='~'){unsafe=true;break;}
        }
    }
    s->tree_static_unsafe=unsafe;
    s->uses_pointer_state=ptr_state;
}
#endif
