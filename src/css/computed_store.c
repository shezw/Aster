/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sparse_style.h"
#include "computed_store.h"
#include "computed_value.h"
#include "shadow.h"
#include "filter.h"
#include "background.h"
#include "grid_tracks.h"
#include "grid_areas.h"
#include "clip_shape.h"
#if SVG_ENABLE
#include "../svg/style.h"
#endif
#include <assert.h>
#include <string.h>
struct CssValueBlock {
    Aster *owner;
    size_t references;
    CssValuePool *pool;
    CssValueBlock *next,**link;
    uint64_t hash;
    uint32_t group_hash[CSS_VAL_GROUP_COUNT];
    uint64_t non_scalar_mask[2];
    uint8_t dirty_groups;
    bool non_scalar_exact;
    CssComputedValue values[CSS_CORE_PROPERTY_COUNT];
};
static bool group_tables_ready;
static uint8_t prop_to_group[CSS_CORE_PROPERTY_COUNT];
static uint8_t group_lists[CSS_VAL_GROUP_COUNT][CSS_CORE_PROPERTY_COUNT];
static uint8_t group_counts[CSS_VAL_GROUP_COUNT];
static void init_group_tables(void)
{
    if(group_tables_ready)return;
    memset(group_counts,0,sizeof(group_counts));
    for(unsigned p=0;p<CSS_CORE_PROPERTY_COUNT;++p){
        uint8_t g=CSS_VAL_GROUP_BOX;
        if(css_property_inherited((CssProperty)p)){
            g=CSS_VAL_GROUP_INHERITED;
        }else if((p>=CSS_BORDER_TOP_COLOR && p<=CSS_BORDER_BOTTOM_LEFT_RADIUS) ||
                 (p>=CSS_BACKGROUND_COLOR && p<=CSS_OPACITY) ||
                 p==CSS_Z_INDEX || p==CSS_USER_SELECT ||
                 (p>=CSS_TRANSFORM && p<=CSS_CONTENT) ||
                 (p>=CSS_OBJECT_FIT && p<=CSS_OUTLINE_OFFSET)){
            g=CSS_VAL_GROUP_VISUAL;
        }else if((p>=CSS_SCROLL_BEHAVIOR && p<=CSS_OVERSCROLL_BEHAVIOR_BLOCK) ||
                 (p>=CSS_TOUCH_ACTION && p<=CSS_APPEARANCE) ||
                 (p>=CSS_SCROLL_MARGIN_TOP && p<=CSS_SCROLL_PADDING_LEFT) ||
                 p==CSS_CONTENT_VISIBILITY){
            g=CSS_VAL_GROUP_RARE;
        }
        prop_to_group[p]=g;
        group_lists[g][group_counts[g]++]=(uint8_t)p;
    }
    group_tables_ready=true;
}
uint8_t css_property_value_group(CssProperty p)
{
    if(!group_tables_ready)init_group_tables();
    return p<CSS_CORE_PROPERTY_COUNT ? prop_to_group[p] : CSS_VAL_GROUP_RARE;
}
const uint8_t *css_group_properties(unsigned group,uint8_t *count)
{
    if(!group_tables_ready)init_group_tables();
    if(group>=CSS_VAL_GROUP_COUNT){*count=0;return NULL;}
    *count=group_counts[group];
    return group_lists[group];
}
static inline unsigned first_set_bit(uint64_t m)
{
#if defined(__GNUC__) || defined(__clang__)
    return (unsigned)__builtin_ctzll(m);
#else
    unsigned b=0;while(!(m&1u)){++b;m>>=1;}return b;
#endif
}
static void unlink_block(CssValueBlock *b)
{
    if(!b->pool)return;
    *b->link=b->next;if(b->next)b->next->link=b->link;
    --b->pool->count;b->pool=NULL;b->next=NULL;b->link=NULL;
}
static void release(CssValueBlock *b)
{
    if(!b || --b->references)return;unlink_block(b);
    if(b->non_scalar_exact){
        for(unsigned w=0;w<2;++w){
            uint64_t m=b->non_scalar_mask[w];
            while(m){
                unsigned bit=first_set_bit(m);m&=m-1;
                unsigned p=w*64u+bit;
                if(p<CSS_CORE_PROPERTY_COUNT && !css_value_is_scalar(b->values[p].kind))
                    css_value_release(&b->values[p]);
            }
        }
    }else{
        for(unsigned p=0;p<CSS_CORE_PROPERTY_COUNT;++p)
            if(!css_value_is_scalar(b->values[p].kind))css_value_release(&b->values[p]);
    }
    aster_free(b->owner,b);
}
static CssValueBlock *create(Aster *a)
{
    CssValueBlock *b=aster_allocate(a,sizeof(*b));
    if(b)*b=(CssValueBlock){.owner=a,.references=1,.dirty_groups=CSS_VAL_GROUP_ALL_MASK};
    return b;
}
AsterStatus css_computed_values_create(CssComputed *s)
{
    CssValueBlock *b=create(s->owner);if(!b)return ASTER_NOMEM;
    s->value_block=b;s->values=b->values;return ASTER_OK;
}
AsterStatus css_computed_copy_html(const CssComputed *source,CssComputed **out)
{
#if SVG_ENABLE
    assert(!source->svg);
#endif
    *out=NULL;
    CssComputed *copy=aster_allocate(source->owner,sizeof(*copy));
    if(!copy)return ASTER_NOMEM;
    *copy=*source;
    if(source->motion){
        copy->motion=aster_allocate(source->owner,sizeof(*copy->motion));
        if(!copy->motion){aster_free(source->owner,copy);return ASTER_NOMEM;}
        *copy->motion=*source->motion;
        for(unsigned i=0;i<CSS_MOTION_PROPERTY_COUNT;++i)css_motion_retain(copy->motion->values[i]);
    }
    if(copy->sparse)++copy->sparse->references;
    ++copy->value_block->references;
    css_variables_retain(copy->variables);
    *out=copy;return ASTER_OK;
}
void css_computed_values_release(CssComputed *s)
{release(s->value_block);s->value_block=NULL;s->values=NULL;}
AsterStatus css_computed_make_writable_groups(CssComputed *s,uint8_t dirty_groups)
{
    CssValueBlock *b=s->value_block;assert(b);
    if(b->references==1){
        unlink_block(b);
        b->dirty_groups|=dirty_groups;
        if(dirty_groups==CSS_VAL_GROUP_ALL_MASK)b->non_scalar_exact=false;
        return ASTER_OK;
    }
    CssValueBlock *copy=create(s->owner);if(!copy)return ASTER_NOMEM;
    memcpy(copy->values,b->values,sizeof(copy->values));
    memcpy(copy->group_hash,b->group_hash,sizeof(copy->group_hash));
    copy->dirty_groups=b->dirty_groups|dirty_groups;
    if(b->non_scalar_exact){
        copy->non_scalar_mask[0]=b->non_scalar_mask[0];
        copy->non_scalar_mask[1]=b->non_scalar_mask[1];
        copy->non_scalar_exact=(dirty_groups!=CSS_VAL_GROUP_ALL_MASK);
        for(unsigned w=0;w<2;++w){
            uint64_t m=b->non_scalar_mask[w];
            while(m){
                unsigned bit=first_set_bit(m);m&=m-1;
                unsigned p=w*64u+bit;
                if(p<CSS_CORE_PROPERTY_COUNT && !css_value_is_scalar(copy->values[p].kind))
                    css_value_retain(&copy->values[p]);
            }
        }
        /* Conservative: if caller edits dirty_groups later, re-scan those groups on sync/release. */
        copy->non_scalar_exact=false;
    }else{
        for(unsigned p=0;p<CSS_CORE_PROPERTY_COUNT;++p)
            if(!css_value_is_scalar(copy->values[p].kind))css_value_retain(&copy->values[p]);
    }
    s->value_block=copy;s->values=copy->values;release(b);return ASTER_OK;
}
AsterStatus css_computed_make_writable(CssComputed *s)
{
    return css_computed_make_writable_groups(s,CSS_VAL_GROUP_ALL_MASK);
}
void css_computed_mark_dirty_groups(CssComputed *s,uint8_t dirty_groups)
{
    if(s && s->value_block){
        s->value_block->dirty_groups|=dirty_groups;
        s->value_block->non_scalar_exact=false;
    }
}
void css_computed_seed_groups(CssComputed *dst,const CssComputed *src,uint8_t clean_mask)
{
    if(!dst || !dst->value_block || !src || !src->value_block)return;
    CssValueBlock *db=dst->value_block;
    const CssValueBlock *sb=src->value_block;
    for(unsigned g=0;g<CSS_VAL_GROUP_COUNT;++g){
        uint8_t bit=(uint8_t)(1u<<g);
        if((clean_mask & bit) && !(sb->dirty_groups & bit)){
            db->group_hash[g]=sb->group_hash[g];
            db->dirty_groups&=(uint8_t)~bit;
        }
    }
}
void css_computed_sync_non_scalar(CssComputed *s)
{
    if(!s || !s->value_block)return;
    CssValueBlock *b=s->value_block;
    uint64_t m0=0,m1=0;
    for(unsigned p=0;p<CSS_CORE_PROPERTY_COUNT;++p){
        if(!css_value_is_scalar(b->values[p].kind)){
            if(p<64)m0|=UINT64_C(1)<<p;else m1|=UINT64_C(1)<<(p-64);
        }
    }
    b->non_scalar_mask[0]=m0;b->non_scalar_mask[1]=m1;b->non_scalar_exact=true;
}
bool css_computed_non_scalar_mask(const CssComputed *s,uint64_t out[2])
{
    if(!s || !s->value_block || !s->value_block->non_scalar_exact)return false;
    out[0]=s->value_block->non_scalar_mask[0];
    out[1]=s->value_block->non_scalar_mask[1];
    return true;
}
static uint32_t hash_group(const CssValueBlock *b,unsigned g,uint64_t *m0,uint64_t *m1,bool clear_scalar);
void css_computed_finalize_groups(CssComputed *s)
{
    if(!s || !s->value_block)return;
    if(!group_tables_ready)init_group_tables();
    CssValueBlock *b=s->value_block;
    uint64_t m0=0,m1=0;
    for(unsigned g=0;g<CSS_VAL_GROUP_COUNT;++g)
        b->group_hash[g]=hash_group(b,g,&m0,&m1,false);
    b->dirty_groups=0;
    b->non_scalar_mask[0]=m0;b->non_scalar_mask[1]=m1;b->non_scalar_exact=true;
}
CssComputedValue *css_computed_mutable_values(CssComputed *s)
{
    assert(s && s->value_block && !s->value_block->pool && s->value_block->references==1);
    return s->value_block->values;
}
static inline uint32_t mix32(uint32_t h,uint32_t v)
{
    h^=v;h*=UINT32_C(16777619);return h;
}
static inline uint64_t mix64(uint64_t h,uint64_t v)
{
    h^=v;h*=UINT64_C(1099511628211);return h^(h>>33);
}
static uint64_t bytes(uint64_t h,const void *data,size_t n)
{
    const unsigned char *p=data;while(n--){h^=*p++;h*=UINT64_C(1099511628211);}return h;
}
static inline uint32_t value_hash32(uint32_t h,const CssComputedValue *v,unsigned depth)
{
    uint32_t hdr=((uint32_t)v->kind)|((uint32_t)v->keyword<<6)|((uint32_t)v->modifier<<22);
    h=mix32(h,hdr);
    if(v->kind==CSS_COMPUTED_KEYWORD || v->kind==CSS_COMPUTED_CURRENT_COLOR)return h;
    if(v->kind==CSS_COMPUTED_NUMBER || v->kind==CSS_COMPUTED_PERCENT){
        uint32_t w[2];memcpy(w,&v->data.number,8);return mix32(mix32(h,w[0]),w[1]);
    }
    if(v->kind==CSS_COMPUTED_COLOR){
        uint32_t w[4];memcpy(w,v->data.color,16);
        return mix32(mix32(mix32(mix32(h,w[0]),w[1]),w[2]),w[3]);
    }
    uint64_t h64=h;
    switch(v->kind){
    case CSS_COMPUTED_FILTER:{
        const CssFilterList *list=v->data.filter;
        for(size_t i=0;i<list->count;++i){
            const AsterFilterOp *op=list->ops+i;
            uint64_t amt=0;memcpy(&amt,&op->amount,sizeof(amt));
            h64=mix64(mix64(h64,(uint64_t)op->kind),amt);
            if(op->kind==ASTER_FILTER_DROP_SHADOW){
                uint64_t ox=0,oy=0,c0=0,c1=0;
                memcpy(&ox,&op->offset_x,sizeof(ox));memcpy(&oy,&op->offset_y,sizeof(oy));
                memcpy(&c0,op->color,8);memcpy(&c1,op->color+2,8);
                h64=mix64(mix64(mix64(mix64(mix64(h64,ox),oy),c0),c1),(uint64_t)op->current_color);}}
        return (uint32_t)(h64^(h64>>32));
    }
    case CSS_COMPUTED_GRID_AREAS:h64=bytes(h64,v->data.grid_areas->serialization.data,v->data.grid_areas->serialization.length);return (uint32_t)(h64^(h64>>32));
    case CSS_COMPUTED_GRID_TRACKS:h64=bytes(h64,v->data.grid_tracks->serialization.data,v->data.grid_tracks->serialization.length);return (uint32_t)(h64^(h64>>32));
    case CSS_COMPUTED_POSITION:h64=css_position_hash(h64,&v->data.position->value);return (uint32_t)(h64^(h64>>32));
    case CSS_COMPUTED_BACKGROUND:h64=v->data.background->hash;return mix32(h,(uint32_t)(h64^(h64>>32)));
    case CSS_COMPUTED_SHADOW:h64=v->data.shadow->hash;return mix32(h,(uint32_t)(h64^(h64>>32)));
    case CSS_COMPUTED_CLIP_SHAPE:h64=css_clip_shape_hash(v->data.clip_shape);return mix32(h,(uint32_t)(h64^(h64>>32)));
    case CSS_COMPUTED_RATIO:{
        uint32_t w[4];memcpy(w,v->data.ratio,16);
        return mix32(mix32(mix32(mix32(h,w[0]),w[1]),w[2]),w[3]);
    }
    case CSS_COMPUTED_TEXT:h64=bytes(h64,v->data.text->data,v->data.text->length);return (uint32_t)(h64^(h64>>32));
    case CSS_COMPUTED_PAIR:
        if(depth<8){h=value_hash32(h,&v->data.pair->x,depth+1);return value_hash32(h,&v->data.pair->y,depth+1);}
        return mix32(h,(uint32_t)(uintptr_t)v->data.pair);
    case CSS_COMPUTED_LENGTH_BLEND:h64=css_length_hash(&v->data.length);return mix32(h,(uint32_t)(h64^(h64>>32)));
    case CSS_COMPUTED_EXPRESSION:h64=css_numeric_hash(v->data.expression);return mix32(h,(uint32_t)(h64^(h64>>32)));
    case CSS_COMPUTED_TRANSFORM:return mix32(h,(uint32_t)(uintptr_t)v->data.transform);
#if SVG_ENABLE
    case CSS_COMPUTED_PAINT:return mix32(h,(uint32_t)(uintptr_t)v->data.paint);
#endif
    default:return h;
    }
}
static inline bool value_equal(const CssComputedValue *a,const CssComputedValue *b,unsigned depth)
{
    if(a->kind!=b->kind || a->keyword!=b->keyword || a->modifier!=b->modifier)return false;
    if(a->kind==CSS_COMPUTED_KEYWORD || a->kind==CSS_COMPUTED_CURRENT_COLOR)return true;
    if(a->kind==CSS_COMPUTED_NUMBER || a->kind==CSS_COMPUTED_PERCENT){
        uint64_t x,y;memcpy(&x,&a->data.number,8);memcpy(&y,&b->data.number,8);return x==y;
    }
    if(a->kind==CSS_COMPUTED_COLOR){
        uint32_t x[4],y[4];memcpy(x,a->data.color,16);memcpy(y,b->data.color,16);
        return x[0]==y[0] && x[1]==y[1] && x[2]==y[2] && x[3]==y[3];
    }
    switch(a->kind){
    case CSS_COMPUTED_FILTER:{
        const CssFilterList *x=a->data.filter,*y=b->data.filter;
        if(x==y)return true;
        if(x->count!=y->count)return false;
        for(size_t i=0;i<x->count;++i){
            const AsterFilterOp *p=x->ops+i,*q=y->ops+i;
            if(p->kind!=q->kind || p->amount!=q->amount)return false;
            if(p->kind==ASTER_FILTER_DROP_SHADOW && (p->offset_x!=q->offset_x || p->offset_y!=q->offset_y ||
                p->current_color!=q->current_color || memcmp(p->color,q->color,sizeof(p->color))))return false;}
        return true;
    }
    case CSS_COMPUTED_GRID_AREAS:{if(a->data.grid_areas==b->data.grid_areas)return true;
        const HtmlBuffer *x=&a->data.grid_areas->serialization,*y=&b->data.grid_areas->serialization;return x->length==y->length && !memcmp(x->data,y->data,x->length);}
    case CSS_COMPUTED_GRID_TRACKS:return a->data.grid_tracks==b->data.grid_tracks || css_grid_tracks_equal(a->data.grid_tracks,b->data.grid_tracks);
    case CSS_COMPUTED_POSITION:return a->data.position==b->data.position || css_position_equal(&a->data.position->value,&b->data.position->value);
    case CSS_COMPUTED_BACKGROUND:return a->data.background==b->data.background || css_background_equal(a->data.background,b->data.background);
    case CSS_COMPUTED_SHADOW:return a->data.shadow==b->data.shadow || css_shadow_equal(a->data.shadow,b->data.shadow);
    case CSS_COMPUTED_CLIP_SHAPE:return a->data.clip_shape==b->data.clip_shape || css_clip_shape_equal(a->data.clip_shape,b->data.clip_shape);
    case CSS_COMPUTED_RATIO:{
        uint64_t x[2],y[2];memcpy(x,a->data.ratio,16);memcpy(y,b->data.ratio,16);return x[0]==y[0] && x[1]==y[1];
    }
    case CSS_COMPUTED_TEXT:return a->data.text==b->data.text || (a->data.text->length==b->data.text->length && !memcmp(a->data.text->data,b->data.text->data,a->data.text->length));
    case CSS_COMPUTED_PAIR:return a->data.pair==b->data.pair || (depth<8 && value_equal(&a->data.pair->x,&b->data.pair->x,depth+1) && value_equal(&a->data.pair->y,&b->data.pair->y,depth+1));
    case CSS_COMPUTED_LENGTH_BLEND:return css_length_equal(&a->data.length,&b->data.length);
    case CSS_COMPUTED_EXPRESSION:return a->data.expression==b->data.expression || css_numeric_equal(a->data.expression,b->data.expression);
    case CSS_COMPUTED_TRANSFORM:return a->data.transform==b->data.transform;
#if SVG_ENABLE
    case CSS_COMPUTED_PAINT:{const SvgComputedPaint *x=a->data.paint,*y=b->data.paint;
        return x==y || (x && y && x->length==y->length && x->has_fallback==y->has_fallback && !memcmp(x->url,y->url,x->length) && value_equal(&x->fallback,&y->fallback,depth+1));}
#endif
    default:return true;
    }
}
static uint32_t hash_group(const CssValueBlock *b,unsigned g,uint64_t *m0,uint64_t *m1,bool clear_scalar)
{
    uint8_t n=group_counts[g];
    const uint8_t *props=group_lists[g];
    uint32_t gh=UINT32_C(2166136261)^g;
    for(uint8_t i=0;i<n;++i){
        unsigned p=props[i];
        const CssComputedValue *v=b->values+p;
        gh=value_hash32(gh,v,0);
        if(!css_value_is_scalar(v->kind)){if(p<64)*m0|=UINT64_C(1)<<p;else *m1|=UINT64_C(1)<<(p-64);}
        else if(clear_scalar){if(p<64)*m0&=~(UINT64_C(1)<<p);else *m1&=~(UINT64_C(1)<<(p-64));}
    }
    return gh;
}
void css_computed_intern(CssComputed *s,CssValuePool *pool)
{
    CssValueBlock *b=s->value_block;if(b->pool==pool)return;
    assert(!b->pool && (!pool->owner || pool->owner==s->owner));pool->owner=s->owner;
    if(!group_tables_ready)init_group_tables();
    uint8_t dirty=b->dirty_groups;
    uint64_t m0=b->non_scalar_exact?b->non_scalar_mask[0]:0;
    uint64_t m1=b->non_scalar_exact?b->non_scalar_mask[1]:0;
    bool build_mask=!b->non_scalar_exact;
    for(unsigned g=0;g<CSS_VAL_GROUP_COUNT;++g){
        if(!(dirty & (1u<<g)) && !build_mask)continue;
        if(dirty & (1u<<g)){
            b->group_hash[g]=hash_group(b,g,&m0,&m1,!build_mask);
        }else if(build_mask){
            uint8_t n=group_counts[g];
            const uint8_t *props=group_lists[g];
            for(uint8_t i=0;i<n;++i){
                unsigned p=props[i];
                if(!css_value_is_scalar(b->values[p].kind)){if(p<64)m0|=UINT64_C(1)<<p;else m1|=UINT64_C(1)<<(p-64);}
            }
        }
    }
    b->dirty_groups=0;
    b->non_scalar_mask[0]=m0;b->non_scalar_mask[1]=m1;b->non_scalar_exact=true;
    uint32_t h=UINT32_C(2166136261);
    h=mix32(mix32(mix32(mix32(h,b->group_hash[0]),b->group_hash[1]),b->group_hash[2]),b->group_hash[3]);
    h^=h>>16;
    uint64_t hash=(uint64_t)h;
    size_t slot=h&(CSS_VALUE_POOL_BUCKETS-1);
    for(CssValueBlock *other=pool->buckets[slot];other;other=other->next){
        if(other->hash!=hash ||
           other->group_hash[0]!=b->group_hash[0] || other->group_hash[1]!=b->group_hash[1] ||
           other->group_hash[2]!=b->group_hash[2] || other->group_hash[3]!=b->group_hash[3])continue;
        unsigned p=0;
        while(p<CSS_CORE_PROPERTY_COUNT && value_equal(b->values+p,other->values+p,0))++p;
        if(p==CSS_CORE_PROPERTY_COUNT){++other->references;s->value_block=other;s->values=other->values;release(b);return;}
    }
    b->hash=hash;b->pool=pool;b->link=pool->buckets+slot;b->next=*b->link;
    if(b->next)b->next->link=&b->next;*b->link=b;++pool->count;
}
AsterStatus css_computed_set_vis_pe(CssComputed *s,CssValuePool *pool,bool ch_vis,CssComputedValue vis,bool ch_pe,CssComputedValue pe,bool allow_intern)
{
    CssValueBlock *b=s->value_block;assert(b);
    if(!group_tables_ready)init_group_tables();
    /* Zero-alloc pool probe: when updating only scalar visibility/pointer-events
     * on an already-interned block, check whether the target block is already in
     * the value pool before cloning 3.5 KB of CssComputedValue entries. */
    if(allow_intern && pool && b->pool==pool && !b->dirty_groups){
        uint8_t n=group_counts[CSS_VAL_GROUP_INHERITED];
        const uint8_t *props=group_lists[CSS_VAL_GROUP_INHERITED];
        uint32_t gh1=UINT32_C(2166136261)^CSS_VAL_GROUP_INHERITED;
        for(uint8_t i=0;i<n;++i){
            unsigned p=props[i];
            const CssComputedValue *v=(ch_vis && p==CSS_VISIBILITY)?&vis:
                                      (ch_pe && p==CSS_POINTER_EVENTS)?&pe:
                                      (b->values+p);
            gh1=value_hash32(gh1,v,0);
        }
        uint32_t h=UINT32_C(2166136261);
        h=mix32(mix32(mix32(mix32(h,b->group_hash[0]),gh1),b->group_hash[2]),b->group_hash[3]);
        h^=h>>16;
        uint64_t hash=(uint64_t)h;
        size_t slot=h&(CSS_VALUE_POOL_BUCKETS-1);
        for(CssValueBlock *other=pool->buckets[slot];other;other=other->next){
            if(other->hash!=hash ||
               other->group_hash[0]!=b->group_hash[0] || other->group_hash[1]!=gh1 ||
               other->group_hash[2]!=b->group_hash[2] || other->group_hash[3]!=b->group_hash[3])continue;
            unsigned p=0;
            while(p<CSS_CORE_PROPERTY_COUNT){
                const CssComputedValue *want=(ch_vis && p==CSS_VISIBILITY)?&vis:
                                             (ch_pe && p==CSS_POINTER_EVENTS)?&pe:
                                             (b->values+p);
                if(!value_equal(want,other->values+p,0))break;
                ++p;
            }
            if(p==CSS_CORE_PROPERTY_COUNT){
                ++other->references;s->value_block=other;s->values=other->values;release(b);
                return ASTER_OK;
            }
        }
    }
    bool was_exact=b->non_scalar_exact;
    uint64_t m0=b->non_scalar_mask[0],m1=b->non_scalar_mask[1];
    AsterStatus status=css_computed_make_writable_groups(s,(uint8_t)(1u<<CSS_VAL_GROUP_INHERITED));
    if(status!=ASTER_OK)return status;
    CssValueBlock *nb=s->value_block;
    if(ch_vis)nb->values[CSS_VISIBILITY]=vis;
    if(ch_pe)nb->values[CSS_POINTER_EVENTS]=pe;
    if(was_exact){
        nb->non_scalar_mask[0]=m0;
        nb->non_scalar_mask[1]=m1;
        nb->non_scalar_exact=true;
    }
    if(allow_intern && pool)css_computed_intern(s,pool);
    return ASTER_OK;
}
bool css_computed_value_equal(const CssComputedValue *a,const CssComputedValue *b)
{return value_equal(a,b,0);}
void css_value_pool_clear(CssValuePool *pool)
{
    for(unsigned i=0;i<CSS_VALUE_POOL_BUCKETS;++i)while(pool->buckets[i])unlink_block(pool->buckets[i]);
    pool->owner=NULL;
}
