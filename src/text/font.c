/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include "layout_cache.h"
#include <limits.h>
#if MCU_OPTIMIZE
#include FT_ADVANCES_H
#endif
static size_t stream_page_bucket(uint32_t font_id,uint64_t page)
{
    uint64_t h=(page*UINT64_C(11400714819323198485))^((uint64_t)font_id*UINT64_C(2654435761));
    return (size_t)((h^(h>>32))&(ASTER_FONT_PAGE_BUCKETS-1u));
}
static void stream_page_unlink_lru(AsterText *t,FontStreamPage *p)
{
    if(p->prev)p->prev->next=p->next;else t->stream_first=p->next;
    if(p->next)p->next->prev=p->prev;else t->stream_last=p->prev;
}
static void stream_page_newest(AsterText *t,FontStreamPage *p)
{
    p->prev=NULL;p->next=t->stream_first;
    if(p->next)p->next->prev=p;else t->stream_last=p;
    t->stream_first=p;
}
static void stream_page_unlink_bucket(AsterText *t,FontStreamPage *p)
{
    if(!p->in_use)return;
    size_t b=stream_page_bucket(p->font_id,p->page);
    FontStreamPage **slot=&t->stream_buckets[b];
    while(*slot && *slot!=p)slot=&(*slot)->bucket_next;
    if(*slot)*slot=p->bucket_next;
    p->bucket_next=NULL;
    p->in_use=false;
    p->valid=0;
}
void text_stream_cache_clear(AsterText *t)
{
    if(!t)return;
    aster_free(t->owner,t->stream_pool);
    t->stream_pool=NULL;
    t->stream_capacity=0;
    t->stream_first=t->stream_last=NULL;
    memset(t->stream_buckets,0,sizeof(t->stream_buckets));
}
void text_stream_cache_remove_font(AsterText *t,uint32_t font_id)
{
    if(!t || !t->stream_pool)return;
    for(size_t i=0;i<t->stream_capacity;++i){
        FontStreamPage *p=&t->stream_pool[i];
        if(p->in_use && p->font_id==font_id){
            stream_page_unlink_bucket(t,p);
            /* Move invalidated slot to LRU tail for immediate reuse. */
            if(p!=t->stream_last){
                stream_page_unlink_lru(t,p);
                p->next=NULL;p->prev=t->stream_last;
                if(p->prev)p->prev->next=p;else t->stream_first=p;
                t->stream_last=p;
            }
        }
    }
}
static size_t font_cache_budget(Aster *owner,AsterFontCacheTier tier)
{
    if(tier==ASTER_FONT_CACHE_DEFAULT)
        tier=MCU_OPTIMIZE?ASTER_FONT_CACHE_LOW:ASTER_FONT_CACHE_MEDIUM;
    if(tier==ASTER_FONT_CACHE_NONE)return 0;
    size_t mem=aster_memory_stats(owner).limit_bytes;
    if(!mem)mem=(size_t)64*1024*1024;
    size_t budget=0,lo=0,hi=0;
    if(tier==ASTER_FONT_CACHE_LOW){budget=mem/1024;lo=32*1024;hi=64*1024;}
    else if(tier==ASTER_FONT_CACHE_HIGH){budget=(mem/200)*3;lo=512*1024;hi=1024*1024;}
    else {budget=mem/256;lo=128*1024;hi=256*1024;}
    if(budget<lo)budget=lo;
    if(budget>hi)budget=hi;
    if(mem/8<budget)budget=mem/8;
    return budget;
}
void aster_text_set_font_cache_tier(AsterText *t,AsterFontCacheTier tier)
{
    if(!t)return;
    if(tier<ASTER_FONT_CACHE_DEFAULT || tier>ASTER_FONT_CACHE_HIGH)tier=ASTER_FONT_CACHE_DEFAULT;
    t->stream_tier=tier;
    text_stream_cache_clear(t);
    size_t budget=font_cache_budget(t->owner,tier);
    size_t cap=budget/sizeof(FontStreamPage);
    if(!cap)return;
    FontStreamPage *pool=aster_allocate(t->owner,cap*sizeof(*pool));
    if(!pool)return;
    memset(pool,0,cap*sizeof(*pool));
    t->stream_pool=pool;
    t->stream_capacity=cap;
    for(size_t i=0;i<cap;++i){
        pool[i].prev=i?&pool[i-1]:NULL;
        pool[i].next=(i+1<cap)?&pool[i+1]:NULL;
    }
    t->stream_first=&pool[0];
    t->stream_last=&pool[cap-1];
}
AsterStatus aster_text_parse_font_cache_tier(const char *name,AsterFontCacheTier *out)
{
    if(!name || !out)return ASTER_INVALID;
    if(!strcmp(name,"default")){*out=ASTER_FONT_CACHE_DEFAULT;return ASTER_OK;}
    if(!strcmp(name,"none")){*out=ASTER_FONT_CACHE_NONE;return ASTER_OK;}
    if(!strcmp(name,"low")){*out=ASTER_FONT_CACHE_LOW;return ASTER_OK;}
    if(!strcmp(name,"medium")){*out=ASTER_FONT_CACHE_MEDIUM;return ASTER_OK;}
    if(!strcmp(name,"high")){*out=ASTER_FONT_CACHE_HIGH;return ASTER_OK;}
    return ASTER_INVALID;
}
static FontStreamPage *stream_page_find(AsterText *t,uint32_t font_id,uint64_t page)
{
    size_t b=stream_page_bucket(font_id,page);
    for(FontStreamPage *p=t->stream_buckets[b];p;p=p->bucket_next){
        if(p->font_id==font_id && p->page==page){
            if(p!=t->stream_first){stream_page_unlink_lru(t,p);stream_page_newest(t,p);}
            return p;
        }
    }
    return NULL;
}
static AsterStatus font_backend_read(AsterFont *f,uint64_t offset,void *buffer,size_t count,size_t *got)
{
    if(f->host_stream.read){
        *got=0;
        return f->host_stream.read(f->host_stream.context,offset,buffer,count,got);
    }
    AsterStatus status=aster_resource_seek(f->resource,offset);
    if(status!=ASTER_OK)return status;
    if(!count){*got=0;return ASTER_OK;}
    return aster_resource_read(f->resource,buffer,count,got);
}
static unsigned long font_read_direct(AsterFont *f,unsigned long offset,unsigned char *buffer,unsigned long count)
{
    if(!count){
        if(!f->host_stream.read){
            AsterStatus st=aster_resource_seek(f->resource,offset);
            if(st!=ASTER_OK){f->io_status=st;return 1;}
        }
        return 0;
    }
    size_t got=0;
    AsterStatus status=font_backend_read(f,(uint64_t)offset,buffer,(size_t)count,&got);
    if(status!=ASTER_OK && status!=ASTER_EOF){f->io_status=status;return 0;}
    return (unsigned long)got;
}
static unsigned long font_read(FT_Stream stream,unsigned long offset,unsigned char *buffer,unsigned long count)
{
    AsterFont *f=stream->descriptor.pointer;
    if(f->memory){
        if(offset>f->memory_size){f->io_status=ASTER_CORRUPT;return count?0:1;}
        size_t got=f->memory_size-offset;if(got>count)got=count;
        if(got)memcpy(buffer,f->memory+offset,got);return (unsigned long)got;
    }
    if(!count){
        if((uint64_t)offset>f->file_size){f->io_status=ASTER_CORRUPT;return 1;}
        return 0;
    }
    if((uint64_t)offset>=f->file_size)return 0;
    AsterText *t=f->text;
    if(!t || !t->stream_pool || !t->stream_capacity || count>ASTER_FONT_PAGE_SIZE*2u)
        return font_read_direct(f,offset,buffer,count);

    uint64_t remaining=f->file_size-(uint64_t)offset;
    size_t want=(size_t)((uint64_t)count<remaining?(uint64_t)count:remaining);
    size_t copied=0;
    while(copied<want){
        uint64_t pos=(uint64_t)offset+copied;
        uint64_t page_idx=pos>>ASTER_FONT_PAGE_SHIFT;
        size_t in_page=(size_t)(pos&(ASTER_FONT_PAGE_SIZE-1u));
        size_t take=ASTER_FONT_PAGE_SIZE-in_page;
        if(take>want-copied)take=want-copied;

        FontStreamPage *p=stream_page_find(t,f->id,page_idx);
        if(!p){
            uint64_t page_off=page_idx<<ASTER_FONT_PAGE_SHIFT;
            uint64_t avail=f->file_size-page_off;
            size_t page_want=(size_t)(avail<ASTER_FONT_PAGE_SIZE?avail:ASTER_FONT_PAGE_SIZE);
            /* Reuse the LRU tail slot in-place: zero heap allocations during font I/O. */
            p=t->stream_last;
            stream_page_unlink_bucket(t,p);
            size_t got=0;
            AsterStatus st=font_backend_read(f,page_off,p->data,page_want,&got);
            if((st!=ASTER_OK && st!=ASTER_EOF) || !got){
                if(st!=ASTER_OK && st!=ASTER_EOF)f->io_status=st;
                return (unsigned long)copied;
            }
            p->font_id=f->id;p->page=page_idx;p->valid=got;p->in_use=true;
            size_t b=stream_page_bucket(f->id,page_idx);
            p->bucket_next=t->stream_buckets[b];t->stream_buckets[b]=p;
            if(p!=t->stream_first){stream_page_unlink_lru(t,p);stream_page_newest(t,p);}
        }
        if(in_page>=p->valid)break;
        size_t can=p->valid-in_page;
        if(take>can)take=can;
        memcpy(buffer+copied,p->data+in_page,take);
        copied+=take;
        if(take<ASTER_FONT_PAGE_SIZE-in_page && copied<want && p->valid<ASTER_FONT_PAGE_SIZE)break;
    }
    return (unsigned long)copied;
}
void aster_font_dispose(AsterText *t,AsterFont *f)
{
    uint32_t id=f->id;
#if !MCU_OPTIMIZE
    if(f->hb)hb_font_destroy(f->hb);
    if(f->hb_base)hb_font_destroy(f->hb_base);
    memset(t->shape_cache,0,sizeof(t->shape_cache));
#endif
    if(f->face)FT_Done_Face(f->face);
    astf_unload(t->owner,&f->astf);
    text_stream_cache_remove_font(t,id);
    aster_resource_close(f->resource);
    if(f->host_stream.close)f->host_stream.close(f->host_stream.context);
    aster_free(t->owner,f->memory);aster_free(t->owner,f->ranges);
    for(size_t i=0;i<256;++i)if(t->cmap_cache[i].valid && t->cmap_cache[i].font_id==id)t->cmap_cache[i].valid=0;
    memset(f,0,sizeof(*f));f->id=id;f->text=t;
}
static AsterStatus options(AsterText *t,AsterFont *f,const AsterFontOptions *config)
{
    f->fallback=!config || config->fallback;
    if(!config || !config->range_count)return ASTER_OK;
    if(!config->ranges || config->range_count>256)return ASTER_INVALID;
    for(size_t i=0;i<config->range_count;++i)
        if(config->ranges[i].first>config->ranges[i].last || config->ranges[i].last>0x10ffff)return ASTER_INVALID;
    f->ranges=aster_allocate(t->owner,config->range_count*sizeof(*f->ranges));if(!f->ranges)return ASTER_NOMEM;
    for(size_t i=0;i<config->range_count;++i){
        AsterFontRange range=config->ranges[i];size_t j=i;
        while(j && f->ranges[j-1].first>range.first){f->ranges[j]=f->ranges[j-1];--j;}
        f->ranges[j]=range;
    }
    size_t n=0;
    for(size_t i=0;i<config->range_count;++i){AsterFontRange range=f->ranges[i];
        if(n && range.first<=f->ranges[n-1].last+1){if(range.last>f->ranges[n-1].last)f->ranges[n-1].last=range.last;}
        else f->ranges[n++]=range;
    }
    f->range_count=n;return ASTER_OK;
}
static bool allowed(const AsterFont *f,uint32_t cp)
{
    if(!f->range_count)return true;
    size_t first=0,last=f->range_count;
    while(first<last){size_t mid=first+(last-first)/2;if(f->ranges[mid].last<cp)first=mid+1;else last=mid;}
    return first<f->range_count && f->ranges[first].first<=cp;
}
#if MCU_OPTIMIZE
AsterStatus text_nominal_glyph(AsterText *t,AsterFont *font,uint32_t cp,TextNominalGlyph *out)
{
    if(font->astf.header && cp>=ASTF_ASCII_FIRST && cp<=ASTF_ASCII_LAST && allowed(font,cp)){
        const AstfFace *sf=astf_find_face_any_weight(&font->astf,font->size);
        if(sf){
            const AstfGlyph *ag=&sf->glyphs[cp-ASTF_ASCII_FIRST];
            *out=(TextNominalGlyph){.codepoint=cp,.font=font->id,.glyph=ag->glyph_id,
                .size_key=font->size+1,.advance_26_6=ag->advance_26_6};
            return ASTER_OK;
        }
    }
    unsigned slot=(cp+font->id*11u+(unsigned)(font->size>>6)*7u)%128;
    TextNominalGlyph *entry=&t->nominal[slot];
    int size_key=font->size+1; /* Zero denotes an empty entry, including for CSS size 0. */
    if(entry->size_key!=size_key || entry->font!=font->id || entry->codepoint!=cp) {
        FT_Fixed advance=0;
        FT_UInt glyph=allowed(font,cp)?FT_Get_Char_Index(font->face,cp):0;
        FT_Error error=FT_Get_Advance(font->face,glyph,FT_LOAD_NO_HINTING|FT_LOAD_NO_BITMAP,&advance);
        if(error || font->io_status!=ASTER_OK || t->scope.failed)
            return aster_text_error(t,ASTER_CORRUPT);
        *entry=(TextNominalGlyph){.codepoint=cp,.font=font->id,.glyph=glyph,.size_key=size_key,
            .advance_26_6=(int)(((int64_t)advance+512)/1024)};
    }
    *out=*entry;
    return ASTER_OK;
}
#else
static hb_bool_t nominal(hb_font_t *font,void *data,hb_codepoint_t cp,hb_codepoint_t *glyph,void *context)
{
    (void)context;*glyph=0;
    return allowed(data,cp) && hb_font_get_nominal_glyph(hb_font_get_parent(font),cp,glyph);
}
static hb_bool_t variation(hb_font_t *font,void *data,hb_codepoint_t cp,hb_codepoint_t selector,hb_codepoint_t *glyph,void *context)
{
    (void)context;*glyph=0;
    return allowed(data,cp) && hb_font_get_variation_glyph(hb_font_get_parent(font),cp,selector,glyph);
}
static void restrict_shaping(AsterFont *f)
{
    if(!f->range_count)return;
    f->hb_base=f->hb;f->hb=hb_font_create_sub_font(f->hb_base);
    hb_font_funcs_t *funcs=hb_font_funcs_create();
    hb_font_funcs_set_nominal_glyph_func(funcs,nominal,NULL,NULL);
    hb_font_funcs_set_variation_glyph_func(funcs,variation,NULL,NULL);
    hb_font_funcs_make_immutable(funcs);hb_font_set_funcs(f->hb,funcs,f,NULL);hb_font_funcs_destroy(funcs);
}
AsterStatus aster_font_rebuild(AsterText *t,AsterFont *f)
{
    if(f->hb)hb_font_destroy(f->hb);if(f->hb_base)hb_font_destroy(f->hb_base);
    f->hb_base=NULL;f->hb=hb_ft_font_create_referenced(f->face);f->shaping_invalid=true;f->size=-1;
    if(f->hb && f->hb!=hb_font_get_empty()){
        hb_ft_font_set_load_flags(f->hb,FT_LOAD_NO_HINTING|FT_LOAD_NO_BITMAP);restrict_shaping(f);}
    if(!f->hb || f->hb==hb_font_get_empty() || t->scope.failed)return ASTER_NOMEM;
    f->shaping_invalid=false;return ASTER_OK;
}
#endif
static AsterStatus add(AsterText *t,const char *path,const void *bytes,size_t length,
                       const AsterFontStream *host_stream,const AsterFontOptions *config,uint32_t *id)
{
    if(id)*id=UINT32_MAX;
    if(!t)return ASTER_INVALID;
    if(host_stream){
        if(!host_stream->read || !host_stream->size || host_stream->size>ULONG_MAX)return ASTER_INVALID;
    }else if((path && !*path) || (!path && (!bytes || !length))){
        return ASTER_INVALID;
    }
    if(t->owner->closed)return ASTER_CLOSED;
    if(length>ULONG_MAX)return ASTER_LIMIT;
    AsterFont *f=NULL;
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)if(!t->fonts[i].face && t->fonts[i].id!=UINT32_MAX){f=&t->fonts[i];break;}
    if(!f)return ASTER_LIMIT;
    f->size=-1;AsterStatus status=options(t,f,config);uint64_t size=length;
    FT_Long face_index=0;
    if(status==ASTER_OK && host_stream){
        f->host_stream=*host_stream;
        f->host_stream.close=NULL; /* Transfer close ownership only after registration succeeds. */
        f->file_size=host_stream->size;
        size=host_stream->size;
        face_index=(FT_Long)host_stream->face_index;
    }else if(status==ASTER_OK && path){
        status=aster_resource_open(t->owner,path,&f->resource);
        if(status==ASTER_OK){size=aster_resource_size(f->resource);
            if(size>ULONG_MAX || !size)status=ASTER_CORRUPT;
            else {f->file_size=size;status=aster_resource_seek(f->resource,size-1);}}
    }else if(status==ASTER_OK){
        f->memory=aster_allocate(t->owner,length);
        if(!f->memory)status=ASTER_NOMEM;
        else {memcpy(f->memory,bytes,length);f->memory_size=length;}
    }
    t->scope.failed=false;AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    if(status==ASTER_OK){
        f->stream=(FT_StreamRec){.size=(unsigned long)size,.descriptor={.pointer=f},.read=font_read};
        FT_Open_Args args={.flags=FT_OPEN_STREAM,.stream=&f->stream};
        FT_Error error=FT_Open_Face(t->library,&args,face_index,&f->face);
        if(!error)error=FT_Select_Charmap(f->face,FT_ENCODING_UNICODE);
#if !MCU_OPTIMIZE
        if(!error)status=aster_font_rebuild(t,f);
#endif
        if(error || status!=ASTER_OK || t->scope.failed)
            status=t->scope.failed || status==ASTER_NOMEM?ASTER_NOMEM:f->io_status!=ASTER_OK?f->io_status:ASTER_CORRUPT;
        else {
            if(host_stream)f->host_stream.close=host_stream->close;
            text_layout_cache_clear(t);++t->font_count;if(id)*id=f->id;
        }
    }
    if(status!=ASTER_OK)aster_font_dispose(t,f);
    aster_vendor_leave(previous);
    if(status==ASTER_OK && path){
        AsterStatus astf_st=astf_load_sidecar(t->owner,path,&f->astf);
        if(astf_st!=ASTER_OK){
            AsterVendorScope *prev2=aster_vendor_enter(&t->scope);
            aster_font_dispose(t,f);
            aster_vendor_leave(prev2);
            --t->font_count;
            if(id)*id=UINT32_MAX;
            return astf_st;
        }
    }
    return status;
}
AsterStatus aster_text_add_font(AsterText *t,const char *path,uint32_t *id)
{return add(t,path,NULL,0,NULL,NULL,id);}
AsterStatus aster_text_add_font_source(AsterText *t,const char *path,const AsterFontOptions *config,uint32_t *id)
{return add(t,path,NULL,0,NULL,config,id);}
AsterStatus aster_text_add_font_memory(AsterText *t,const void *bytes,size_t length,const AsterFontOptions *config,uint32_t *id)
{return add(t,NULL,bytes,length,NULL,config,id);}
AsterStatus aster_text_add_font_stream(AsterText *t,const AsterFontStream *stream,const AsterFontOptions *config,uint32_t *id)
{return add(t,NULL,NULL,0,stream,config,id);}
bool aster_text_font_present(const AsterText *t,uint32_t id)
{return t && t->fonts[id&31u].face && t->fonts[id&31u].id==id;}
AsterStatus aster_text_font_at(const AsterText *t,size_t index,uint32_t *id)
{
    if(!t || !id)return ASTER_INVALID;
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)if(t->fonts[i].face){if(!index--){*id=t->fonts[i].id;return ASTER_OK;}}
    *id=UINT32_MAX;return ASTER_NOT_FOUND;
}
AsterStatus aster_text_remove_font(AsterText *t,uint32_t id)
{
    if(!t)return ASTER_INVALID;if(t->owner->closed)return ASTER_CLOSED;
    AsterFont *f=aster_font(t,id);if(!f)return ASTER_NOT_FOUND;
    text_layout_cache_clear(t);
    for(AsterTextLayout *l=t->layouts;l;l=l->next)
        for(size_t i=0;i<l->metrics.glyphs;++i)if(l->glyphs[i].font==id)return ASTER_BUSY;
    text_glyph_cache_remove_font(t,id);
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);aster_font_dispose(t,f);aster_vendor_leave(previous);
    /* Reserve the two glyph sentinel values; exhausted slots are retired. */
    f->id=id<UINT32_MAX-63?id+32:UINT32_MAX;--t->font_count;return ASTER_OK;
}
bool aster_font_covers(AsterText *t,AsterFont *f,uint32_t cp)
{
    if(!allowed(f,cp))return false;
    if(f->astf.header && cp>=ASTF_ASCII_FIRST && cp<=ASTF_ASCII_LAST)
        return f->astf.faces[0].glyphs[cp-ASTF_ASCII_FIRST].glyph_id!=0;
    if(cp<128){
        uint64_t bit=UINT64_C(1)<<(cp&63u);
        unsigned w=cp>>6;
        if(f->ascii_known[w]&bit)return (f->ascii_covered[w]&bit)!=0;
        bool has=FT_Get_Char_Index(f->face,cp)!=0;
        if(f->io_status==ASTER_OK && !t->scope.failed){
            f->ascii_known[w]|=bit;
            if(has)f->ascii_covered[w]|=bit;
        }
        return has;
    }
    unsigned slot=((cp*2654435761u)^(f->id*40503u))&255u;
    TextCmapCache *e=&t->cmap_cache[slot];
    if(e->valid && e->font_id==f->id && e->cp==cp)return e->covered!=0;
    bool has=FT_Get_Char_Index(f->face,cp)!=0;
    if(f->io_status==ASTER_OK && !t->scope.failed){
        *e=(TextCmapCache){.font_id=f->id,.cp=cp,.covered=has?1:0,.valid=1};
    }
    return has;
}

/* Invalid UTF-8 consumes its maximal valid prefix, producing U+FFFD. */
size_t aster_text_decode(const unsigned char *s, size_t n, uint32_t *cp)
{
    unsigned c=s[0], need=0; uint32_t value=0;
    if (c<128) { *cp=c; return 1; }
    if (c>=0xc2 && c<=0xdf) { need=2; value=c&31; }
    else if (c>=0xe0 && c<=0xef) { need=3; value=c&15; }
    else if (c>=0xf0 && c<=0xf4) { need=4; value=c&7; }
    else { *cp=0xfffd; return 1; }
    size_t i=1;
    for (;i<need && i<n;++i) {
        unsigned d=s[i];
        if ((d&0xc0)!=0x80 || (i==1 && ((c==0xe0 && d<0xa0) ||
            (c==0xed && d>=0xa0) || (c==0xf0 && d<0x90) || (c==0xf4 && d>=0x90)))) break;
        value=(value<<6)|(d&63);
    }
    *cp=i==need ? value : 0xfffd; return i;
}
bool aster_text_ignorable(uint32_t cp)
{
    if(cp<0x00ad)return false;
    if(cp==0xfe0e || cp==0xfe0f || (cp>=0xe0100 && cp<=0xe01ef))return true;
#if MCU_OPTIMIZE
    /* Category Cf from the same pinned Unicode data used by ICU. */
    static const struct { uint32_t first,last; } ranges[]={
#include "aster-format-ranges.inc"
    };
    if(cp<ranges[0].first)return false;
    size_t low=0,high=sizeof(ranges)/sizeof(ranges[0]);
    while(low<high) {
        size_t mid=low+(high-low)/2;
        if(cp<ranges[mid].first)high=mid;
        else if(cp>ranges[mid].last)low=mid+1;
        else return true;
    }
    return false;
#else
    return hb_unicode_general_category(hb_unicode_funcs_get_default(),cp)==HB_UNICODE_GENERAL_CATEGORY_FORMAT;
#endif
}
AsterStatus aster_text_font_covers_text(AsterText *t,uint32_t id,const char *utf8,size_t length,bool *out)
{
    if(out)*out=false;
    if(!t || !out || (!utf8 && length) || !aster_text_font_present(t,id))return ASTER_INVALID;
    if(t->owner->closed)return ASTER_CLOSED;
    AsterFont *f=aster_font(t,id);t->scope.failed=false;
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);bool covers=true;
    for(size_t at=0;at<length;){uint32_t cp;at+=aster_text_decode((const unsigned char *)utf8+at,length-at,&cp);
        if(!aster_text_ignorable(cp) && !aster_font_covers(t,f,cp)){covers=false;break;}}
    AsterStatus status=aster_text_error(t,ASTER_OK);aster_vendor_leave(previous);
    if(status==ASTER_OK)*out=covers;return status;
}
