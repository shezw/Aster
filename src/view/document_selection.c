/* Aster | Native paragraph selection and painted glyph positions | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_selection.h"
#include "paragraph.h"
#include "control.h"
#include "ui_theme.h"
#include <float.h>
#include <math.h>

AsterStatus view_selection_record(AsterView *v,ViewSelectionMap *m,uint32_t node,uint32_t byte,uint32_t end,uint32_t from,uint32_t to)
{
    if(!view_node_real(&v->nodes[node]))return ASTER_OK;
    if(m->count==m->capacity){
        size_t next=m->capacity?m->capacity*2:16;
        if(next<m->capacity || next>SIZE_MAX/sizeof(*m->offsets))return ASTER_LIMIT;
        ViewTextOffset *p=aster_reallocate(v->owner,m->offsets,next*sizeof(*p));
        if(!p)return ASTER_NOMEM;
        m->offsets=p;m->capacity=next;
    }
    m->offsets[m->count++]=(ViewTextOffset){node,byte,end,from,to};
    return ASTER_OK;
}
void view_selection_map_free(AsterView *v,ViewSelectionMap *m)
{
    if(m){aster_text_layout_destroy(m->layout);aster_free(v->owner,m->offsets);aster_free(v->owner,m);}
}
/* Reconstruct the original normalized UTF-8 and its DOM UTF-16 provenance.
 * The retained line breaks, floats, visual run advances and strut govern the
 * second shape. Only paragraphs used for hit-testing or highlight get a map. */
AsterStatus view_selection_prepare(AsterView *v,ViewParagraph *p)
{
    if(p->selection)return ASTER_OK;
    ViewSelectionMap *m=aster_allocate(v->owner,sizeof(*m));
    if(!m)return ASTER_NOMEM;
    *m=(ViewSelectionMap){0};
    ViewParagraphWork work={.capture=m,.replay=p};
    AsterStatus st=ASTER_OK;
    uint32_t previous=UINT32_MAX;
    for(size_t i=0;i<p->count && st==ASTER_OK;++i){
        const ViewRunInfo *r=&p->runs[i];
        if(r->kind || r->node==previous)continue;
        previous=r->node;
        if(v->nodes[r->node].kind==VIEW_TEXT)st=view_paragraph_text(v,&work,r->node);
        else if(dom_is(v->nodes[r->node].node,"br"))st=view_paragraph_break(v,&work,r->node);
        else st=view_paragraph_object(v,&work,r->node,(AsterTextObject){0});
    }
    if(st!=ASTER_OK)goto done;
    if(work.count<p->count){
        ViewSourceRun *runs=aster_reallocate(v->owner,work.runs,p->count*sizeof(*runs));
        if(!runs){st=ASTER_NOMEM;goto done;}
        work.runs=runs;work.capacity=p->count;
    }
    work.count=p->count;
    for(size_t i=0;i<p->count;++i){
        const ViewRunInfo *r=&p->runs[i];
        const ViewNode *n=&v->nodes[r->node];
        bool atomic=!r->kind && n->kind!=VIEW_TEXT && !dom_is(n->node,"br");
        work.runs[i]=(ViewSourceRun){.node=r->node,.begin=r->begin,.end=r->end,.kind=r->kind,.atomic=atomic,
            .object={.ascent=r->ascent,.descent=r->descent}};
        if(r->kind){
            bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");
            unsigned side=(r->kind==ASTER_TEXT_INLINE_START)!=rtl?VIEW_LEFT:VIEW_RIGHT;
            work.runs[i].break_shaping=n->box.margin[side] || n->box.padding[side] || n->box.border[side];
        }
    }
    const AsterGlyph *glyphs=aster_text_glyphs(p->layout);
    size_t count=aster_text_metrics(p->layout).glyphs;
    for(size_t i=0;i<count;++i){
        const AsterGlyph *g=&glyphs[i];
        if(g->font==UINT32_MAX || g->font==ASTER_TEXT_EDGE_FONT)work.runs[g->span].object.advance=g->advance;
    }
    ViewParagraph *copy=NULL;
    st=view_paragraph_shape(v,&work,p->parent,NAN,false,&copy);
    if(st==ASTER_OK && copy){
        m->layout=copy->layout;copy->layout=NULL;p->selection=m;m=NULL;
    }else if(st==ASTER_OK)st=ASTER_NOT_FOUND;
    view_paragraph_free(v,copy);
done:
    view_paragraph_clear(v,&work);view_selection_map_free(v,m);return st;
}
static bool selectable(const AsterView *v,uint32_t i)
{
    for(;i!=UINT32_MAX;i=v->nodes[i].parent){
        const ViewNode *n=&v->nodes[i];
        if(!n->style)continue;
        if(css_computed_keyword(n->style,CSS_USER_SELECT,"none"))return false;
        if(css_computed_keyword(n->style,CSS_USER_SELECT,"text") || css_computed_keyword(n->style,CSS_USER_SELECT,"all"))return true;
    }
    return true;
}
static double distance(AsterRect b,double x,double y)
{
    double dx=fmax(0,fmax(b.x-x,x-b.x-b.width)),dy=fmax(0,fmax(b.y-y,y-b.y-b.height));
    return dx*dx+dy*dy;
}
AsterStatus view_prepare_caret_map(AsterView *v,ViewParagraph *chosen)
{
    if(v->selection_hit && v->selection_hit!=chosen){
        view_selection_map_free(v,v->selection_hit->selection);v->selection_hit->selection=NULL;
    }
    v->selection_hit=chosen;
    return view_selection_prepare(v,chosen);
}
static AsterStatus paragraph_point(AsterView *v,AsterNode *target,double x,double y,bool selection,DomPoint *out)
{
    *out=(DomPoint){0};
    if(!target || !target->view_slot)return ASTER_OK;
    AsterStatus status=aster_view_update(v);
    if(status!=ASTER_OK || !target->view_slot)return status;
    uint32_t root=target->view_slot-1;
    if(root>=v->count || v->nodes[root].node!=target)return ASTER_OK;
    if(selection && !selectable(v,root))return ASTER_OK;
    ViewParagraph *chosen=NULL;double best=DBL_MAX,local_x=0,local_y=0;
    for(uint32_t index=root;index<v->nodes[root].subtree_end;++index){
        const ViewNode *n=&v->nodes[index];
        if(n->kind!=VIEW_TEXT || !n->text_paragraph)continue;
        if(!view_node_real(n) || (selection && !selectable(v,index)) || !css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))continue;
        double px=x,py=y;
        if(!view_local_point(v,index,&px,&py))continue;
        for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){
            double d=distance(v->fragments[f].rect,px,py);
            if(d>=best)continue;
            best=d;chosen=n->text_paragraph;
            double dx,dy;view_inline_shift(v,index,chosen->parent,&dx,&dy);
            local_x=px-chosen->x-dx;local_y=py-chosen->y-dy;
        }
        if(best==0)break;
    }
    if(!chosen)return ASTER_OK;
    status=view_prepare_caret_map(v,chosen);
    if(status!=ASTER_OK)return status;
    const ViewSelectionMap *m=chosen->selection;
    AsterTextPosition pos;
    status=text_document_hit_test(m->layout,(float)local_x,(float)local_y,&pos);
    if(status!=ASTER_OK)return status;
    const ViewTextOffset *prior=NULL,*next=NULL;
    for(size_t i=0;i<m->count;++i){
        const ViewTextOffset *offset=&m->offsets[i];
        if(offset->end_byte<=pos.offset)prior=offset;
        if(offset->byte>=pos.offset){next=offset;break;}
    }
    if(prior && (!next || pos.affinity==ASTER_TEXT_UPSTREAM))*out=(DomPoint){v->nodes[prior->node].node,prior->end_units};
    else if(next)*out=(DomPoint){v->nodes[next->node].node,next->units};
    return ASTER_OK;
}
AsterStatus view_caret_point(void *opaque,double x,double y,DomPoint *out)
{
    AsterView *v=opaque;
    AsterNode *target=NULL;
    *out=(DomPoint){0};
    AsterStatus status=aster_view_hit_test(v,x,y,&target);
    if(status!=ASTER_OK || !target || !target->view_slot)return status;
    uint32_t index=target->view_slot-1;
    if(index>=v->count || v->nodes[index].node!=target)return ASTER_OK;
    ViewNode *box=&v->nodes[index];
    if(dom_edit_text_field(target) && box->control){
        uint32_t offset=0;
        status=view_control_offset_at(v,index,x,y,&offset);
        if(status==ASTER_OK)*out=(DomPoint){target,offset};
        return status;
    }
    status=paragraph_point(v,target,x,y,false,out);
    if(status==ASTER_OK && !out->node)*out=(DomPoint){target,0};
    return status;
}

AsterStatus view_caret_geometry(void *opaque,DomPoint point,AsterRect *rect)
{
    AsterView *v=opaque;
    *rect=(AsterRect){0};
    AsterStatus status=aster_view_update(v);
    if(status!=ASTER_OK || !point.node->view_slot)return status;
    uint32_t index=point.node->view_slot-1;
    if(index>=v->count || v->nodes[index].node!=point.node)return ASTER_OK;
    ViewNode *box=&v->nodes[index];
    if(dom_edit_text_field(point.node) && box->control)
        return view_control_caret_geometry(v,index,point.offset,0,rect);
    if(box->kind!=VIEW_TEXT || !box->text_paragraph)return ASTER_OK;
    ViewParagraph *p=box->text_paragraph;
    status=view_prepare_caret_map(v,p);
    if(status!=ASTER_OK)return status;
    ViewSelectionMap *map=p->selection;
    for(size_t i=0;i<map->count;++i){
        const ViewTextOffset *o=&map->offsets[i];
        if(o->node!=index || o->end_units<point.offset)continue;
        bool at_end=point.offset==o->end_units;
        AsterTextPosition pos={at_end?o->end_byte:o->byte,at_end?ASTER_TEXT_UPSTREAM:ASTER_TEXT_DOWNSTREAM};
        AsterTextCaret caret;
        status=aster_text_caret(map->layout,pos,&caret);
        if(status!=ASTER_OK)return status;
        double dx,dy;view_inline_shift(v,index,p->parent,&dx,&dy);
        *rect=view_client_rect(v,index,(AsterRect){p->x+dx+caret.x,p->y+dy+caret.y,0,caret.height});
        return ASTER_OK;
    }
    return ASTER_OK;
}

AsterStatus view_selection_pointer(AsterView *v,AsterNode *target,const AsterInput *e,bool extend,bool *tracking)
{
    if(e->type==ASTER_POINTER_DOWN){
        *tracking=false;
        for(AsterNode *n=target;n;n=n->parent)
            if(dom_name_in(n,"input textarea select button option"))return ASTER_OK;
    }
    DomPoint point;
    AsterStatus status=paragraph_point(v,target,e->x,e->y,true,&point);
    if(status!=ASTER_OK)return status;
    if(!point.node){
        if(e->type==ASTER_POINTER_DOWN && !extend)dom_selection_use(v->document,NULL,false);
        return ASTER_OK;
    }
    DomLiveRange *r=v->document->selection;
    DomPoint anchor=point;
    if(extend && r)anchor=v->document->selection_backward?r->end:r->start;
    if(dom_point_root(anchor.node)!=v->document->root)return ASTER_OK;
    *tracking=true;
    if(r){
        DomPoint old_anchor=v->document->selection_backward?r->end:r->start;
        DomPoint old_focus=v->document->selection_backward?r->start:r->end;
        if(old_anchor.node==anchor.node && old_anchor.offset==anchor.offset &&
           old_focus.node==point.node && old_focus.offset==point.offset)return ASTER_OK;
    }
    if(extend && r && r->start.node==r->end.node && r->start.offset==r->end.offset){
        bool canceled=false;
        const DomUIEvent event={.kind=DOM_UI_EVENT,.bubbles=true,.cancelable=true,.timestamp_ns=e->timestamp_ns};
        /* Listeners may move/remove text or replace the selection. Re-hit after
         * dispatch and take the anchor from the current live range. */
        status=view_ui_event(v,anchor.node,"selectstart",&event,&canceled);
        if(status!=ASTER_OK || canceled){*tracking=false;return status;}
        r=v->document->selection;
        if(!r){*tracking=false;return ASTER_OK;}
        status=paragraph_point(v,target,e->x,e->y,true,&point);
        if(status!=ASTER_OK || !point.node)return status;
        anchor=v->document->selection_backward?r->end:r->start;
        if(dom_point_root(anchor.node)!=v->document->root)return ASTER_OK;
    }
    return dom_selection_points(v->document,anchor,point);
}
static bool intersects(const DomLiveRange *r,AsterNode *node)
{
    if(!r || node->type!=ASTER_NODE_TEXT || dom_point_root(r->start.node)!=node->document->root)return false;
    return dom_point_order(r->end,(DomPoint){node,0})>0 &&
           dom_point_order(r->start,(DomPoint){node,dom_point_length(node)})<0;
}
typedef struct {
    AsterView *view;
    ViewSelectionInk *ink;
    double dx,dy;
    AsterStatus status;
} CollectHighlight;
static bool collect_rect(void *opaque,const AsterTextSelectionRect *r)
{
    CollectHighlight *c=opaque;
    ViewSelectionInk *ink=c->ink;
    if(ink->count==ink->capacity){
        if(ink->capacity>SIZE_MAX/(2*sizeof(*ink->rects))){c->status=ASTER_LIMIT;return false;}
        size_t size=ink->capacity*2*sizeof(*ink->rects);
        AsterRect *grown=aster_reallocate(c->view->owner,ink->rects==ink->local?NULL:ink->rects,size);
        if(!grown){c->status=ASTER_NOMEM;return false;}
        if(ink->rects==ink->local)memcpy(grown,ink->local,sizeof(ink->local));
        ink->rects=grown;ink->capacity*=2;
    }
    ink->rects[ink->count++]=(AsterRect){r->x+c->dx,r->y+c->dy,r->width,r->height};
    return true;
}
static AsterColor highlight_color(const CssComputedValue *v)
{
    const float *c=css_used_rgba(v,(float[4]){0});
    return (AsterColor){lroundf(c[0]*255),lroundf(c[1]*255),lroundf(c[2]*255),lroundf(c[3]*255)};
}
bool view_text_byte_range(ViewParagraph *p,uint32_t node,uint32_t start,uint32_t end,uint32_t *first,uint32_t *last)
{
    *first=UINT32_MAX;*last=0;
    ViewSelectionMap *m=p->selection;
    for(size_t i=0;i<m->count;++i){
        const ViewTextOffset *o=&m->offsets[i];
        if(o->node!=node || o->end_units<=start || o->units>=end || o->end_byte>p->source_length)continue;
        if(*first==UINT32_MAX)*first=o->byte;
        *last=o->end_byte;
    }
    return *first<*last;
}
static AsterStatus selected_rects(AsterView *v,const ViewPaintItem *item,ViewSelectionInk *ink)
{
    ViewParagraph *p=item->paragraph;
    ViewNode *n=&v->nodes[item->node];
    const DomLiveRange *range=v->document->selection;
    AsterStatus status=view_selection_prepare(v,p);
    if(status!=ASTER_OK)return status;
    uint32_t start=n->node==range->start.node?range->start.offset:0;
    uint32_t end=n->node==range->end.node?range->end.offset:UINT32_MAX;
    uint32_t first,last;
    if(!view_text_byte_range(p,item->node,start,end,&first,&last))return ASTER_OK;
    ViewSelectionMap *m=p->selection;
    CollectHighlight collector={.view=v,.ink=ink,.status=ASTER_OK};
    view_inline_shift(v,item->node,p->parent,&collector.dx,&collector.dy);
    status=aster_text_selection(m->layout,first,last,collect_rect,&collector);
    return status==ASTER_OK?collector.status:status;
}
AsterStatus view_selection_background(AsterView *v,const ViewPaintItem *item,AsterDrawNode *group,ViewSelectionInk *ink)
{
    *ink=(ViewSelectionInk){0};ink->rects=ink->local;ink->capacity=4;
    ViewNode *n=&v->nodes[item->node];
    const DomLiveRange *range=v->document->selection;
    if(!v->document_highlight || !view_node_real(n) || !intersects(range,n->node) || !selectable(v,item->node))return ASTER_OK;
    n->document_selected=true;
    ViewParagraph *p=item->paragraph;
    AsterStatus status=selected_rects(v,item,ink);
    /* Only the paragraph under the pointer keeps a map between frames.
     * Selecting a long document never accumulates a second layout per paragraph. */
    if(p!=v->selection_hit){view_selection_map_free(v,p->selection);p->selection=NULL;}
    if(status!=ASTER_OK || !ink->count)return status;
    CssComputedValue colors[2];bool authored=false;
    status=css_document_selection_colors(v->styles,n->node->parent,colors,&authored);
    if(status!=ASTER_OK)return status;
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    bool dark=aster_ui_style_is_dark(v,n->style);
    ink->foreground=authored?highlight_color(&colors[0]):(dark?t->primary:t->on_surface);
    AsterColor bg=authored?highlight_color(&colors[1]):t->primary_tint;
    for(size_t i=0;bg.a && i<ink->count && status==ASTER_OK;++i){
        const AsterRect *r=&ink->rects[i];
        status=view_fill_rectangle(v,group,p->x+r->x,p->y+r->y,r->width,r->height,bg,UINT32_MAX);
    }
    return status;
}
void view_document_selection_changed(void *opaque)
{
    AsterView *v=opaque;
    /* A script-owned range still receives DOM notifications. This subscriber
     * owns only selection ink and its damage, including for ranges set before attach. */
    if(v->owner->config.disable_page_text_selection)return;
    DomLiveRange *r=v->document->selection;
    bool highlight=r && (r->start.node!=r->end.node || r->start.offset!=r->end.offset);
    if(!highlight && !v->document_highlight)return;
    v->document_highlight=highlight;
    v->paint_dirty=true;
    if(v->dirty || v->busy || !v->count || v->revision!=v->document->revision){
        view_damage_full(v);return;
    }
    for(uint32_t i=0;i<v->count;++i){
        ViewNode *n=&v->nodes[i];
        if(n->kind!=VIEW_TEXT || !view_node_real(n) || !n->text_paragraph)continue;
        bool selected=highlight && intersects(r,n->node);
        if(!selected && !n->document_selected)continue;
        n->document_selected=selected;
        ViewParagraph *p=n->text_paragraph;
        double dx,dy;view_inline_shift(v,i,p->parent,&dx,&dy);
        const AsterTextLine *lines=aster_text_lines(p->layout);
        for(size_t j=0;j<aster_text_metrics(p->layout).lines;++j){
            const AsterTextLine *line=&lines[j];
            /* Include the separator's selected advance outside ordinary glyph
             * bounds. Use the clipped visible line strip for a hard break. */
            AsterRect bounds={p->x+dx+line->x,p->y+dy+line->top,line->width,line->height},clip;
            if(j+1<aster_text_metrics(p->layout).lines && line->end<lines[j+1].begin){
                if(!view_paint_screen_clip(v,i,true,&clip)){view_damage_full(v);return;}
                bounds.x=clip.x;bounds.width=clip.width;
            }
            view_damage_visible_bounds(v,i,bounds);
        }
    }
}
