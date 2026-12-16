/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include "layout_cache.h"
#include "visibility.h"
#include <stdatomic.h>
#include <limits.h>
#include <math.h>
#include <string.h>
/* HarfBuzz has process-global lazy caches. Alpha admits one text owner,
 * and runs its registered finalizers at that owner's destruction. */
static atomic_flag text_in_use = ATOMIC_FLAG_INIT;
static Aster *text_domain_owner;
static size_t text_domain_refs;
#if !MCU_OPTIMIZE
static AsterText *active_text;
static void (*domain_finalizers[ASTER_TEXT_FINALIZERS])(void);
static size_t domain_finalizer_count;
void aster_text_at_exit(void (*cleanup)(void))
{
    for (size_t i = 0; i < domain_finalizer_count; ++i)
        if (domain_finalizers[i] == cleanup) return;
    /* The pinned shaping-only build has fewer than 32 lazy cache sites. */
    if (domain_finalizer_count == ASTER_TEXT_FINALIZERS) {
        if (active_text) active_text->scope.failed = true;
        return;
    }
    domain_finalizers[domain_finalizer_count++] = cleanup;
}
#endif
static void *ft_allocate(FT_Memory memory, long bytes)
{
    (void)memory;
    return bytes > 0 ? aster_vendor_malloc((size_t)bytes) : NULL;
}
static void ft_release(FT_Memory memory, void *block)
{ (void)memory; aster_vendor_free(block); }
static void *ft_resize(FT_Memory memory, long old_size, long new_size, void *block)
{
    (void)memory; (void)old_size;
    return new_size >= 0 ? aster_vendor_realloc(block,(size_t)new_size) : NULL;
}
AsterStatus aster_text_error(AsterText *t, AsterStatus fallback)
{
    AsterStatus status=t->scope.failed?ASTER_NOMEM:fallback;

    bool read_failed=false;
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)if(t->fonts[i].io_status!=ASTER_OK){read_failed=true;if(status!=ASTER_NOMEM)status=t->fonts[i].io_status;}
    if(t->scope.failed || read_failed) {
#if MCU_OPTIMIZE
        memset(t->nominal,0,sizeof(t->nominal));
#else
        /* HB can cache an empty GSUB/GPOS table after a failed read. */
        for(size_t i=0;i<ASTER_MAX_FONTS;++i)if(t->fonts[i].face)t->fonts[i].shaping_invalid=true;
#endif
    }
    return status;
}
static void close_text(void *text) { aster_text_destroy(text); }
AsterStatus aster_text_create(Aster *owner, size_t cache_bytes, AsterText **out)
{
    if (!owner || !out) return ASTER_INVALID;
    *out = NULL;
    if (owner->closed) return ASTER_CLOSED;
    Aster *domain=owner->presentation_owner;
    Aster *dom=domain?domain:owner;
    if(owner->text)return ASTER_BUSY;
    if(domain && text_domain_owner!=domain)return ASTER_BUSY;
    bool acquired=false;
    if(!domain){
        if(text_domain_refs==0){
            if(atomic_flag_test_and_set(&text_in_use))return ASTER_BUSY;
            text_domain_owner=owner;
            acquired=true;
        }else if(text_domain_owner!=owner){
            return ASTER_BUSY;
        }
    }
    AsterText *t = aster_allocate(owner,sizeof(*t));
    if (!t) {
        if(acquired){text_domain_owner=NULL;atomic_flag_clear(&text_in_use);}
        return ASTER_NOMEM;
    }
    ++text_domain_refs;
    memset(t,0,sizeof(*t));
    t->owner=owner; t->cache_limit=cache_bytes;
    for(uint32_t i=0;i<ASTER_MAX_FONTS;++i){t->fonts[i].id=i;t->fonts[i].text=t;}
    /* Each page owns its FT library and faces. HB lazy singletons can be
     * initialized by any page and survive until the domain's last teardown. */
    t->scope=(AsterVendorScope){.owner=dom,.tag=dom};
    t->memory=(struct FT_MemoryRec_){t,ft_allocate,ft_release,ft_resize};
#if !MCU_OPTIMIZE
    if(!domain)active_text=t;
#endif
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    FT_Error error=FT_New_Library(&t->memory,&t->library);
    if (!error) FT_Add_Default_Modules(t->library);
#if !MCU_OPTIMIZE
    /* Font demand checks Unicode categories before shaping and outside a
     * vendor call scope. Initialize HB's lazy UCD object here so those reads
     * cannot allocate without an owner or cache empty functions after OOM. */
    if (!error && !t->scope.failed) (void)hb_unicode_funcs_get_default();
#endif
    bool failed=error || t->scope.failed;
    aster_vendor_leave(previous);
    if (failed) { aster_text_destroy(t); return ASTER_NOMEM; }
    owner->text=t; owner->text_close=close_text; *out=t;
    return ASTER_OK;
}
AsterStatus aster_font_size(AsterText *t, uint32_t font, int size)
{
    AsterFont *f=aster_font(t,font);if(!f)return ASTER_INVALID;
#if !MCU_OPTIMIZE
    if(f->shaping_invalid){AsterStatus status=aster_font_rebuild(t,f);if(status!=ASTER_OK)return status;}
#endif
    if (f->size == size) return ASTER_OK;
    /* FreeType's TrueType driver needs at least one pixel. Smaller CSS sizes
     * are shaped here at 1 px and scaled by the layout/raster consumers. */
    FT_Error error=FT_Set_Char_Size(f->face,0,size<64 ? 64 : size,72,72);
    if (error) return aster_text_error(t,ASTER_CORRUPT);
#if !MCU_OPTIMIZE
    hb_font_t *base=f->hb_base?f->hb_base:f->hb;hb_ft_font_changed(base);
    if(f->hb_base){int x,y;unsigned px,py;hb_font_get_scale(base,&x,&y);hb_font_get_ppem(base,&px,&py);
        hb_font_set_scale(f->hb,x,y);hb_font_set_ppem(f->hb,px,py);hb_font_set_ptem(f->hb,hb_font_get_ptem(base));}
#endif
    f->size=size;
    return ASTER_OK;
}
size_t aster_text_font_count(const AsterText *t) { return t ? t->font_count : 0; }
void aster_text_trim_cache(AsterText *t)
{
    if (!t) return;
    text_layout_cache_clear(t);
    text_stream_cache_clear(t);
    memset(t->metric_cache,0,sizeof(t->metric_cache));
#if MCU_OPTIMIZE
    memset(t->nominal,0,sizeof(t->nominal));
#else
    memset(t->shape_cache,0,sizeof(t->shape_cache));
#endif
    while (t->cache_first) { AsterGlyphCache *c=t->cache_first; t->cache_first=c->next; aster_free(t->owner,c); }
    t->cache_last=NULL;
    memset(t->cache_buckets,0,sizeof(t->cache_buckets));
    t->cache_bytes=0;
}
void aster_text_destroy(AsterText *t)
{
    if (!t) return;
    Aster *owner=t->owner;
    bool last = (text_domain_refs <= 1u);
    if (text_domain_refs) --text_domain_refs;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    aster_text_trim_cache(t);
    /* Owner destruction invalidates every outstanding public handle. */
    while (t->layouts) {t->layouts->references=1;aster_text_layout_destroy(t->layouts);}
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)aster_font_dispose(t,&t->fonts[i]);
#if !MCU_OPTIMIZE
    if(t->hb_buffer){hb_buffer_destroy(t->hb_buffer);t->hb_buffer=NULL;}
    if(last){
        while (domain_finalizer_count) domain_finalizers[--domain_finalizer_count]();
    }
#endif
    if (t->library) FT_Done_Library(t->library);
    aster_vendor_leave(previous);
#if !MCU_OPTIMIZE
    if(active_text==t)active_text=NULL;
#endif
    if (owner->text == t) { owner->text=NULL; owner->text_close=NULL; }
    aster_free(owner,t);
    if(last){text_domain_owner=NULL;atomic_flag_clear(&text_in_use);}
}
AsterStatus text_slice_ink(const AsterTextLayout *source,const TextGlyphSlice *slices,size_t count,AsterTextLayout **out)
{
    *out=NULL;
    size_t total=0;
    for(size_t i=0;i<count;++i){
        if(slices[i].first>source->metrics.glyphs || slices[i].count>source->metrics.glyphs-slices[i].first ||
           slices[i].count>SIZE_MAX/sizeof(AsterGlyph)-total)return ASTER_LIMIT;
        total+=slices[i].count;
    }
    AsterText *t=source->text;
    AsterTextLayout *ink=aster_allocate(t->owner,sizeof(*ink));
    if(!ink)return ASTER_NOMEM;
    *ink=(AsterTextLayout){.text=t,.next=t->layouts,.references=1};
    if(ink->next)ink->next->prev=ink;
    t->layouts=ink;
    if(total){
        ink->glyphs=aster_allocate(t->owner,total*sizeof(*ink->glyphs));
        if(!ink->glyphs){aster_text_layout_destroy(ink);return ASTER_NOMEM;}
        for(size_t i=0;i<count;++i)if(slices[i].count){
            memcpy(ink->glyphs+ink->metrics.glyphs,source->glyphs+slices[i].first,slices[i].count*sizeof(*ink->glyphs));
            ink->metrics.glyphs+=slices[i].count;
        }
        text_layout_build_span_ranges(ink);
    }
    *out=ink;
    return ASTER_OK;
}
void text_layout_build_span_ranges(AsterTextLayout *l)
{
    if (!l || l->span_ranges || l->metrics.glyphs <= 32u || !l->glyphs) return;
    uint32_t max_span = 0;
    for (size_t i = 0; i < l->metrics.glyphs; ++i) {
        if (l->glyphs[i].span > max_span) max_span = l->glyphs[i].span;
    }
    if (max_span == 0u || max_span >= UINT32_MAX / 2u) return;
    uint32_t count = max_span + 1u;
    if ((size_t)count > SIZE_MAX / sizeof(TextSpanGlyphRange)) return;
    TextSpanGlyphRange *ranges = aster_allocate(l->text->owner, (size_t)count * sizeof(*ranges));
    if (!ranges) return; /* Best-effort acceleration: fall back cleanly on OOM. */
    for (uint32_t s = 0; s < count; ++s) {
        ranges[s].first = UINT32_MAX; ranges[s].end = 0u;
        ranges[s].min_y = INFINITY; ranges[s].max_y = -INFINITY;
    }
    for (size_t i = 0; i < l->metrics.glyphs; ++i) {
        const AsterGlyph *g = &l->glyphs[i];
        uint32_t s = g->span;
        if (ranges[s].first == UINT32_MAX) ranges[s].first = (uint32_t)i;
        ranges[s].end = (uint32_t)i + 1u;
        if (g->invisible) continue;
        const AsterFont *af = aster_font(l->text, g->font);
        int upem = 0, xmin = 0, ymin = 0, xmax = 0, ymax = 0;
        if (af) {
            if (af->astf.header) {
                const AstfHeader *h = af->astf.header;
                upem = h->units_per_em; xmin = h->bbox_xmin; ymin = h->bbox_ymin; xmax = h->bbox_xmax; ymax = h->bbox_ymax;
            } else if (af->face) {
                FT_Face face = af->face;
                upem = face->units_per_EM; xmin = (int)face->bbox.xMin; ymin = (int)face->bbox.yMin; xmax = (int)face->bbox.xMax; ymax = (int)face->bbox.yMax;
            }
        }
        if (!af || !upem || xmax <= xmin || ymax <= ymin) {
            ranges[s].min_y = -INFINITY; ranges[s].max_y = INFINITY;
        } else {
            double scale = (double)g->size_26_6 / (64.0 * upem);
            double pad = 2.0 + (g->bold ? ceil((double)g->size_26_6 / (64.0 * 24.0)) : 0.0);
            float gy0 = (float)(g->y - ymax * scale - pad);
            float gy1 = (float)(g->y - ymin * scale + pad);
            if (gy0 < ranges[s].min_y) ranges[s].min_y = gy0;
            if (gy1 > ranges[s].max_y) ranges[s].max_y = gy1;
        }
    }
    l->span_ranges = ranges;
    l->span_range_count = count;
}
void text_layout_retain(AsterTextLayout *l)
{
    if (l) ++l->references;
}
void aster_text_layout_destroy(AsterTextLayout *l)
{
    if (!l) return;
    if(--l->references)return;
    if (l->prev) l->prev->next=l->next; else l->text->layouts=l->next;
    if (l->next) l->next->prev=l->prev;
    aster_free(l->text->owner,l->span_ranges); aster_free(l->text->owner,l->vertical); aster_free(l->text->owner,l->carets); aster_free(l->text->owner,l->glyphs); aster_free(l->text->owner,l->lines); aster_free(l->text->owner,l);
}
AsterTextMetrics aster_text_metrics(const AsterTextLayout *l)
{ return l ? l->metrics : (AsterTextMetrics){0}; }
const AsterGlyph *aster_text_glyphs(const AsterTextLayout *l) { return l ? l->glyphs : NULL; }
const AsterTextLine *aster_text_lines(const AsterTextLayout *l) { return l ? l->lines : NULL; }
