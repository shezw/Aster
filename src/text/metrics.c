/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include FT_TRUETYPE_TABLES_H
#include <math.h>
static AsterStatus glyph_metric(AsterText *t,AsterFont *font,uint32_t cp,bool advance,float scale,float *value)
{
    FT_UInt glyph=FT_Get_Char_Index(font->face,cp); if (!glyph) return aster_text_error(t,ASTER_OK);
    FT_Error error=FT_Load_Glyph(font->face,glyph,FT_LOAD_NO_SCALE|FT_LOAD_NO_BITMAP);
    if (error) return aster_text_error(t,ASTER_CORRUPT);
    *value=(advance ? font->face->glyph->metrics.horiAdvance : font->face->glyph->metrics.horiBearingY)*scale;
    return aster_text_error(t,ASTER_OK);
}
AsterStatus aster_text_font_metrics(AsterText *t,uint32_t id,float size,AsterFontMetrics *out)
{
    if (!t || !out || !aster_text_font_present(t,id) || !isfinite(size) || size<0 || size>4096) return ASTER_INVALID;
    *out=(AsterFontMetrics){0}; if (t->owner->closed) return ASTER_CLOSED;
    if (!size) return ASTER_OK;
    {
        AsterFont *af=aster_font(t,id);
        if (af && af->astf.header) {
            int32_t s266=(int32_t)lroundf(size*64.0f);
            const AstfFace *sf=astf_find_face_any_weight(&af->astf,s266);
            if (sf && fabsf(sf->size_px-size)<=1e-4f) {
                *out=sf->metrics;
                return ASTER_OK;
            }
        }
    }
    TextMetricCache *slot=&t->metric_cache[0];
    for(unsigned i=0;i<32;++i){TextMetricCache *entry=&t->metric_cache[i];
        if(entry->used && entry->font==id && entry->size==size){entry->used=++t->metric_tick;*out=entry->metrics;return ASTER_OK;}
        if(entry->used<slot->used)slot=entry;
    }
    t->scope.failed=false; for (size_t i=0;i<ASTER_MAX_FONTS;++i) t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    AsterFont *font=aster_font(t,id); FT_Face face=font->face;
    AsterStatus status=face->units_per_EM ? ASTER_OK : ASTER_CORRUPT;
    AsterFontMetrics result={.ex=size*.5f,.ch=size*.5f,.cap=size*.7f,.ic=size};
    if (status==ASTER_OK) {
        float scale=size/face->units_per_EM;
        result.ascent=face->ascender*scale;
        result.descent=-face->descender*scale;
        result.line_height=face->height*scale;
        if (result.line_height<=0) result.line_height=result.ascent+result.descent;
        TT_OS2 *os2=FT_Get_Sfnt_Table(face,FT_SFNT_OS2);
        if (os2 && os2->version!=0xffff && os2->version>=2 && os2->sxHeight>0) result.ex=os2->sxHeight*scale;
        else status=glyph_metric(t,font,'x',false,scale,&result.ex);
        if (status==ASTER_OK) {
            if (os2 && os2->version!=0xffff && os2->version>=2 && os2->sCapHeight>0) result.cap=os2->sCapHeight*scale;
            else status=glyph_metric(t,font,'H',false,scale,&result.cap);
        }
        if (status==ASTER_OK) status=glyph_metric(t,font,'0',true,scale,&result.ch);
        if (status==ASTER_OK) status=glyph_metric(t,font,0x6c34,true,scale,&result.ic);
        result.average=os2&&os2->version!=0xffff&&os2->xAvgCharWidth>0?os2->xAvgCharWidth*scale:result.ch;
        result.max_advance=fmaxf(result.average,face->max_advance_width*scale);
    }
    status=aster_text_error(t,status); if (status==ASTER_OK) {*out=result;*slot=(TextMetricCache){id,size,++t->metric_tick,result};}
    aster_vendor_leave(previous); return status;
}
