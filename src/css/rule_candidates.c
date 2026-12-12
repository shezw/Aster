/* Aster | Stylesheet rule candidates in cascade order | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "rule_candidates.h"
#include "selector_internal.h"
#include <string.h>

enum { MAX_ROWS=128, ROW_BYTES=16384, DESKTOP_ROW_BYTES=262144, MIN_INDEX_RULES=32, MAX_INDEX_RULES=32767,
       GENERAL_BUCKET=64, ALWAYS_CANDIDATE=0x8000 };

typedef struct {
    uint16_t offsets[GENERAL_BUCKET+2];
    uint16_t rules[];
} RuleIndex;
typedef struct { uint64_t features; bool valid; } CandidateRow;
struct CssCandidateCache {
    size_t slots,blocks;
    RuleIndex *index;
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
static struct CssCandidateCache *create_cache(CssSheet *sheet)
{
    size_t blocks=1+(sheet->rule_count-1)/64;
    size_t per_row=sizeof(CandidateRow)+blocks*sizeof(uint64_t);
    size_t limit_bytes=aster_memory_stats(sheet->owner).limit_bytes;
    size_t row_budget=limit_bytes>16u*1024*1024 ? (size_t)DESKTOP_ROW_BYTES : (size_t)ROW_BYTES;
    size_t slots=MAX_ROWS;
    while(slots && per_row>(row_budget-sizeof(struct CssCandidateCache))/slots)slots/=2;
    size_t extra=sheet->rule_count>=MIN_INDEX_RULES && sheet->rule_count<=MAX_INDEX_RULES
        ? sizeof(RuleIndex)+sheet->rule_count*sizeof(uint16_t):0;
    /* Keep the existing per-sheet ceiling on the two embedded budget tiers. */
    if(extra && limit_bytes<=16u*1024*1024){
        if(sizeof(struct CssCandidateCache)+per_row+extra>ROW_BYTES)extra=0;
        else while(slots && sizeof(struct CssCandidateCache)+slots*per_row+extra>ROW_BYTES)slots/=2;
    }
    while(slots){
        size_t bytes=sizeof(struct CssCandidateCache)+slots*per_row;
        struct CssCandidateCache *cache=aster_allocate(sheet->owner,bytes+extra);
        if(cache){
            memset(cache,0,bytes+extra);
            cache->blocks=blocks;cache->slots=slots;
            if(extra){
                cache->index=(RuleIndex *)((unsigned char *)cache+bytes);
                index_rules(sheet,cache->index);
            }
            return cache;
        }
        if(extra)extra=0;
        else slots/=2;
    }
    return NULL;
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
