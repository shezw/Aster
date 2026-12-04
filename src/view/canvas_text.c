/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../canvas/text.h"
#include "../canvas/path.h"
#include "../css/font_shorthand.h"
#include "../text/outline.h"
#include <math.h>
typedef struct {CanvasPath path;double x,y,scale;} TextPath;
static AsterStatus outline(void *context,AsterPathOp op,const double p[6])
{
    TextPath *out=context;CanvasPathOperation operation=op==ASTER_MOVE?CANVAS_PATH_MOVE:op==ASTER_LINE?CANVAS_PATH_LINE:op==ASTER_CUBIC?CANVAS_PATH_CUBIC:CANVAS_PATH_CLOSE;
    CanvasMatrix m={out->scale,0,0,1,out->x,out->y};return canvas_path_build(&out->path,m,operation,p);
}
static double anchor(CanvasTextAlign align,bool rtl,double width)
{
    if(align==CANVAS_TEXT_CENTER)return width/2;
    return align==CANVAS_TEXT_RIGHT || (align==CANVAS_TEXT_START && rtl) || (align==CANVAS_TEXT_END && !rtl)?width:0;
}
static double baseline(CanvasTextBaseline kind,const TextBaselines *b)
{
    switch(kind){
    case CANVAS_TEXT_TOP:return b->em_over;
    case CANVAS_TEXT_HANGING:return b->hanging;
    case CANVAS_TEXT_MIDDLE:return (b->em_over+b->em_under)/2;
    case CANVAS_TEXT_IDEOGRAPHIC:return b->ideographic;
    case CANVAS_TEXT_BOTTOM:return b->em_under;
    default:return b->alphabetic;
    }
}
static const char *language(AsterNode *n)
{for(;n;n=n->parent){AsterStringView value=aster_node_attribute(n,"lang",NULL);if(value.length)return value.data;}return "und";}
static size_t separator(const unsigned char *p,size_t n)
{
    if(*p=='\t'||*p=='\n'||*p=='\v'||*p=='\f'||*p=='\r')return 1;
    return n>=3 && p[0]==0xe2 && p[1]==0x80 && (p[2]==0xa8 || p[2]==0xa9)?3:0;
}
AsterStatus view_canvas_text(void *context,AsterNode *node,const CanvasTextRequest *request,CanvasTextMetrics *out)
{
    AsterView *v=context;if(out)*out=(CanvasTextMetrics){0};
    if(!v || !node || node->document!=v->document || !node->canvas || !request || !out || (!request->text && request->length))return ASTER_INVALID;
    if(v->owner->closed)return ASTER_CLOSED;if(v->busy)return ASTER_BUSY;
    if(!request->measure && (!isfinite(request->x) || !isfinite(request->y) || isnan(request->max_width) || request->max_width<=0))return ASTER_OK;
    CanvasPaintState state=canvas_paint_state(node->canvas);AsterStatus status=ASTER_OK;
    if(!state.font){CanvasFont *font=NULL;status=css_canvas_font_node(node,(AsterStringView){"10px sans-serif",15},&font);
        if(status==ASTER_OK){state.font=font;status=canvas_paint_set_state(node->canvas,&state);}canvas_font_release(font);}
    if(status!=ASTER_OK)return status;
    if(css_document_style_needs_update(v->styles))status=v->document->view_flush(v,false);
    if(status!=ASTER_OK)return status;
    bool rtl=state.text_direction==CANVAS_TEXT_RTL;
    if(state.text_direction==CANVAS_TEXT_INHERIT){
        const CssComputed *element=NULL;
        if(status==ASTER_OK)status=css_document_style_get(v->styles,node,&element);
        if(status==ASTER_NOT_FOUND)status=ASTER_OK;
        if(status==ASTER_OK && element)rtl=css_computed_keyword(element,CSS_DIRECTION,"rtl");
    }
    if(status!=ASTER_OK)return status;
    /* No author callbacks run while shaped resources are borrowed. */
    v->busy=true;++v->owner->callback_depth;
    const CssComputed *font=state.font->value;const char *lang=language(node);
    char *normalized=NULL;const char *text=request->text?request->text:"";size_t length=request->length;
    for(size_t i=0;i<length;++i)if(separator((const unsigned char *)text+i,length-i)){
        normalized=aster_allocate(v->owner,request->length);if(!normalized){status=ASTER_NOMEM;break;}
        size_t out=0;for(size_t in=0;in<length;){size_t n=separator((const unsigned char *)text+in,length-in);
            if(n){normalized[out++]=' ';in+=n;}else normalized[out++]=text[in++];}
        text=normalized;length=out;break;}
    uint32_t fonts[32];AsterTextStyle style={0};AsterTextLayout *layout=NULL;TextBaselines baselines={0};TextInk ink={.empty=true};
    if(status==ASTER_OK)status=view_fonts_require_metrics(v->fonts,font);
    if(status==ASTER_OK)status=view_fonts_style(v->fonts,font,lang,fonts,32,&style);
    style.nowrap=style.single_line=true;style.trim_spaces=false;style.direction=rtl?ASTER_DIRECTION_RTL:ASTER_DIRECTION_LTR;
    if(status==ASTER_OK)status=view_fonts_layout(v->fonts,font,text,length,&style,&layout);
    size_t count=0;if(status==ASTER_OK)status=view_fonts_select(v->fonts,font,fonts,32,&count);
    if(status==ASTER_OK && !count)status=ASTER_NOT_FOUND;
    if(status==ASTER_OK)status=text_font_baselines(v->text,fonts[0],style.size,lang,&baselines);
    if(status==ASTER_OK){
        AsterTextMetrics metrics=aster_text_metrics(layout);double a=anchor(state.text_align,rtl,metrics.width),b=baseline(state.text_baseline,&baselines);
        double scale=metrics.width>request->max_width?request->max_width/metrics.width:1;
        TextPath path={.path={.owner=v->owner},.x=request->x-a*scale,.y=request->y+b-metrics.first_baseline,.scale=scale};
        status=text_layout_outline(layout,request->measure?NULL:outline,&path,&ink);
        if(status==ASTER_OK){
            *out=(CanvasTextMetrics){{metrics.width,ink.empty?0:a-ink.left,ink.empty?0:ink.right-a,
                baselines.ascent-b,baselines.descent+b,
                ink.empty?0:metrics.first_baseline-ink.top-b,ink.empty?0:ink.bottom-metrics.first_baseline+b,
                baselines.em_over-b,-baselines.em_under+b,baselines.hanging-b,baselines.alphabetic-b,baselines.ideographic-b}};
            if(!request->measure)status=path.path.count?canvas_paint_object(node->canvas,&path.path,request->stroke,ASTER_FILL_NONZERO):canvas_paint_empty_source(node->canvas);
        }
        canvas_path_dispose(&path.path);
    }
    aster_text_layout_destroy(layout);aster_free(v->owner,normalized);
    --v->owner->callback_depth;v->busy=false;return status;
}
