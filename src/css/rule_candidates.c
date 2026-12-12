/* Aster | Stylesheet rule candidates in cascade order | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "rule_candidates.h"
#include "selector_internal.h"
#include "dom_internal.h"
#include <string.h>

enum { MAX_ROWS=128, ROW_BYTES=16384, DESKTOP_ROW_BYTES=262144, MIN_INDEX_RULES=32, MAX_INDEX_RULES=32767,
       MIN_MAP_RULES=16, MAX_MAP_RULES=65535, GENERAL_BUCKET=64, ALWAYS_CANDIDATE=0x8000 };

typedef struct {
    uint16_t offsets[GENERAL_BUCKET+2];
    uint16_t rules[];
} RuleIndex;
typedef struct {
    uint32_t hash;
    uint16_t rule;
    uint16_t pseudo_bit;
} RuleMapEntry;
typedef struct {
    uint32_t bucket_count;
    uint32_t bucket_mask;
    uint32_t entry_count;
    uint32_t general_count;
    uint32_t *offsets;
    RuleMapEntry *entries;
    RuleMapEntry *general;
} RuleMap;
typedef struct { uint64_t features; bool valid; } CandidateRow;
struct CssCandidateCache {
    size_t slots,blocks;
    RuleIndex *index;
    RuleMap *map;
    CandidateRow rows[];
};

static unsigned first_bit(uint64_t bits)
{
#if defined(__GNUC__) || defined(__clang__)
    return (unsigned)__builtin_ctzll(bits);
#else
    unsigned n=0;while(!(bits&1)){++n;bits>>=1;}return n;
#endif
}
static inline unsigned ascii_lower(unsigned c){return c>='A' && c<='Z'?c+32:c;}
static inline bool ascii_space(unsigned c){return c==9 || c==10 || c==12 || c==13 || c==32;}
static uint32_t key_hash(SelKind kind,AsterStringView value)
{
    uint32_t h=UINT32_C(2166136261)^((uint32_t)kind*UINT32_C(0x9e3779b1));
    for(size_t i=0;i<value.length;++i){
        h^=ascii_lower((unsigned char)value.data[i]);
        h*=UINT32_C(16777619);
    }
    return h?h:1u;
}
static inline void push_key(CssNodeKeys *out,uint32_t h)
{
    if(out->count<CSS_NODE_KEYS_MAX)out->hashes[out->count++]=h;
    else out->overflow=true;
}
void css_node_keys_collect(const AsterNode *node,CssNodeKeys *out)
{
    out->count=0;out->overflow=false;
    if(!node || node->type!=ASTER_NODE_ELEMENT)return;
    push_key(out,key_hash(SEL_TYPE,(AsterStringView){html_string(&node->name),node->name.length}));
    for(size_t i=0;i<node->attribute_count;++i){
        const DomAttribute *a=&node->attributes[i];
        AsterStringView aname={html_string(&a->name),a->name.length};
        push_key(out,key_hash(SEL_ATTRIBUTE,aname));
        if(a->ns!=ASTER_NS_NONE || a->prefix.length)continue;
        if(aname.length==2 && ascii_lower((unsigned char)aname.data[0])=='i' &&
           ascii_lower((unsigned char)aname.data[1])=='d'){
            AsterStringView aval={html_string(&a->value),a->value.length};
            if(aval.length)push_key(out,key_hash(SEL_ID,aval));
        }else if(aname.length==5 && ascii_lower((unsigned char)aname.data[0])=='c' &&
                 ascii_lower((unsigned char)aname.data[1])=='l' &&
                 ascii_lower((unsigned char)aname.data[2])=='a' &&
                 ascii_lower((unsigned char)aname.data[3])=='s' &&
                 ascii_lower((unsigned char)aname.data[4])=='s'){
            const char *s=html_string(&a->value);size_t len=a->value.length;
            for(size_t at=0;at<len;){
                while(at<len && ascii_space((unsigned char)s[at]))++at;
                size_t start=at;
                while(at<len && !ascii_space((unsigned char)s[at]))++at;
                if(at>start)push_key(out,key_hash(SEL_CLASS,(AsterStringView){s+start,at-start}));
            }
        }
    }
}

/* Extract the best exact key for one selector branch's rightmost compound.
 * Returns hash!=0 if keyed, or 0 if the branch must go into the general list. */
static uint32_t branch_key(const AsterSelector *s,const SelBranch *b,uint16_t *out_pbit)
{
    uint16_t pbit=1u;
    const SelCompound *c=&s->compounds[b->last];
    int best_prio=0;
    SelKind best_kind=SEL_UNIVERSAL;
    AsterStringView best_name={0};
    for(uint32_t k=c->first;k!=SEL_NONE;k=s->tests[k].next){
        const SelTest *t=&s->tests[k];
        if(t->kind==SEL_PSEUDO_ELEMENT){
            if(t->a>=1 && t->a<=15)pbit=(uint16_t)(1u<<(unsigned)t->a);
            continue;
        }
        if(b->targets_part || s->has_parts)continue;
        int prio=0;
        if(t->kind==SEL_ID)prio=4;
        else if(t->kind==SEL_CLASS)prio=3;
        else if(t->kind==SEL_ATTRIBUTE)prio=2;
        else if(t->kind==SEL_TYPE)prio=1;
        if(!prio)continue;
        AsterStringView nm=sel_text(s,t->name);
        if(!nm.length)continue;
        /* Prefer higher priority; among classes prefer longer (rarer) token. */
        if(prio>best_prio || (prio==best_prio && prio==3 && nm.length>best_name.length)){
            best_prio=prio;best_kind=t->kind;best_name=nm;
        }
    }
    *out_pbit=pbit;
    if(b->targets_part || s->has_parts || !best_prio)return 0u;
    return key_hash(best_kind,best_name);
}

static void count_map_entries(const CssSheet *sheet,uint32_t *out_entries,uint32_t *out_general)
{
    uint32_t entries=0,general=0;
    for(size_t i=0;i<sheet->rule_count;++i){
        const CssRule *r=&sheet->rules[i];
        if(r->kind!=CSS_STYLE_RULE || !r->selector)continue;
        const AsterSelector *s=r->selector;
        uint32_t seen_h[16];uint16_t seen_p[16];unsigned seen_n=0;
        uint16_t gen_p=0;
        for(uint32_t bi=s->lists[s->root].first;bi!=SEL_NONE;bi=s->branches[bi].next){
            uint16_t pbit=1u;
            uint32_t h=branch_key(s,&s->branches[bi],&pbit);
            if(!h){gen_p|=pbit;continue;}
            bool dup=false;
            for(unsigned k=0;k<seen_n;++k){
                if(seen_h[k]==h){seen_p[k]|=pbit;dup=true;break;}
            }
            if(!dup){
                if(seen_n<16u){seen_h[seen_n]=h;seen_p[seen_n]=pbit;++seen_n;}
                ++entries;
            }
        }
        if(gen_p)++general;
    }
    *out_entries=entries;*out_general=general;
}

static void build_rule_map(const CssSheet *sheet,RuleMap *map)
{
    uint32_t bcount=map->bucket_count,bmask=map->bucket_mask;
    uint32_t *offsets=map->offsets;
    RuleMapEntry *entries=map->entries;
    RuleMapEntry *general=map->general;
    memset(offsets,0,(size_t)(bcount+1u)*sizeof(*offsets));
    for(unsigned pass=0;pass<2;++pass){
        uint32_t gpos=0;
        for(size_t i=0;i<sheet->rule_count;++i){
            const CssRule *r=&sheet->rules[i];
            if(r->kind!=CSS_STYLE_RULE || !r->selector)continue;
            const AsterSelector *s=r->selector;
            uint32_t seen_h[16];uint16_t seen_p[16];unsigned seen_n=0;
            uint16_t gen_p=0;
            for(uint32_t bi=s->lists[s->root].first;bi!=SEL_NONE;bi=s->branches[bi].next){
                uint16_t pbit=1u;
                uint32_t h=branch_key(s,&s->branches[bi],&pbit);
                if(!h){gen_p|=pbit;continue;}
                bool dup=false;
                for(unsigned k=0;k<seen_n;++k){
                    if(seen_h[k]==h){seen_p[k]|=pbit;dup=true;break;}
                }
                if(!dup){
                    if(seen_n<16u){seen_h[seen_n]=h;seen_p[seen_n]=pbit;++seen_n;}
                    else {
                        uint32_t b=h&bmask;
                        if(!pass)++offsets[b+1u];
                        else entries[offsets[b]++]=(RuleMapEntry){h,(uint16_t)i,pbit};
                    }
                }
            }
            for(unsigned k=0;k<seen_n;++k){
                uint32_t b=seen_h[k]&bmask;
                if(!pass)++offsets[b+1u];
                else entries[offsets[b]++]=(RuleMapEntry){seen_h[k],(uint16_t)i,seen_p[k]};
            }
            if(gen_p && pass)general[gpos++]=(RuleMapEntry){0u,(uint16_t)i,gen_p};
        }
        if(!pass){
            for(uint32_t b=0;b<bcount;++b)offsets[b+1u]+=offsets[b];
        }else{
            /* Restore offsets[] after pass 1 incremented each bucket start to its end. */
            for(uint32_t b=bcount;b>0;--b)offsets[b]=offsets[b-1u];
            offsets[0]=0;
        }
    }
}

/* A selector list can enter a feature bucket only if every alternative needs
 * that bit. A branch without any required features always passes the filter. */
static uint64_t shared_features(const AsterSelector *selector,bool *always)
{
    uint64_t shared=UINT64_MAX;
    *always=false;
    for(uint32_t i=selector->lists[selector->root].first;i!=SEL_NONE;i=selector->branches[i].next){
        uint64_t required=selector->branches[i].required_features;
        if(!required){*always=true;return 0;}
        shared&=required;
    }
    return shared;
}
/* Prefer the feature shared by the fewest rules in this sheet. Even hash
 * collisions only add candidates: the original branch filter still runs. */
static unsigned choose_bucket(uint64_t shared,const uint16_t frequency[64])
{
    unsigned best=GENERAL_BUCKET;
    for(;shared;shared&=shared-1){
        unsigned bit=first_bit(shared);
        if(best==GENERAL_BUCKET || frequency[bit]<frequency[best])best=bit;
    }
    return best;
}
static void index_rules(const CssSheet *sheet,RuleIndex *index)
{
    uint16_t frequency[64]={0},cursor[GENERAL_BUCKET+1]={0};
    for(size_t i=0;i<sheet->rule_count;++i){
        if(sheet->rules[i].kind!=CSS_STYLE_RULE)continue;
        bool always;
        uint64_t bits=shared_features(sheet->rules[i].selector,&always);
        for(;bits;bits&=bits-1)++frequency[first_bit(bits)];
    }
    /* Count first, then fill contiguous bucket ranges without per-rule allocation. */
    for(unsigned pass=0;pass<2;++pass){
        for(size_t i=0;i<sheet->rule_count;++i){
            if(sheet->rules[i].kind!=CSS_STYLE_RULE)continue;
            bool always;
            unsigned bucket=choose_bucket(shared_features(sheet->rules[i].selector,&always),frequency);
            if(!pass)++index->offsets[bucket+1];
            else index->rules[cursor[bucket]++]=(uint16_t)i|(always?ALWAYS_CANDIDATE:0);
        }
        if(!pass)for(unsigned b=0;b<=GENERAL_BUCKET;++b){
            cursor[b]=index->offsets[b];index->offsets[b+1]+=index->offsets[b];
        }
    }
}
static size_t align8(size_t n){return (n+7u)&~(size_t)7u;}
static struct CssCandidateCache *create_cache(CssSheet *sheet)
{
    size_t blocks=1+(sheet->rule_count-1)/64;
    size_t per_row=sizeof(CandidateRow)+blocks*sizeof(uint64_t);
    size_t limit_bytes=aster_memory_stats(sheet->owner).limit_bytes;
    bool desktop=limit_bytes>16u*1024*1024;
    size_t row_budget=desktop ? (size_t)DESKTOP_ROW_BYTES : (size_t)ROW_BYTES;
    size_t slots=MAX_ROWS;
    while(slots && per_row>(row_budget-sizeof(struct CssCandidateCache))/slots)slots/=2;
    size_t extra=sheet->rule_count>=MIN_INDEX_RULES && sheet->rule_count<=MAX_INDEX_RULES
        ? align8(sizeof(RuleIndex)+sheet->rule_count*sizeof(uint16_t)):0;
    /* Build exact-key RuleMap when rule count warrants it and budget permits. */
    uint32_t map_entries=0,map_general=0,map_buckets=0;
    size_t map_bytes=0;
    if(sheet->rule_count>=MIN_MAP_RULES && sheet->rule_count<=MAX_MAP_RULES){
        count_map_entries(sheet,&map_entries,&map_general);
        map_buckets=64u;
        uint32_t max_b=desktop?4096u:256u;
        while(map_buckets<max_b && map_buckets<map_entries)map_buckets<<=1;
        size_t mb=align8(sizeof(RuleMap))
            +align8((size_t)(map_buckets+1u)*sizeof(uint32_t))
            +align8((size_t)map_entries*sizeof(RuleMapEntry))
            +(size_t)map_general*sizeof(RuleMapEntry);
        if(desktop || mb<=ROW_BYTES/2u){
            map_bytes=mb;
            /* When RuleMap is active on desktop, keep bloom cache compact (16 rows). */
            if(desktop && slots>16u)slots=16u;
        }
    }
    /* Keep the existing per-sheet ceiling on the two embedded budget tiers. */
    if(!desktop){
        while(slots && sizeof(struct CssCandidateCache)+slots*per_row+extra+map_bytes>ROW_BYTES)slots/=2;
        if(!slots && map_bytes){map_bytes=0;slots=MAX_ROWS;
            while(slots && per_row>(row_budget-sizeof(struct CssCandidateCache))/slots)slots/=2;
            while(slots && sizeof(struct CssCandidateCache)+slots*per_row+extra>ROW_BYTES)slots/=2;
        }
        if(extra && sizeof(struct CssCandidateCache)+per_row+extra>ROW_BYTES)extra=0;
    }
    while(slots){
        size_t base_bytes=align8(sizeof(struct CssCandidateCache)+slots*per_row);
        size_t total=base_bytes+extra+map_bytes;
        struct CssCandidateCache *cache=aster_allocate(sheet->owner,total);
        if(cache){
            memset(cache,0,total);
            cache->blocks=blocks;cache->slots=slots;
            unsigned char *tail=(unsigned char *)cache+base_bytes;
            if(extra){
                cache->index=(RuleIndex *)tail;
                index_rules(sheet,cache->index);
                tail+=extra;
            }
            if(map_bytes){
                RuleMap *rm=(RuleMap *)tail;
                rm->bucket_count=map_buckets;
                rm->bucket_mask=map_buckets-1u;
                rm->entry_count=map_entries;
                rm->general_count=map_general;
                unsigned char *p=tail+align8(sizeof(RuleMap));
                rm->offsets=(uint32_t *)p; p+=align8((size_t)(map_buckets+1u)*sizeof(uint32_t));
                rm->entries=(RuleMapEntry *)p; p+=align8((size_t)map_entries*sizeof(RuleMapEntry));
                rm->general=(RuleMapEntry *)p;
                build_rule_map(sheet,rm);
                cache->map=rm;
            }
            return cache;
        }
        if(map_bytes)map_bytes=0;
        else if(extra)extra=0;
        else slots/=2;
    }
    return NULL;
}
static void sort_u16(uint16_t *a,size_t n)
{
    if(n<=1)return;
    if(n<=48){
        for(size_t i=1;i<n;++i){
            uint16_t v=a[i];size_t j=i;
            while(j>0 && a[j-1]>v){a[j]=a[j-1];--j;}
            a[j]=v;
        }
        return;
    }
    /* Shell sort with Ciura gaps for medium n (49..512), zero stack recursion. */
    static const size_t gaps[]={132,57,23,10,4,1};
    for(size_t g=0;g<sizeof(gaps)/sizeof(gaps[0]);++g){
        size_t gap=gaps[g];
        if(gap>=n)continue;
        for(size_t i=gap;i<n;++i){
            uint16_t v=a[i];size_t j=i;
            while(j>=gap && a[j-gap]>v){a[j]=a[j-gap];j-=gap;}
            a[j]=v;
        }
    }
}
bool css_rule_map_collect(CssSheet *sheet,const CssNodeKeys *keys,CssPseudo pseudo,
                          uint16_t *out,size_t capacity,size_t *out_count)
{
    if(!sheet || !keys || keys->overflow || sheet->rule_count<MIN_MAP_RULES ||
       sheet->rule_count>MAX_MAP_RULES || (unsigned)pseudo>15u)return false;
    if(!sheet->candidates)sheet->candidates=create_cache(sheet);
    struct CssCandidateCache *cache=sheet->candidates;
    if(!cache || !cache->map)return false;
    const RuleMap *map=cache->map;
    const uint32_t *offsets=map->offsets;
    const RuleMapEntry *entries=map->entries;
    const RuleMapEntry *general=map->general;
    uint32_t bmask=map->bucket_mask;
    uint16_t want=(uint16_t)(1u<<(unsigned)pseudo);
    size_t n=0;
    for(unsigned k=0;k<keys->count;++k){
        uint32_t h=keys->hashes[k];
        uint32_t b=h&bmask;
        uint32_t end=offsets[b+1u];
        for(uint32_t j=offsets[b];j<end;++j){
            if(entries[j].hash==h && (entries[j].pseudo_bit & want)){
                if(n==capacity)return false;
                out[n++]=entries[j].rule;
            }
        }
    }
    for(uint32_t j=0;j<map->general_count;++j){
        if(general[j].pseudo_bit & want){
            if(n==capacity)return false;
            out[n++]=general[j].rule;
        }
    }
    if(n>1){
        sort_u16(out,n);
        size_t u=1;
        for(size_t i=1;i<n;++i)if(out[i]!=out[u-1])out[u++]=out[i];
        n=u;
    }
    *out_count=n;
    return true;
}
static void add_bucket(const CssSheet *sheet,const RuleIndex *index,unsigned bucket,
                       uint64_t features,uint64_t *masks)
{
    for(unsigned j=index->offsets[bucket];j<index->offsets[bucket+1];++j){
        uint16_t entry=index->rules[j];
        size_t i=entry&(ALWAYS_CANDIDATE-1);
        if((entry&ALWAYS_CANDIDATE) || css_selector_candidate(sheet->rules[i].selector,features))
            masks[i/64]|=UINT64_C(1)<<(i%64);
    }
}
uint64_t css_rule_candidates(CssSheet *sheet,size_t first,uint64_t features,uint64_t subset)
{
    if(first>=sheet->rule_count)return 0;
    size_t count=sheet->rule_count-first;
    if(count<64)subset&=(UINT64_C(1)<<count)-1;
    if(!subset)return 0;
    if(!sheet->candidates && !first && sheet->rule_count>=4)sheet->candidates=create_cache(sheet);
    struct CssCandidateCache *cache=sheet->candidates;
    if(!cache){
        uint64_t matched=0;
        for(uint64_t bits=subset;bits;bits&=bits-1){
            unsigned bit=first_bit(bits);
            const CssRule *rule=&sheet->rules[first+bit];
            if(rule->kind==CSS_STYLE_RULE && css_selector_candidate(rule->selector,features))
                matched|=UINT64_C(1)<<bit;
        }
        return matched;
    }
    uint32_t hash=(uint32_t)features^(uint32_t)(features>>32);
    hash=(hash^(hash>>16))*UINT32_C(0x9e3779b1);
    size_t slot=((uint64_t)hash*cache->slots)>>32;
    CandidateRow *row=&cache->rows[slot];
    uint64_t *masks=(uint64_t *)(cache->rows+cache->slots)+slot*cache->blocks;
    if(row->valid && row->features==features)return masks[first/64]&subset;
    memset(masks,0,cache->blocks*sizeof(*masks));
    if(cache->index){
        add_bucket(sheet,cache->index,GENERAL_BUCKET,features,masks);
        for(uint64_t bits=features;bits;bits&=bits-1)
            add_bucket(sheet,cache->index,first_bit(bits),features,masks);
    }else for(size_t i=0;i<sheet->rule_count;++i){
        const CssRule *rule=&sheet->rules[i];
        if(rule->kind==CSS_STYLE_RULE && css_selector_candidate(rule->selector,features))
            masks[i/64]|=UINT64_C(1)<<(i%64);
    }
    row->features=features;row->valid=true;
    return masks[first/64]&subset;
}
