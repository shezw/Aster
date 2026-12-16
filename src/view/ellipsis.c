/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include <math.h>

typedef struct {
    size_t line;
    TextGlyphSlice keep;
    float edge;
} LineCut;
typedef struct ViewEllipsis {
    AsterTextLayout *ink,*marker;
    double left,right;
    size_t count;
    bool rtl,has_atomic;
    LineCut cuts[];
} ViewEllipsis;

void view_ellipsis_free(AsterView *v,ViewParagraph *p)
{
    ViewEllipsis *e=p->ellipsis;
    if(!e)return;
    aster_text_layout_destroy(e->ink);
    aster_text_layout_destroy(e->marker);
    aster_free(v->owner,e);
    p->ellipsis=NULL;
}
AsterTextLayout *view_ink_layout(const ViewParagraph *p)
{ return p->ellipsis?p->ellipsis->ink:p->layout; }

static bool spills(const AsterTextLine *line,bool rtl,double left,double right)
{
    return line->glyph_count && (rtl?line->x<left:line->x+line->width>right);
}

/* In bidi visual order the original advances already include kerning, shaped
 * ligatures and inline boxes. Keep whole clusters from the inline start. */
static LineCut cut_line(const AsterGlyph *g,const AsterTextLine *line,bool rtl,double limit)
{
    size_t first=line->first_glyph,end=first+line->glyph_count;
    size_t at=rtl?end:first;
    double pen=rtl?line->x+line->width:line->x;
    bool has_content=false;
    while(rtl?at>first:at<end){
        size_t next=at;
        const AsterGlyph *start=&g[rtl?next-1:next];
        bool edge=start->font==ASTER_TEXT_EDGE_FONT;
        double advance=0;
        do{
            const AsterGlyph *glyph=rtl?&g[--next]:&g[next++];
            advance+=glyph->advance;
            if(edge || !(rtl?next>first:next<end))break;
            const AsterGlyph *following=&g[rtl?next-1:next];
            if(following->cluster!=start->cluster || following->font==ASTER_TEXT_EDGE_FONT)break;
        }while(true);
        double after=pen+(rtl?-advance:advance);
        if(has_content && (rtl?after<limit:after>limit))break;
        has_content|=!edge;
        pen=after;at=next;
    }
    return (LineCut){.edge=(float)pen,.keep=rtl?(TextGlyphSlice){at,end-at}:(TextGlyphSlice){first,at-first}};
}

static AsterStatus prepare_paragraph(AsterView *v,ViewParagraph *p)
{
    if(v->document_highlight){
        for(size_t i=0;i<p->count;++i)if(v->nodes[p->runs[i].node].document_selected){
            view_ellipsis_free(v,p);
            return ASTER_OK;
        }
    }
    const ViewNode *box=&v->nodes[p->parent];
    double scroll_x,scroll_y;
    view_scroll_offset(v,p->parent,&scroll_x,&scroll_y);
    double left=box->x+box->box.border[VIEW_LEFT]+(double)box->box.scrollbar[VIEW_LEFT]+box->box.padding[VIEW_LEFT]-p->x+scroll_x;
    double right=left+box->box.content_width;
    bool rtl=css_computed_keyword(box->style,CSS_DIRECTION,"rtl");
    if(p->ellipsis && p->ellipsis->left==left && p->ellipsis->right==right && p->ellipsis->rtl==rtl)return ASTER_OK;
    view_ellipsis_free(v,p);

    const AsterTextLine *lines=aster_text_lines(p->layout);
    const AsterGlyph *glyphs=aster_text_glyphs(p->layout);
    size_t count=aster_text_metrics(p->layout).lines,overflow=0;
    for(size_t i=0;i<count;++i)if(spills(&lines[i],rtl,left,right))++overflow;
    if(!overflow)return ASTER_OK;
    if(overflow>(SIZE_MAX-sizeof(ViewEllipsis))/sizeof(LineCut) || count>SIZE_MAX/sizeof(TextGlyphSlice))return ASTER_LIMIT;
    ViewEllipsis *e=aster_allocate(v->owner,sizeof(*e)+overflow*sizeof(LineCut));
    if(!e)return ASTER_NOMEM;
    *e=(ViewEllipsis){.left=left,.right=right,.rtl=rtl};
    for(size_t i=0;i<p->count;++i)
        e->has_atomic|=v->nodes[p->runs[i].node].kind==VIEW_ATOMIC;
    p->ellipsis=e;
    uint32_t fonts[32];AsterTextStyle style;
    AsterStatus status=view_paragraph_text_style(v,p->parent,fonts,&style);
    if(status==ASTER_OK){
        style.align=ASTER_TEXT_LEFT;style.max_width=0;
        status=aster_text_layout(v->text,"…",3,&style,&e->marker);
    }
    TextGlyphSlice *slices=NULL;
    if(status==ASTER_OK){
        slices=aster_allocate(v->owner,count*sizeof(*slices));
        if(!slices)status=ASTER_NOMEM;
    }
    if(status==ASTER_OK){
        double marker=aster_text_metrics(e->marker).width;
        for(size_t i=0;i<count;++i){
            const AsterTextLine *line=lines+i;
            slices[i]=(TextGlyphSlice){line->first_glyph,line->glyph_count};
            if(!spills(line,rtl,left,right))continue;
            LineCut cut=cut_line(glyphs,line,rtl,rtl?left+marker:right-marker);
            cut.line=i;slices[i]=cut.keep;
            e->cuts[e->count++]=cut;
        }
        status=text_slice_ink(p->layout,slices,count,&e->ink);
    }
    aster_free(v->owner,slices);
    if(status!=ASTER_OK)view_ellipsis_free(v,p);
    return status;
}

AsterStatus view_ellipsis_prepare(AsterView *v)
{
    for(size_t i=0;i<v->count;++i)v->nodes[i].ellipsis_hidden=false;
    for(size_t i=0;i<v->paint_count;++i){
        const ViewPaintItem *item=&v->paint_items[i];
        if(item->kind!=VIEW_PAINT_ELLIPSIS)continue;
        ViewParagraph *p=item->paragraph;
        AsterStatus status=prepare_paragraph(v,p);
        if(status!=ASTER_OK)return status;
        if(!p->ellipsis || !p->ellipsis->has_atomic)continue;
        const AsterGlyph *glyphs=aster_text_glyphs(p->layout);
        const AsterTextLine *lines=aster_text_lines(p->layout);
        for(size_t j=0;j<p->ellipsis->count;++j){
            const LineCut *cut=&p->ellipsis->cuts[j];
            const AsterTextLine *line=lines+cut->line;
            size_t first=p->ellipsis->rtl?line->first_glyph:cut->keep.first+cut->keep.count;
            size_t end=p->ellipsis->rtl?cut->keep.first:line->first_glyph+line->glyph_count;
            for(size_t k=first;k<end;++k)if(glyphs[k].font==UINT32_MAX)
                v->nodes[p->runs[glyphs[k].span].node].ellipsis_hidden=true;
        }
    }
    /* An atomic inline can contain positioned descendants in other paint groups. */
    for(size_t i=1;i<v->count;++i)
        v->nodes[i].ellipsis_hidden|=v->nodes[v->nodes[i].parent].ellipsis_hidden;
    return ASTER_OK;
}

bool view_ellipsis_cut(const AsterView *v,const ViewNode *node,uint32_t line,double *edge,bool *rtl)
{
    if(!v->has_ellipsis || !line)return false;
    while(node->kind==VIEW_INLINE)node=&v->nodes[node->parent];
    for(const ViewParagraph *p=node->paragraphs;p;p=p->next){
        const ViewEllipsis *e=p->ellipsis;
        if(!e || line<p->first_line)continue;
        size_t target=line-p->first_line,lo=0,hi=e->count;
        while(lo<hi){size_t mid=lo+(hi-lo)/2;if(e->cuts[mid].line<target)lo=mid+1;else hi=mid;}
        if(lo<e->count && e->cuts[lo].line==target){
            *edge=p->x+e->cuts[lo].edge;*rtl=e->rtl;return true;
        }
    }
    return false;
}

AsterStatus view_ellipsis_paint(AsterView *v,const ViewPaintItem *item,AsterDrawNode *parent)
{
    const ViewParagraph *p=item->paragraph;
    const ViewEllipsis *e=p->ellipsis;
    if(!e || !css_computed_keyword(v->nodes[item->node].style,CSS_VISIBILITY,"visible"))return ASTER_OK;
    const AsterTextLine *lines=aster_text_lines(p->layout);
    AsterTextMetrics marker=aster_text_metrics(e->marker);
    AsterColor color=view_paint_color(v->nodes[item->node].style,CSS_COLOR);
    AsterRect bounds;
    if(!text_span_bounds(e->marker,0,&bounds))return ASTER_INVALID;
    for(size_t i=0;i<e->count;++i){
        const LineCut *cut=&e->cuts[i];
        double x=cut->edge-(e->rtl?marker.width:0);
        /* Glyph rasterization rounds origins in paragraph space. Applying the
         * fractional pen as a bitmap transform would resample the dots twice. */
        x=round(x);
        double y=round(lines[cut->line].baseline-marker.first_baseline);
        if(x+marker.width<=e->left || x>=e->right)continue;
        /* The normal effect chain supplies the block's rounded overflow clip. */
        AsterRect clip={e->left-x,bounds.y,e->right-e->left,bounds.height};
        AsterStatus status=view_paint_label(v,item->node,parent,e->marker,false,color,true,clip,p->x+x,p->y+y);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
