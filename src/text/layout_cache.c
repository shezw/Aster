/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include "layout_cache.h"
struct TextLayoutCache {
    TextLayoutCache *next,*prev,*bucket_next;
    AsterTextLayout *layout;
    uint64_t hash;
    size_t length,charged;
    unsigned char key[];
};
typedef struct {
    uint64_t hash;
    size_t length,capacity;
    unsigned char *write;
    const unsigned char *compare;
    bool valid,equal;
} Key;
static void bytes(Key *k,const void *data,size_t n)
{
    if(!k->valid)return;
    if(n>k->capacity-k->length || (n && !data)){k->valid=false;return;}
    const unsigned char *p=data;
    if(k->write){if(n)memcpy(k->write+k->length,p,n);}
    else if(k->compare){if(n && memcmp(k->compare+k->length,p,n))k->equal=false;}
    else for(size_t i=0;i<n;++i){k->hash^=p[i];k->hash*=UINT64_C(1099511628211);}
    k->length+=n;
}
#define FIELD(k,v) bytes(k,&(v),sizeof(v))
static void style(Key *k,const AsterTextStyle *s)
{
    FIELD(k,s->size);FIELD(k,s->max_width);FIELD(k,s->line_height);FIELD(k,s->direction);FIELD(k,s->align);FIELD(k,s->first_line_indent);
    unsigned flags=s->line_height_set | (s->trim_spaces<<1) | (s->nowrap<<2) |
        (s->caret_mapping<<3) | (s->pixel_metrics<<4) | ((s->object!=NULL)<<5) | (s->single_line<<6) | (s->synthetic_bold<<7);
    FIELD(k,flags);
    if(s->object){FIELD(k,s->object->advance);FIELD(k,s->object->ascent);FIELD(k,s->object->descent);}
    FIELD(k,s->font_count);
    if(s->font_count>32 || (s->font_count && !s->fonts)){k->valid=false;return;}
    bytes(k,s->fonts,s->font_count*sizeof(*s->fonts));
    const char *language=s->language?s->language:"und";size_t n=strlen(language);FIELD(k,n);bytes(k,language,n);
}
static void key(Key *k,const char *text,size_t length,const AsterTextStyle *paragraph,
    const AsterTextSpan *spans,size_t count,const TextHiddenRange *hidden,size_t hidden_count)
{
    FIELD(k,length);bytes(k,text,length);style(k,paragraph);FIELD(k,count);
    for(size_t i=0;i<count && k->valid;++i){const AsterTextSpan *s=&spans[i];
        FIELD(k,s->begin);FIELD(k,s->end);FIELD(k,s->kind);FIELD(k,s->advance);FIELD(k,s->break_shaping);style(k,&s->style);}
    FIELD(k,hidden_count);
    for(size_t i=0;i<hidden_count && k->valid;++i){FIELD(k,hidden[i].begin);FIELD(k,hidden[i].end);}
}
#undef FIELD
static void unlink_lru(AsterText *t,TextLayoutCache *e)
{
    if(e->prev)e->prev->next=e->next;else t->layout_first=e->next;
    if(e->next)e->next->prev=e->prev;else t->layout_last=e->prev;
}
static void newest(AsterText *t,TextLayoutCache *e)
{
    e->prev=NULL;e->next=t->layout_first;
    if(e->next)e->next->prev=e;else t->layout_last=e;t->layout_first=e;
}
static void evict(AsterText *t,TextLayoutCache *e)
{
    TextLayoutCache **p=&t->layout_buckets[e->hash%128];while(*p!=e)p=&(*p)->bucket_next;*p=e->bucket_next;
    unlink_lru(t,e);t->layout_bytes-=e->charged;aster_text_layout_destroy(e->layout);aster_free(t->owner,e);
}
void text_layout_cache_trim(AsterText *t)
{if(t){while(t->layout_last)evict(t,t->layout_last);}}
void text_layout_cache_clear(AsterText *t)
{if(t){while(t->layout_last)evict(t,t->layout_last);memset(t->intrinsic_cache,0,sizeof(t->intrinsic_cache));
#if !MCU_OPTIMIZE
memset(t->shape_cache,0,sizeof(t->shape_cache));
#endif
}}
TextLayoutCacheStats text_layout_cache_stats(const AsterText *t)
{return t?(TextLayoutCacheStats){t->layout_bytes,t->layout_limit,t->layout_hits,t->layout_misses}:(TextLayoutCacheStats){0};}
void text_layout_cache_limit(AsterText *t,size_t limit)
{if(t){t->layout_limit=limit;while(t->layout_bytes>limit)evict(t,t->layout_last);}}
AsterTextLayout *text_layout_cache_get(AsterText *t,const char *text,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t count,const TextHiddenRange *hidden,size_t hidden_count)
{
    if(!t->layout_limit)return NULL;
    Key k={.hash=UINT64_C(14695981039346656037),.capacity=16384,.valid=true,.equal=true};
    key(&k,text,length,paragraph,spans,count,hidden,hidden_count);
    if(k.valid)for(TextLayoutCache *e=t->layout_buckets[k.hash%128];e;e=e->bucket_next){
        if(e->hash!=k.hash || e->length!=k.length)continue;
        Key comparison={.compare=e->key,.capacity=e->length,.valid=true,.equal=true};
        key(&comparison,text,length,paragraph,spans,count,hidden,hidden_count);
        if(!comparison.valid || !comparison.equal || comparison.length!=e->length)continue;
        unlink_lru(t,e);newest(t,e);++e->layout->references;++t->layout_hits;return e->layout;
    }
    ++t->layout_misses;return NULL;
}
void text_layout_cache_put(AsterText *t,const char *text,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t count,const TextHiddenRange *hidden,size_t hidden_count,AsterTextLayout *l)
{
    if(!t->layout_limit)return;
    Key k={.hash=UINT64_C(14695981039346656037),.capacity=16384,.valid=true};
    key(&k,text,length,paragraph,spans,count,hidden,hidden_count);if(!k.valid)return;
    size_t charged=sizeof(TextLayoutCache)+k.length+sizeof(AsterAllocation)+sizeof(*l)+sizeof(AsterAllocation);
    if(l->glyphs)charged+=l->capacity*sizeof(*l->glyphs)+sizeof(AsterAllocation);
    if(l->lines)charged+=l->line_capacity*sizeof(*l->lines)+sizeof(AsterAllocation);
    if(l->carets)charged+=sizeof(*l->carets)+l->carets->count*sizeof(*l->carets->cells)+sizeof(AsterAllocation);
    if(charged>t->layout_limit)return;
    while(t->layout_bytes>t->layout_limit-charged)evict(t,t->layout_last);
    TextLayoutCache *e=aster_allocate(t->owner,sizeof(*e)+k.length);if(!e)return;
    *e=(TextLayoutCache){.hash=k.hash,.length=k.length,.charged=charged,.layout=l};
    Key write={.write=e->key,.capacity=k.length,.valid=true};key(&write,text,length,paragraph,spans,count,hidden,hidden_count);
    e->bucket_next=t->layout_buckets[k.hash%128];t->layout_buckets[k.hash%128]=e;
    newest(t,e);t->layout_bytes+=charged;++l->references;
}
