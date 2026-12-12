/* Aster | A S T E R | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "invalidation.h"
#include "selector_internal.h"
#include <string.h>

static unsigned ascii_lower(unsigned c) { return c>='A' && c<='Z' ? c+32 : c; }

uint64_t css_invalidation_key(SelKind kind,AsterStringView name)
{
    bool fold=(kind==SEL_ATTRIBUTE);
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<name.length;++i){
        unsigned char c=(unsigned char)name.data[i];
        h^=(uint64_t)(fold ? ascii_lower(c) : c);
        h*=UINT64_C(1099511628211);
    }
    h=(h & ((UINT64_C(1)<<56)-1)) | 1u;
    return ((uint64_t)(unsigned)kind<<56) | h;
}

static bool inv_grow(Aster *owner,CssInvalidationSet *set)
{
    size_t next_cap=set->capacity ? set->capacity*2 : 64;
    CssInvEntry *next=aster_allocate(owner,next_cap*sizeof(*next));
    if(!next)return false;
    memset(next,0,next_cap*sizeof(*next));
    size_t mask=next_cap-1;
    for(size_t i=0;i<set->capacity;++i){
        if(!set->entries[i].key)continue;
        size_t slot=(size_t)(set->entries[i].key ^ (set->entries[i].key>>28)) & mask;
        while(next[slot].key)slot=(slot+1)&mask;
        next[slot]=set->entries[i];
    }
    aster_free(owner,set->entries);
    set->entries=next;
    set->capacity=next_cap;
    return true;
}

static bool inv_add_key(Aster *owner,CssInvalidationSet *set,uint64_t key,uint8_t flags,uint64_t desc_features)
{
    if((set->count+1)*10 >= set->capacity*7){
        if(!inv_grow(owner,set))return false;
    }
    size_t mask=set->capacity-1;
    size_t slot=(size_t)(key ^ (key>>28)) & mask;
    while(set->entries[slot].key && set->entries[slot].key!=key)slot=(slot+1)&mask;
    if(!set->entries[slot].key){
        set->entries[slot].key=key;
        ++set->count;
    }
    set->entries[slot].flags|=flags;
    set->entries[slot].desc_features|=desc_features;
    return true;
}

static int state_slot(SelKind kind)
{
    switch(kind){
        case SEL_HOVER:         return 0; /* ASTER_STATE_HOVER = 1<<0 */
        case SEL_ACTIVE:        return 1; /* ASTER_STATE_ACTIVE = 1<<1 */
        case SEL_FOCUS:         return 2; /* ASTER_STATE_FOCUS = 1<<2 */
        case SEL_FOCUS_VISIBLE: return 3; /* ASTER_STATE_FOCUS_VISIBLE = 1<<3 */
        case SEL_FOCUS_WITHIN:  return 4; /* ASTER_STATE_FOCUS_WITHIN = 1<<4 */
        case SEL_INDETERMINATE: return 5; /* ASTER_STATE_INDETERMINATE = 1<<5 */
        default:                return -1;
    }
}

static bool attr_eq_ci(AsterStringView s,const char *lit)
{
    size_t n=strlen(lit);
    if(s.length!=n)return false;
    for(size_t i=0;i<n;++i)
        if(ascii_lower((unsigned char)s.data[i])!=(unsigned char)lit[i])return false;
    return true;
}

static uint64_t compound_direct_features(const AsterSelector *sel,uint32_t comp_idx)
{
    uint64_t f=0;
    for(uint32_t ti=sel->compounds[comp_idx].first;ti!=SEL_NONE;ti=sel->tests[ti].next){
        const SelTest *t=&sel->tests[ti];
        if(t->kind==SEL_TYPE || t->kind==SEL_ID || t->kind==SEL_CLASS || t->kind==SEL_ATTRIBUTE){
            AsterStringView nm={sel->strings.data+t->name.offset,t->name.length};
            if(nm.length)f|=css_selector_feature(t->kind,nm);
        }
    }
    return f;
}
static uint32_t has_key_hash(SelKind kind,AsterStringView value)
{
    uint32_t h=UINT32_C(2166136261)^((uint32_t)kind*UINT32_C(0x9e3779b1));
    for(size_t i=0;i<value.length;++i){
        unsigned char c=(unsigned char)value.data[i];
        if(c>='A' && c<='Z')c=(unsigned char)(c+32);
        h^=c;
        h*=UINT32_C(16777619);
    }
    return h?h:1u;
}
static uint32_t compound_best_key(const AsterSelector *sel,uint32_t comp_idx,uint32_t *out_prio)
{
    uint32_t best_prio=0,best_h=0;
    size_t best_len=0;
    for(uint32_t ti=sel->compounds[comp_idx].first;ti!=SEL_NONE;ti=sel->tests[ti].next){
        const SelTest *t=&sel->tests[ti];
        uint32_t prio=0;
        if(t->kind==SEL_ID)prio=4;
        else if(t->kind==SEL_CLASS)prio=3;
        else if(t->kind==SEL_ATTRIBUTE)prio=2;
        else if(t->kind==SEL_TYPE)prio=1;
        if(!prio)continue;
        AsterStringView nm={sel->strings.data+t->name.offset,t->name.length};
        if(!nm.length)continue;
        if(prio>best_prio || (prio==best_prio && prio==3 && nm.length>best_len)){
            best_prio=prio;best_len=nm.length;best_h=has_key_hash(t->kind,nm);
        }
    }
    if(out_prio)*out_prio=best_prio;
    return best_h;
}
static bool sublist_contains_empty(const AsterSelector *sel,uint32_t list_idx)
{
    if(list_idx==SEL_NONE)return false;
    for(uint32_t bi=sel->lists[list_idx].first;bi!=SEL_NONE;bi=sel->branches[bi].next){
        for(uint32_t ci=sel->branches[bi].last;ci!=SEL_NONE;ci=sel->compounds[ci].previous){
            for(uint32_t ti=sel->compounds[ci].first;ti!=SEL_NONE;ti=sel->tests[ti].next){
                const SelTest *t=&sel->tests[ti];
                if(t->kind==SEL_EMPTY)return true;
                if((t->kind==SEL_IS || t->kind==SEL_WHERE || t->kind==SEL_NOT || t->kind==SEL_HAS) &&
                   t->sublist!=SEL_NONE && sublist_contains_empty(sel,t->sublist))return true;
            }
        }
    }
    return false;
}
static bool add_has_entry(Aster *owner,CssInvalidationSet *set,uint64_t subj_feat,uint32_t subj_key,
                          uint64_t inner_feat,bool lateral,bool has_empty)
{
    if(set->has_entries_overflow)return true;
    for(uint16_t i=0;i<set->has_entry_count;++i){
        if(set->has_entries[i].subj_feat==subj_feat && set->has_entries[i].subj_key==subj_key &&
           set->has_entries[i].inner_feat==inner_feat){
            if(lateral)set->has_entries[i].lateral=true;
            if(has_empty)set->has_entries[i].has_empty=true;
            return true;
        }
    }
    if(set->has_entry_count>=CSS_INV_MAX_HAS_RULES){set->has_entries_overflow=true;return true;}
    if(set->has_entry_count==set->has_entry_capacity){
        uint16_t ncap=set->has_entry_capacity?(uint16_t)(set->has_entry_capacity*2u):16u;
        if(ncap>CSS_INV_MAX_HAS_RULES)ncap=CSS_INV_MAX_HAS_RULES;
        CssHasEntry *next=aster_reallocate(owner,set->has_entries,(size_t)ncap*sizeof(*next));
        if(!next){set->has_entries_overflow=true;return true;}
        set->has_entries=next;set->has_entry_capacity=ncap;
    }
    set->has_entries[set->has_entry_count++]=(CssHasEntry){subj_feat,inner_feat,subj_key,lateral,has_empty};
    return true;
}
static void record_has_sublist(Aster *owner,CssInvalidationSet *set,const AsterSelector *sel,
                               uint32_t sublist,uint64_t subj_feat,uint32_t subj_key)
{
    if(sublist==SEL_NONE){add_has_entry(owner,set,subj_feat,subj_key,0,true,true);return;}
    bool any_empty=sublist_contains_empty(sel,sublist);
    for(uint32_t bi=sel->lists[sublist].first;bi!=SEL_NONE;bi=sel->branches[bi].next){
        const SelBranch *br=&sel->branches[bi];
        bool lateral=(br->axis=='+' || br->axis=='~');
        bool has_inner_sib=false;
        for(uint32_t ci=br->last;ci!=SEL_NONE;ci=sel->compounds[ci].previous){
            unsigned char rel=sel->compounds[ci].relation;
            if(rel=='+' || rel=='~'){has_inner_sib=true;break;}
        }
        uint64_t inner_feat=has_inner_sib?0:compound_direct_features(sel,br->last);
        add_has_entry(owner,set,subj_feat,subj_key,inner_feat,lateral,any_empty);
    }
}
static bool walk_list(Aster *owner,CssInvalidationSet *set,const AsterSelector *sel,uint32_t list_idx,
                      uint64_t enclosing_feat,uint32_t enclosing_key,uint32_t enclosing_prio,
                      uint8_t outer_flags,uint64_t outer_desc,uint8_t outer_any,bool in_has);

static bool record_test(Aster *owner,CssInvalidationSet *set,const AsterSelector *sel,const SelTest *t,
                        uint64_t host_comp_feat,uint32_t host_comp_key,uint32_t host_comp_prio,
                        uint8_t flags,uint64_t desc_features,uint8_t desc_any,bool in_has)
{
    if(t->kind==SEL_HAS){
        set->has_has_selector=true;
        set->has_tree_structural_selector=true;
        record_has_sublist(owner,set,sel,t->sublist,in_has?0:host_comp_feat,in_has?0:host_comp_key);
        return t->sublist==SEL_NONE || walk_list(owner,set,sel,t->sublist,0,0,0,CSS_INV_WHOLE_DOC,0,CSS_INV_DESC_ANY,true);
    }
    if(in_has && t->kind==SEL_EMPTY)set->has_rel_empty=true;
    if((t->kind>=SEL_EMPTY && t->kind<=SEL_NTH_LAST_TYPE) || t->kind==SEL_DEFAULT){
        set->has_tree_structural_selector=true;
    }
    if(t->kind==SEL_NTH_CHILD || t->kind==SEL_NTH_LAST_CHILD){
        if(t->sublist!=SEL_NONE){
            uint8_t nf=(uint8_t)(flags | CSS_INV_SIBLINGS | CSS_INV_DESCENDANTS | CSS_INV_DESC_ANY);
            return walk_list(owner,set,sel,t->sublist,0,0,0,nf,0,CSS_INV_DESC_ANY,in_has);
        }
        return true;
    }
    if(t->kind==SEL_IS || t->kind==SEL_WHERE || t->kind==SEL_NOT || t->kind==SEL_HOST){
        return t->sublist==SEL_NONE || walk_list(owner,set,sel,t->sublist,
            in_has?0:host_comp_feat,in_has?0:host_comp_key,in_has?0:host_comp_prio,
            flags,desc_features,desc_any,in_has);
    }
    uint8_t eff=in_has ? CSS_INV_WHOLE_DOC : flags;
    uint64_t eff_desc=0;
    if(!in_has && (eff & (CSS_INV_DESCENDANTS | CSS_INV_SIBLINGS))){
        eff|=desc_any;
        eff_desc=desc_features;
    }
    int sslot=state_slot(t->kind);
    if(sslot>=0){
        set->states[sslot].flags|=eff;
        set->states[sslot].desc_features|=eff_desc;
        return true;
    }
    if(t->kind==SEL_CLASS || t->kind==SEL_ID || t->kind==SEL_ATTRIBUTE){
        AsterStringView name={sel->strings.data+t->name.offset,t->name.length};
        if(t->kind==SEL_ATTRIBUTE){
            if(attr_eq_ci(name,"class"))set->has_class_attr_selector=true;
            else if(attr_eq_ci(name,"style")){
                set->has_style_attr_selector=true;
                if(in_has)set->has_rel_style_attr=true;
            }
        }
        uint64_t key=css_invalidation_key(t->kind,name);
        return inv_add_key(owner,set,key,eff,eff_desc);
    }
    return true;
}

static uint32_t branch_ancestor_best_key(const AsterSelector *sel,uint32_t comp_idx,uint32_t *out_prio)
{
    uint32_t best_prio=0,best_h=0;
    for(uint32_t ci=comp_idx;ci!=SEL_NONE;){
        uint32_t lp=0,lk=compound_best_key(sel,ci,&lp);
        if(lp>best_prio){best_prio=lp;best_h=lk;}
        unsigned char rel=sel->compounds[ci].relation;
        if(rel!=' ' && rel!='>')break;
        ci=sel->compounds[ci].previous;
    }
    if(out_prio)*out_prio=best_prio;
    return best_h;
}
static bool walk_compound(Aster *owner,CssInvalidationSet *set,const AsterSelector *sel,uint32_t comp_idx,
                          uint64_t enclosing_feat,uint32_t enclosing_key,uint32_t enclosing_prio,
                          uint8_t flags,uint64_t desc_features,uint8_t desc_any,bool in_has)
{
    uint64_t cf=0;
    uint32_t ck=0,cp=0;
    if(!in_has){
        cf=enclosing_feat | compound_direct_features(sel,comp_idx);
        uint32_t lp=0,lk=branch_ancestor_best_key(sel,comp_idx,&lp);
        if(lp>enclosing_prio){ck=lk;cp=lp;}else{ck=enclosing_key;cp=enclosing_prio;}
    }
    for(uint32_t ti=sel->compounds[comp_idx].first;ti!=SEL_NONE;ti=sel->tests[ti].next){
        if(!record_test(owner,set,sel,&sel->tests[ti],cf,ck,cp,flags,desc_features,desc_any,in_has))return false;
    }
    return true;
}

static bool walk_list(Aster *owner,CssInvalidationSet *set,const AsterSelector *sel,uint32_t list_idx,
                      uint64_t enclosing_feat,uint32_t enclosing_key,uint32_t enclosing_prio,
                      uint8_t outer_flags,uint64_t outer_desc,uint8_t outer_any,bool in_has)
{
    for(uint32_t bi=sel->lists[list_idx].first;bi!=SEL_NONE;bi=sel->branches[bi].next){
        const SelBranch *br=&sel->branches[bi];
        bool is_root=(outer_flags==0 && !in_has);
        uint64_t target_feat=is_root ? br->required_features : outer_desc;
        uint8_t target_any=is_root ? (target_feat==0 ? CSS_INV_DESC_ANY : 0) : (outer_any | (target_feat==0 ? CSS_INV_DESC_ANY : 0));

        bool crossed_desc=(!is_root && (outer_flags & CSS_INV_DESCENDANTS)!=0);
        bool crossed_sib=(!is_root && (outer_flags & CSS_INV_SIBLINGS)!=0);

        uint32_t ci=br->last;
        bool at_subject=is_root;
        while(ci!=SEL_NONE){
            uint8_t flags;
            if(in_has){
                flags=CSS_INV_WHOLE_DOC;
            }else if(at_subject){
                flags=CSS_INV_SELF;
            }else{
                flags=0;
                if(crossed_desc)flags|=CSS_INV_DESCENDANTS;
                if(crossed_sib)flags|=CSS_INV_SIBLINGS;
                if(!flags)flags=CSS_INV_SELF;
            }
            bool is_last=(ci==br->last);
            if(!walk_compound(owner,set,sel,ci,is_last?enclosing_feat:0,is_last?enclosing_key:0,is_last?enclosing_prio:0,
                              flags,target_feat,target_any,in_has))return false;

            unsigned char rel=sel->compounds[ci].relation;
            ci=sel->compounds[ci].previous;
            at_subject=false;
            if(ci!=SEL_NONE){
                if(rel=='+' || rel=='~'){crossed_sib=true;set->has_tree_structural_selector=true;}
                else crossed_desc=true;
            }
        }
    }
    return true;
}

CssInvalidationSet *css_sheet_invalidation(CssSheet *sheet)
{
    if(!sheet)return NULL;
    if(sheet->invalidation)return sheet->invalidation;
    Aster *owner=sheet->owner;
    CssInvalidationSet *set=aster_allocate(owner,sizeof(*set));
    if(!set)return NULL;
    memset(set,0,sizeof(*set));
    for(size_t i=0;i<sheet->rule_count;++i){
        const CssRule *rule=&sheet->rules[i];
        if(rule->kind!=CSS_STYLE_RULE || !rule->selector)continue;
        if(!walk_list(owner,set,rule->selector,rule->selector->root,0,0,0,0,0,0,false)){
            css_invalidation_destroy(owner,set);
            return NULL;
        }
    }
    sheet->invalidation=set;
    return set;
}

void css_invalidation_destroy(Aster *owner,CssInvalidationSet *set)
{
    if(!set)return;
    if(!set->borrowed){
        aster_free(owner,set->entries);
        aster_free(owner,set->has_entries);
        aster_free(owner,set);
    }
}

void css_invalidation_query_key(const CssInvalidationSet *set,uint64_t key,CssInvResult *out)
{
    if(!set || !set->capacity || !key)return;
    size_t mask=set->capacity-1;
    size_t slot=(size_t)(key ^ (key>>28)) & mask;
    while(set->entries[slot].key){
        if(set->entries[slot].key==key){
            out->flags|=set->entries[slot].flags;
            out->desc_features|=set->entries[slot].desc_features;
            return;
        }
        slot=(slot+1)&mask;
    }
}

void css_invalidation_query_state(const CssInvalidationSet *set,unsigned state_mask,CssInvResult *out)
{
    if(!set || !state_mask)return;
    for(unsigned b=0;b<CSS_INV_STATE_SLOTS;++b){
        if(state_mask & (1u<<b)){
            out->flags|=set->states[b].flags;
            out->desc_features|=set->states[b].desc_features;
        }
    }
}
