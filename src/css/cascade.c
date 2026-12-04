/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed_value.h"
#include "cascade.h"
#include "capabilities.h"
typedef struct {
    const CssSyntax *syntax;
    CssAssignment assignment;
    uint64_t specificity;
    uint32_t layer,lower,order;
    int32_t context; /* Depth relative to the target tree; outer scopes are negative. */
    bool inline_style,important;
} Candidate;
typedef struct CustomCandidate {
    struct CustomCandidate *next;
    size_t length;
    Candidate candidates[6];
    CssVariableInput animated;
    bool has_animation;
    char name[];
} CustomCandidate;
enum { CASCADE_DIRTY_WORDS = (CSS_PHYSICAL_COUNT + 63) / 64 };
struct CssCascade {
    Aster *owner;
    Candidate (*candidates)[6];
    Candidate (*logical)[6];
    uint64_t dirty_mask[CASCADE_DIRTY_WORDS];
    uint16_t dirty_list[CSS_PHYSICAL_COUNT];
    uint16_t dirty_count;
    uint8_t logical_slot[CSS_LOGICAL_SIDE_COUNT];
    unsigned logical_count,logical_capacity;
    uint32_t order;
    CustomCandidate *custom;
    size_t custom_count;
    uint32_t layer;
    Candidate *lower;
    size_t lower_count,lower_capacity;
    int32_t context;
    bool require_supported;
    CssCascadeResult *pooled_result;
    bool result_in_use;
};
struct CssSubstitution {
    CssSubstitution *next;
    const CssSyntax *source;
    CssRange range;
    CssSyntax value;
    bool valid,allow_tainted;
};
static void init_result_defaults(CssCascadeResult *result)
{
    for(CssProperty p=0;p<CSS_PHYSICAL_COUNT;++p)
        result->values[p].wide=css_property_inherited(p)?CSS_INHERIT:CSS_INITIAL;
}
AsterStatus css_cascade_create(Aster *owner,CssCascade **out)
{
    if (out) *out=NULL;
    if (!owner || !out) return ASTER_INVALID;
    CssCascade *c=aster_allocate(owner,sizeof(*c)); if (!c) return ASTER_NOMEM;
    *c=(CssCascade){.owner=owner}; c->candidates=aster_allocate(owner,CSS_PHYSICAL_COUNT*sizeof(*c->candidates));
    if (!c->candidates) { aster_free(owner,c); return ASTER_NOMEM; }
    memset(c->candidates,0,CSS_PHYSICAL_COUNT*sizeof(*c->candidates));
    c->layer=UINT32_MAX; *out=c; return ASTER_OK;
}
void css_cascade_reset(CssCascade *c)
{
    if (!c) return;
    while (c->custom) { CustomCandidate *next=c->custom->next; aster_free(c->owner,c->custom); c->custom=next; }
    if(c->logical_count)memset(c->logical_slot,0,sizeof(c->logical_slot));
    c->logical_count=0;c->order=0;
    c->lower_count=0;c->layer=UINT32_MAX;c->context=0;
    c->custom_count=0;
    if(c->dirty_count){
        for(unsigned i=0;i<c->dirty_count;++i)
            memset(c->candidates[c->dirty_list[i]],0,sizeof(*c->candidates));
        c->dirty_count=0;
        memset(c->dirty_mask,0,sizeof(c->dirty_mask));
    }
}
void css_cascade_layer(CssCascade *c,uint32_t order){c->layer=order;}
void css_cascade_context(CssCascade *c,int32_t depth){c->context=depth;}
void css_cascade_require_supported(CssCascade *c) { if (c) c->require_supported=true; }
void css_cascade_trim(CssCascade *c)
{
    if(c && c->pooled_result && !c->result_in_use){
        aster_free(c->owner,c->pooled_result);
        c->pooled_result=NULL;
    }
}
void css_cascade_destroy(CssCascade *c)
{
    if (c) {
        css_cascade_reset(c);
        if(c->pooled_result){
            if(c->result_in_use){c->pooled_result->pooled=false;c->pooled_result->pool_owner=NULL;}
            else aster_free(c->owner,c->pooled_result);
        }
        aster_free(c->owner,c->logical);aster_free(c->owner,c->lower);aster_free(c->owner,c->candidates); aster_free(c->owner,c);
    }
}
/* Only competing layer groups need extra slots. Source order and specificity
 * still select one declaration per group. Integer links survive reallocation. */
static int group_order(const Candidate *a,const Candidate *b)
{
    if(a->context!=b->context)return (a->context>b->context)==a->important?1:-1;
    if(a->inline_style!=b->inline_style)return a->inline_style?1:-1;
    if(a->layer==b->layer)return 0;
    return (a->layer>b->layer)!=a->important?1:-1;
}
static AsterStatus offer(CssCascade *c,Candidate *head,Candidate value)
{
    uint32_t index=0;
    Candidate *slot=head;
    if(!slot->syntax){*slot=value;return ASTER_OK;}
    for(;;){
        int order=group_order(&value,slot);
        if(!order){
            if(value.specificity>=slot->specificity){value.lower=slot->lower;*slot=value;}
            return ASTER_OK;
        }
        if(order>0 || !slot->lower){
            if(c->lower_count==c->lower_capacity){
                size_t cap=c->lower_capacity?c->lower_capacity*2:8;
                if(cap>UINT32_MAX/sizeof(Candidate))return ASTER_LIMIT;
                Candidate *items=aster_reallocate(c->owner,c->lower,cap*sizeof(*items));
                if(!items)return ASTER_NOMEM;
                c->lower=items;c->lower_capacity=cap;
                slot=index?&items[index-1]:head;
            }
            if(order>0){Candidate old=*slot;*slot=value;value=old;}
            c->lower[c->lower_count]=value;
            slot->lower=(uint32_t)++c->lower_count;
            return ASTER_OK;
        }
        index=slot->lower;slot=&c->lower[index-1];
    }
}
static AsterStatus custom_entry(CssCascade *c,AsterStringView name,CustomCandidate **out)
{
    CustomCandidate *custom=c->custom;
    while (custom && (custom->length!=name.length || memcmp(custom->name,name.data,name.length))) custom=custom->next;
    if (!custom) {
        if (name.length>SIZE_MAX-sizeof(*custom)-1) return ASTER_LIMIT;
        custom=aster_allocate(c->owner,sizeof(*custom)+name.length+1); if (!custom) return ASTER_NOMEM;
        *custom=(CustomCandidate){.next=c->custom,.length=name.length}; memcpy(custom->name,name.data,name.length); custom->name[name.length]=0;
        c->custom=custom; ++c->custom_count;
    }
    *out=custom;return ASTER_OK;
}
AsterStatus css_cascade_animate_custom(CssCascade *c,const CssVariableInput *input)
{
    if(!c || !input || !input->name.data || input->name.length<=2 || input->name.data[0]!='-' || input->name.data[1]!='-' ||
        (input->syntax && !css_variable_value(input->syntax,input->value,NULL)))return ASTER_INVALID;
    CustomCandidate *custom=NULL;AsterStatus status=custom_entry(c,input->name,&custom);
    if(status==ASTER_OK){custom->animated=*input;custom->animated.tainted=true;custom->has_animation=true;}
    return status;
}
static AsterStatus offer_logical(CssCascade *c,unsigned rank,Candidate value)
{
    /* all already offers every physical member of the group. */
    if(value.assignment.source==CSS_ALL)return ASTER_OK;
    unsigned id=value.assignment.property-CSS_PHYSICAL_COUNT;
    unsigned slot=c->logical_slot[id];
    if(!slot){
        if(c->logical_count==c->logical_capacity){
            unsigned capacity=c->logical_capacity?c->logical_capacity*2:2;
            if(capacity>CSS_LOGICAL_SIDE_COUNT)capacity=CSS_LOGICAL_SIDE_COUNT;
            void *items=aster_reallocate(c->owner,c->logical,capacity*sizeof(*c->logical));
            if(!items)return ASTER_NOMEM;
            c->logical=items;c->logical_capacity=capacity;
        }
        slot=++c->logical_count;c->logical_slot[id]=(uint8_t)slot;
        memset(c->logical[slot-1],0,sizeof(*c->logical));
    }
    return offer(c,&c->logical[slot-1][rank],value);
}
AsterStatus css_cascade_offer(CssCascade *c,CssOrigin origin,const CssSyntax *syntax,const CssAssignment *assignment,AsterStringView name,bool important,uint64_t specificity,bool inline_style)
{
    if (!c || origin>CSS_ORIGIN_AUTHOR || !syntax || !assignment) return ASTER_INVALID;
    unsigned rank=(unsigned)origin+(important ? 3 : 0);
    if(c->order==UINT32_MAX)return ASTER_LIMIT;
    Candidate value={.order=++c->order,.syntax=syntax,.assignment=*assignment,.layer=c->layer,.important=important,.specificity=specificity,.inline_style=inline_style,.context=c->context};
    if (assignment->property==CSS_CUSTOM_PROPERTY) {
        CustomCandidate *custom=NULL;AsterStatus status=custom_entry(c,name,&custom);if(status!=ASTER_OK)return status;
        return offer(c,&custom->candidates[rank],value);
    } else {
        if (assignment->property>=CSS_LONGHAND_COUNT) return ASTER_INVALID;
        if(css_logical_side(assignment->property))return offer_logical(c,rank,value);
        CssProperty phys=css_overscroll_physical(assignment->property);
        uint64_t bit=UINT64_C(1)<<(phys&63u);
        if(!(c->dirty_mask[phys>>6]&bit)){
            c->dirty_mask[phys>>6]|=bit;
            c->dirty_list[c->dirty_count++]=(uint16_t)phys;
        }
        return offer(c,&c->candidates[phys][rank],value);
    }
}
static void expand_declaration(const CssSyntax *syntax,const CssDeclaration *d,bool supported,CssExpansion *out)
{
    CssProperty property=css_property_find(css_text(syntax,d->name));
    if(property==CSS_CUSTOM_PROPERTY){
        out->count=0;
        if(css_variable_value(syntax,d->value,NULL)){
            out->entries[0]=(CssAssignment){.property=property,.source=property,.value=d->value};
            out->count=1;
        }
    }else if(!css_expand(property,syntax,d->value,out) || (supported && !css_expansion_supported(syntax,out))){
        out->count=0;
    }
}

static AsterStatus offer_assignments(CssCascade *c,CssOrigin origin,const CssSyntax *syntax,
    const CssDeclaration *d,const CssAssignment *items,size_t count,uint64_t specificity,bool inline_style)
{
    AsterStringView name=css_text(syntax,d->name);
    for(size_t i=0;i<count;++i){
        AsterStatus status=css_cascade_offer(c,origin,syntax,&items[i],name,d->important,specificity,inline_style);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}

AsterStatus css_cascade_apply(CssCascade *c,CssOrigin origin,const CssSyntax *syntax,const CssDeclaration *declarations,size_t count,uint64_t specificity,bool inline_style)
{
    if (!c || origin>CSS_ORIGIN_AUTHOR || !syntax || (!declarations && count)) return ASTER_INVALID;
    for(size_t i=0;i<count;++i){
        CssExpansion expansion;
        expand_declaration(syntax,&declarations[i],c->require_supported,&expansion);
        AsterStatus status=offer_assignments(c,origin,syntax,&declarations[i],expansion.entries,expansion.count,specificity,inline_style);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}

/* Zero is unprepared. Small positive counts refer to a slice of the sheet's
 * expansion pool. The common single-property form needs no pool allocation. */
enum { DECL_DIRECT_PENDING=253, DECL_DIRECT, DECL_IGNORED, MAX_SHEET_ASSIGNMENTS=32768 };
_Static_assert((unsigned)CSS_LONGHAND_COUNT<DECL_DIRECT_PENDING && CSS_CUSTOM_PROPERTY<=UINT16_MAX,
    "prepared declaration encoding");

static void remember_expansion(CssSheet *sheet,CssDeclaration *d,const CssExpansion *expanded)
{
    if(!expanded->count){d->prepared_count=DECL_IGNORED;return;}
    const CssAssignment *first=expanded->entries;
    if(expanded->count==1 && first->property==first->source && !first->literal &&
       !first->second.begin && !first->second.end &&
       first->value.begin==d->value.begin && first->value.end==d->value.end){
        d->property_or_offset=(uint16_t)first->property;
        d->prepared_count=first->pending?DECL_DIRECT_PENDING:DECL_DIRECT;
        if(!first->pending && first->static_kind>=CSS_STATIC_INITIAL && first->static_kind<=CSS_STATIC_CURRENT_COLOR){
            CssStaticValue *sv=sheet->direct_static;
            if(!sv && sheet->declaration_count){
                sv=aster_allocate(sheet->owner,sheet->declaration_count*sizeof(*sv));
                if(sv){memset(sv,0,sheet->declaration_count*sizeof(*sv));sheet->direct_static=sv;}
            }
            if(sv){
                size_t idx=(size_t)(d-sheet->declarations);
                if(idx<sheet->declaration_count){
                    sv[idx].kind=first->static_kind;
                    sv[idx].keyword=first->static_keyword;
                    sv[idx].modifier=first->static_modifier;
                    memcpy(&sv[idx].data,&first->static_data,sizeof(sv[idx].data));
                }
            }
        }
        return;
    }
    size_t needed=sheet->expanded_count+expanded->count;
    if(needed>MAX_SHEET_ASSIGNMENTS)return;
    if(needed>sheet->expanded_capacity){
        size_t capacity=sheet->expanded_capacity?sheet->expanded_capacity*2u:8u;
        if(capacity<needed)capacity=needed;
        if(capacity>MAX_SHEET_ASSIGNMENTS)capacity=MAX_SHEET_ASSIGNMENTS;
        CssAssignment *items=aster_reallocate(sheet->owner,sheet->expanded,capacity*sizeof(*items));
        if(!items)return; /* The caller still applies the stack expansion. */
        sheet->expanded=items;
        sheet->expanded_capacity=(uint16_t)capacity;
    }
    memcpy(sheet->expanded+sheet->expanded_count,first,expanded->count*sizeof(*first));
    d->property_or_offset=sheet->expanded_count;
    d->prepared_count=(uint8_t)expanded->count;
    sheet->expanded_count=(uint16_t)needed;
}

static AsterStatus prepare_declaration(CssCascade *c,CssOrigin origin,CssSheet *sheet,CssDeclaration *d,uint64_t specificity)
{
    CssExpansion expanded;
    expand_declaration(&sheet->syntax,d,true,&expanded);
    for(size_t i=0;i<expanded.count;++i)
        css_assignment_classify_static(sheet->owner,&sheet->syntax,&expanded.entries[i]);
    remember_expansion(sheet,d,&expanded);
    return offer_assignments(c,origin,&sheet->syntax,d,expanded.entries,expanded.count,specificity,false);
}

typedef struct {
    CssRange value;
    const char *literal;
    uint16_t property;
    uint8_t important;
    uint8_t static_kind;
    uint16_t static_keyword,static_modifier;
    union { double number; float color[4]; } static_data;
} CssStaticPatchEntry;

enum { PATCH_UNCOMPILED=0, PATCH_COMPILED=1, PATCH_FALLBACK=2 };
typedef struct {
    uint32_t static_offset;
    uint16_t static_count;
    uint16_t dyn_first,dyn_end;
    uint8_t compiled;
    uint8_t has_dynamic;
} CssRulePatch;

static inline bool is_core_static(CssProperty p,uint8_t sk)
{
    return p<CSS_CORE_PROPERTY_COUNT && sk>=CSS_STATIC_INITIAL && sk<=CSS_STATIC_CURRENT_COLOR;
}

static void compile_rule_patch(CssSheet *sheet,const CssRule *rule,size_t rule_idx)
{
    CssDeclaration *declarations=sheet->declarations+rule->first_declaration;
    /* Only compile once every declaration in this rule is already prepared. */
    for(size_t i=0;i<rule->declaration_count;++i)
        if(declarations[i].prepared_count==0)return;
    CssRulePatch *patches=(CssRulePatch *)sheet->rule_patches;
    if(!patches){
        patches=aster_allocate(sheet->owner,sheet->rule_count*sizeof(*patches));
        if(!patches)return;
        memset(patches,0,sheet->rule_count*sizeof(*patches));
        sheet->rule_patches=patches;
    }
    CssRulePatch *patch=&patches[rule_idx];
    if(patch->compiled)return;
    CssStaticPatchEntry tmp[CSS_CORE_PROPERTY_COUNT*2];
    int16_t slot_idx[CSS_CORE_PROPERTY_COUNT][2];
    memset(slot_idx,-1,sizeof(slot_idx));
    uint64_t static_mask[2]={0,0},dyn_core_mask[2]={0,0};
    uint16_t scount=0;
    uint16_t dyn_first=UINT16_MAX,dyn_end=0;
    bool has_dyn=false;
    const CssStaticValue *dsv=(const CssStaticValue *)sheet->direct_static;
    for(size_t i=0;i<rule->declaration_count;++i){
        const CssDeclaration *d=&declarations[i];
        uint8_t imp=d->important?1u:0u;
        if(d->prepared_count==DECL_IGNORED)continue;
        if(d->prepared_count==DECL_DIRECT || d->prepared_count==DECL_DIRECT_PENDING){
            CssProperty p=(CssProperty)d->property_or_offset;
            size_t didx=(size_t)(d-sheet->declarations);
            if(d->prepared_count==DECL_DIRECT && dsv && didx<sheet->declaration_count &&
               is_core_static(p,dsv[didx].kind)){
                int16_t s=slot_idx[p][imp];
                if(s<0){
                    s=(int16_t)scount++;
                    slot_idx[p][imp]=s;
                }
                tmp[s]=(CssStaticPatchEntry){
                    .value=d->value,.literal=NULL,
                    .property=(uint16_t)p,.important=imp,.static_kind=dsv[didx].kind,
                    .static_keyword=dsv[didx].keyword,.static_modifier=dsv[didx].modifier
                };
                memcpy(&tmp[s].static_data,&dsv[didx].data,sizeof(tmp[s].static_data));
                static_mask[p>>6]|=UINT64_C(1)<<(p&63u);
            }else{
                has_dyn=true;
                if((uint16_t)i<dyn_first)dyn_first=(uint16_t)i;
                dyn_end=(uint16_t)(i+1);
                if(p<CSS_CORE_PROPERTY_COUNT)dyn_core_mask[p>>6]|=UINT64_C(1)<<(p&63u);
            }
        }else{
            const CssAssignment *items=sheet->expanded+d->property_or_offset;
            bool decl_has_dyn=false;
            for(size_t k=0;k<d->prepared_count;++k){
                const CssAssignment *a=&items[k];
                if(!a->pending && is_core_static(a->property,a->static_kind)){
                    CssProperty p=a->property;
                    int16_t s=slot_idx[p][imp];
                    if(s<0){
                        s=(int16_t)scount++;
                        slot_idx[p][imp]=s;
                    }
                    tmp[s]=(CssStaticPatchEntry){
                        .value=a->value,.literal=a->literal,
                        .property=(uint16_t)p,.important=imp,.static_kind=a->static_kind,
                        .static_keyword=a->static_keyword,.static_modifier=a->static_modifier
                    };
                    memcpy(&tmp[s].static_data,&a->static_data,sizeof(tmp[s].static_data));
                    static_mask[p>>6]|=UINT64_C(1)<<(p&63u);
                }else{
                    decl_has_dyn=true;
                    if(a->property<CSS_CORE_PROPERTY_COUNT)
                        dyn_core_mask[a->property>>6]|=UINT64_C(1)<<(a->property&63u);
                }
            }
            if(decl_has_dyn){
                has_dyn=true;
                if((uint16_t)i<dyn_first)dyn_first=(uint16_t)i;
                dyn_end=(uint16_t)(i+1);
            }
        }
    }
    /* If a dynamic declaration touches the same core property as a static one in this rule,
     * preserve exact source-order interleaving via fallback path. */
    if((static_mask[0]&dyn_core_mask[0]) || (static_mask[1]&dyn_core_mask[1]) || rule->declaration_count>UINT16_MAX){
        patch->compiled=PATCH_FALLBACK;
        return;
    }
    uint32_t offset=sheet->patch_entry_count;
    if(scount){
        uint32_t needed=sheet->patch_entry_count+scount;
        if(needed>sheet->patch_entry_capacity){
            uint32_t cap=sheet->patch_entry_capacity?sheet->patch_entry_capacity*2u:64u;
            while(cap<needed){if(cap>UINT32_MAX/2u){cap=needed;break;}cap*=2u;}
            CssStaticPatchEntry *pool=aster_reallocate(sheet->owner,sheet->patch_entries,(size_t)cap*sizeof(*pool));
            if(!pool)return;
            sheet->patch_entries=pool;
            sheet->patch_entry_capacity=cap;
        }
        memcpy((CssStaticPatchEntry *)sheet->patch_entries+offset,tmp,(size_t)scount*sizeof(*tmp));
        sheet->patch_entry_count=needed;
    }
    patch->static_offset=offset;
    patch->static_count=scount;
    patch->has_dynamic=has_dyn?1u:0u;
    patch->dyn_first=has_dyn?dyn_first:0;
    patch->dyn_end=has_dyn?dyn_end:0;
    patch->compiled=PATCH_COMPILED;
}

static AsterStatus apply_static_patch(CssCascade *c,CssOrigin origin,const CssSyntax *syntax,
                                      const CssStaticPatchEntry *entries,uint16_t count,uint64_t specificity)
{
    if(!count)return ASTER_OK;
    if(c->order>UINT32_MAX-count)return ASTER_LIMIT;
    uint32_t layer=c->layer;
    int32_t ctx=c->context;
    uint32_t order=c->order;
    for(uint16_t i=0;i<count;++i){
        const CssStaticPatchEntry *e=&entries[i];
        CssProperty phys=(CssProperty)e->property;
        unsigned rank=(unsigned)origin+(e->important?3u:0u);
        uint64_t bit=UINT64_C(1)<<(phys&63u);
        if(!(c->dirty_mask[phys>>6]&bit)){
            c->dirty_mask[phys>>6]|=bit;
            c->dirty_list[c->dirty_count++]=(uint16_t)phys;
        }
        Candidate *slot=&c->candidates[phys][rank];
        ++order;
        if(!slot->syntax || (slot->layer==layer && slot->context==ctx && !slot->inline_style)){
            if(!slot->syntax || specificity>=slot->specificity){
                uint32_t prev_lower=slot->syntax?slot->lower:0;
                slot->syntax=syntax;
                slot->specificity=specificity;
                slot->layer=layer;
                slot->lower=prev_lower;
                slot->order=order;
                slot->context=ctx;
                slot->inline_style=false;
                slot->important=e->important!=0;
                slot->assignment.property=phys;
                slot->assignment.source=phys;
                slot->assignment.value=e->value;
                slot->assignment.second=(CssRange){0,0};
                slot->assignment.literal=e->literal;
                slot->assignment.pending=false;
                slot->assignment.static_kind=e->static_kind;
                slot->assignment.static_keyword=e->static_keyword;
                slot->assignment.static_modifier=e->static_modifier;
                memcpy(&slot->assignment.static_data,&e->static_data,sizeof(slot->assignment.static_data));
            }
        }else{
            Candidate val={
                .syntax=syntax,.specificity=specificity,.layer=layer,.lower=0,.order=order,
                .context=ctx,.inline_style=false,.important=e->important!=0,
                .assignment={.property=phys,.source=phys,.value=e->value,.literal=e->literal,
                             .static_kind=e->static_kind,
                             .static_keyword=e->static_keyword,.static_modifier=e->static_modifier}
            };
            memcpy(&val.assignment.static_data,&e->static_data,sizeof(val.assignment.static_data));
            c->order=order;
            AsterStatus st=offer(c,slot,val);
            if(st!=ASTER_OK)return st;
        }
    }
    c->order=order;
    return ASTER_OK;
}

AsterStatus css_cascade_apply_rule(CssCascade *c,CssOrigin origin,CssSheet *sheet,const CssRule *rule,uint64_t specificity)
{
    if(!c || !sheet || !rule || origin>CSS_ORIGIN_AUTHOR)return ASTER_INVALID;
    if(!rule->declaration_count)return ASTER_OK;
    CssDeclaration *declarations=sheet->declarations+rule->first_declaration;
    /* Grammar-only cascades can accept values the document does not support. */
    if(!c->require_supported)return css_cascade_apply(c,origin,&sheet->syntax,declarations,rule->declaration_count,specificity,false);
    if(sheet->rules && rule>=sheet->rules && rule<sheet->rules+sheet->rule_count){
        size_t rule_idx=(size_t)(rule-sheet->rules);
        CssRulePatch *patches=(CssRulePatch *)sheet->rule_patches;
        if(!patches || !patches[rule_idx].compiled){
            compile_rule_patch(sheet,rule,rule_idx);
            patches=(CssRulePatch *)sheet->rule_patches;
        }
        if(patches && patches[rule_idx].compiled==PATCH_COMPILED){
            const CssRulePatch *patch=&patches[rule_idx];
            AsterStatus status=apply_static_patch(c,origin,&sheet->syntax,
                (const CssStaticPatchEntry *)sheet->patch_entries+patch->static_offset,
                patch->static_count,specificity);
            if(status!=ASTER_OK || !patch->has_dynamic)return status;
            const CssStaticValue *dsv=(const CssStaticValue *)sheet->direct_static;
            for(uint16_t i=patch->dyn_first;i<patch->dyn_end;++i){
                const CssDeclaration *d=&declarations[i];
                if(d->prepared_count==DECL_IGNORED)continue;
                if(d->prepared_count==DECL_DIRECT || d->prepared_count==DECL_DIRECT_PENDING){
                    CssProperty p=(CssProperty)d->property_or_offset;
                    size_t didx=(size_t)(d-sheet->declarations);
                    if(d->prepared_count==DECL_DIRECT && dsv && didx<sheet->declaration_count &&
                       is_core_static(p,dsv[didx].kind))continue;
                    CssAssignment value={.property=p,.source=p,.value=d->value,.pending=d->prepared_count==DECL_DIRECT_PENDING};
                    status=css_cascade_offer(c,origin,&sheet->syntax,&value,css_text(&sheet->syntax,d->name),d->important,specificity,false);
                }else{
                    const CssAssignment *items=sheet->expanded+d->property_or_offset;
                    AsterStringView name=css_text(&sheet->syntax,d->name);
                    for(size_t k=0;k<d->prepared_count && status==ASTER_OK;++k){
                        if(!items[k].pending && is_core_static(items[k].property,items[k].static_kind))continue;
                        status=css_cascade_offer(c,origin,&sheet->syntax,&items[k],name,d->important,specificity,false);
                    }
                }
                if(status!=ASTER_OK)return status;
            }
            return ASTER_OK;
        }
    }
    for(size_t i=0;i<rule->declaration_count;++i){
        CssDeclaration *d=&declarations[i];
        AsterStatus status;
        switch(d->prepared_count){
        case 0:
            status=prepare_declaration(c,origin,sheet,d,specificity);
            break;
        case DECL_IGNORED:
            continue;
        case DECL_DIRECT:
        case DECL_DIRECT_PENDING: {
            CssProperty p=(CssProperty)d->property_or_offset;
            CssAssignment value={.property=p,.source=p,.value=d->value,.pending=d->prepared_count==DECL_DIRECT_PENDING};
            if(sheet->direct_static && d->prepared_count==DECL_DIRECT){
                const CssStaticValue *sv=(const CssStaticValue *)sheet->direct_static+(size_t)(d-sheet->declarations);
                if(sv->kind>=CSS_STATIC_INITIAL && sv->kind<=CSS_STATIC_CURRENT_COLOR){
                    value.static_kind=sv->kind;
                    value.static_keyword=sv->keyword;
                    value.static_modifier=sv->modifier;
                    memcpy(&value.static_data,&sv->data,sizeof(value.static_data));
                }
            }
            status=css_cascade_offer(c,origin,&sheet->syntax,&value,css_text(&sheet->syntax,d->name),d->important,specificity,false);
            break;
        }
        default:
            status=offer_assignments(c,origin,&sheet->syntax,d,sheet->expanded+d->property_or_offset,d->prepared_count,specificity,false);
            break;
        }
        if(status!=ASTER_OK)return status;
    }
    if(sheet->rules && rule>=sheet->rules && rule<sheet->rules+sheet->rule_count){
        size_t rule_idx=(size_t)(rule-sheet->rules);
        CssRulePatch *patches=(CssRulePatch *)sheet->rule_patches;
        if(!patches || !patches[rule_idx].compiled)compile_rule_patch(sheet,rule,rule_idx);
    }
    return ASTER_OK;
}
static CssWide wide(const Candidate *c)
{
    if(c->assignment.literal ||
       (c->assignment.static_kind>=CSS_STATIC_INITIAL && c->assignment.static_kind<=CSS_STATIC_CURRENT_COLOR))
        return CSS_WIDE_NONE;
    return css_wide(c->syntax,c->assignment.value);
}
/* A rollback excludes the interval between a layer's normal and important
 * positions. Compare groups in normal order even for an important rollback. */
static bool below_layer(const Candidate *value,const Candidate *limit)
{
    if(value->context!=limit->context)return value->context>limit->context;
    if(value->inline_style!=limit->inline_style)return !value->inline_style;
    return value->layer<limit->layer;
}
static const Candidate *winner(const CssCascade *cascade,const Candidate candidates[6],const Candidate *peer)
{
    if(!peer && !candidates[3].syntax && !candidates[4].syntax && !candidates[5].syntax &&
       candidates[2].syntax && !candidates[2].lower){
        CssWide kw=wide(&candidates[2]);
        if(kw!=CSS_REVERT && kw!=CSS_REVERT_LAYER)return &candidates[2];
    }
    static const unsigned order[]={3,4,5,2,1,0};
    unsigned excluded=3;
    const Candidate *limit[3]={0};
    for(unsigned i=0;i<6;++i){
        unsigned rank=order[i],origin=rank%3;
        if(origin>=excluded)continue;
        const Candidate *a=candidates[rank].syntax?&candidates[rank]:NULL;
        const Candidate *b=peer && peer[rank].syntax?&peer[rank]:NULL;
        while(a || b){
            /* Merge the two ordered layer chains before applying rollback.
             * Specificity and source order choose within one layer. */
            int group=a && b?group_order(a,b):a?1:-1;
            const Candidate *c;
            if(group>0)c=a;
            else if(group<0)c=b;
            else if(a->specificity!=b->specificity)c=a->specificity>b->specificity?a:b;
            else c=a->order>b->order?a:b;
            if(group>=0)a=a->lower?&cascade->lower[a->lower-1]:NULL;
            if(group<=0)b=b->lower?&cascade->lower[b->lower-1]:NULL;
            if(limit[origin] && !below_layer(c,limit[origin]))continue;
            CssWide keyword=wide(c);
            if(keyword==CSS_REVERT){excluded=origin;break;}
            if(keyword!=CSS_REVERT_LAYER)return c;
            limit[origin]=c;
        }
    }
    return NULL;
}
static AsterStatus variables(CssCascade *c,CssVariables *parent,CssVariables **out)
{
    CssVariableInput *input=NULL; size_t count=0;
    if (c->custom_count) {
        if (c->custom_count>SIZE_MAX/sizeof(*input)) return ASTER_LIMIT;
        input=aster_allocate(c->owner,c->custom_count*sizeof(*input)); if (!input) return ASTER_NOMEM;
    }
    for (CustomCandidate *custom=c->custom;custom;custom=custom->next) {
        const Candidate *candidate=winner(c,custom->candidates,NULL);
        bool important=candidate && candidate->important;
        if(custom->has_animation && !important){input[count++]=custom->animated;continue;}
        if(!candidate)continue;
        CssWide keyword=wide(candidate);
        if(keyword==CSS_INHERIT || keyword==CSS_UNSET)continue;
        input[count++]=(CssVariableInput){.name={custom->name,custom->length},
            .syntax=keyword==CSS_INITIAL?NULL:candidate->syntax,.value=candidate->assignment.value};
    }
    AsterStatus status=css_variables_create(c->owner,parent,input,count,out); aster_free(c->owner,input); return status;
}
static AsterStatus substitution(CssCascadeResult *result,const Candidate *candidate,bool allow_tainted,CssSubstitution **out)
{
    CssRange range=candidate->assignment.value;
    for (CssSubstitution *v=result->substitutions;v;v=v->next) if (v->source==candidate->syntax && v->range.begin==range.begin && v->range.end==range.end && v->allow_tainted==allow_tainted) { *out=v; return ASTER_OK; }
    CssSubstitution *v=aster_allocate(result->owner,sizeof(*v)); if (!v) return ASTER_NOMEM;
    *v=(CssSubstitution){.source=candidate->syntax,.range=range,.next=result->substitutions,.allow_tainted=allow_tainted}; result->substitutions=v;
    AsterStatus status=css_variables_substitute_checked(result->owner,result->variables,v->source,v->range,allow_tainted,&v->value);
    v->value.base=candidate->syntax->base;
    v->valid=status==ASTER_OK; *out=v; return status==ASTER_INVALID ? ASTER_OK : status;
}
static AsterStatus resolve_value(CssCascade *c,CssCascadeResult *result,CssProperty p,const Candidate *peer)
{
    CssCascadedValue *value=&result->values[p];
    value->wide=css_property_inherited(p)?CSS_INHERIT:CSS_INITIAL;
    const Candidate *candidate=winner(c,c->candidates[p],peer);
    if(!candidate)return ASTER_OK;
    AsterStatus status=ASTER_OK;
    value->context=candidate->context;value->important=candidate->important;value->specified=true;
    if(candidate->important)result->has_important=true;
    if(p>=CSS_CORE_PROPERTY_COUNT){
        if(p<CSS_MOTION_PROPERTY_END)result->non_core_mask|=1u;
#if SVG_ENABLE
        else if(p>=CSS_FILL)result->non_core_mask|=4u;
#endif
        else result->non_core_mask|=2u;
    }
    if (candidate->assignment.pending) {
        bool animation_value=p>=CSS_CORE_PROPERTY_COUNT && p<CSS_MOTION_PROPERTY_END;
        CssSubstitution *v; status=substitution(result,candidate,!animation_value && p!=CSS_DIRECTION && p!=CSS_UNICODE_BIDI,&v); if (status!=ASTER_OK) return status;
        CssExpansion expansion;
        if (!v->valid || !css_expand(candidate->assignment.source,&v->value,(CssRange){0,(uint32_t)v->value.count-1},&expansion) ||
            (c->require_supported && !css_expansion_supported(&v->value,&expansion))) return ASTER_OK;
        for (size_t i=0;i<expansion.count;++i) if (expansion.entries[i].property==candidate->assignment.property) {
            value->syntax=&v->value; value->assignment=expansion.entries[i]; value->wide=CSS_WIDE_NONE; break;
        }
    } else { value->syntax=candidate->syntax; value->assignment=candidate->assignment; value->wide=CSS_WIDE_NONE; }
    if (value->syntax && !value->assignment.literal &&
        !(value->assignment.static_kind>=CSS_STATIC_INITIAL && value->assignment.static_kind<=CSS_STATIC_CURRENT_COLOR))
        value->wide=css_wide(value->syntax,value->assignment.value);
    if (value->wide==CSS_UNSET || value->wide==CSS_REVERT || value->wide==CSS_REVERT_LAYER)
        value->wide=css_property_inherited(p) ? CSS_INHERIT : CSS_INITIAL;
    if(value->wide==CSS_INHERIT && !css_property_inherited(p))result->inherits_noninherited=true;
    return ASTER_OK;
}
AsterStatus css_cascade_resolve_in_direction(CssCascade *c,CssVariables *parent,bool inherited_rtl,CssCascadeResult **out)
{
    if(out)*out=NULL;
    if(!c || !out)return ASTER_INVALID;
    CssCascadeResult *result=NULL;
    if(!c->result_in_use){
        if(!c->pooled_result){
            c->pooled_result=aster_allocate(c->owner,sizeof(*c->pooled_result));
            if(!c->pooled_result)return ASTER_NOMEM;
            *c->pooled_result=(CssCascadeResult){.owner=c->owner,.pool_owner=c,.pooled=true};
            init_result_defaults(c->pooled_result);
        }
        result=c->pooled_result;
        c->result_in_use=true;
    }else{
        result=aster_allocate(c->owner,sizeof(*result));
        if(!result)return ASTER_NOMEM;
        *result=(CssCascadeResult){.owner=c->owner};
        init_result_defaults(result);
    }
    AsterStatus status=variables(c,parent,&result->variables);
    bool dir_dirty=(c->dirty_mask[CSS_DIRECTION>>6]&(UINT64_C(1)<<(CSS_DIRECTION&63u)))!=0;
    if(status==ASTER_OK && dir_dirty){
        status=resolve_value(c,result,CSS_DIRECTION,NULL);
        result->specified_list[result->specified_count++]=(uint16_t)CSS_DIRECTION;
    }
    uint8_t mapped[CSS_PHYSICAL_COUNT];
    uint16_t logical_only[CSS_LOGICAL_SIDE_COUNT];
    unsigned logical_only_count=0;
    if(c->logical_count && status==ASTER_OK){
        const CssCascadedValue *dir=&result->values[CSS_DIRECTION];
        bool rtl=dir->wide==CSS_INHERIT && inherited_rtl;
        if(dir->wide==CSS_WIDE_NONE){
            if(dir->assignment.literal)rtl=!strcmp(dir->assignment.literal,"rtl");
            else{
                uint32_t at=css_space(dir->syntax,dir->assignment.value.begin,dir->assignment.value.end);
                rtl=css_equal(dir->syntax,dir->syntax->tokens[at].text,"rtl",true);
            }
        }
        memset(mapped,0,sizeof(mapped));
        for(CssProperty p=CSS_PHYSICAL_COUNT;p<CSS_LONGHAND_COUNT;++p){
            uint8_t slot=c->logical_slot[p-CSS_PHYSICAL_COUNT];
            if(!slot)continue;
            CssProperty phys=css_box_physical(p,rtl);
            if(!mapped[phys] && !(c->dirty_mask[phys>>6]&(UINT64_C(1)<<(phys&63u))))
                logical_only[logical_only_count++]=(uint16_t)phys;
            mapped[phys]=slot;
        }
    }
    for(unsigned i=0;i<c->dirty_count && status==ASTER_OK;++i){
        CssProperty p=(CssProperty)c->dirty_list[i];
        if(p==CSS_DIRECTION)continue;
        unsigned slot=c->logical_count?mapped[p]:0;
        status=resolve_value(c,result,p,slot?c->logical[slot-1]:NULL);
        result->specified_list[result->specified_count++]=(uint16_t)p;
    }
    for(unsigned i=0;i<logical_only_count && status==ASTER_OK;++i){
        CssProperty p=(CssProperty)logical_only[i];
        unsigned slot=mapped[p];
        status=resolve_value(c,result,p,c->logical[slot-1]);
        result->specified_list[result->specified_count++]=(uint16_t)p;
    }
    if (status!=ASTER_OK) { css_cascade_result_destroy(result); return status; }
    *out=result; return ASTER_OK;
}
void css_cascade_result_destroy(CssCascadeResult *result)
{
    if (!result) return;
    Aster *owner=result->owner; css_variables_release(result->variables);
    while (result->substitutions) {
        CssSubstitution *next=result->substitutions->next;
        css_syntax_destroy(&result->substitutions->value); aster_free(owner,result->substitutions); result->substitutions=next;
    }
    if(result->pooled){
        for(unsigned i=0;i<result->specified_count;++i){
            CssProperty p=(CssProperty)result->specified_list[i];
            result->values[p]=(CssCascadedValue){.wide=css_property_inherited(p)?CSS_INHERIT:CSS_INITIAL};
        }
        result->specified_count=0;
        result->variables=NULL;
        result->substitutions=NULL;
        result->inherits_noninherited=false;
        result->non_core_mask=0;
        result->has_important=false;
        result->pool_owner->result_in_use=false;
        return;
    }
    aster_free(owner,result);
}
