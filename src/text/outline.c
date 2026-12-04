/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "outline.h"
#include "text_internal.h"
#if !MCU_OPTIMIZE
#include "hb-ot.h"
#endif
#include FT_OUTLINE_H
#include FT_BBOX_H
#include FT_TRUETYPE_TABLES_H
#include <math.h>
typedef struct {
    TextOutlineVisitor visit;void *context;AsterStatus status;
    double scale,x,y,last_x,last_y;bool open;
} Outline;
static int emit(Outline *o,AsterPathOp op,const double p[6])
{if(o->status==ASTER_OK)o->status=o->visit(o->context,op,p);return o->status==ASTER_OK?0:1;}
static int move(const FT_Vector *to,void *context)
{
    Outline *o=context;double p[6]={0};if(o->open && emit(o,ASTER_CLOSE,p))return 1;
    p[0]=o->last_x=o->x+to->x*o->scale;p[1]=o->last_y=o->y-to->y*o->scale;o->open=true;return emit(o,ASTER_MOVE,p);
}
static int line(const FT_Vector *to,void *context)
{
    Outline *o=context;double p[6]={o->x+to->x*o->scale,o->y-to->y*o->scale};o->last_x=p[0];o->last_y=p[1];return emit(o,ASTER_LINE,p);
}
static int conic(const FT_Vector *control,const FT_Vector *to,void *context)
{
    Outline *o=context;double cx=o->x+control->x*o->scale,cy=o->y-control->y*o->scale;
    double x=o->x+to->x*o->scale,y=o->y-to->y*o->scale;
    double p[]={o->last_x+(cx-o->last_x)*2/3,o->last_y+(cy-o->last_y)*2/3,x+(cx-x)*2/3,y+(cy-y)*2/3,x,y};
    o->last_x=x;o->last_y=y;return emit(o,ASTER_CUBIC,p);
}
static int cubic(const FT_Vector *first,const FT_Vector *second,const FT_Vector *to,void *context)
{
    Outline *o=context;double p[]={o->x+first->x*o->scale,o->y-first->y*o->scale,o->x+second->x*o->scale,o->y-second->y*o->scale,o->x+to->x*o->scale,o->y-to->y*o->scale};
    o->last_x=p[4];o->last_y=p[5];return emit(o,ASTER_CUBIC,p);
}
AsterStatus text_layout_outline(AsterTextLayout *l,TextOutlineVisitor visit,void *context,TextInk *ink)
{
    if(ink)*ink=(TextInk){.empty=true};if(!l || !ink)return ASTER_INVALID;
    AsterText *t=l->text;if(t->owner->closed)return ASTER_CLOSED;
    t->scope.failed=false;for(size_t i=0;i<ASTER_MAX_FONTS;++i)t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);AsterStatus status=ASTER_OK;TextInk bounds={.empty=true};
    for(size_t i=0;i<l->metrics.glyphs && status==ASTER_OK;++i){
        const AsterGlyph *g=&l->glyphs[i];if(g->invisible || !g->size_26_6 || g->font>=ASTER_TEXT_EDGE_FONT)continue;
        AsterFont *font=aster_font(t,g->font);if(!font || !font->face->units_per_EM){status=ASTER_CORRUPT;break;}
        FT_Face face=font->face;FT_Error error=FT_Load_Glyph(face,g->glyph,FT_LOAD_NO_SCALE|FT_LOAD_NO_HINTING|FT_LOAD_NO_BITMAP);
        if(error){status=aster_text_error(t,ASTER_CORRUPT);break;}
        if(face->glyph->format!=FT_GLYPH_FORMAT_OUTLINE){status=ASTER_UNSUPPORTED;break;}
        FT_Outline *shape=&face->glyph->outline;if(!shape->n_points)continue;
        if(g->bold){
            FT_Pos xstrength=(FT_Pos)face->units_per_EM/32;
            if(xstrength<1)xstrength=1;
            FT_Outline_EmboldenXY(shape,xstrength,0);
            FT_Outline_Translate(shape,-(xstrength/2),0);
        }
        double scale=(double)g->size_26_6/(64*face->units_per_EM);FT_BBox box;
        if(FT_Outline_Get_BBox(shape,&box)){status=ASTER_CORRUPT;break;}
        TextInk b={g->x+box.xMin*scale,g->y-box.yMax*scale,g->x+box.xMax*scale,g->y-box.yMin*scale,false};
        if(bounds.empty)bounds=b;else{bounds.left=fmin(bounds.left,b.left);bounds.top=fmin(bounds.top,b.top);bounds.right=fmax(bounds.right,b.right);bounds.bottom=fmax(bounds.bottom,b.bottom);}
        if(visit){Outline out={.visit=visit,.context=context,.scale=scale,.x=g->x,.y=g->y};
            const FT_Outline_Funcs funcs={move,line,conic,cubic,0,0};error=FT_Outline_Decompose(shape,&funcs,&out);
            if(!error && out.open){const double p[6]={0};error=emit(&out,ASTER_CLOSE,p);}
            status=out.status;if(error && status==ASTER_OK)status=ASTER_CORRUPT;
        }
    }
    status=aster_text_error(t,status);aster_vendor_leave(previous);if(status==ASTER_OK)*ink=bounds;return status;
}
AsterStatus text_font_baselines(AsterText *t,uint32_t id,float size,const char *language,TextBaselines *out)
{
    if(!t || !out)return ASTER_INVALID;*out=(TextBaselines){0};AsterFontMetrics metrics;
    AsterStatus status=aster_text_font_metrics(t,id,size,&metrics);if(status!=ASTER_OK || !size)return status;
    t->scope.failed=false;for(size_t i=0;i<ASTER_MAX_FONTS;++i)t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    int units=(int)lroundf(size*64);status=aster_font_size(t,id,units);
    if(status==ASTER_OK){AsterFont *font=aster_font(t,id);
        /* Canvas em edges use a one-em box. OS/2 typo proportions preserve
         * the alphabetic position when the font's ascent+descent exceed an em.
         * HB's generic fallback uses unnormalized extents/ink heuristics and
         * therefore cannot be used as a Canvas baseline policy. */
        TT_OS2 *os2=FT_Get_Sfnt_Table(font->face,FT_SFNT_OS2);
        double ascent=metrics.ascent,descent=metrics.descent;
        if(os2 && os2->version!=0xffff && os2->sTypoAscender>=0 && os2->sTypoDescender<=0 && os2->sTypoAscender!=os2->sTypoDescender){ascent=os2->sTypoAscender;descent=-os2->sTypoDescender;}
        double em=ascent+descent,over=em>0?size*ascent/em:size*.8;
        *out=(TextBaselines){metrics.ascent,metrics.descent,over,over-size,metrics.ascent*.8,-metrics.descent,0};
#if MCU_OPTIMIZE
        (void)language;
#else
        hb_position_t p;
        hb_ot_layout_baseline_tag_t tags[]={HB_OT_LAYOUT_BASELINE_TAG_HANGING,HB_OT_LAYOUT_BASELINE_TAG_IDEO_EMBOX_BOTTOM_OR_LEFT,HB_OT_LAYOUT_BASELINE_TAG_ROMAN};
        double *values[]={&out->hanging,&out->ideographic,&out->alphabetic},scale=units<64?units/(64.*64):1./64;
        for(unsigned i=0;i<3;++i)if(hb_ot_layout_get_baseline2(font->hb,tags[i],HB_DIRECTION_LTR,HB_SCRIPT_LATIN,hb_language_from_string(language?language:"und",-1),&p))*values[i]=p*scale;
#endif
    }
    status=aster_text_error(t,status);aster_vendor_leave(previous);return status;
}
