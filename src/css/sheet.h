/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_SHEET_H
#define ASTER_CSS_SHEET_H
#include "syntax.h"
#include "pseudo.h"
#include "aster/selector.h"
typedef enum { CSS_STYLE_RULE,CSS_MEDIA_RULE,CSS_FONT_FACE_RULE,CSS_KEYFRAMES_RULE,CSS_KEYFRAME_RULE,CSS_SUPPORTS_RULE,CSS_LAYER_BLOCK,CSS_LAYER_STATEMENT,CSS_CONTAINER_RULE } CssRuleKind;
typedef struct {
    CssSpan name;
    CssRange value;
    bool important;
    /* Lazy document-cascade preparation. These fields fit in the original
     * declaration's tail padding. The source name and range stay intact. */
    uint8_t prepared_count;
    uint16_t property_or_offset;
} CssDeclaration;
typedef struct {
    unsigned kind:8;
    unsigned condition_matches:1;
    unsigned excluded_by_group:1;
    unsigned local_effect_only:1;
    unsigned has_bg_color:1;
    unsigned has_box_shadow:1;
    unsigned has_inset_shadow:1;
    unsigned has_outset_shadow:1;
    uint32_t parent,first_declaration,declaration_count;
    AsterSelector *selector;
    CssRange prelude;
} CssRule;
typedef struct CssSheet CssSheet;
typedef struct {
    CssSpan url;
    CssRange media,layer;
    uint32_t before_rule;
    bool layered;
    bool enabled;
    CssSheet *sheet;
} CssImport;
typedef struct { uint64_t rules[CSS_PSEUDO_SELECTION]; } CssPseudoRuleBlock;
/* Inputs used to evaluate a parsed @media expression (see media.c). Sheets
 * may be shared by documents with different viewports on the owner thread. */
typedef struct {
    double width,height,initial_font_size,device_pixel_ratio;
    bool scripting,dark,reduced;
} CssMediaInputs;
struct CssSheet {
    Aster *owner;
    CssSyntax syntax;
    CssRule *rules;
    CssDeclaration *declarations;
    size_t rule_count,rule_capacity,declaration_count,declaration_capacity;
    size_t references;
    CssImport *imports;
    size_t import_count,import_capacity;
    HtmlBuffer base; /* Actual source URL/path; relative resources use this sheet. */
    struct CssCandidateCache *candidates;
    struct CssInvalidationSet *invalidation;
    CssPseudoRuleBlock *pseudo_blocks;
    struct CssAssignment *expanded;
    uint16_t expanded_count,expanded_capacity;
    void *direct_static; /* Optional CssStaticValue[declaration_count] for DECL_DIRECT fast path. */
    uint64_t relational_attributes,observed_attributes;
    uint8_t selection_states;
    unsigned pseudo_mask;
    bool has_parts;
    CssMediaInputs media_inputs;
    bool has_layers,style_attribute_siblings,sibling_selectors,has_conditions,conditions_ready,has_containers,has_custom_keyframes;
    void *rule_patches; /* Optional CssRulePatch[rule_count] for compiled static patch fast path. */
    void *patch_entries; /* Flat CssStaticPatchEntry pool for compiled rules. */
    uint32_t patch_entry_count,patch_entry_capacity;
};
uint32_t css_rule_enclosing_layer(const CssSheet *,const CssRule *);
void css_sheet_classify_box_shadow(const CssSyntax *,CssRange,CssRule *);
AsterStatus css_import_parse(CssSheet *,CssRange);
/* Syntax/selector layer only. Property grammar and at-rule conditions are
 * validated by the style compiler before any CSSOM/computed-style exposure. */
AsterStatus css_sheet_parse(Aster *,const char *,size_t,CssSheet **);
/* Inline declaration list; one selector-less style rule, no brace wrapper. */
AsterStatus css_declarations_parse(Aster *,const char *,size_t,CssSheet **);
/* Immutable parsed arena may be shared by resolved effects after replacement. */
void css_sheet_retain(CssSheet *);
void css_sheet_destroy(CssSheet *);
#endif
