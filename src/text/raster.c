/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include "gfx_internal.h"
#include "native_pixels.h"
#include "coverage.h"
#include "visibility.h"
#include <math.h>
#include <limits.h>

typedef struct { const uint8_t *pixels; unsigned width,height; int left,top,stride; bool immutable; } GlyphBitmap;
typedef struct {uint32_t width,height;uint32_t *pixels;uint8_t *coverage;const TextHighlight *highlight;} RasterTarget;

static inline uint32_t fast_div255(uint32_t v)
{
    uint32_t t = v + 0x80u;
    return (t + (t >> 8)) >> 8;
}

static void ink_mask_argb8888(uint32_t *dst_pixels, uint32_t dst_stride,
                              const uint8_t *mask, int mask_stride,
                              int sx, int sy, int dx, int dy, int w, int h,
                              AsterColor color)
{
    uint32_t sa = color.a;
    if (!sa) return;
    uint32_t sr = fast_div255((uint32_t)color.r * sa);
    uint32_t sg = fast_div255((uint32_t)color.g * sa);
    uint32_t sb = fast_div255((uint32_t)color.b * sa);
    uint32_t solid = (sa << 24) | (sr << 16) | (sg << 8) | sb;
    bool opaque = (sa == 255u);

    for (int row = 0; row < h; ++row) {
        const uint8_t *m = mask + (ptrdiff_t)(sy + row) * mask_stride + sx;
        uint32_t *d = dst_pixels + (size_t)(dy + row) * dst_stride + dx;
        for (int col = 0; col < w; ++col) {
            uint32_t cov = m[col];
            if (!cov) continue;
            if (cov == 255u && opaque) {
                d[col] = solid;
                continue;
            }
            uint32_t ma = opaque ? cov : fast_div255(sa * cov);
            uint32_t mr = fast_div255(sr * cov);
            uint32_t mg = fast_div255(sg * cov);
            uint32_t mb = fast_div255(sb * cov);
            uint32_t src = (ma << 24) | (mr << 16) | (mg << 8) | mb;
            uint32_t cur = d[col];
            if (!cur || ma == 255u) {
                d[col] = src;
            } else {
                uint32_t inv = 255u - ma;
                uint32_t oa = ma + fast_div255((cur >> 24) * inv);
                uint32_t or_ = mr + fast_div255(((cur >> 16) & 0xFFu) * inv);
                uint32_t og = mg + fast_div255(((cur >> 8) & 0xFFu) * inv);
                uint32_t ob = mb + fast_div255((cur & 0xFFu) * inv);
                if (oa > 255u) oa = 255u;
                if (or_ > 255u) or_ = 255u;
                if (og > 255u) og = 255u;
                if (ob > 255u) ob = 255u;
                d[col] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
            }
        }
    }
}
static size_t glyph_bucket(uint32_t font, uint32_t glyph, int size, bool bold)
{
    uint32_t h = font * UINT32_C(2654435761) ^ glyph * UINT32_C(2246822519) ^ (uint32_t)size * UINT32_C(3266489917) ^ (bold ? UINT32_C(0x9e3779b9) : 0u);
    h ^= h >> 16;
    return h & (ASTER_GLYPH_BUCKETS - 1);
}
static void cache_unlink(AsterText *t, AsterGlyphCache *c)
{
    if (c->prev) c->prev->next = c->next; else t->cache_first = c->next;
    if (c->next) c->next->prev = c->prev; else t->cache_last = c->prev;
}
static void cache_newest(AsterText *t, AsterGlyphCache *c)
{
    c->prev = NULL;
    c->next = t->cache_first;
    if (c->next) c->next->prev = c; else t->cache_last = c;
    t->cache_first = c;
}
static void evict(AsterText *t)
{
    AsterGlyphCache *c = t->cache_last;
    AsterGlyphCache **p = &t->cache_buckets[glyph_bucket(c->font, c->glyph, c->size, c->bold)];
    while (*p != c) p = &(*p)->bucket_next;
    *p = c->bucket_next;
    cache_unlink(t, c);
    t->cache_bytes -= c->bytes;
    aster_free(t->owner, c);
}
void text_glyph_cache_remove_font(AsterText *t, uint32_t font)
{
    for (size_t i = 0; i < ASTER_GLYPH_BUCKETS; ++i)
        for (AsterGlyphCache **p = &t->cache_buckets[i]; *p; ) {
            AsterGlyphCache *entry = *p;
            if (entry->font == font) {
                *p = entry->bucket_next;
                cache_unlink(t, entry);
                t->cache_bytes -= entry->bytes;
                aster_free(t->owner, entry);
            } else {
                p = &entry->bucket_next;
            }
        }
}
static AsterStatus bitmap(AsterTextLayout *l, const AsterGlyph *glyph, GlyphBitmap *out)
{
    AsterText *t=l->text;
    int raster_size=(int)glyph->size_26_6;
    if (!raster_size) { *out=(GlyphBitmap){.immutable=true}; return ASTER_OK; }
    AsterFont *af=aster_font(t,glyph->font);
    if (af && af->astf.header) {
        const uint8_t *px=NULL;
        const AstfGlyph *ag=astf_glyph_for_id(&af->astf,glyph->glyph,raster_size,glyph->bold,&px);
        if (ag) {
            *out=(GlyphBitmap){px,ag->width,ag->height,ag->left,ag->top,(int)((ag->width+3u)&~3u),true};
            return ASTER_OK;
        }
    }
    size_t bucket=glyph_bucket(glyph->font,glyph->glyph,raster_size,glyph->bold);
    for (AsterGlyphCache *c=t->cache_buckets[bucket];c;c=c->bucket_next)
        if (c->font==glyph->font && c->glyph==glyph->glyph && c->size==raster_size && c->bold==glyph->bold) {
            if (c!=t->cache_first) { cache_unlink(t,c); cache_newest(t,c); }
            *out=(GlyphBitmap){c->width && c->height ? c->pixels : NULL,c->width,c->height,c->left,c->top,(int)((c->width+3)&~3u),false};
            return ASTER_OK;
        }
    AsterStatus s=aster_font_size(t,glyph->font,raster_size); if (s!=ASTER_OK) return s;
    if (!af) return ASTER_INVALID;
    int32_t emb=0;
    if (glyph->bold) {
        emb=(int32_t)raster_size/32;
        if (emb<16) emb=16;
    }
    XF_SfntBitmap xbm={0};
    XF_SfntStatus xst=xf_sfnt_render_glyph(af->face,glyph->glyph,raster_size,emb,0,false,&xbm);
    if (xst!=XF_SFNT_OK) return aster_xf_status(t,xst);
    if (xbm.is_bgra) {
        xf_sfnt_free_bitmap(af->face,&xbm);
        return ASTER_UNSUPPORTED;
    }
    if (xbm.width>INT_MAX || xbm.height>INT_MAX || (xbm.height && xbm.width>SIZE_MAX/xbm.height)) {
        xf_sfnt_free_bitmap(af->face,&xbm);
        return ASTER_LIMIT;
    }
    size_t stride=((size_t)xbm.width+3u)&~(size_t)3u;
    if(stride>INT_MAX || (xbm.height && stride>SIZE_MAX/xbm.height)){
        xf_sfnt_free_bitmap(af->face,&xbm);
        return ASTER_LIMIT;
    }
    size_t size=stride*xbm.height;
    if (size>SIZE_MAX-sizeof(AsterGlyphCache)-sizeof(AsterAllocation)) {
        xf_sfnt_free_bitmap(af->face,&xbm);
        return ASTER_LIMIT;
    }
    size_t charged=sizeof(AsterGlyphCache)+size+sizeof(AsterAllocation);
    if (charged>t->cache_limit) {
        if (!xbm.width || !xbm.height || !xbm.pixels) {
            xf_sfnt_free_bitmap(af->face,&xbm);
            *out=(GlyphBitmap){NULL,0,0,xbm.left,xbm.top,0,false};
            return ASTER_OK;
        }
        /* Free xbm into vendor pool first or allocate transient uncached buffer. */
        if (t->uncached_pixels) {
            aster_free(t->owner,t->uncached_pixels);
            t->uncached_pixels=NULL;
            t->uncached_bytes=0;
        }
        uint8_t *tmp=aster_allocate(t->owner,size);
        if (!tmp) {
            xf_sfnt_free_bitmap(af->face,&xbm);
            return ASTER_NOMEM;
        }
        memset(tmp,0,size);
        for (uint32_t row=0;row<xbm.height;++row)
            memcpy(tmp+(size_t)row*stride,xbm.pixels+(ptrdiff_t)row*xbm.stride,xbm.width);
        int bleft=xbm.left, btop=xbm.top;
        unsigned bw=xbm.width, bh=xbm.height;
        xf_sfnt_free_bitmap(af->face,&xbm);
        t->uncached_pixels=tmp;
        t->uncached_bytes=size;
        *out=(GlyphBitmap){tmp,bw,bh,bleft,btop,(int)stride,false};
        return ASTER_OK;
    }
    while (t->cache_last && t->cache_bytes>t->cache_limit-charged) evict(t);
    AsterGlyphCache *c=aster_allocate(t->owner,sizeof(*c)+size);
    if (!c) {
        xf_sfnt_free_bitmap(af->face,&xbm);
        return ASTER_NOMEM;
    }
    *c=(AsterGlyphCache){.bucket_next=t->cache_buckets[bucket],.font=glyph->font,.glyph=glyph->glyph,.size=raster_size,.bold=glyph->bold,
        .left=xbm.left,.top=xbm.top,.width=xbm.width,.height=xbm.height,.bytes=charged};
    if (size) memset(c->pixels,0,size);
    for (uint32_t row=0;row<xbm.height;++row)
        memcpy(c->pixels+(size_t)row*stride,xbm.pixels+(ptrdiff_t)row*xbm.stride,xbm.width);
    xf_sfnt_free_bitmap(af->face,&xbm);
    t->cache_buckets[bucket]=c;
    cache_newest(t,c);
    t->cache_bytes+=charged;
    *out=(GlyphBitmap){c->width && c->height ? c->pixels : NULL,c->width,c->height,c->left,c->top,(int)stride,false};
    return ASTER_OK;
}
/* The font-wide outline bounds conservatively reject invisible glyphs before
 * FreeType rasterization. Two pixels cover hinting/rounding at either edge;
 * faces without useful bounds fall back to the exact bitmap intersection. */
static bool outside(const AsterTextLayout *l,const AsterGlyph *glyph,const AsterRect *clip)
{
    if(!clip)return false;
    const AsterFont *af=aster_font(l->text,glyph->font);
    if(!af)return false;
    int upem,xmin,ymin,xmax,ymax;
    if(af->astf.header){
        const AstfHeader *h=af->astf.header;
        upem=h->units_per_em;xmin=h->bbox_xmin;ymin=h->bbox_ymin;xmax=h->bbox_xmax;ymax=h->bbox_ymax;
    }else{
        upem=af->info.units_per_em;xmin=af->info.bbox_xmin;ymin=af->info.bbox_ymin;xmax=af->info.bbox_xmax;ymax=af->info.bbox_ymax;
    }
    if(!upem||xmax<=xmin||ymax<=ymin)return false;
    double scale=(double)glyph->size_26_6/(64*upem);
    double pad=2+(glyph->bold?ceil((double)glyph->size_26_6/(64*24)):0);
    return glyph->x+xmax*scale+pad<floor(clip->x)||glyph->x+xmin*scale-pad>ceil(clip->x+clip->width)||
        glyph->y-ymin*scale+pad<floor(clip->y)||glyph->y-ymax*scale-pad>ceil(clip->y+clip->height);
}
static void glyph_range_for_spans(const AsterTextLayout *layout, uint32_t span_begin, uint32_t span_end,
                                  size_t *out_begin, size_t *out_end)
{
    if (!layout || !layout->metrics.glyphs) { *out_begin = 0; *out_end = 0; return; }
    if (!layout->span_ranges || span_begin >= span_end) {
        *out_begin = 0;
        *out_end = layout->metrics.glyphs;
        return;
    }
    if (span_begin >= layout->span_range_count) { *out_begin = 0; *out_end = 0; return; }
    uint32_t lim = span_end < layout->span_range_count ? span_end : layout->span_range_count;
    uint32_t first = UINT32_MAX, end = 0u;
    for (uint32_t s = span_begin; s < lim; ++s) {
        TextSpanGlyphRange r = layout->span_ranges[s];
        if (r.first < r.end) {
            if (r.first < first) first = r.first;
            if (r.end > end) end = r.end;
        }
    }
    if (first >= end) { *out_begin = 0; *out_end = 0; return; }
    *out_begin = first;
    *out_end = end <= layout->metrics.glyphs ? end : layout->metrics.glyphs;
}
bool text_span_bounds(const AsterTextLayout *layout,uint32_t span,AsterRect *bounds)
{
    double left=INFINITY,top=INFINITY,right=-INFINITY,bottom=-INFINITY;
    size_t g0 = 0, g1 = layout ? layout->metrics.glyphs : 0;
    if (layout && layout->span_ranges) glyph_range_for_spans(layout, span, span + 1u, &g0, &g1);
    for(size_t i=g0;i<g1;++i) {
        const AsterGlyph *g=&layout->glyphs[i];
        /* Inline objects and formatting boundaries occupy advances without ink. */
        if(g->invisible || !g->size_26_6 || g->span!=span)continue;
        const AsterFont *af=aster_font(layout->text,g->font);
        if(!af)return false;
        int upem,xmin,ymin,xmax,ymax;
        if(af->astf.header){
            const AstfHeader *h=af->astf.header;
            upem=h->units_per_em;xmin=h->bbox_xmin;ymin=h->bbox_ymin;xmax=h->bbox_xmax;ymax=h->bbox_ymax;
        }else{
            const XF_SfntFaceInfo *inf=&af->info;
            upem=inf->units_per_em;xmin=inf->bbox_xmin;ymin=inf->bbox_ymin;xmax=inf->bbox_xmax;ymax=inf->bbox_ymax;
        }
        if(!upem || xmax<=xmin || ymax<=ymin)return false;
        double scale=(double)g->size_26_6/(64*upem);
        double pad=2+(g->bold?ceil((double)g->size_26_6/(64*24)):0);
        left=fmin(left,g->x+xmin*scale-pad);right=fmax(right,g->x+xmax*scale+pad);
        top=fmin(top,g->y-ymax*scale-pad);bottom=fmax(bottom,g->y-ymin*scale+pad);
    }
    *bounds=left<=right?(AsterRect){left,top,right-left,bottom-top}:(AsterRect){0};
    return true;
}
bool aster_text_span_may_intersect(const AsterTextLayout *layout,uint32_t span,AsterRect clip)
{
    if(!layout || !isfinite(clip.x) || !isfinite(clip.y) || !isfinite(clip.width) || !isfinite(clip.height) || clip.width<0 || clip.height<0)return true;
    if(!clip.width || !clip.height)return false;
    size_t g0 = 0, g1 = layout->metrics.glyphs;
    if (layout->span_ranges) {
        if (span >= layout->span_range_count) return false;
        TextSpanGlyphRange r = layout->span_ranges[span];
        if (r.first >= r.end) return false;
        if (r.max_y < (float)floor(clip.y) || r.min_y > (float)ceil(clip.y + clip.height)) return false;
        g0 = r.first;
        g1 = r.end <= layout->metrics.glyphs ? r.end : layout->metrics.glyphs;
    }
    for(size_t i=g0;i<g1;++i){const AsterGlyph *g=&layout->glyphs[i];
        if(!g->invisible && g->span==span && !outside(layout,g,&clip))return true;
    }
    return false;
}
static bool selected_span(const TextHighlight *h,uint32_t span)
{
    return h && h->foreground.a && h->includes_span(h->context,span);
}
/* Return the next selection boundary on this device scanline. */
static int ink_run(const TextHighlight *highlight,double x,double y,double scale,int remaining,bool *selected)
{
    int run=remaining;*selected=false;
    if(!highlight)return run;
    for(size_t i=0;i<highlight->count;++i){
        AsterRect r=highlight->regions[i];
        if(y<r.y || y>=r.y+r.height)continue;
        double right=(double)r.x+r.width;
        double edge;
        if(x<r.x)edge=r.x;
        else if(x<right){*selected=true;edge=right;}
        else continue;
        double distance=ceil((edge-x)*scale);
        if(distance<run)run=distance<1?1:(int)distance;
    }
    return run;
}
static bool scale_glyph(AsterGlyph *glyph,double scale)
{
    if(scale==1)return true;
    double size=round(glyph->size_26_6*scale);
    glyph->x*=scale;glyph->y*=scale;
    if(!(size<=INT_MAX && fabs(glyph->x)<INT_MAX/4 && fabs(glyph->y)<INT_MAX/4))return false;
    glyph->size_26_6=(uint32_t)size;
    return true;
}
static AsterStatus raster_active(AsterTextLayout *l,RasterTarget target,int left,int top,AsterColor color,
                          const AsterColor *colors,size_t color_count,const AsterRect *clip,const AsterTextPaint *paints,double scale,
                          size_t g0,size_t g1,const GlyphBitmap *cached_bms,const uint8_t *cached_valid,size_t cached_count)
{
    AsterStatus s=ASTER_OK;
    for (size_t i=g0;i<g1;++i) {
        AsterGlyph shifted=l->glyphs[i]; const AsterGlyph *glyph=&shifted; GlyphBitmap b;
        if(glyph->invisible)continue;
        if(paints) {
            if(glyph->span>=color_count){s=ASTER_INVALID;return s;}
            const AsterTextPaint *p=&paints[glyph->span];if(!p->color.a && !selected_span(target.highlight,glyph->span))continue;
            if(!isfinite(p->x)||!isfinite(p->y)){s=ASTER_INVALID;return s;}
            shifted.x+=p->x;shifted.y+=p->y;
        }
        if(!scale_glyph(&shifted,scale))return ASTER_LIMIT;
        if(colors && glyph->span>=color_count)return ASTER_INVALID;
        if(!isfinite(glyph->x)||!isfinite(glyph->y)||fabsf(glyph->x)>(float)(INT_MAX/4)||fabsf(glyph->y)>(float)(INT_MAX/4))return ASTER_LIMIT;
        if(outside(l,glyph,clip))continue;
        size_t ci = i - g0;
        if(cached_bms && ci<cached_count && cached_valid[ci]){
            b=cached_bms[ci];
        }else{
            s=bitmap(l,glyph,&b); if (s!=ASTER_OK) return s;
        }
        if(!b.width || !b.height || !b.pixels)continue;
        int64_t x=(int64_t)lroundf(glyph->x)+b.left-left,y=(int64_t)lroundf(glyph->y)-b.top-top;
        int64_t x0=x<0?-x:0,y0=y<0?-y:0,x1=(int64_t)target.width-x,y1=(int64_t)target.height-y;
        if(x1>b.width)x1=b.width;if(y1>b.height)y1=b.height;
        if(x0>=x1||y0>=y1)continue;
        AsterColor normal=target.coverage?(AsterColor){255,255,255,255}:
            paints?paints[glyph->span].color:colors?colors[glyph->span]:color;
        if(!target.highlight && target.pixels && !target.coverage && b.stride>0 &&
           target.width<=INT_MAX/4 && target.height<=INT_MAX){
            ink_mask_argb8888(target.pixels,target.width,b.pixels,b.stride,
                              (int)x0,(int)y0,(int)(x+x0),(int)(y+y0),
                              (int)(x1-x0),(int)(y1-y0),normal);
            continue;
        }
        if(!target.highlight && b.stride>0 && !(b.stride&3) && !((uintptr_t)b.pixels&3) &&
           (target.pixels || !(target.width&3)) && target.width<=INT_MAX/4 && target.height<=INT_MAX){
            AsterInkMask mask={b.pixels,b.width,b.height,b.stride};
            AsterInkTarget dest={target.pixels,target.coverage,target.width,target.height};
            aster_pixel_ink_mask(&dest,&mask,(int)x0,(int)y0,(int)(x+x0),(int)(y+y0),
                                 (int)(x1-x0),(int)(y1-y0),normal);
            continue;
        }
        for(int64_t row=y0;row<y1;++row){
            const uint8_t *coverage=b.pixels+(ptrdiff_t)row*b.stride;
            size_t at=(size_t)(y+row)*target.width+(size_t)(x+x0);

            for(int64_t col=x0;col<x1;){
                bool selected;
                int run=ink_run(target.highlight,(left+x+col+.5)/scale,(top+y+row+.5)/scale,scale,(int)(x1-col),&selected);
                aster_pixel_ink_row(coverage+col,run,target.pixels?target.pixels+at:NULL,
                    target.coverage?target.coverage+at:NULL,selected?target.highlight->foreground:normal);
                at+=run;col+=run;
            }
        }
    }
    return ASTER_OK;
}
static AsterStatus raster(AsterTextLayout *l,RasterTarget target,int left,int top,AsterColor color,
                          const AsterColor *colors,size_t count,const AsterRect *clip,const AsterTextPaint *paints,double scale,
                          size_t g0,size_t g1,const GlyphBitmap *cached_bms,const uint8_t *cached_valid,size_t cached_count)
{
    if(!target.highlight && target.pixels && !target.coverage) {
        return raster_active(l,target,left,top,color,colors,count,clip,paints,scale,g0,g1,cached_bms,cached_valid,cached_count);
    }
    AsterPixelScope scope;
    AsterStatus status=aster_pixel_scope_open(&scope,l->text->owner);
    if(status==ASTER_OK)status=raster_active(l,target,left,top,color,colors,count,clip,paints,scale,g0,g1,cached_bms,cached_valid,cached_count);
    return aster_pixel_scope_close(&scope,status);
}
static AsterStatus text_image_into(AsterTextLayout *l,AsterGraphics *g,AsterColor color,const AsterColor *colors,size_t color_count,
                            uint32_t span_begin,uint32_t span_end,
                            const AsterRect *clip,const AsterTextPaint *paints,AsterImage **out,float *origin_x,float *origin_y,bool *clipped,TextCoverage *coverage,AsterImage *reuse,bool *updated,const TextHighlight *highlight)
{
    if (!l || !out || (!coverage && (!g || l->text->owner!=g->owner))) return ASTER_INVALID;
    *out=NULL;if(clipped)*clipped=false;
    if (l->text->owner->closed) return ASTER_CLOSED;
    double scale=g && g->text_raster_scale>0?g->text_raster_scale:1;
    AsterRect device_clip;
    if(clip && scale!=1){
        device_clip=(AsterRect){clip->x*scale,clip->y*scale,clip->width*scale,clip->height*scale};
        clip=&device_clip;
    }
    int clip_left=0,clip_top=0,clip_right=0,clip_bottom=0;
    if(clip){
        if(!isfinite(clip->x)||!isfinite(clip->y)||!isfinite(clip->width)||!isfinite(clip->height)||clip->width<0||clip->height<0||
            fabs(clip->x)>INT_MAX/4||fabs(clip->y)>INT_MAX/4||fabs(clip->x+clip->width)>INT_MAX/4||fabs(clip->y+clip->height)>INT_MAX/4)return ASTER_INVALID;
        clip_left=(int)floor(clip->x);clip_top=(int)floor(clip->y);clip_right=(int)ceil(clip->x+clip->width);clip_bottom=(int)ceil(clip->y+clip->height);
        if(!clip->width)clip_right=clip_left;if(!clip->height)clip_bottom=clip_top;
    }
    size_t g0 = 0, g1 = l->metrics.glyphs;
    if (span_begin < span_end && l->span_ranges) {
        glyph_range_for_spans(l, span_begin, span_end, &g0, &g1);
    }
    AsterText *t=l->text; t->scope.failed=false;
    for (size_t i=0;i<ASTER_MAX_FONTS;++i) t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    int left=0,top=0,right=0,bottom=0; bool empty=true;
    AsterStatus s=ASTER_OK;
    enum { RASTER_STACK_GLYPHS = 64 };
    GlyphBitmap stack_bms[RASTER_STACK_GLYPHS];
    uint8_t stack_valid[RASTER_STACK_GLYPHS];
    size_t range_len = g1 > g0 ? (g1 - g0) : 0;
    size_t cached_count = range_len <= RASTER_STACK_GLYPHS ? range_len : 0;
    if (cached_count) memset(stack_valid,0,cached_count);
    for (size_t i=g0;i<g1;++i) {
        AsterGlyph shifted=l->glyphs[i]; const AsterGlyph *glyph=&shifted; GlyphBitmap b;
        if(glyph->invisible)continue;
        if(paints) {
            if(glyph->span>=color_count){s=ASTER_INVALID;goto done;}
            const AsterTextPaint *p=&paints[glyph->span];if(!p->color.a && !selected_span(highlight,glyph->span))continue;
            if(!isfinite(p->x)||!isfinite(p->y)){s=ASTER_INVALID;goto done;}
            shifted.x+=p->x;shifted.y+=p->y;
        }
        if(!scale_glyph(&shifted,scale)){s=ASTER_LIMIT;goto done;}
        if (colors && glyph->span>=color_count) { s=ASTER_INVALID; goto done; }
        if(outside(l,glyph,clip)){if(clipped)*clipped=true;continue;}
        s=bitmap(l,glyph,&b); if (s!=ASTER_OK) goto done;
        size_t ci = i - g0;
        if (ci<cached_count && (b.immutable || !b.width || !b.height)) {
            stack_bms[ci]=b; stack_valid[ci]=1;
        }
        if (!b.width || !b.height) continue;
        if (fabsf(glyph->x)>(float)(INT_MAX/4) || fabsf(glyph->y)>(float)(INT_MAX/4)) { s=ASTER_LIMIT; goto done; }
        int64_t x=(int64_t)lroundf(glyph->x)+b.left,y=(int64_t)lroundf(glyph->y)-b.top;
        int64_t x2=x+b.width,y2=y+b.height;
        if(clipped && clip && (x<clip_left||y<clip_top||x2>clip_right||y2>clip_bottom))*clipped=true;
        if(clip){if(x<clip_left)x=clip_left;if(y<clip_top)y=clip_top;if(x2>clip_right)x2=clip_right;if(y2>clip_bottom)y2=clip_bottom;}
        if(x>=x2||y>=y2)continue;
        if(x<INT_MIN/2||y<INT_MIN/2||x2>INT_MAX/2||y2>INT_MAX/2){s=ASTER_LIMIT;goto done;}
        if(empty||x<left)left=(int)x;if(empty||y<top)top=(int)y;
        if(empty||x2>right)right=(int)x2;if(empty||y2>bottom)bottom=(int)y2;
        empty=false;
    }
    if(reuse){
        /* Equal storage bounds keep bitmap residency independent of edit history. */
        int x=(int)*origin_x,y=(int)*origin_y;
        if(empty || left!=x || top!=y || right!=(int64_t)x+reuse->width || bottom!=(int64_t)y+reuse->height)goto done;
        memset(reuse->pixels,0,(size_t)reuse->width*reuse->height*4);
        ++reuse->revision;
        if(!empty)s=raster(l,(RasterTarget){reuse->width,reuse->height,reuse->pixels,NULL,NULL},x,y,color,colors,color_count,clip,paints,scale,g0,g1,stack_bms,stack_valid,cached_count);
        *updated=s==ASTER_OK;
        goto done;
    }
    if(empty && (clipped||coverage)){if(origin_x)*origin_x=0;if(origin_y)*origin_y=0;goto done;}
    RasterTarget target={.highlight=highlight,.width=empty?1u:(uint32_t)(right-left),.height=empty?1u:(uint32_t)(bottom-top)};
    if(coverage){
        if((size_t)target.width>SIZE_MAX/target.height){s=ASTER_LIMIT;goto done;}
        size_t size=(size_t)target.width*target.height;uint8_t *pixels=aster_allocate(t->owner,size);
        if(!pixels){s=ASTER_NOMEM;goto done;}memset(pixels,0,size);
        coverage->owner=t->owner;coverage->pixels=pixels;coverage->width=target.width;coverage->height=target.height;coverage->x=left;coverage->y=top;target.coverage=pixels;
    }else{
        s=aster_image_create_cpu(g,target.width,target.height,out);if(s!=ASTER_OK)goto done;target.pixels=(*out)->pixels;
    }
    if(!empty)s=raster(l,target,left,top,color,colors,color_count,clip,paints,scale,g0,g1,stack_bms,stack_valid,cached_count);
    if (origin_x) *origin_x=(float)left;
    if (origin_y) *origin_y=(float)top;
done:
    if(t->uncached_pixels){aster_free(t->owner,t->uncached_pixels);t->uncached_pixels=NULL;t->uncached_bytes=0;}
    s=aster_text_error(t,s);
    if (s!=ASTER_OK && *out) { aster_image_destroy(*out); *out=NULL; }
    if(s!=ASTER_OK && coverage)text_coverage_clear(coverage);
    aster_vendor_leave(previous); return s;
}
static AsterStatus text_image(AsterTextLayout *l,AsterGraphics *g,AsterColor color,const AsterColor *colors,size_t count,
    const AsterRect *clip,const AsterTextPaint *paints,AsterImage **out,float *x,float *y,bool *clipped,TextCoverage *coverage)
{
    return text_image_into(l,g,color,colors,count,0u,0u,clip,paints,out,x,y,clipped,coverage,NULL,NULL,NULL);
}
AsterStatus text_image_spans_clipped(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t count,
    uint32_t span_begin,uint32_t span_end,const AsterRect *clip,AsterImage **out,float *x,float *y,bool *clipped)
{
    if(!paints || !count)return ASTER_INVALID;
    bool discarded=false;
    AsterStatus status=text_image_into(l,g,(AsterColor){0},NULL,count,span_begin,span_end,clip,paints,out,x,y,&discarded,NULL,NULL,NULL,NULL);
    if(clipped)*clipped=discarded;
    return status;
}
AsterStatus text_highlight_image(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t count,
    const AsterRect *clip,const TextHighlight *highlight,AsterImage **out,float *x,float *y,bool *clipped)
{
    return text_image_into(l,g,(AsterColor){0},NULL,count,0u,0u,clip,paints,out,x,y,clipped,NULL,NULL,NULL,highlight);
}
AsterStatus text_highlight_spans_image(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t count,
    uint32_t span_begin,uint32_t span_end,const AsterRect *clip,const TextHighlight *highlight,AsterImage **out,float *x,float *y,bool *clipped)
{
    return text_image_into(l,g,(AsterColor){0},NULL,count,span_begin,span_end,clip,paints,out,x,y,clipped,NULL,NULL,NULL,highlight);
}
AsterStatus text_refresh_image(AsterTextLayout *layout,AsterImage *image,const AsterTextPaint *paint,const AsterRect *clip,float x,float y,bool *done,bool *clipped)
{
    AsterImage *unused=NULL;
    return text_image_into(layout,image->graphics,(AsterColor){0},NULL,1,0u,0u,clip,paint,&unused,&x,&y,clipped,NULL,image,done,NULL);
}
static uint64_t gpu_glyph_atlas_key(const AsterFont *af,uint32_t glyph_id,uint32_t size_26_6,bool bold)
{
    uint64_t h=UINT64_C(14695981039346656037);
    uint64_t fptr=(uint64_t)(uintptr_t)(af->astf.header?(const void *)af->astf.header:(const void *)af->face);
    uint64_t parts[4]={ fptr, (uint64_t)glyph_id, (uint64_t)size_26_6, (uint64_t)(bold?1u:0u) };
    for(size_t i=0;i<4;++i){
        h^=parts[i];
        h*=UINT64_C(1099511628211);
    }
    return h ? h : UINT64_C(1);
}
static uint32_t pack_premul_argb(AsterColor c)
{
    uint32_t a=c.a;
    uint32_t r=((uint32_t)c.r*a+127u)/255u;
    uint32_t g=((uint32_t)c.g*a+127u)/255u;
    uint32_t b=((uint32_t)c.b*a+127u)/255u;
    return (a<<24)|(r<<16)|(g<<8)|b;
}
AsterStatus text_draw_gpu_glyphs_spans(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t color_count,
    uint32_t span_begin,uint32_t span_end,const AsterRect *clip,bool *clipped,AsterDrawNode **out)
{
    if(out)*out=NULL;
    if(clipped)*clipped=false;
    if(!l || !g || !paints || !color_count || !out || g->backend!=ASTER_GPU)return ASTER_UNSUPPORTED;
    if(l->text->owner!=g->owner)return ASTER_INVALID;
    if(l->text->owner->closed)return ASTER_CLOSED;
    if(l->metrics.glyphs==0u)return ASTER_OK;

    size_t g0=0, g1=l->metrics.glyphs;
    if(span_begin<span_end && l->span_ranges)glyph_range_for_spans(l,span_begin,span_end,&g0,&g1);
    if(g0>=g1)return ASTER_OK;

    double scale=g->text_raster_scale>0?g->text_raster_scale:1.0;
    AsterRect device_clip={0};
    if(clip && scale!=1.0){
        device_clip=(AsterRect){clip->x*scale,clip->y*scale,clip->width*scale,clip->height*scale};
        clip=&device_clip;
    }
    float cl=0,ct=0,cr=0,cb=0;
    if(clip){
        if(!isfinite(clip->x)||!isfinite(clip->y)||!isfinite(clip->width)||!isfinite(clip->height)||clip->width<0||clip->height<0)
            return ASTER_INVALID;
        cl=(float)floor(clip->x); ct=(float)floor(clip->y);
        cr=(float)ceil(clip->x+clip->width); cb=(float)ceil(clip->y+clip->height);
    }

    AsterText *t=l->text; t->scope.failed=false;
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);

    AsterGlyphInstance stack_items[64];
    AsterGlyphInstance *items=stack_items;
    size_t max_n=g1-g0;
    if(max_n>64u){
        items=aster_allocate(t->owner,max_n*sizeof(*items));
        if(!items){ aster_vendor_leave(previous); return ASTER_NOMEM; }
    }

    size_t emitted=0u;
    uint32_t atlas_gen=0u;
    float min_x=0,min_y=0,max_x=0,max_y=0;
    AsterStatus s=ASTER_OK;

    for(size_t i=g0;i<g1;++i){
        AsterGlyph shifted=l->glyphs[i];
        if(shifted.invisible)continue;
        if(shifted.span>=color_count){ s=ASTER_INVALID; break; }
        const AsterTextPaint *p=&paints[shifted.span];
        if(!p->color.a)continue;
        if(!isfinite(p->x)||!isfinite(p->y)){ s=ASTER_INVALID; break; }
        shifted.x+=p->x; shifted.y+=p->y;
        if(!scale_glyph(&shifted,scale)){ s=ASTER_LIMIT; break; }
        if(outside(l,&shifted,clip)){ if(clipped)*clipped=true; continue; }

        GlyphBitmap b;
        s=bitmap(l,&shifted,&b);
        if(s!=ASTER_OK)break;
        if(!b.width || !b.height || !b.pixels)continue;

        const AsterFont *af=aster_font(t,shifted.font);
        if(!af){ s=ASTER_INVALID; break; }
        uint64_t key=gpu_glyph_atlas_key(af,shifted.glyph,shifted.size_26_6,shifted.bold);
        float u0=0,v0=0,u1=0,v1=0;
        s=aster_gpu_atlas_upload_glyph(g,key,b.width,b.height,b.pixels,b.stride,&u0,&v0,&u1,&v1,&atlas_gen);
        if(s!=ASTER_OK)break;

        float gx=(float)lroundf(shifted.x)+(float)b.left;
        float gy=(float)lroundf(shifted.y)-(float)b.top;
        float gw=(float)b.width, gh=(float)b.height;
        if(clip){
            float x0=gx, y0=gy, x1=gx+gw, y1=gy+gh;
            if(x0<cl || y0<ct || x1>cr || y1>cb){
                if(clipped)*clipped=true;
                float nx0=x0<cl?cl:x0, ny0=y0<ct?ct:y0;
                float nx1=x1>cr?cr:x1, ny1=y1>cb?cb:y1;
                if(nx0>=nx1 || ny0>=ny1)continue;
                float du=(u1-u0)/gw, dv=(v1-v0)/gh;
                u0+=(nx0-x0)*du; u1-=(x1-nx1)*du;
                v0+=(ny0-y0)*dv; v1-=(y1-ny1)*dv;
                gx=nx0; gy=ny0; gw=nx1-nx0; gh=ny1-ny0;
            }
        }
        if(emitted==0u){ min_x=gx; min_y=gy; max_x=gx+gw; max_y=gy+gh; }
        else{
            if(gx<min_x)min_x=gx; if(gy<min_y)min_y=gy;
            if(gx+gw>max_x)max_x=gx+gw; if(gy+gh>max_y)max_y=gy+gh;
        }
        items[emitted++]=(AsterGlyphInstance){
            .x=gx,.y=gy,.w=gw,.h=gh,.u0=u0,.v0=v0,.u1=u1,.v1=v1,
            .color=pack_premul_argb(p->color)
        };
    }

    if(s==ASTER_OK && emitted>0u){
        AsterRect bounds={ min_x, min_y, max_x-min_x, max_y-min_y };
        s=aster_draw_glyph_run(g,items,emitted,bounds,atlas_gen,out);
    }
    if(items!=stack_items)aster_free(t->owner,items);
    if(t->uncached_pixels){aster_free(t->owner,t->uncached_pixels);t->uncached_pixels=NULL;t->uncached_bytes=0;}
    s=aster_text_error(t,s);
    aster_vendor_leave(previous);
    return s;
}
AsterStatus text_draw_gpu_glyphs(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t color_count,
    const AsterRect *clip,bool *clipped,AsterDrawNode **out)
{
    return text_draw_gpu_glyphs_spans(l,g,paints,color_count,0u,0u,clip,clipped,out);
}
AsterStatus aster_text_image(AsterTextLayout *l,AsterGraphics *g,AsterColor color,AsterImage **out,float *x,float *y)
{ return text_image(l,g,color,NULL,0,NULL,NULL,out,x,y,NULL,NULL); }
AsterStatus aster_text_image_styled(AsterTextLayout *l,AsterGraphics *g,const AsterColor *colors,size_t count,AsterImage **out,float *x,float *y)
{
    if (!colors || !count) return ASTER_INVALID;
    return text_image(l,g,(AsterColor){0},colors,count,NULL,NULL,out,x,y,NULL,NULL);
}

AsterStatus aster_text_image_clipped(AsterTextLayout *l,AsterGraphics *g,AsterColor color,AsterRect clip,AsterImage **out,float *x,float *y)
{ return text_image(l,g,color,NULL,0,&clip,NULL,out,x,y,NULL,NULL); }

AsterStatus aster_text_image_positioned(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t count,AsterImage **out,float *x,float *y)
{
    if(!paints || !count)return ASTER_INVALID;
    return text_image(l,g,(AsterColor){0},NULL,count,NULL,paints,out,x,y,NULL,NULL);
}

AsterStatus aster_text_image_positioned_clipped(AsterTextLayout *l,AsterGraphics *g,const AsterTextPaint *paints,size_t count,AsterRect clip,AsterImage **out,float *x,float *y,bool *clipped)
{
    if(!paints || !count)return ASTER_INVALID;
    bool discarded=false;AsterStatus status=text_image(l,g,(AsterColor){0},NULL,count,&clip,paints,out,x,y,&discarded,NULL);
    if(clipped)*clipped=discarded;return status;
}

static AsterStatus repaint(AsterTextLayout *l,AsterImage *image,AsterColor color,
                           const AsterTextPaint *paints,size_t count,float x,float y)
{
    if(!l || !image || l->text->owner!=image->graphics->owner || !isfinite(x) || !isfinite(y) ||
        fabsf(x)>(float)(INT_MAX/4) || fabsf(y)>(float)(INT_MAX/4) || x!=floorf(x) || y!=floorf(y))return ASTER_INVALID;
    if(image->graphics->owner->closed)return ASTER_CLOSED;
    if(paints)for(size_t i=0;i<l->metrics.glyphs;++i){uint32_t span=l->glyphs[i].span;
        if(span>=count || !isfinite(paints[span].x) || !isfinite(paints[span].y))return ASTER_INVALID;}
    AsterText *t=l->text;t->scope.failed=false;
    for(size_t i=0;i<ASTER_MAX_FONTS;++i)t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    memset(image->pixels,0,(size_t)image->width*image->height*4);
    ++image->revision; /* Even a failed partial repaint invalidates backend data. */
    AsterRect clip={x,y,image->width,image->height};
    AsterStatus status=raster(l,(RasterTarget){image->width,image->height,image->pixels,NULL,NULL},(int)x,(int)y,color,NULL,count,&clip,paints,image->graphics->text_raster_scale>0?image->graphics->text_raster_scale:1,0u,l->metrics.glyphs,NULL,NULL,0);
    if(t->uncached_pixels){aster_free(t->owner,t->uncached_pixels);t->uncached_pixels=NULL;t->uncached_bytes=0;}
    status=aster_text_error(t,status);aster_vendor_leave(previous);return status;
}
AsterStatus aster_text_image_repaint(AsterTextLayout *l,AsterImage *image,AsterColor color,float x,float y)
{return repaint(l,image,color,NULL,0,x,y);}
AsterStatus aster_text_image_repaint_positioned(AsterTextLayout *l,AsterImage *image,const AsterTextPaint *paints,size_t count,float x,float y)
{
    if(!paints || !count)return ASTER_INVALID;
    return repaint(l,image,(AsterColor){0},paints,count,x,y);
}
AsterStatus text_coverage(AsterTextLayout *layout,const AsterTextPaint *paints,size_t count,const AsterRect *clip,TextCoverage *out)
{
    return text_scene_coverage(NULL,layout,paints,count,clip,out);
}
AsterStatus text_scene_coverage(AsterGraphics *scene,AsterTextLayout *layout,const AsterTextPaint *paints,size_t count,const AsterRect *clip,TextCoverage *out)
{
    if(!out)return ASTER_INVALID;*out=(TextCoverage){0};if((paints&&!count)||(!paints&&count))return ASTER_INVALID;
    AsterImage *unused=NULL;
    return text_image(layout,scene,(AsterColor){255,255,255,255},NULL,count,clip,paints,&unused,&out->x,&out->y,&out->clipped,out);
}
void text_coverage_clear(TextCoverage *coverage)
{if(coverage){if(coverage->owner)aster_free(coverage->owner,coverage->pixels);*coverage=(TextCoverage){0};}}
