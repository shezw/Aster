/* Aster | A S T E R | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sheet_cache.h"
#include "cascade.h"
#include "computed_value.h"
#include "invalidation.h"
#include "properties.h"
#include "selector_internal.h"
#include "../core/pbt_format.h"
#include <string.h>

#define ASTC_MAGIC_0 'A'
#define ASTC_MAGIC_1 'S'
#define ASTC_MAGIC_2 'T'
#define ASTC_MAGIC_3 'C'
#define ASTC_VERSION 1u

typedef struct {
    uint8_t magic[4];
    uint32_t version,flags,schema_hash,entry_count,reserved;
} AstcBundleHeader;

typedef struct {
    uint64_t source_len,hash0,hash1;
    uint32_t offset,size;
} AstcBundleEntry;

typedef struct {
    uint32_t input_len,strings_len,token_count;
    uint32_t rule_count,decl_count,selector_count,pseudo_block_count;
    uint32_t inv_capacity,inv_count;
    uint64_t relational_attributes,observed_attributes;
    uint32_t pseudo_mask;
    uint8_t selection_states,flags_lo,flags_hi,inv_flags;
} AstcSheetHeader;

typedef struct {
    uint8_t kind,flags,pad0,pad1;
    uint32_t start,end,match;
    uint32_t text_off,text_len,repr_off,repr_len;
    uint64_t payload; /* double bits or range_start/range_end */
} AstcToken;

typedef struct {
    uint8_t kind,flags,pad0,pad1;
    uint32_t parent,first_decl,decl_count,prelude_begin,prelude_end,selector_idx;
} AstcRule;

typedef struct {
    uint32_t name_off,name_len,val_begin,val_end;
    uint8_t important,pad[3];
} AstcDecl;

typedef struct {
    uint32_t strings_len,test_count,compound_count,branch_count,list_count,root;
    uint32_t pseudo_mask;
    uint64_t relational_attributes,observed_attributes;
    uint8_t subject_states,related_states,flags,pad;
} AstcSelectorHeader;

typedef struct {
    uint32_t kind,next,sublist;
    uint32_t name_off,name_len,val_off,val_len;
    int32_t a,b;
    uint8_t op,fold,ns,pad;
} AstcSelTest;

typedef struct {
    uint32_t first,previous,depth;
    uint8_t relation,pad[3];
    uint64_t specificity;
} AstcSelCompound;

typedef struct {
    uint32_t last,next,depth;
    uint8_t axis,targets_part,following,subtree,ancestor_class,pad[3];
    uint64_t specificity,required_features;
} AstcSelBranch;

typedef struct {
    uint32_t first,depth;
    uint64_t specificity;
} AstcSelList;

typedef struct {
    uint64_t key,desc_features;
    uint8_t flags,pad[7];
} AstcInvEntry;

enum { CACHE_KIND_ASTC=0, CACHE_KIND_CSSB=1, CACHE_KIND_PBTB=2 };
struct CssSheetCache {
    Aster *owner;
    const unsigned char *bytes;
    size_t size;
    uint32_t entry_count;
    uint8_t kind;
    bool owned;
};

uint64_t css_pbt_schema_hash(void)
{
    uint64_t h=UINT64_C(0x5042544353533302);
    const uint64_t fields[]={
        PBT_FORMAT_VER, (uint64_t)CSS_CORE_PROPERTY_COUNT, (uint64_t)CSS_LONGHAND_COUNT,
        (uint64_t)CSS_PROPERTY_COUNT, (uint64_t)CSS_PSEUDO_SELECTION, (uint64_t)CSS_INV_STATE_SLOTS,
        (uint64_t)css_astc_schema_hash(), (uint64_t)CSS_STATIC_DYNAMIC
    };
    for(size_t i=0;i<sizeof(fields)/sizeof(*fields);++i){
        h^=fields[i];h*=UINT64_C(1099511628211);
    }
    return h;
}

uint32_t css_astc_schema_hash(void)
{
    uint32_t h=UINT32_C(2166136261);
    const uint32_t fields[]={
        ASTC_VERSION, (uint32_t)CSS_LONGHAND_COUNT, (uint32_t)CSS_CORE_PROPERTY_COUNT,
        (uint32_t)CSS_PSEUDO_SELECTION, (uint32_t)CSS_INV_STATE_SLOTS,
        (uint32_t)sizeof(AstcSheetHeader), (uint32_t)sizeof(AstcToken),
        (uint32_t)sizeof(AstcRule), (uint32_t)sizeof(AstcDecl),
        (uint32_t)sizeof(AstcSelectorHeader), (uint32_t)sizeof(AstcSelTest),
        (uint32_t)sizeof(AstcSelCompound), (uint32_t)sizeof(AstcSelBranch),
        (uint32_t)sizeof(AstcSelList), (uint32_t)sizeof(AstcInvEntry)
    };
    for(size_t i=0;i<sizeof(fields)/sizeof(*fields);++i){
        h^=fields[i];h*=UINT32_C(16777619);
    }
    return h;
}

void css_astc_content_hash(const char *data,size_t length,uint64_t out[2])
{
    uint64_t h0=UINT64_C(14695981039346656037);
    uint64_t h1=UINT64_C(0x9e3779b97f4a7c15) ^ (uint64_t)length;
    for(size_t i=0;i<length;++i){
        unsigned char c=(unsigned char)data[i];
        h0^=c; h0*=UINT64_C(1099511628211);
        h1^=(uint64_t)c + (h1<<6) + (h1>>2);
    }
    out[0]=h0; out[1]=h1;
}

typedef struct {
    Aster *owner;
    unsigned char *data;
    size_t len,cap;
} ByteBuf;

static bool bb_reserve(ByteBuf *b,size_t extra)
{
    if(extra>SIZE_MAX-b->len)return false;
    size_t need=b->len+extra;
    if(need<=b->cap)return true;
    size_t cap=b->cap ? b->cap*2 : 4096;
    while(cap<need){if(cap>SIZE_MAX/2){cap=need;break;}cap*=2;}
    unsigned char *next=aster_reallocate(b->owner,b->data,cap);
    if(!next)return false;
    b->data=next;b->cap=cap;return true;
}

static bool bb_append(ByteBuf *b,const void *src,size_t n)
{
    if(!n)return true;
    if(!bb_reserve(b,n))return false;
    memcpy(b->data+b->len,src,n);
    b->len+=n;return true;
}

static bool bb_align8(ByteBuf *b)
{
    static const uint8_t zeros[8]={0};
    size_t rem=b->len & 7u;
    return rem ? bb_append(b,zeros,8u-rem) : true;
}

static bool serialize_sheet(ByteBuf *out,CssSheet *sheet)
{
    /* Skip sheets with @import rules so runtime import discovery always runs cleanly. */
    if(sheet->import_count)return false;
    CssInvalidationSet *inv=css_sheet_invalidation(sheet);
    uint32_t sel_count=0;
    for(size_t i=0;i<sheet->rule_count;++i)if(sheet->rules[i].selector)++sel_count;
    size_t pb_count=sheet->pseudo_blocks ? (sheet->rule_count+63)/64 : 0;

    AstcSheetHeader sh={0};
    sh.input_len=(uint32_t)sheet->syntax.input.length;
    sh.strings_len=(uint32_t)sheet->syntax.strings.length;
    sh.token_count=(uint32_t)sheet->syntax.count;
    sh.rule_count=(uint32_t)sheet->rule_count;
    sh.decl_count=(uint32_t)sheet->declaration_count;
    sh.selector_count=sel_count;
    sh.pseudo_block_count=(uint32_t)pb_count;
    sh.inv_capacity=inv ? (uint32_t)inv->capacity : 0;
    sh.inv_count=inv ? (uint32_t)inv->count : 0;
    sh.relational_attributes=sheet->relational_attributes;
    sh.observed_attributes=sheet->observed_attributes;
    sh.pseudo_mask=(uint32_t)sheet->pseudo_mask;
    sh.selection_states=sheet->selection_states;
    sh.flags_lo=(uint8_t)((sheet->has_parts?1u:0u)|(sheet->has_layers?2u:0u)|
                          (sheet->style_attribute_siblings?4u:0u)|(sheet->sibling_selectors?8u:0u)|
                          (sheet->has_conditions?16u:0u)|(sheet->has_containers?32u:0u)|
                          (sheet->syntax.unicode_ranges?64u:0u));
    sh.inv_flags=inv ? (uint8_t)((inv->has_class_attr_selector?1u:0u)|
                                 (inv->has_style_attr_selector?2u:0u)|
                                 (inv->has_has_selector?4u:0u)) : 0;
    if(!bb_append(out,&sh,sizeof(sh)))return false;

    if(sh.input_len && !bb_append(out,html_string(&sheet->syntax.input),sh.input_len))return false;
    if(!bb_align8(out))return false;
    if(sh.strings_len && !bb_append(out,html_string(&sheet->syntax.strings),sh.strings_len))return false;
    if(!bb_align8(out))return false;

    for(size_t i=0;i<sheet->syntax.count;++i){
        const CssToken *t=&sheet->syntax.tokens[i];
        AstcToken wt={.kind=t->kind,.flags=t->flags,.start=t->start,.end=t->end,.match=t->match,
            .text_off=t->text.offset,.text_len=t->text.length,
            .repr_off=t->representation.offset,.repr_len=t->representation.length};
        if(t->kind==CSS_UNICODE_RANGE){
            wt.payload=((uint64_t)t->range_end<<32)|(uint64_t)t->range_start;
        }else{
            memcpy(&wt.payload,&t->number,sizeof(wt.payload));
        }
        if(!bb_append(out,&wt,sizeof(wt)))return false;
    }

    uint32_t sel_idx=0;
    for(size_t i=0;i<sheet->rule_count;++i){
        const CssRule *r=&sheet->rules[i];
        AstcRule wr={.kind=(uint8_t)r->kind,
            .flags=(uint8_t)((r->local_effect_only?1u:0u)|(r->condition_matches?2u:0u)|(r->excluded_by_group?4u:0u)),
            .parent=r->parent,.first_decl=r->first_declaration,.decl_count=r->declaration_count,
            .prelude_begin=r->prelude.begin,.prelude_end=r->prelude.end,
            .selector_idx=r->selector ? sel_idx++ : UINT32_MAX};
        if(!bb_append(out,&wr,sizeof(wr)))return false;
    }

    for(size_t i=0;i<sheet->declaration_count;++i){
        const CssDeclaration *d=&sheet->declarations[i];
        AstcDecl wd={.name_off=d->name.offset,.name_len=d->name.length,
            .val_begin=d->value.begin,.val_end=d->value.end,.important=d->important?1u:0u};
        if(!bb_append(out,&wd,sizeof(wd)))return false;
    }

    for(size_t i=0;i<sheet->rule_count;++i){
        const AsterSelector *s=sheet->rules[i].selector;
        if(!s)continue;
        AstcSelectorHeader wsh={
            .strings_len=(uint32_t)s->strings.length,.test_count=(uint32_t)s->test_count,
            .compound_count=(uint32_t)s->compound_count,.branch_count=(uint32_t)s->branch_count,
            .list_count=(uint32_t)s->list_count,.root=s->root,.pseudo_mask=(uint32_t)s->pseudo_mask,
            .relational_attributes=s->relational_attributes,.observed_attributes=s->observed_attributes,
            .subject_states=s->subject_states,.related_states=s->related_states,
            .flags=(uint8_t)((s->interaction_sensitive?1u:0u)|(s->style_attribute_siblings?2u:0u)|
                             (s->sibling_dependency?4u:0u)|(s->needs_ancestor_class?8u:0u)|(s->has_parts?16u:0u))
        };
        if(!bb_append(out,&wsh,sizeof(wsh)))return false;
        if(wsh.strings_len && !bb_append(out,html_string(&s->strings),wsh.strings_len))return false;
        if(!bb_align8(out))return false;
        for(size_t k=0;k<s->test_count;++k){
            const SelTest *t=&s->tests[k];
            AstcSelTest wt={.kind=(uint32_t)t->kind,.next=t->next,.sublist=t->sublist,
                .name_off=t->name.offset,.name_len=t->name.length,.val_off=t->value.offset,.val_len=t->value.length,
                .a=t->a,.b=t->b,.op=t->op,.fold=t->fold,.ns=t->ns};
            if(!bb_append(out,&wt,sizeof(wt)))return false;
        }
        for(size_t k=0;k<s->compound_count;++k){
            const SelCompound *c=&s->compounds[k];
            AstcSelCompound wc={.first=c->first,.previous=c->previous,.depth=c->depth,
                .relation=c->relation,.specificity=c->specificity};
            if(!bb_append(out,&wc,sizeof(wc)))return false;
        }
        for(size_t k=0;k<s->branch_count;++k){
            const SelBranch *br=&s->branches[k];
            AstcSelBranch wb={.last=br->last,.next=br->next,.depth=br->depth,.axis=br->axis,
                .targets_part=br->targets_part?1u:0u,.following=br->following?1u:0u,.subtree=br->subtree?1u:0u,
                .ancestor_class=br->ancestor_class,.specificity=br->specificity,.required_features=br->required_features};
            if(!bb_append(out,&wb,sizeof(wb)))return false;
        }
        for(size_t k=0;k<s->list_count;++k){
            const SelList *l=&s->lists[k];
            AstcSelList wl={.first=l->first,.depth=l->depth,.specificity=l->specificity};
            if(!bb_append(out,&wl,sizeof(wl)))return false;
        }
    }

    if(pb_count && !bb_append(out,sheet->pseudo_blocks,pb_count*sizeof(CssPseudoRuleBlock)))return false;

    if(inv){
        for(unsigned k=0;k<CSS_INV_STATE_SLOTS;++k){
            AstcInvEntry we={.key=inv->states[k].key,.desc_features=inv->states[k].desc_features,.flags=inv->states[k].flags};
            if(!bb_append(out,&we,sizeof(we)))return false;
        }
        for(size_t k=0;k<inv->capacity;++k){
            AstcInvEntry we={.key=inv->entries[k].key,.desc_features=inv->entries[k].desc_features,.flags=inv->entries[k].flags};
            if(!bb_append(out,&we,sizeof(we)))return false;
        }
    }
    return bb_align8(out);
}

static void rebuild_rule_hints(CssSheet *sheet)
{
    for(size_t i=0;i<sheet->rule_count;++i){
        CssRule *rule=&sheet->rules[i];
        rule->has_bg_color=0;
        rule->has_box_shadow=0;
        rule->has_inset_shadow=0;
        rule->has_outset_shadow=0;
        if(!rule->selector || !rule->selector->subject_states)continue;
        for(uint32_t j=0;j<rule->declaration_count;++j){
            uint32_t di=rule->first_declaration+j;
            if(di>=sheet->declaration_count)break;
            CssSpan name=sheet->declarations[di].name;
            if(css_equal(&sheet->syntax,name,"background-color",true) ||
               css_equal(&sheet->syntax,name,"background",true))rule->has_bg_color=1;
            if(css_equal(&sheet->syntax,name,"box-shadow",true))
                css_sheet_classify_box_shadow(&sheet->syntax,sheet->declarations[di].value,rule);
        }
    }
}
AsterStatus css_astc_bundle_serialize(Aster *owner,const char *const *sources,const size_t *lengths,
                                      CssSheet *const *sheets,size_t count,
                                      unsigned char **out_bytes,size_t *out_size)
{
    if(out_bytes)*out_bytes=NULL;
    if(out_size)*out_size=0;
    if(!owner || !out_bytes || !out_size)return ASTER_INVALID;
    ByteBuf buf={.owner=owner};
    AstcBundleHeader hdr={{ASTC_MAGIC_0,ASTC_MAGIC_1,ASTC_MAGIC_2,ASTC_MAGIC_3},
        ASTC_VERSION,1u,css_astc_schema_hash(),0,0};
    if(!bb_append(&buf,&hdr,sizeof(hdr)))goto nomem;
    size_t table_off=buf.len;
    AstcBundleEntry *entries=count ? aster_allocate(owner,count*sizeof(*entries)) : NULL;
    if(count && !entries)goto nomem;
    if(count)memset(entries,0,count*sizeof(*entries));
    if(count && !bb_append(&buf,entries,count*sizeof(*entries))){aster_free(owner,entries);goto nomem;}
    if(!bb_align8(&buf)){aster_free(owner,entries);goto nomem;}
    size_t valid=0;
    for(size_t i=0;i<count;++i){
        size_t start=buf.len;
        if(!serialize_sheet(&buf,sheets[i])){
            buf.len=start;continue;
        }
        uint64_t h[2];css_astc_content_hash(sources[i],lengths[i],h);
        entries[valid++]=(AstcBundleEntry){.source_len=(uint64_t)lengths[i],.hash0=h[0],.hash1=h[1],
            .offset=(uint32_t)start,.size=(uint32_t)(buf.len-start)};
    }
    hdr.entry_count=(uint32_t)valid;
    memcpy(buf.data,&hdr,sizeof(hdr));
    if(valid)memcpy(buf.data+table_off,entries,valid*sizeof(*entries));
    aster_free(owner,entries);
    *out_bytes=buf.data;*out_size=buf.len;
    return ASTER_OK;
nomem:
    aster_free(owner,buf.data);
    return ASTER_NOMEM;
}

typedef struct {
    const unsigned char *data;
    size_t size,pos;
} ByteReader;

static bool br_read(ByteReader *r,void *dst,size_t n)
{
    if(n>r->size-r->pos)return false;
    if(n)memcpy(dst,r->data+r->pos,n);
    r->pos+=n;return true;
}

static bool br_align8(ByteReader *r)
{
    size_t rem=r->pos & 7u;
    if(!rem)return true;
    size_t skip=8u-rem;
    if(skip>r->size-r->pos)return false;
    r->pos+=skip;return true;
}

static AsterStatus deserialize_sheet(Aster *owner,const unsigned char *payload,size_t size,CssSheet **out)
{
    *out=NULL;
    ByteReader r={payload,size,0};
    AstcSheetHeader sh;
    if(!br_read(&r,&sh,sizeof(sh)))return ASTER_INVALID;
    if(sh.token_count==0 || sh.rule_count>1000000 || sh.decl_count>4000000 || sh.selector_count>sh.rule_count)
        return ASTER_INVALID;
    CssSheet *sheet=aster_allocate(owner,sizeof(*sheet));
    if(!sheet)return ASTER_NOMEM;
    *sheet=(CssSheet){.owner=owner,.references=1};
    sheet->syntax.owner=owner;
    sheet->syntax.base=&sheet->base;
    sheet->syntax.unicode_ranges=(sh.flags_lo&64u)!=0;
    sheet->relational_attributes=sh.relational_attributes;
    sheet->observed_attributes=sh.observed_attributes;
    sheet->pseudo_mask=sh.pseudo_mask;
    sheet->selection_states=sh.selection_states;
    sheet->has_parts=(sh.flags_lo&1u)!=0;
    sheet->has_layers=(sh.flags_lo&2u)!=0;
    sheet->style_attribute_siblings=(sh.flags_lo&4u)!=0;
    sheet->sibling_selectors=(sh.flags_lo&8u)!=0;
    sheet->has_conditions=(sh.flags_lo&16u)!=0;
    sheet->has_containers=(sh.flags_lo&32u)!=0;

    if(sh.input_len){
        if(sh.input_len>r.size-r.pos)goto fail_invalid;
        if(!html_buffer_append(owner,&sheet->syntax.input,(const char *)(r.data+r.pos),sh.input_len))goto fail_nomem;
        r.pos+=sh.input_len;
    }
    if(!br_align8(&r))goto fail_invalid;
    if(sh.strings_len){
        if(sh.strings_len>r.size-r.pos)goto fail_invalid;
        if(!html_buffer_append(owner,&sheet->syntax.strings,(const char *)(r.data+r.pos),sh.strings_len))goto fail_nomem;
        r.pos+=sh.strings_len;
    }
    if(!br_align8(&r))goto fail_invalid;

    sheet->syntax.tokens=aster_allocate(owner,(size_t)sh.token_count*sizeof(CssToken));
    if(!sheet->syntax.tokens)goto fail_nomem;
    sheet->syntax.count=sheet->syntax.capacity=sh.token_count;
    for(uint32_t i=0;i<sh.token_count;++i){
        AstcToken wt;
        if(!br_read(&r,&wt,sizeof(wt)))goto fail_invalid;
        CssToken *t=&sheet->syntax.tokens[i];
        *t=(CssToken){.kind=wt.kind,.flags=wt.flags,.start=wt.start,.end=wt.end,.match=wt.match,
            .text={wt.text_off,wt.text_len},.representation={wt.repr_off,wt.repr_len}};
        if(t->kind==CSS_UNICODE_RANGE){
            t->range_start=(uint32_t)(wt.payload & 0xffffffffu);
            t->range_end=(uint32_t)(wt.payload >> 32);
        }else{
            memcpy(&t->number,&wt.payload,sizeof(t->number));
        }
    }

    uint32_t *sel_indices=NULL;
    if(sh.rule_count){
        sheet->rules=aster_allocate(owner,(size_t)sh.rule_count*sizeof(CssRule));
        sel_indices=aster_allocate(owner,(size_t)sh.rule_count*sizeof(uint32_t));
        if(!sheet->rules || !sel_indices){aster_free(owner,sel_indices);goto fail_nomem;}
        memset(sheet->rules,0,(size_t)sh.rule_count*sizeof(CssRule));
        sheet->rule_count=sheet->rule_capacity=sh.rule_count;
        for(uint32_t i=0;i<sh.rule_count;++i){
            AstcRule wr;
            if(!br_read(&r,&wr,sizeof(wr))){aster_free(owner,sel_indices);goto fail_invalid;}
            sheet->rules[i]=(CssRule){.kind=wr.kind,.condition_matches=(wr.flags&2u)!=0,
                .excluded_by_group=(wr.flags&4u)!=0,.local_effect_only=(wr.flags&1u)!=0,
                .parent=wr.parent,.first_declaration=wr.first_decl,.declaration_count=wr.decl_count,
                .selector=NULL,.prelude={wr.prelude_begin,wr.prelude_end}};
            sel_indices[i]=wr.selector_idx;
        }
    }

    if(sh.decl_count){
        sheet->declarations=aster_allocate(owner,(size_t)sh.decl_count*sizeof(CssDeclaration));
        if(!sheet->declarations){aster_free(owner,sel_indices);goto fail_nomem;}
        sheet->declaration_count=sheet->declaration_capacity=sh.decl_count;
        for(uint32_t i=0;i<sh.decl_count;++i){
            AstcDecl wd;
            if(!br_read(&r,&wd,sizeof(wd))){aster_free(owner,sel_indices);goto fail_invalid;}
            sheet->declarations[i]=(CssDeclaration){.name={wd.name_off,wd.name_len},
                .value={wd.val_begin,wd.val_end},.important=wd.important!=0};
        }
    }

    for(uint32_t i=0;i<sh.rule_count;++i){
        if(sel_indices[i]==UINT32_MAX)continue;
        AstcSelectorHeader wsh;
        if(!br_read(&r,&wsh,sizeof(wsh))){aster_free(owner,sel_indices);goto fail_invalid;}
        AsterSelector *s=aster_allocate(owner,sizeof(*s));
        if(!s){aster_free(owner,sel_indices);goto fail_nomem;}
        *s=(AsterSelector){.owner=owner,.root=wsh.root,.pseudo_mask=wsh.pseudo_mask,
            .interaction_sensitive=(wsh.flags&1u)!=0,.style_attribute_siblings=(wsh.flags&2u)!=0,
            .sibling_dependency=(wsh.flags&4u)!=0,.needs_ancestor_class=(wsh.flags&8u)!=0,
            .has_parts=(wsh.flags&16u)!=0,.relational_attributes=wsh.relational_attributes,
            .observed_attributes=wsh.observed_attributes,.subject_states=wsh.subject_states,
            .related_states=wsh.related_states};
        sheet->rules[i].selector=s;
        if(wsh.strings_len){
            if(wsh.strings_len>r.size-r.pos){aster_free(owner,sel_indices);goto fail_invalid;}
            if(!html_buffer_append(owner,&s->strings,(const char *)(r.data+r.pos),wsh.strings_len)){aster_free(owner,sel_indices);goto fail_nomem;}
            r.pos+=wsh.strings_len;
        }
        if(!br_align8(&r)){aster_free(owner,sel_indices);goto fail_invalid;}
        if(wsh.test_count){
            s->tests=aster_allocate(owner,(size_t)wsh.test_count*sizeof(SelTest));
            if(!s->tests){aster_free(owner,sel_indices);goto fail_nomem;}
            s->test_count=s->test_capacity=wsh.test_count;
            for(uint32_t k=0;k<wsh.test_count;++k){
                AstcSelTest wt;
                if(!br_read(&r,&wt,sizeof(wt))){aster_free(owner,sel_indices);goto fail_invalid;}
                s->tests[k]=(SelTest){.kind=(SelKind)wt.kind,.next=wt.next,.sublist=wt.sublist,
                    .name={wt.name_off,wt.name_len},.value={wt.val_off,wt.val_len},
                    .a=wt.a,.b=wt.b,.op=wt.op,.fold=wt.fold,.ns=wt.ns};
            }
        }
        if(wsh.compound_count){
            s->compounds=aster_allocate(owner,(size_t)wsh.compound_count*sizeof(SelCompound));
            if(!s->compounds){aster_free(owner,sel_indices);goto fail_nomem;}
            s->compound_count=s->compound_capacity=wsh.compound_count;
            for(uint32_t k=0;k<wsh.compound_count;++k){
                AstcSelCompound wc;
                if(!br_read(&r,&wc,sizeof(wc))){aster_free(owner,sel_indices);goto fail_invalid;}
                s->compounds[k]=(SelCompound){.first=wc.first,.previous=wc.previous,.depth=wc.depth,
                    .relation=wc.relation,.specificity=wc.specificity};
            }
        }
        if(wsh.branch_count){
            s->branches=aster_allocate(owner,(size_t)wsh.branch_count*sizeof(SelBranch));
            if(!s->branches){aster_free(owner,sel_indices);goto fail_nomem;}
            s->branch_count=s->branch_capacity=wsh.branch_count;
            for(uint32_t k=0;k<wsh.branch_count;++k){
                AstcSelBranch wb;
                if(!br_read(&r,&wb,sizeof(wb))){aster_free(owner,sel_indices);goto fail_invalid;}
                s->branches[k]=(SelBranch){.last=wb.last,.next=wb.next,.depth=wb.depth,.axis=wb.axis,
                    .targets_part=wb.targets_part!=0,.following=wb.following!=0,.subtree=wb.subtree!=0,
                    .ancestor_class=wb.ancestor_class,.specificity=wb.specificity,.required_features=wb.required_features};
            }
        }
        if(wsh.list_count){
            s->lists=aster_allocate(owner,(size_t)wsh.list_count*sizeof(SelList));
            if(!s->lists){aster_free(owner,sel_indices);goto fail_nomem;}
            s->list_count=s->list_capacity=wsh.list_count;
            for(uint32_t k=0;k<wsh.list_count;++k){
                AstcSelList wl;
                if(!br_read(&r,&wl,sizeof(wl))){aster_free(owner,sel_indices);goto fail_invalid;}
                s->lists[k]=(SelList){.first=wl.first,.depth=wl.depth,.specificity=wl.specificity};
            }
        }
        css_selector_compute_static_flags(s);
    }
    aster_free(owner,sel_indices);
    rebuild_rule_hints(sheet);

    if(sh.pseudo_block_count){
        sheet->pseudo_blocks=aster_allocate(owner,(size_t)sh.pseudo_block_count*sizeof(CssPseudoRuleBlock));
        if(!sheet->pseudo_blocks)goto fail_nomem;
        if(!br_read(&r,sheet->pseudo_blocks,(size_t)sh.pseudo_block_count*sizeof(CssPseudoRuleBlock)))goto fail_invalid;
    }

    if(sh.inv_capacity || sh.inv_flags){
        CssInvalidationSet *inv=aster_allocate(owner,sizeof(*inv));
        if(!inv)goto fail_nomem;
        memset(inv,0,sizeof(*inv));
        inv->capacity=sh.inv_capacity;
        inv->count=sh.inv_count;
        inv->has_class_attr_selector=(sh.inv_flags&1u)!=0;
        inv->has_style_attr_selector=(sh.inv_flags&2u)!=0;
        inv->has_has_selector=(sh.inv_flags&4u)!=0;
        inv->has_entries_overflow=inv->has_has_selector;
        inv->has_rel_style_attr=inv->has_style_attr_selector && inv->has_has_selector;
        inv->has_rel_empty=inv->has_has_selector;
        sheet->invalidation=inv;
        for(unsigned k=0;k<CSS_INV_STATE_SLOTS;++k){
            AstcInvEntry we;
            if(!br_read(&r,&we,sizeof(we)))goto fail_invalid;
            inv->states[k]=(CssInvEntry){.key=we.key,.desc_features=we.desc_features,.flags=we.flags};
        }
        if(sh.inv_capacity){
            inv->entries=aster_allocate(owner,(size_t)sh.inv_capacity*sizeof(CssInvEntry));
            if(!inv->entries)goto fail_nomem;
            for(uint32_t k=0;k<sh.inv_capacity;++k){
                AstcInvEntry we;
                if(!br_read(&r,&we,sizeof(we)))goto fail_invalid;
                inv->entries[k]=(CssInvEntry){.key=we.key,.desc_features=we.desc_features,.flags=we.flags};
            }
        }
    }
    *out=sheet;
    return ASTER_OK;
fail_nomem:
    css_sheet_destroy(sheet);return ASTER_NOMEM;
fail_invalid:
    css_sheet_destroy(sheet);return ASTER_INVALID;
}

static bool bb_uvar(ByteBuf *b,uint32_t v)
{
    uint8_t tmp[5];size_t n=0;
    do{uint8_t byte=(uint8_t)(v & 0x7fu);v>>=7;if(v)byte|=0x80u;tmp[n++]=byte;}while(v);
    return bb_append(b,tmp,n);
}

static bool br_uvar(ByteReader *r,uint32_t *out)
{
    uint32_t v=0;unsigned shift=0;
    for(unsigned i=0;i<5;++i){
        if(r->pos>=r->size)return false;
        uint8_t byte=r->data[r->pos++];
        v|=(uint32_t)(byte & 0x7fu)<<shift;
        if(!(byte & 0x80u)){*out=v;return true;}
        shift+=7;
    }
    return false;
}

static bool bb_uvar64(ByteBuf *b,uint64_t v)
{
    uint8_t tmp[10];size_t n=0;
    do{uint8_t byte=(uint8_t)(v & 0x7fu);v>>=7;if(v)byte|=0x80u;tmp[n++]=byte;}while(v);
    return bb_append(b,tmp,n);
}

static bool br_uvar64(ByteReader *r,uint64_t *out)
{
    uint64_t v=0;unsigned shift=0;
    for(unsigned i=0;i<10;++i){
        if(r->pos>=r->size)return false;
        uint8_t byte=r->data[r->pos++];
        v|=(uint64_t)(byte & 0x7fu)<<shift;
        if(!(byte & 0x80u)){*out=v;return true;}
        shift+=7;
    }
    return false;
}

static bool bb_svar(ByteBuf *b,int32_t v)
{
    uint32_t zz=((uint32_t)v << 1) ^ (uint32_t)(v >> 31);
    return bb_uvar(b,zz);
}

static bool br_svar(ByteReader *r,int32_t *out)
{
    uint32_t zz=0;
    if(!br_uvar(r,&zz))return false;
    *out=(int32_t)((zz >> 1) ^ (0u - (zz & 1u)));
    return true;
}

typedef struct {
    ByteBuf buf;
    uint32_t *ht_off;
    uint32_t *ht_len;
    uint32_t ht_cap;
} StrPool;

static bool sp_init(StrPool *sp,Aster *owner,uint32_t cap)
{
    memset(sp,0,sizeof(*sp));
    sp->buf.owner=owner;
    sp->ht_cap=cap;
    sp->ht_off=aster_allocate(owner,(size_t)cap*sizeof(uint32_t));
    sp->ht_len=aster_allocate(owner,(size_t)cap*sizeof(uint32_t));
    if(!sp->ht_off || !sp->ht_len){
        aster_free(owner,sp->ht_off);aster_free(owner,sp->ht_len);
        sp->ht_off=sp->ht_len=NULL;return false;
    }
    memset(sp->ht_len,0,(size_t)cap*sizeof(uint32_t));
    return true;
}

static void sp_free(StrPool *sp)
{
    Aster *o=sp->buf.owner;
    aster_free(o,sp->buf.data);
    aster_free(o,sp->ht_off);
    aster_free(o,sp->ht_len);
    memset(sp,0,sizeof(*sp));
}

static bool sp_intern(StrPool *sp,const char *s,uint32_t len,uint32_t *out_off)
{
    if(!len){*out_off=0;return true;}
    uint32_t h=2166136261u;
    for(uint32_t i=0;i<len;++i){h^=(unsigned char)s[i];h*=16777619u;}
    uint32_t mask=sp->ht_cap-1u;
    for(uint32_t step=0;step<sp->ht_cap;++step){
        uint32_t slot=(h+step)&mask;
        if(sp->ht_len[slot]==0){
            uint32_t off=(uint32_t)sp->buf.len;
            if(!bb_append(&sp->buf,s,len))return false;
            sp->ht_off[slot]=off;
            sp->ht_len[slot]=len;
            *out_off=off;
            return true;
        }
        if(sp->ht_len[slot]==len && memcmp(sp->buf.data+sp->ht_off[slot],s,len)==0){
            *out_off=sp->ht_off[slot];
            return true;
        }
    }
    uint32_t off=(uint32_t)sp->buf.len;
    if(!bb_append(&sp->buf,s,len))return false;
    *out_off=off;
    return true;
}

/* Compact static payload encoding:
 * tag = (kind & 0x0f) | (sub << 4) | (has_mod ? 0x80 : 0)
 * - Number/Percent: sub=0 exact int32 (svar), sub=1 exact float32, sub=2 float64
 * - Color:          sub=0 exact RGBA8 (4B),   sub=1 4x float32 (16B) */
static bool bb_static_payload(ByteBuf *b,uint8_t kind,uint16_t kw,uint16_t mod,const void *data_ptr)
{
    uint8_t sub=0;
    bool has_mod=(mod!=0);
    double dv=0.0;
    float cf[4]={0};
    uint8_t rgba[4]={0};
    if(kind==CSS_STATIC_NUMBER || kind==CSS_STATIC_PERCENT){
        memcpy(&dv,data_ptr,sizeof(dv));
        if(dv>=-2097152.0 && dv<=2097151.0 && (double)(int32_t)dv==dv && !(dv==0.0 && (1.0/dv)<0.0)){
            sub=0;
        }else if((double)(float)dv==dv){
            sub=1;
        }else{
            sub=2;
        }
    }else if(kind==CSS_STATIC_COLOR){
        memcpy(cf,data_ptr,sizeof(cf));
        bool exact8=true;
        for(int i=0;i<4;++i){
            if(cf[i]<0.0f || cf[i]>1.0f){exact8=false;break;}
            int q=(int)(cf[i]*255.0f+0.5f);
            if(q<0)q=0;if(q>255)q=255;
            float back=(float)q/255.0f;
            float diff=cf[i]-back;
            if(diff<0.0f)diff=-diff;
            if(diff>1e-6f){exact8=false;break;}
            rgba[i]=(uint8_t)q;
        }
        sub=exact8 ? 0 : 1;
    }
    uint8_t tag=(uint8_t)((kind & 0x0fu) | ((sub & 0x07u)<<4) | (has_mod ? 0x80u : 0u));
    if(!bb_append(b,&tag,1))return false;
    if(kind==CSS_STATIC_KEYWORD || kind==CSS_STATIC_NUMBER){
        if(!bb_uvar(b,kw))return false;
        if(has_mod && !bb_uvar(b,mod))return false;
    }
    if(kind==CSS_STATIC_NUMBER || kind==CSS_STATIC_PERCENT){
        if(sub==0){if(!bb_svar(b,(int32_t)dv))return false;}
        else if(sub==1){float fv=(float)dv;if(!bb_append(b,&fv,sizeof(fv)))return false;}
        else{if(!bb_append(b,&dv,sizeof(dv)))return false;}
    }else if(kind==CSS_STATIC_COLOR){
        if(sub==0){if(!bb_append(b,rgba,4))return false;}
        else{if(!bb_append(b,cf,sizeof(cf)))return false;}
    }
    return true;
}

static bool br_static_payload(ByteReader *r,uint8_t *kind,uint16_t *kw,uint16_t *mod,void *data_ptr)
{
    uint8_t tag=0;
    if(!br_read(r,&tag,1))return false;
    *kind=(uint8_t)(tag & 0x0fu);
    uint8_t sub=(uint8_t)((tag >> 4) & 0x07u);
    bool has_mod=(tag & 0x80u)!=0;
    *kw=0;*mod=0;
    if(*kind==CSS_STATIC_KEYWORD || *kind==CSS_STATIC_NUMBER){
        uint32_t k=0,m=0;
        if(!br_uvar(r,&k))return false;
        if(has_mod && !br_uvar(r,&m))return false;
        *kw=(uint16_t)k;*mod=(uint16_t)m;
    }
    if(*kind==CSS_STATIC_NUMBER || *kind==CSS_STATIC_PERCENT){
        double dv=0.0;
        if(sub==0){int32_t iv=0;if(!br_svar(r,&iv))return false;dv=(double)iv;}
        else if(sub==1){float fv=0.0f;if(!br_read(r,&fv,sizeof(fv)))return false;dv=(double)fv;}
        else{if(!br_read(r,&dv,sizeof(dv)))return false;}
        memcpy(data_ptr,&dv,sizeof(dv));
    }else if(*kind==CSS_STATIC_COLOR){
        float cf[4]={0};
        if(sub==0){
            uint8_t rgba[4]={0};
            if(!br_read(r,rgba,4))return false;
            for(int i=0;i<4;++i)cf[i]=(float)rgba[i]/255.0f;
        }else{
            if(!br_read(r,cf,sizeof(cf)))return false;
        }
        memcpy(data_ptr,cf,sizeof(cf));
    }
    return true;
}

static bool serialize_pbt_sheet(ByteBuf *out,CssSheet *sheet,uint32_t *out_static,uint32_t *out_dynamic)
{
    if(sheet->import_count || sheet->syntax.count==0)return false;
    Aster *owner=sheet->owner;
    /* Pre-prepare all normal style rules so prepared_count, expanded[], and direct_static[] are populated. */
    CssCascade *cas=NULL;
    if(css_cascade_create(owner,&cas)==ASTER_OK){
        css_cascade_require_supported(cas);
        for(size_t i=0;i<sheet->rule_count;++i){
            if(sheet->rules[i].kind==CSS_STYLE_RULE && sheet->rules[i].declaration_count){
                (void)css_cascade_apply_rule(cas,CSS_ORIGIN_AUTHOR,sheet,&sheet->rules[i],0);
                css_cascade_reset(cas);
            }
        }
        css_cascade_destroy(cas);
    }
    CssInvalidationSet *inv=css_sheet_invalidation(sheet);
    uint32_t sel_count=0;
    for(size_t i=0;i<sheet->rule_count;++i)if(sheet->rules[i].selector)++sel_count;
    size_t pb_count=sheet->pseudo_blocks ? (sheet->rule_count+63)/64 : 0;

    /* Step 1: Identify which tokens & declarations are dynamic vs fully static. */
    size_t orig_tok_cnt=sheet->syntax.count;
    uint8_t *keep_tok=aster_allocate(owner,orig_tok_cnt);
    uint32_t *tok_remap=aster_allocate(owner,(orig_tok_cnt+1)*sizeof(uint32_t));
    uint8_t *decl_static=sheet->declaration_count ? aster_allocate(owner,sheet->declaration_count) : NULL;
    uint8_t *decl_pcnt=sheet->declaration_count ? aster_allocate(owner,sheet->declaration_count) : NULL;
    uint16_t *decl_poff=sheet->declaration_count ? aster_allocate(owner,sheet->declaration_count*sizeof(uint16_t)) : NULL;
    if(!keep_tok || !tok_remap || (sheet->declaration_count && (!decl_static || !decl_pcnt || !decl_poff))){
        aster_free(owner,keep_tok);aster_free(owner,tok_remap);
        aster_free(owner,decl_static);aster_free(owner,decl_pcnt);aster_free(owner,decl_poff);
        return false;
    }
    memset(keep_tok,0,orig_tok_cnt);
    if(sheet->declaration_count)memset(decl_static,0,sheet->declaration_count);

    const CssStaticValue *dsv=(const CssStaticValue *)sheet->direct_static;
    uint32_t static_cnt=0,dyn_cnt=0,ds_nonzero=0;
    for(size_t i=0;i<sheet->declaration_count;++i){
        const CssDeclaration *d=&sheet->declarations[i];
        uint8_t pcnt=d->prepared_count;
        uint16_t poff=d->property_or_offset;
        if(pcnt>0 && pcnt<253){
            for(unsigned k=0;k<pcnt;++k){
                const CssAssignment *a=&sheet->expanded[poff+k];
                if(a->literal && a->literal!=css_property_initial(a->property) &&
                   !(a->static_kind>=CSS_STATIC_INITIAL && a->static_kind<=CSS_STATIC_CURRENT_COLOR)){
                    pcnt=0;poff=0;break;
                }
            }
        }
        decl_pcnt[i]=pcnt;
        decl_poff[i]=poff;
        if(pcnt==255){
            decl_static[i]=1;
        }else if(pcnt==254){
            if(poff!=CSS_CUSTOM_PROPERTY && dsv &&
               dsv[i].kind>=CSS_STATIC_INITIAL && dsv[i].kind<=CSS_STATIC_CURRENT_COLOR){
                decl_static[i]=1;++static_cnt;++ds_nonzero;
            }else{
                ++dyn_cnt;
            }
        }else if(pcnt>0 && pcnt<253){
            bool all_s=true;
            for(unsigned k=0;k<pcnt;++k){
                const CssAssignment *a=&sheet->expanded[poff+k];
                bool is_lit_init=(a->literal && a->literal==css_property_initial(a->property));
                if(!a->pending && a->property!=CSS_CUSTOM_PROPERTY &&
                   (is_lit_init || (a->static_kind>=CSS_STATIC_INITIAL && a->static_kind<=CSS_STATIC_CURRENT_COLOR))){
                    ++static_cnt;
                }else{
                    ++dyn_cnt;all_s=false;
                }
            }
            if(all_s)decl_static[i]=1;
        }else{
            ++dyn_cnt;
        }
    }
    if(out_static)*out_static=static_cnt;
    if(out_dynamic)*out_dynamic=dyn_cnt;

    /* Mark tokens needed by at-rule preludes, non-style rules (e.g. @keyframes/@font-face), and dynamic decls. */
    for(size_t r=0;r<sheet->rule_count;++r){
        const CssRule *ru=&sheet->rules[r];
        bool is_normal_style=(ru->kind==CSS_STYLE_RULE &&
                              (ru->parent==UINT32_MAX || sheet->rules[ru->parent].kind!=CSS_KEYFRAMES_RULE));
        if(!is_normal_style){
            for(uint32_t t=ru->prelude.begin;t<ru->prelude.end && t<orig_tok_cnt;++t)keep_tok[t]=1;
        }
        for(uint32_t k=0;k<ru->declaration_count;++k){
            uint32_t di=ru->first_declaration+k;
            if(di>=sheet->declaration_count)break;
            if(!is_normal_style)decl_static[di]=0;
            if(!decl_static[di]){
                const CssDeclaration *d=&sheet->declarations[di];
                for(uint32_t t=d->value.begin;t<d->value.end && t<orig_tok_cnt;++t)keep_tok[t]=1;
                if(decl_pcnt[di]>0 && decl_pcnt[di]<253){
                    for(unsigned m=0;m<decl_pcnt[di];++m){
                        const CssAssignment *a=&sheet->expanded[decl_poff[di]+m];
                        bool is_lit_init=(a->literal && a->literal==css_property_initial(a->property));
                        if(a->pending || (!is_lit_init && (a->static_kind<CSS_STATIC_INITIAL || a->static_kind>CSS_STATIC_CURRENT_COLOR))){
                            for(uint32_t t=a->value.begin;t<a->value.end && t<orig_tok_cnt;++t)keep_tok[t]=1;
                            for(uint32_t t=a->second.begin;t<a->second.end && t<orig_tok_cnt;++t)keep_tok[t]=1;
                        }
                    }
                }
            }
        }
    }
    /* Preserve matched delimiter pairs and final EOF token. */
    for(size_t t=0;t<orig_tok_cnt;++t){
        if(keep_tok[t]){
            uint32_t m=sheet->syntax.tokens[t].match;
            if(m && m<orig_tok_cnt)keep_tok[m]=1;
        }
    }
    keep_tok[orig_tok_cnt-1]=1;

    uint32_t kept_tok_cnt=0;
    for(size_t t=0;t<orig_tok_cnt;++t){
        tok_remap[t]=kept_tok_cnt;
        if(keep_tok[t])++kept_tok_cnt;
    }
    tok_remap[orig_tok_cnt]=kept_tok_cnt;

    /* Step 2: Build deduplicated compact string pool for ONLY kept tokens and dynamic decl names. */
    StrPool sp;
    if(!sp_init(&sp,owner,4096)){
        aster_free(owner,keep_tok);aster_free(owner,tok_remap);
        aster_free(owner,decl_static);aster_free(owner,decl_pcnt);aster_free(owner,decl_poff);
        return false;
    }
    const char *orig_str=html_string(&sheet->syntax.strings);
    uint32_t *decl_noff=sheet->declaration_count ? aster_allocate(owner,sheet->declaration_count*sizeof(uint32_t)) : NULL;
    uint32_t *tok_toff=aster_allocate(owner,(size_t)kept_tok_cnt*sizeof(uint32_t));
    uint32_t *tok_roff=aster_allocate(owner,(size_t)kept_tok_cnt*sizeof(uint32_t));
    if((sheet->declaration_count && !decl_noff) || !tok_toff || !tok_roff){
        sp_free(&sp);aster_free(owner,decl_noff);aster_free(owner,tok_toff);aster_free(owner,tok_roff);
        aster_free(owner,keep_tok);aster_free(owner,tok_remap);
        aster_free(owner,decl_static);aster_free(owner,decl_pcnt);aster_free(owner,decl_poff);
        return false;
    }
    for(size_t i=0;i<sheet->declaration_count;++i){
        decl_noff[i]=0;
        if(!decl_static[i] && sheet->declarations[i].name.length){
            if(!sp_intern(&sp,orig_str+sheet->declarations[i].name.offset,
                          sheet->declarations[i].name.length,&decl_noff[i]))goto fail_pbt;
        }
    }
    uint32_t kt=0;
    for(size_t t=0;t<orig_tok_cnt;++t){
        if(!keep_tok[t])continue;
        const CssToken *tok=&sheet->syntax.tokens[t];
        tok_toff[kt]=0;tok_roff[kt]=0;
        if(tok->text.length && !sp_intern(&sp,orig_str+tok->text.offset,tok->text.length,&tok_toff[kt]))goto fail_pbt;
        if(tok->representation.length && !sp_intern(&sp,orig_str+tok->representation.offset,tok->representation.length,&tok_roff[kt]))goto fail_pbt;
        ++kt;
    }

    /* Recompute exact ds_nonzero after non-style rules cleared decl_static. */
    ds_nonzero=0;
    if(dsv){
        for(size_t i=0;i<sheet->declaration_count;++i){
            if(decl_pcnt[i]==254 && decl_static[i])++ds_nonzero;
        }
    }

    /* Step 3: Emit compact varint header (0 bytes of syntax.input stored!). */
    uint8_t flags_lo=(uint8_t)((sheet->has_parts?1u:0u)|(sheet->has_layers?2u:0u)|
                               (sheet->style_attribute_siblings?4u:0u)|(sheet->sibling_selectors?8u:0u)|
                               (sheet->has_conditions?16u:0u)|(sheet->has_containers?32u:0u)|
                               (sheet->syntax.unicode_ranges?64u:0u));
    uint8_t inv_flags=inv ? (uint8_t)((inv->has_class_attr_selector?1u:0u)|
                                      (inv->has_style_attr_selector?2u:0u)|
                                      (inv->has_has_selector?4u:0u)) : 0;
    if(!bb_uvar(out,(uint32_t)sp.buf.len) || !bb_uvar(out,kept_tok_cnt) ||
       !bb_uvar(out,(uint32_t)sheet->rule_count) || !bb_uvar(out,(uint32_t)sheet->declaration_count) ||
       !bb_uvar(out,sel_count) || !bb_uvar(out,(uint32_t)pb_count) ||
       !bb_uvar(out,inv?(uint32_t)inv->capacity:0u) || !bb_uvar(out,inv?(uint32_t)inv->count:0u) ||
       !bb_uvar(out,sheet->expanded_count) || !bb_uvar(out,ds_nonzero) ||
       !bb_uvar64(out,sheet->relational_attributes) || !bb_uvar64(out,sheet->observed_attributes) ||
       !bb_uvar(out,(uint32_t)sheet->pseudo_mask))goto fail_pbt;
    uint8_t hflags[3]={sheet->selection_states,flags_lo,inv_flags};
    if(!bb_append(out,hflags,3))goto fail_pbt;

    /* Compact deduplicated string pool. */
    if(sp.buf.len && !bb_append(out,sp.buf.data,sp.buf.len))goto fail_pbt;

    /* Compact kept token stream (only dynamic/at-rule tokens, ~10-15% of original!). */
    uint32_t prev_end=0;
    kt=0;
    for(size_t i=0;i<orig_tok_cnt;++i){
        if(!keep_tok[i])continue;
        const CssToken *t=&sheet->syntax.tokens[i];
        bool has_payload=(t->kind==CSS_NUMBER || t->kind==CSS_PERCENTAGE ||
                          t->kind==CSS_DIMENSION || t->kind==CSS_UNICODE_RANGE);
        uint32_t mapped_match=(t->match && t->match<orig_tok_cnt && keep_tok[t->match]) ? tok_remap[t->match] : 0;
        uint8_t mask=0;
        if(t->flags)mask|=1u;
        if(mapped_match)mask|=2u;
        if(t->text.length)mask|=4u;
        if(t->representation.length)mask|=8u;
        if(has_payload)mask|=16u;
        if(t->start!=prev_end)mask|=32u;
        uint8_t head[2]={t->kind,mask};
        if(!bb_append(out,head,2))goto fail_pbt;
        if(mask & 1u){if(!bb_append(out,&t->flags,1))goto fail_pbt;}
        if(mask & 32u){if(!bb_uvar(out,t->start))goto fail_pbt;}
        if(!bb_uvar(out,t->end>=t->start ? t->end-t->start : 0))goto fail_pbt;
        prev_end=t->end;
        if(mask & 2u){if(!bb_uvar(out,mapped_match))goto fail_pbt;}
        if(mask & 4u){if(!bb_uvar(out,tok_toff[kt]) || !bb_uvar(out,t->text.length))goto fail_pbt;}
        if(mask & 8u){if(!bb_uvar(out,tok_roff[kt]) || !bb_uvar(out,t->representation.length))goto fail_pbt;}
        if(mask & 16u){
            if(t->kind==CSS_UNICODE_RANGE){
                if(!bb_uvar(out,t->range_start) || !bb_uvar(out,t->range_end))goto fail_pbt;
            }else{
                double dv=t->number;
                if(dv>=-2097152.0 && dv<=2097151.0 && (double)(int32_t)dv==dv && !(dv==0.0 && (1.0/dv)<0.0)){
                    uint8_t nt=0;if(!bb_append(out,&nt,1) || !bb_svar(out,(int32_t)dv))goto fail_pbt;
                }else if((double)(float)dv==dv){
                    uint8_t nt=1;float fv=(float)dv;if(!bb_append(out,&nt,1) || !bb_append(out,&fv,4))goto fail_pbt;
                }else{
                    uint8_t nt=2;if(!bb_append(out,&nt,1) || !bb_append(out,&dv,8))goto fail_pbt;
                }
            }
        }
        ++kt;
    }

    /* Compact rules: bit-packed flags + varints (first_decl implicit when monotonic). */
    uint32_t decl_cursor=0;
    for(size_t i=0;i<sheet->rule_count;++i){
        const CssRule *r=&sheet->rules[i];
        bool is_normal_style=(r->kind==CSS_STYLE_RULE &&
                              (r->parent==UINT32_MAX || sheet->rules[r->parent].kind!=CSS_KEYFRAMES_RULE));
        bool has_prelude=(!is_normal_style && r->prelude.end>r->prelude.begin);
        bool explicit_first=(r->declaration_count && r->first_declaration!=decl_cursor);
        uint8_t rflags=(uint8_t)((r->local_effect_only?1u:0u)|(r->condition_matches?2u:0u)|
                                 (r->excluded_by_group?4u:0u)|(r->selector?8u:0u)|
                                 (r->parent!=UINT32_MAX?16u:0u)|(has_prelude?32u:0u)|
                                 (r->declaration_count?64u:0u)|(explicit_first?128u:0u));
        uint8_t rh[2]={(uint8_t)r->kind,rflags};
        if(!bb_append(out,rh,2))goto fail_pbt;
        if(rflags & 16u){if(!bb_uvar(out,r->parent))goto fail_pbt;}
        if(rflags & 128u){if(!bb_uvar(out,r->first_declaration))goto fail_pbt;}
        if(rflags & 64u){
            if(!bb_uvar(out,r->declaration_count))goto fail_pbt;
            decl_cursor=r->first_declaration+r->declaration_count;
        }
        if(rflags & 32u){
            uint32_t pb=tok_remap[r->prelude.begin];
            uint32_t pl=r->prelude.end-r->prelude.begin;
            if(!bb_uvar(out,pb) || !bb_uvar(out,pl))goto fail_pbt;
        }
    }

    /* Compact declarations: static decls emit ONLY (flags + pcnt + poff) — zero token/name spans! */
    for(size_t i=0;i<sheet->declaration_count;++i){
        const CssDeclaration *d=&sheet->declarations[i];
        uint8_t pcnt=decl_pcnt[i];
        uint16_t poff=decl_poff[i];
        bool is_stat=decl_static[i]!=0;
        uint8_t dflags=(uint8_t)((d->important?1u:0u)|(is_stat?2u:0u));
        uint8_t dmeta[2]={dflags,pcnt};
        if(!bb_append(out,dmeta,2))goto fail_pbt;
        if(pcnt && pcnt!=255){if(!bb_uvar(out,poff))goto fail_pbt;}
        if(!is_stat){
            uint32_t vb=(d->value.end>d->value.begin) ? tok_remap[d->value.begin] : 0;
            uint32_t vl=(d->value.end>d->value.begin) ? (d->value.end-d->value.begin) : 0;
            if(!bb_uvar(out,decl_noff[i]) || !bb_uvar(out,d->name.length) ||
               !bb_uvar(out,vb) || !bb_uvar(out,vl))goto fail_pbt;
        }
    }

    /* Compact expanded assignments (delta-source + omit payload for literal initial values). */
    uint32_t prev_src=UINT32_MAX;
    for(uint32_t i=0;i<sheet->expanded_count;++i){
        const CssAssignment *a=&sheet->expanded[i];
        bool is_lit_init=(a->literal && a->literal==css_property_initial(a->property));
        bool is_as=(!a->pending && a->property!=CSS_CUSTOM_PROPERTY &&
                    (is_lit_init || (a->static_kind>=CSS_STATIC_INITIAL && a->static_kind<=CSS_STATIC_CURRENT_COLOR)));
        bool has_v=(!is_as && a->value.end>a->value.begin);
        bool has_s=(!is_as && a->second.end>a->second.begin);
        bool same_prev_src=((uint32_t)a->source==prev_src);
        bool emit_src=(!same_prev_src && a->property!=a->source);
        bool emit_payload=(!is_lit_init && (a->static_kind!=CSS_STATIC_NONE));
        uint8_t flags=(uint8_t)((a->pending?1u:0u)|(is_lit_init?2u:0u)|
                                (has_s?4u:0u)|(emit_src?8u:0u)|(has_v?16u:0u)|
                                (same_prev_src?32u:0u)|(emit_payload?64u:0u));
        if(!bb_uvar(out,(uint32_t)a->property) || !bb_append(out,&flags,1))goto fail_pbt;
        if(emit_src){if(!bb_uvar(out,(uint32_t)a->source))goto fail_pbt;}
        prev_src=(uint32_t)a->source;
        if(flags & 16u){
            if(!bb_uvar(out,tok_remap[a->value.begin]) || !bb_uvar(out,a->value.end-a->value.begin))goto fail_pbt;
        }
        if(flags & 4u){
            if(!bb_uvar(out,tok_remap[a->second.begin]) || !bb_uvar(out,a->second.end-a->second.begin))goto fail_pbt;
        }
        if(emit_payload){
            if(!bb_static_payload(out,a->static_kind,a->static_keyword,a->static_modifier,&a->static_data))goto fail_pbt;
        }
    }

    /* Compact direct_static values (delta-coded indices). */
    if(dsv && ds_nonzero){
        uint32_t prev_idx=0;
        for(size_t i=0;i<sheet->declaration_count;++i){
            if(decl_pcnt[i]==254 && decl_static[i]){
                if(!bb_uvar(out,(uint32_t)i-prev_idx))goto fail_pbt;
                prev_idx=(uint32_t)i;
                if(!bb_static_payload(out,dsv[i].kind,dsv[i].keyword,dsv[i].modifier,&dsv[i].data))goto fail_pbt;
            }
        }
    }

    /* Compact Selectors: varint + presence bitmasks, zero fixed-struct bloat, zero align8 waste! */
    for(size_t i=0;i<sheet->rule_count;++i){
        const AsterSelector *s=sheet->rules[i].selector;
        if(!s)continue;
        uint8_t sflags=(uint8_t)((s->interaction_sensitive?1u:0u)|(s->style_attribute_siblings?2u:0u)|
                                 (s->sibling_dependency?4u:0u)|(s->needs_ancestor_class?8u:0u)|(s->has_parts?16u:0u));
        uint8_t smask=(uint8_t)((s->pseudo_mask?1u:0u)|(s->relational_attributes?2u:0u)|
                                (s->observed_attributes?4u:0u)|(s->subject_states?8u:0u)|
                                (s->related_states?16u:0u)|(sflags?32u:0u)|(s->root?64u:0u));
        if(!bb_append(out,&smask,1) || !bb_uvar(out,(uint32_t)s->strings.length) ||
           !bb_uvar(out,(uint32_t)s->test_count) || !bb_uvar(out,(uint32_t)s->compound_count) ||
           !bb_uvar(out,(uint32_t)s->branch_count) || !bb_uvar(out,(uint32_t)s->list_count))goto fail_pbt;
        if(smask & 64u){if(!bb_uvar(out,s->root))goto fail_pbt;}
        if(smask & 1u){if(!bb_uvar(out,(uint32_t)s->pseudo_mask))goto fail_pbt;}
        if(smask & 2u){if(!bb_uvar64(out,s->relational_attributes))goto fail_pbt;}
        if(smask & 4u){if(!bb_uvar64(out,s->observed_attributes))goto fail_pbt;}
        if(smask & 8u){if(!bb_append(out,&s->subject_states,1))goto fail_pbt;}
        if(smask & 16u){if(!bb_append(out,&s->related_states,1))goto fail_pbt;}
        if(smask & 32u){if(!bb_append(out,&sflags,1))goto fail_pbt;}
        if(s->strings.length && !bb_append(out,html_string(&s->strings),s->strings.length))goto fail_pbt;

        for(size_t k=0;k<s->test_count;++k){
            const SelTest *t=&s->tests[k];
            uint8_t tm=(uint8_t)((t->next!=SEL_NONE?1u:0u)|(t->sublist!=SEL_NONE?2u:0u)|
                                 (t->name.length?4u:0u)|(t->value.length?8u:0u)|
                                 ((t->a||t->b)?16u:0u)|((t->op||t->fold||t->ns)?32u:0u));
            uint8_t th[2]={(uint8_t)t->kind,tm};
            if(!bb_append(out,th,2))goto fail_pbt;
            if(tm & 1u){if(!bb_uvar(out,t->next))goto fail_pbt;}
            if(tm & 2u){if(!bb_uvar(out,t->sublist))goto fail_pbt;}
            if(tm & 4u){if(!bb_uvar(out,t->name.offset) || !bb_uvar(out,t->name.length))goto fail_pbt;}
            if(tm & 8u){if(!bb_uvar(out,t->value.offset) || !bb_uvar(out,t->value.length))goto fail_pbt;}
            if(tm & 16u){if(!bb_svar(out,t->a) || !bb_svar(out,t->b))goto fail_pbt;}
            if(tm & 32u){uint8_t extra[3]={t->op,t->fold,t->ns};if(!bb_append(out,extra,3))goto fail_pbt;}
        }
        for(size_t k=0;k<s->compound_count;++k){
            const SelCompound *c=&s->compounds[k];
            uint8_t cm=(uint8_t)((c->previous!=SEL_NONE?1u:0u)|(c->depth?2u:0u)|(c->relation?4u:0u));
            if(!bb_append(out,&cm,1) || !bb_uvar(out,c->first) || !bb_uvar64(out,c->specificity))goto fail_pbt;
            if(cm & 1u){if(!bb_uvar(out,c->previous))goto fail_pbt;}
            if(cm & 2u){if(!bb_uvar(out,c->depth))goto fail_pbt;}
            if(cm & 4u){if(!bb_append(out,&c->relation,1))goto fail_pbt;}
        }
        for(size_t k=0;k<s->branch_count;++k){
            const SelBranch *br=&s->branches[k];
            uint8_t bm=(uint8_t)((br->next!=SEL_NONE?1u:0u)|(br->depth?2u:0u)|(br->axis?4u:0u)|
                                 (br->targets_part?8u:0u)|(br->following?16u:0u)|(br->subtree?32u:0u)|
                                 (br->ancestor_class?64u:0u)|(br->required_features?128u:0u));
            if(!bb_append(out,&bm,1) || !bb_uvar(out,br->last) || !bb_uvar64(out,br->specificity))goto fail_pbt;
            if(bm & 1u){if(!bb_uvar(out,br->next))goto fail_pbt;}
            if(bm & 2u){if(!bb_uvar(out,br->depth))goto fail_pbt;}
            if(bm & 4u){if(!bb_append(out,&br->axis,1))goto fail_pbt;}
            if(bm & 64u){if(!bb_append(out,&br->ancestor_class,1))goto fail_pbt;}
            if(bm & 128u){if(!bb_uvar64(out,br->required_features))goto fail_pbt;}
        }
        for(size_t k=0;k<s->list_count;++k){
            const SelList *l=&s->lists[k];
            if(!bb_uvar(out,l->first) || !bb_uvar(out,l->depth) || !bb_uvar64(out,l->specificity))goto fail_pbt;
        }
    }

    if(pb_count && !bb_append(out,sheet->pseudo_blocks,pb_count*sizeof(CssPseudoRuleBlock)))goto fail_pbt;

    /* Sparse invalidation set: emit ONLY non-zero slots! */
    if(inv){
        uint32_t state_mask=0;
        for(unsigned k=0;k<CSS_INV_STATE_SLOTS;++k){
            if(inv->states[k].key || inv->states[k].desc_features || inv->states[k].flags)
                state_mask|=(1u<<k);
        }
        if(!bb_uvar(out,state_mask))goto fail_pbt;
        for(unsigned k=0;k<CSS_INV_STATE_SLOTS;++k){
            if(state_mask & (1u<<k)){
                if(!bb_uvar64(out,inv->states[k].key) || !bb_uvar64(out,inv->states[k].desc_features) ||
                   !bb_append(out,&inv->states[k].flags,1))goto fail_pbt;
            }
        }
        uint32_t nz=0;
        for(size_t k=0;k<inv->capacity;++k)if(inv->entries[k].key)++nz;
        if(!bb_uvar(out,nz))goto fail_pbt;
        uint32_t prev_k=0;
        for(size_t k=0;k<inv->capacity;++k){
            if(!inv->entries[k].key)continue;
            if(!bb_uvar(out,(uint32_t)k-prev_k) || !bb_uvar64(out,inv->entries[k].key) ||
               !bb_uvar64(out,inv->entries[k].desc_features) || !bb_append(out,&inv->entries[k].flags,1))goto fail_pbt;
            prev_k=(uint32_t)k;
        }
    }

    sp_free(&sp);aster_free(owner,decl_noff);aster_free(owner,tok_toff);aster_free(owner,tok_roff);
    aster_free(owner,keep_tok);aster_free(owner,tok_remap);
    aster_free(owner,decl_static);aster_free(owner,decl_pcnt);aster_free(owner,decl_poff);
    return bb_align8(out);
fail_pbt:
    sp_free(&sp);aster_free(owner,decl_noff);aster_free(owner,tok_toff);aster_free(owner,tok_roff);
    aster_free(owner,keep_tok);aster_free(owner,tok_remap);
    aster_free(owner,decl_static);aster_free(owner,decl_pcnt);aster_free(owner,decl_poff);
    return false;
}

AsterStatus css_pbt_serialize_cssb(Aster *owner,const char *source,size_t length,CssSheet *sheet,
                                   unsigned char **out_bytes,size_t *out_size,
                                   uint32_t *out_static_count,uint32_t *out_dynamic_count)
{
    if(out_bytes)*out_bytes=NULL;
    if(out_size)*out_size=0;
    if(!owner || !source || !sheet || !out_bytes || !out_size)return ASTER_INVALID;
    ByteBuf payload={.owner=owner};
    uint32_t scnt=0,dcnt=0;
    if(!serialize_pbt_sheet(&payload,sheet,&scnt,&dcnt)){
        aster_free(owner,payload.data);return ASTER_UNSUPPORTED;
    }
    if(out_static_count)*out_static_count=scnt;
    if(out_dynamic_count)*out_dynamic_count=dcnt;
    uint32_t sec_off=(uint32_t)(sizeof(PbtCssbHeader)+sizeof(PbtSectionEntry));
    uint32_t total=sec_off+(uint32_t)payload.len;
    unsigned char *buf=aster_allocate(owner,total);
    if(!buf){aster_free(owner,payload.data);return ASTER_NOMEM;}
    PbtCssbHeader hdr={
        .magic=PBT_MAGIC_CSSB,
        .version=PBT_FORMAT_VER,
        .section_count=1,
        .flags=0,
        .total_size=total,
        .schema_hash=css_pbt_schema_hash(),
        .rule_count=(uint32_t)sheet->rule_count,
        .static_decl_count=scnt,
        .dynamic_decl_count=dcnt,
        .reserved=0
    };
    pbt_sha256(source,length,hdr.source_sha256);
    PbtSectionEntry sec={
        .kind=PBT_SEC_CSS_SHEET,.arch=PBT_ARCH_NONE,.flags=0,
        .offset=sec_off,.size=(uint32_t)payload.len,.count=1,.reserved=0
    };
    memcpy(buf,&hdr,sizeof(hdr));
    memcpy(buf+sizeof(hdr),&sec,sizeof(sec));
    memcpy(buf+sec_off,payload.data,payload.len);
    aster_free(owner,payload.data);
    *out_bytes=buf;*out_size=total;
    return ASTER_OK;
}

static AsterStatus deserialize_pbt_sheet(Aster *owner,const unsigned char *payload,size_t size,
                                         const char *source_text,size_t source_len,CssSheet **out)
{
    *out=NULL;
    ByteReader r={payload,size,0};
    uint32_t strings_len=0,token_count=0,rule_count=0,decl_count=0,selector_count=0;
    uint32_t pb_count=0,inv_cap=0,inv_cnt=0,expanded_count=0,ds_count=0,pseudo_mask=0;
    uint64_t rel_attr=0,obs_attr=0;
    uint8_t hflags[3]={0};
    if(!br_uvar(&r,&strings_len) || !br_uvar(&r,&token_count) ||
       !br_uvar(&r,&rule_count) || !br_uvar(&r,&decl_count) ||
       !br_uvar(&r,&selector_count) || !br_uvar(&r,&pb_count) ||
       !br_uvar(&r,&inv_cap) || !br_uvar(&r,&inv_cnt) ||
       !br_uvar(&r,&expanded_count) || !br_uvar(&r,&ds_count) ||
       !br_uvar64(&r,&rel_attr) || !br_uvar64(&r,&obs_attr) ||
       !br_uvar(&r,&pseudo_mask) || !br_read(&r,hflags,3))
        return ASTER_INVALID;
    if(token_count==0 || rule_count>1000000 || decl_count>4000000 ||
       selector_count>rule_count || expanded_count>65535)
        return ASTER_INVALID;

    CssSheet *sheet=aster_allocate(owner,sizeof(*sheet));
    if(!sheet)return ASTER_NOMEM;
    *sheet=(CssSheet){.owner=owner,.references=1};
    sheet->syntax.owner=owner;
    sheet->syntax.base=&sheet->base;
    sheet->syntax.unicode_ranges=(hflags[1]&64u)!=0;
    sheet->relational_attributes=rel_attr;
    sheet->observed_attributes=obs_attr;
    sheet->pseudo_mask=pseudo_mask;
    sheet->selection_states=hflags[0];
    sheet->has_parts=(hflags[1]&1u)!=0;
    sheet->has_layers=(hflags[1]&2u)!=0;
    sheet->style_attribute_siblings=(hflags[1]&4u)!=0;
    sheet->sibling_selectors=(hflags[1]&8u)!=0;
    sheet->has_conditions=(hflags[1]&16u)!=0;
    sheet->has_containers=(hflags[1]&32u)!=0;

    /* Hydrate syntax.input directly from the verified source text (0 bytes duplicated in CSSB). */
    if(source_text && source_len){
        if(!html_buffer_append(owner,&sheet->syntax.input,source_text,source_len))goto fail_nomem;
    }
    if(strings_len){
        if(strings_len>r.size-r.pos)goto fail_invalid;
        if(!html_buffer_append(owner,&sheet->syntax.strings,(const char *)(r.data+r.pos),strings_len))goto fail_nomem;
        r.pos+=strings_len;
    }

    sheet->syntax.tokens=aster_allocate(owner,(size_t)token_count*sizeof(CssToken));
    if(!sheet->syntax.tokens)goto fail_nomem;
    sheet->syntax.count=sheet->syntax.capacity=token_count;
    uint32_t prev_end=0;
    for(uint32_t i=0;i<token_count;++i){
        uint8_t head[2];
        if(!br_read(&r,head,2))goto fail_invalid;
        uint8_t kind=head[0],mask=head[1],tflags=0;
        if(mask & 1u){if(!br_read(&r,&tflags,1))goto fail_invalid;}
        uint32_t start=prev_end,len=0,match=0,toff=0,tlen=0,roff=0,rlen=0;
        if(mask & 32u){if(!br_uvar(&r,&start))goto fail_invalid;}
        if(!br_uvar(&r,&len))goto fail_invalid;
        uint32_t end=start+len;prev_end=end;
        if(mask & 2u){if(!br_uvar(&r,&match))goto fail_invalid;}
        if(mask & 4u){if(!br_uvar(&r,&toff) || !br_uvar(&r,&tlen))goto fail_invalid;}
        if(mask & 8u){if(!br_uvar(&r,&roff) || !br_uvar(&r,&rlen))goto fail_invalid;}
        CssToken *t=&sheet->syntax.tokens[i];
        *t=(CssToken){.kind=kind,.flags=tflags,.start=start,.end=end,.match=match,
            .text={toff,tlen},.representation={roff,rlen}};
        if(mask & 16u){
            if(kind==CSS_UNICODE_RANGE){
                if(!br_uvar(&r,&t->range_start) || !br_uvar(&r,&t->range_end))goto fail_invalid;
            }else{
                uint8_t nt=0;
                if(!br_read(&r,&nt,1))goto fail_invalid;
                if(nt==0){int32_t iv=0;if(!br_svar(&r,&iv))goto fail_invalid;t->number=(double)iv;}
                else if(nt==1){float fv=0.0f;if(!br_read(&r,&fv,4))goto fail_invalid;t->number=(double)fv;}
                else if(nt==2){if(!br_read(&r,&t->number,8))goto fail_invalid;}
                else goto fail_invalid;
            }
        }
    }

    uint8_t *has_sel=NULL;
    if(rule_count){
        sheet->rules=aster_allocate(owner,(size_t)rule_count*sizeof(CssRule));
        has_sel=aster_allocate(owner,(size_t)rule_count);
        if(!sheet->rules || !has_sel){aster_free(owner,has_sel);goto fail_nomem;}
        memset(sheet->rules,0,(size_t)rule_count*sizeof(CssRule));
        sheet->rule_count=sheet->rule_capacity=rule_count;
        uint32_t decl_cursor=0;
        for(uint32_t i=0;i<rule_count;++i){
            uint8_t rh[2];
            if(!br_read(&r,rh,2)){aster_free(owner,has_sel);goto fail_invalid;}
            uint8_t rflags=rh[1];
            uint32_t parent=UINT32_MAX,first_decl=decl_cursor,dc=0,pb=0,pl=0;
            if(rflags & 16u){if(!br_uvar(&r,&parent)){aster_free(owner,has_sel);goto fail_invalid;}}
            if(rflags & 128u){if(!br_uvar(&r,&first_decl)){aster_free(owner,has_sel);goto fail_invalid;}}
            if(rflags & 64u){
                if(!br_uvar(&r,&dc)){aster_free(owner,has_sel);goto fail_invalid;}
                decl_cursor=first_decl+dc;
            }
            if(rflags & 32u){if(!br_uvar(&r,&pb) || !br_uvar(&r,&pl)){aster_free(owner,has_sel);goto fail_invalid;}}
            sheet->rules[i]=(CssRule){.kind=(CssRuleKind)rh[0],.condition_matches=(rflags&2u)!=0,
                .excluded_by_group=(rflags&4u)!=0,.local_effect_only=(rflags&1u)!=0,
                .parent=parent,.first_declaration=first_decl,.declaration_count=dc,
                .selector=NULL,.prelude={pb,pb+pl}};
            has_sel[i]=(rflags&8u)!=0;
        }
    }

    if(decl_count){
        sheet->declarations=aster_allocate(owner,(size_t)decl_count*sizeof(CssDeclaration));
        if(!sheet->declarations){aster_free(owner,has_sel);goto fail_nomem;}
        sheet->declaration_count=sheet->declaration_capacity=decl_count;
        for(uint32_t i=0;i<decl_count;++i){
            uint8_t dmeta[2];
            if(!br_read(&r,dmeta,2)){aster_free(owner,has_sel);goto fail_invalid;}
            uint32_t poff=0,noff=0,nlen=0,vbeg=0,vlen=0;
            if(dmeta[1] && dmeta[1]!=255){if(!br_uvar(&r,&poff)){aster_free(owner,has_sel);goto fail_invalid;}}
            if(!(dmeta[0] & 2u)){
                if(!br_uvar(&r,&noff) || !br_uvar(&r,&nlen) ||
                   !br_uvar(&r,&vbeg) || !br_uvar(&r,&vlen)){aster_free(owner,has_sel);goto fail_invalid;}
            }
            sheet->declarations[i]=(CssDeclaration){.name={noff,nlen},.value={vbeg,vbeg+vlen},
                .important=(dmeta[0]&1u)!=0,.prepared_count=dmeta[1],.property_or_offset=(uint16_t)poff};
        }
    }

    if(expanded_count){
        sheet->expanded=aster_allocate(owner,(size_t)expanded_count*sizeof(CssAssignment));
        if(!sheet->expanded){aster_free(owner,has_sel);goto fail_nomem;}
        memset(sheet->expanded,0,(size_t)expanded_count*sizeof(CssAssignment));
        sheet->expanded_count=sheet->expanded_capacity=(uint16_t)expanded_count;
        uint32_t prev_src=UINT32_MAX;
        for(uint32_t i=0;i<expanded_count;++i){
            uint32_t prop=0,src=0,vbeg=0,vlen=0,sbeg=0,slen=0;uint8_t flags=0;
            if(!br_uvar(&r,&prop) || !br_read(&r,&flags,1)){aster_free(owner,has_sel);goto fail_invalid;}
            if(flags & 32u)src=prev_src;
            else if(flags & 8u){if(!br_uvar(&r,&src)){aster_free(owner,has_sel);goto fail_invalid;}}
            else src=prop;
            prev_src=src;
            if(flags & 16u){if(!br_uvar(&r,&vbeg) || !br_uvar(&r,&vlen)){aster_free(owner,has_sel);goto fail_invalid;}}
            if(flags & 4u){if(!br_uvar(&r,&sbeg) || !br_uvar(&r,&slen)){aster_free(owner,has_sel);goto fail_invalid;}}
            CssAssignment *a=&sheet->expanded[i];
            a->property=(CssProperty)prop;a->source=(CssProperty)src;
            a->value=(CssRange){vbeg,vbeg+vlen};a->second=(CssRange){sbeg,sbeg+slen};
            a->pending=(flags&1u)!=0;
            if(flags & 64u){
                if(!br_static_payload(&r,&a->static_kind,&a->static_keyword,&a->static_modifier,&a->static_data)){
                    aster_free(owner,has_sel);goto fail_invalid;
                }
            }
            if(flags & 2u){
                a->literal=css_property_initial(a->property);
                if(a->property<CSS_CORE_PROPERTY_COUNT && a->static_kind==CSS_STATIC_NONE)
                    a->static_kind=CSS_STATIC_INITIAL;
            }
        }
    }

    if(ds_count && decl_count){
        CssStaticValue *dsv=aster_allocate(owner,(size_t)decl_count*sizeof(*dsv));
        if(!dsv){aster_free(owner,has_sel);goto fail_nomem;}
        memset(dsv,0,(size_t)decl_count*sizeof(*dsv));
        sheet->direct_static=dsv;
        uint32_t idx=0;
        for(uint32_t i=0;i<ds_count;++i){
            uint32_t delta=0;
            if(!br_uvar(&r,&delta)){aster_free(owner,has_sel);goto fail_invalid;}
            idx+=delta;
            if(idx>=decl_count){aster_free(owner,has_sel);goto fail_invalid;}
            if(!br_static_payload(&r,&dsv[idx].kind,&dsv[idx].keyword,&dsv[idx].modifier,&dsv[idx].data)){
                aster_free(owner,has_sel);goto fail_invalid;
            }
        }
    }

    for(uint32_t i=0;i<rule_count;++i){
        if(!has_sel[i])continue;
        uint8_t smask=0,sflags=0,subj_st=0,rel_st=0;
        uint32_t s_str_len=0,tc=0,cc=0,bc=0,lc=0,sroot=0,spseudo=0;
        uint64_t srel=0,sobs=0;
        if(!br_read(&r,&smask,1) || !br_uvar(&r,&s_str_len) ||
           !br_uvar(&r,&tc) || !br_uvar(&r,&cc) || !br_uvar(&r,&bc) || !br_uvar(&r,&lc)){
            aster_free(owner,has_sel);goto fail_invalid;
        }
        if(smask & 64u){if(!br_uvar(&r,&sroot)){aster_free(owner,has_sel);goto fail_invalid;}}
        if(smask & 1u){if(!br_uvar(&r,&spseudo)){aster_free(owner,has_sel);goto fail_invalid;}}
        if(smask & 2u){if(!br_uvar64(&r,&srel)){aster_free(owner,has_sel);goto fail_invalid;}}
        if(smask & 4u){if(!br_uvar64(&r,&sobs)){aster_free(owner,has_sel);goto fail_invalid;}}
        if(smask & 8u){if(!br_read(&r,&subj_st,1)){aster_free(owner,has_sel);goto fail_invalid;}}
        if(smask & 16u){if(!br_read(&r,&rel_st,1)){aster_free(owner,has_sel);goto fail_invalid;}}
        if(smask & 32u){if(!br_read(&r,&sflags,1)){aster_free(owner,has_sel);goto fail_invalid;}}
        AsterSelector *s=aster_allocate(owner,sizeof(*s));
        if(!s){aster_free(owner,has_sel);goto fail_nomem;}
        *s=(AsterSelector){.owner=owner,.root=sroot,.pseudo_mask=spseudo,
            .interaction_sensitive=(sflags&1u)!=0,.style_attribute_siblings=(sflags&2u)!=0,
            .sibling_dependency=(sflags&4u)!=0,.needs_ancestor_class=(sflags&8u)!=0,
            .has_parts=(sflags&16u)!=0,.relational_attributes=srel,.observed_attributes=sobs,
            .subject_states=subj_st,.related_states=rel_st};
        sheet->rules[i].selector=s;
        if(s_str_len){
            if(s_str_len>r.size-r.pos){aster_free(owner,has_sel);goto fail_invalid;}
            if(!html_buffer_append(owner,&s->strings,(const char *)(r.data+r.pos),s_str_len)){aster_free(owner,has_sel);goto fail_nomem;}
            r.pos+=s_str_len;
        }
        if(tc){
            s->tests=aster_allocate(owner,(size_t)tc*sizeof(SelTest));
            if(!s->tests){aster_free(owner,has_sel);goto fail_nomem;}
            s->test_count=s->test_capacity=tc;
            for(uint32_t k=0;k<tc;++k){
                uint8_t th[2];
                if(!br_read(&r,th,2)){aster_free(owner,has_sel);goto fail_invalid;}
                uint8_t tm=th[1];
                uint32_t nxt=SEL_NONE,sub=SEL_NONE,no=0,nl=0,vo=0,vl=0;
                int32_t a=0,b=0;uint8_t extra[3]={0};
                if(tm & 1u){if(!br_uvar(&r,&nxt)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(tm & 2u){if(!br_uvar(&r,&sub)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(tm & 4u){if(!br_uvar(&r,&no) || !br_uvar(&r,&nl)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(tm & 8u){if(!br_uvar(&r,&vo) || !br_uvar(&r,&vl)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(tm & 16u){if(!br_svar(&r,&a) || !br_svar(&r,&b)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(tm & 32u){if(!br_read(&r,extra,3)){aster_free(owner,has_sel);goto fail_invalid;}}
                s->tests[k]=(SelTest){.kind=(SelKind)th[0],.next=nxt,.sublist=sub,
                    .name={no,nl},.value={vo,vl},.a=a,.b=b,.op=extra[0],.fold=extra[1],.ns=extra[2]};
            }
        }
        if(cc){
            s->compounds=aster_allocate(owner,(size_t)cc*sizeof(SelCompound));
            if(!s->compounds){aster_free(owner,has_sel);goto fail_nomem;}
            s->compound_count=s->compound_capacity=cc;
            for(uint32_t k=0;k<cc;++k){
                uint8_t cm=0,rel=0;uint32_t fst=0,prv=SEL_NONE,dep=0;uint64_t spec=0;
                if(!br_read(&r,&cm,1) || !br_uvar(&r,&fst) || !br_uvar64(&r,&spec)){aster_free(owner,has_sel);goto fail_invalid;}
                if(cm & 1u){if(!br_uvar(&r,&prv)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(cm & 2u){if(!br_uvar(&r,&dep)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(cm & 4u){if(!br_read(&r,&rel,1)){aster_free(owner,has_sel);goto fail_invalid;}}
                s->compounds[k]=(SelCompound){.first=fst,.previous=prv,.depth=dep,.relation=rel,.specificity=spec};
            }
        }
        if(bc){
            s->branches=aster_allocate(owner,(size_t)bc*sizeof(SelBranch));
            if(!s->branches){aster_free(owner,has_sel);goto fail_nomem;}
            s->branch_count=s->branch_capacity=bc;
            for(uint32_t k=0;k<bc;++k){
                uint8_t bm=0,ax=0,anc=0;uint32_t lst=0,nxt=SEL_NONE,dep=0;uint64_t spec=0,req=0;
                if(!br_read(&r,&bm,1) || !br_uvar(&r,&lst) || !br_uvar64(&r,&spec)){aster_free(owner,has_sel);goto fail_invalid;}
                if(bm & 1u){if(!br_uvar(&r,&nxt)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(bm & 2u){if(!br_uvar(&r,&dep)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(bm & 4u){if(!br_read(&r,&ax,1)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(bm & 64u){if(!br_read(&r,&anc,1)){aster_free(owner,has_sel);goto fail_invalid;}}
                if(bm & 128u){if(!br_uvar64(&r,&req)){aster_free(owner,has_sel);goto fail_invalid;}}
                s->branches[k]=(SelBranch){.last=lst,.next=nxt,.depth=dep,.axis=ax,
                    .targets_part=(bm&8u)!=0,.following=(bm&16u)!=0,.subtree=(bm&32u)!=0,
                    .ancestor_class=anc,.specificity=spec,.required_features=req};
            }
        }
        if(lc){
            s->lists=aster_allocate(owner,(size_t)lc*sizeof(SelList));
            if(!s->lists){aster_free(owner,has_sel);goto fail_nomem;}
            s->list_count=s->list_capacity=lc;
            for(uint32_t k=0;k<lc;++k){
                uint32_t fst=0,dep=0;uint64_t spec=0;
                if(!br_uvar(&r,&fst) || !br_uvar(&r,&dep) || !br_uvar64(&r,&spec)){aster_free(owner,has_sel);goto fail_invalid;}
                s->lists[k]=(SelList){.first=fst,.depth=dep,.specificity=spec};
            }
        }
        css_selector_compute_static_flags(s);
    }
    aster_free(owner,has_sel);
    rebuild_rule_hints(sheet);

    if(pb_count){
        sheet->pseudo_blocks=aster_allocate(owner,(size_t)pb_count*sizeof(CssPseudoRuleBlock));
        if(!sheet->pseudo_blocks)goto fail_nomem;
        if(!br_read(&r,sheet->pseudo_blocks,(size_t)pb_count*sizeof(CssPseudoRuleBlock)))goto fail_invalid;
    }

    if(inv_cap || hflags[2]){
        CssInvalidationSet *inv=aster_allocate(owner,sizeof(*inv));
        if(!inv)goto fail_nomem;
        memset(inv,0,sizeof(*inv));
        inv->capacity=inv_cap;
        inv->count=inv_cnt;
        inv->has_class_attr_selector=(hflags[2]&1u)!=0;
        inv->has_style_attr_selector=(hflags[2]&2u)!=0;
        inv->has_has_selector=(hflags[2]&4u)!=0;
        inv->has_entries_overflow=inv->has_has_selector;
        inv->has_rel_style_attr=inv->has_style_attr_selector && inv->has_has_selector;
        inv->has_rel_empty=inv->has_has_selector;
        sheet->invalidation=inv;
        uint32_t sm=0;
        if(!br_uvar(&r,&sm))goto fail_invalid;
        for(unsigned k=0;k<CSS_INV_STATE_SLOTS;++k){
            if(sm & (1u<<k)){
                if(!br_uvar64(&r,&inv->states[k].key) || !br_uvar64(&r,&inv->states[k].desc_features) ||
                   !br_read(&r,&inv->states[k].flags,1))goto fail_invalid;
            }
        }
        uint32_t nz=0;
        if(!br_uvar(&r,&nz))goto fail_invalid;
        if(inv_cap){
            inv->entries=aster_allocate(owner,(size_t)inv_cap*sizeof(CssInvEntry));
            if(!inv->entries)goto fail_nomem;
            memset(inv->entries,0,(size_t)inv_cap*sizeof(CssInvEntry));
            uint32_t idx=0;
            for(uint32_t i=0;i<nz;++i){
                uint32_t delta=0;
                if(!br_uvar(&r,&delta))goto fail_invalid;
                idx+=delta;
                if(idx>=inv_cap)goto fail_invalid;
                if(!br_uvar64(&r,&inv->entries[idx].key) || !br_uvar64(&r,&inv->entries[idx].desc_features) ||
                   !br_read(&r,&inv->entries[idx].flags,1))goto fail_invalid;
            }
        }
    }
    *out=sheet;
    return ASTER_OK;
fail_nomem:
    css_sheet_destroy(sheet);return ASTER_NOMEM;
fail_invalid:
    css_sheet_destroy(sheet);return ASTER_INVALID;
}

static AsterStatus deserialize_cssb_image(Aster *owner,const uint8_t *cssb,size_t len,
                                          const char *source_text,size_t source_len,CssSheet **out)
{
    if(!pbt_validate_cssb(cssb,len,css_pbt_schema_hash()))return ASTER_INVALID;
    PbtCssbHeader h;memcpy(&h,cssb,sizeof(h));
    const PbtSectionEntry *secs=(const PbtSectionEntry *)(cssb+sizeof(h));
    const PbtSectionEntry *sh=pbt_find_section(secs,h.section_count,PBT_SEC_CSS_SHEET,PBT_ARCH_NONE);
    if(!sh)return ASTER_INVALID;
    return deserialize_pbt_sheet(owner,cssb+sh->offset,sh->size,source_text,source_len,out);
}

static AsterStatus sheet_cache_create_impl(Aster *owner,const unsigned char *bytes,size_t size,bool owned,CssSheetCache **out)
{
    *out=NULL;
    if(!owner || !bytes || size<4)return ASTER_INVALID;
    uint32_t magic=0;memcpy(&magic,bytes,4);
    if(magic==PBT_MAGIC_BUNDLE){
        if(!pbt_validate_bundle(bytes,size))return ASTER_INVALID;
        PbtBundleHeader bh;memcpy(&bh,bytes,sizeof(bh));
        if(bh.css_schema_hash && bh.css_schema_hash!=css_pbt_schema_hash())return ASTER_INVALID;
        CssSheetCache *c=aster_allocate(owner,sizeof(*c));
        if(!c)return ASTER_NOMEM;
        *c=(CssSheetCache){.owner=owner,.bytes=bytes,.size=size,.entry_count=bh.entry_count,.kind=CACHE_KIND_PBTB,.owned=owned};
        *out=c;return ASTER_OK;
    }
    if(magic==PBT_MAGIC_CSSB){
        if(!pbt_validate_cssb(bytes,size,css_pbt_schema_hash()))return ASTER_INVALID;
        CssSheetCache *c=aster_allocate(owner,sizeof(*c));
        if(!c)return ASTER_NOMEM;
        *c=(CssSheetCache){.owner=owner,.bytes=bytes,.size=size,.entry_count=1,.kind=CACHE_KIND_CSSB,.owned=owned};
        *out=c;return ASTER_OK;
    }
    if(size<sizeof(AstcBundleHeader))return ASTER_INVALID;
    AstcBundleHeader hdr;
    memcpy(&hdr,bytes,sizeof(hdr));
    if(hdr.magic[0]!=ASTC_MAGIC_0 || hdr.magic[1]!=ASTC_MAGIC_1 ||
       hdr.magic[2]!=ASTC_MAGIC_2 || hdr.magic[3]!=ASTC_MAGIC_3 ||
       hdr.version!=ASTC_VERSION || hdr.flags!=1u || hdr.schema_hash!=css_astc_schema_hash())
        return ASTER_INVALID;
    if((size_t)hdr.entry_count > (size-sizeof(AstcBundleHeader))/sizeof(AstcBundleEntry))
        return ASTER_INVALID;
    const AstcBundleEntry *entries=(const AstcBundleEntry *)(bytes+sizeof(AstcBundleHeader));
    for(uint32_t i=0;i<hdr.entry_count;++i){
        if(entries[i].offset>size || entries[i].size>size-entries[i].offset)
            return ASTER_INVALID;
    }
    CssSheetCache *c=aster_allocate(owner,sizeof(*c));
    if(!c)return ASTER_NOMEM;
    *c=(CssSheetCache){.owner=owner,.bytes=bytes,.size=size,.entry_count=hdr.entry_count,.kind=CACHE_KIND_ASTC,.owned=owned};
    *out=c;return ASTER_OK;
}

AsterStatus css_sheet_cache_create(Aster *owner,unsigned char *bytes,size_t size,CssSheetCache **out)
{
    return sheet_cache_create_impl(owner,bytes,size,true,out);
}

AsterStatus css_sheet_cache_create_borrowed(Aster *owner,const unsigned char *bytes,size_t size,CssSheetCache **out)
{
    return sheet_cache_create_impl(owner,bytes,size,false,out);
}

void css_sheet_cache_destroy(CssSheetCache *cache)
{
    if(!cache)return;
    if(cache->owned)aster_free(cache->owner,(void *)cache->bytes);
    aster_free(cache->owner,cache);
}

AsterStatus css_sheet_cache_lookup(const CssSheetCache *cache,Aster *owner,const char *text,size_t length,CssSheet **out)
{
    if(out)*out=NULL;
    if(!cache || !cache->entry_count || !text)return ASTER_NOT_FOUND;
    if(cache->kind==CACHE_KIND_CSSB){
        uint8_t sha[32];pbt_sha256(text,length,sha);
        PbtCssbHeader h;memcpy(&h,cache->bytes,sizeof(h));
        if(memcmp(h.source_sha256,sha,32)!=0)return ASTER_NOT_FOUND;
        return deserialize_cssb_image(owner,cache->bytes,cache->size,text,length,out)==ASTER_OK ? ASTER_OK : ASTER_NOT_FOUND;
    }
    if(cache->kind==CACHE_KIND_PBTB){
        uint8_t sha[32];pbt_sha256(text,length,sha);
        const PbtBundleEntry *e=pbt_bundle_find(cache->bytes,cache->size,NULL,sha);
        if(!e || e->kind!=PBT_ENTRY_CSSB)return ASTER_NOT_FOUND;
        return deserialize_cssb_image(owner,cache->bytes+e->payload_offset,e->payload_size,text,length,out)==ASTER_OK ? ASTER_OK : ASTER_NOT_FOUND;
    }
    uint64_t h[2];css_astc_content_hash(text,length,h);
    const AstcBundleEntry *entries=(const AstcBundleEntry *)(cache->bytes+sizeof(AstcBundleHeader));
    for(uint32_t i=0;i<cache->entry_count;++i){
        if(entries[i].source_len==length && entries[i].hash0==h[0] && entries[i].hash1==h[1]){
            AsterStatus st=deserialize_sheet(owner,cache->bytes+entries[i].offset,entries[i].size,out);
            return st==ASTER_OK ? ASTER_OK : ASTER_NOT_FOUND;
        }
    }
    return ASTER_NOT_FOUND;
}
