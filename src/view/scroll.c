/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "scrollbar.h"
#include "scroll_physics.h"
#include <math.h>
AsterRect view_padding_rect(const ViewNode *n)
{
    return (AsterRect){n->x+n->box.border[VIEW_LEFT]+(double)n->box.scrollbar[VIEW_LEFT],
        n->y+n->box.border[VIEW_TOP]+(double)n->box.scrollbar[VIEW_TOP],
        n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT],
        n->box.content_height+n->box.padding[VIEW_TOP]+n->box.padding[VIEW_BOTTOM]};
}
void view_scroll_edges(const CssComputed *style,CssProperty first,double w,double h,double edges[4])
{
    for(unsigned i=0;i<4;++i){
        double n=style?css_computed_length(style,(CssProperty)(first+i),i%2?w:h,0):0;
        edges[i]=isfinite(n)?n:0;
    }
}
static void include(AsterRect *a,AsterRect b)
{
    double right=fmax(a->x+a->width,b.x+b.width),bottom=fmax(a->y+a->height,b.y+b.height);
    a->x=fmin(a->x,b.x); a->y=fmin(a->y,b.y); a->width=right-a->x; a->height=bottom-a->y;
}
static bool keyword(const ViewNode *n,unsigned axis,const char *word)
{ return n->style && css_computed_keyword(n->style,axis ? CSS_OVERFLOW_Y : CSS_OVERFLOW_X,word); }
static bool is_root(const AsterView *v,uint32_t i)
{ return i && view_node_real(&v->nodes[i]) && v->nodes[i].node->parent==v->document->root; }
static bool propagated(const AsterView *v,uint32_t i)
{ return is_root(v,i) || (i && i==v->overflow_source); }
bool view_clips(const AsterView *v,uint32_t i,unsigned axis)
{
    return i && v->nodes[i].kind!=VIEW_INLINE && v->nodes[i].kind!=VIEW_TEXT &&
        !propagated(v,i) && ((v->nodes[i].control && !view_range(v->nodes[i].node)) || view_contains_paint(&v->nodes[i]) || !keyword(&v->nodes[i],axis,"visible"));
}
bool view_user_scrollable(const AsterView *v,uint32_t i,unsigned axis)
{
    if(!i){uint32_t source=v->overflow_source;return source==UINT32_MAX || (!keyword(&v->nodes[source],axis,"hidden")&&!keyword(&v->nodes[source],axis,"clip"));}
    return !propagated(v,i)&&view_clips(v,i,axis)&&(keyword(&v->nodes[i],axis,"auto")||keyword(&v->nodes[i],axis,"scroll"));
}
/* Out-of-flow boxes chain to their containing block. A viewport-fixed box
 * can still initiate a scroll of the viewport, which has no parent. */
uint32_t view_scroll_chain_parent(const AsterView *v,uint32_t i)
{
    if (!i) return UINT32_MAX;
    uint32_t parent=view_effect_parent(v,i);
    return parent==UINT32_MAX ? 0 : parent;
}
bool view_scroll_chain_stops(const AsterView *v,uint32_t i,unsigned axis)
{
    const ViewNode *n=&v->nodes[i];
    CssProperty policy=axis ? CSS_OVERSCROLL_BEHAVIOR_Y : CSS_OVERSCROLL_BEHAVIOR_X;
    if (!i || !n->style || !n->style->values[policy].keyword) return false;
    if (!view_clips(v,i,axis) || keyword(n,axis,"clip") || keyword(n,axis,"visible")) return false;
    return css_computed_keyword(n->style,policy,"contain") || css_computed_keyword(n->style,policy,"none");
}
bool view_programmatic_scrollport(const AsterView *v,uint32_t i,unsigned axis)
{ return !i || (view_clips(v,i,axis) && !keyword(&v->nodes[i],axis,"clip") && (v->nodes[i].control || !keyword(&v->nodes[i],axis,"visible"))); }
static bool reversed(const AsterView *v,uint32_t i,unsigned axis)
{
    const ViewNode *n=&v->nodes[i];
    if (!i) {
        for (i=1;i<v->count && !is_root(v,i);++i) {}
        if (i==v->count) return false; n=&v->nodes[i];
    }
    bool flex=view_is_flex(n),column=flex && (css_computed_keyword(n->style,CSS_FLEX_DIRECTION,"column") || css_computed_keyword(n->style,CSS_FLEX_DIRECTION,"column-reverse"));
    bool wrap=flex && css_computed_keyword(n->style,CSS_FLEX_WRAP,"wrap-reverse");
    if (axis) return column ? css_computed_keyword(n->style,CSS_FLEX_DIRECTION,"column-reverse") : wrap;
    bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");
    return rtl!=(column ? wrap : flex && css_computed_keyword(n->style,CSS_FLEX_DIRECTION,"row-reverse"));
}
static double extent(const AsterView *v,uint32_t i,unsigned axis)
{
    if (v->scroll_layout_dirty) (void)view_scroll_layout((AsterView *)v);
    AsterRect p=view_padding_rect(&v->nodes[i]),o=v->nodes[i].overflow;
    double start=axis ? p.y : p.x,size=axis ? p.height : p.width;
    double low=axis ? o.y : o.x,high=low+(axis ? o.height : o.width);
    return fmax(size,reversed(v,i,axis) ? start+size-low : high-start);
}
bool view_scrollbar_axis(const AsterView *v,uint32_t i,unsigned axis,double *minimum,double *maximum)
{
    if (!view_user_scrollable(v,i,axis) || !view_scrollbar_width(v,i)) return false;
    AsterRect port=view_padding_rect(&v->nodes[i]);
    double range=fmax(0,extent(v,i,axis)-(axis?port.height:port.width));
    uint32_t css=i?i:v->overflow_source;
    if (!range && (css==UINT32_MAX || !keyword(&v->nodes[css],axis,"scroll"))) return false;
    *minimum=reversed(v,i,axis)?-range:0;
    *maximum=*minimum+range;
    return true;
}

static double clamp(const AsterView *v,uint32_t i,unsigned axis,double value)
{
    if (!isfinite(value) || !view_programmatic_scrollport(v,i,axis)) return 0;
    AsterRect p=view_padding_rect(&v->nodes[i]); double limit=extent(v,i,axis)-(axis ? p.height : p.width);
    return reversed(v,i,axis) ? fmin(0,fmax(-limit,value)) : fmax(0,fmin(limit,value));
}
bool view_scroll_area(const AsterView *v,uint32_t i,AsterRect *out)
{
    AsterRect rect=view_padding_rect(&v->nodes[i]);bool any=false;
    for(unsigned axis=0;axis<2;++axis)if(view_programmatic_scrollport(v,i,axis)){
        double size=extent(v,i,axis),old=axis?rect.height:rect.width;any=true;
        if(axis){if(reversed(v,i,axis))rect.y-=size-old;rect.height=size;}
        else {if(reversed(v,i,axis))rect.x-=size-old;rect.width=size;}
    }
    *out=rect;return any;
}
static void complete(DomScrollCompletion callback,bool interrupted,bool immediate)
{ if (callback.finish) callback.finish(callback.context,interrupted,immediate); }
static void end_motion(AsterView *v,ViewScroll *s,bool interrupted)
{
    ViewScrollMotion *m=s->motion; if (!m) return;
    DomScrollCompletion callback=m->completion; s->motion=NULL;
    aster_free(v->owner,m); complete(callback,interrupted,false);
}
void view_scroll_forget_requests(void *opaque)
{
    AsterView *v=opaque;
    for (ViewScroll *s=v->scrolls;s;s=s->next) if (s->motion) s->motion->completion=(DomScrollCompletion){0};
}
void view_scroll_clear(AsterView *v)
{
    view_fragment_cancel(v);
    v->document->anchor_style_changed=NULL;
    for (size_t i=0;i<v->count;++i) v->nodes[i].scroll=NULL;
    while (v->scrolls) {
        ViewScroll *s=v->scrolls; v->scrolls=s->next;
        end_motion(v,s,true); view_scroll_physics_free(v,s); aster_node_release(s->anchor); aster_node_release(s->node); aster_free(v->owner,s);
    }
}
void view_scroll_detach(void *opaque,AsterNode *root)
{
    /* Already queued events describe completed movement and survive unlink. */
    AsterView *v=opaque; ViewScroll **link=&v->scrolls;
    if(v->loading_fragment && view_ancestor(root,v->loading_fragment))view_fragment_cancel(v);
    while (*link) {
        ViewScroll *s=*link; AsterNode *n=s->node;
        if(s->anchor && view_ancestor(root,s->anchor))view_node_assign(&s->anchor,NULL);
        while (n && n!=root) n=n->parent;
        if (!n) { link=&s->next; continue; }
        for (size_t i=0;i<v->count;++i) if (v->nodes[i].scroll==s) v->nodes[i].scroll=NULL;
        *link=s->next; end_motion(v,s,true); view_scroll_physics_free(v,s); aster_node_release(s->anchor); aster_node_release(s->node); aster_free(v->owner,s);
    }
    if(!v->scrolls)v->document->anchor_style_changed=NULL;
}
void view_scroll_offset(const AsterView *v,uint32_t index,double *x,double *y)
{
    const ViewScroll *s=v->nodes[index].scroll;
    if(!s){*x=0;*y=0;return;}
    if(!v->scroll_layout_dirty && s->clamp_valid && s->clamp_gen==v->scroll_clamp_gen &&
       s->clamp_node==index && s->clamp_raw_x==s->x && s->clamp_raw_y==s->y){
        *x=s->clamp_x;*y=s->clamp_y;return;
    }
    double cx=clamp(v,index,0,s->x),cy=clamp(v,index,1,s->y);
    ViewScroll *ms=(ViewScroll *)s;
    ms->clamp_raw_x=s->x;ms->clamp_raw_y=s->y;
    ms->clamp_x=cx;ms->clamp_y=cy;
    ms->clamp_node=index;ms->clamp_gen=v->scroll_clamp_gen;
    ms->clamp_valid=!v->scroll_layout_dirty;
    *x=cx;*y=cy;
}
enum {
    SCROLL_F_ORDERS=1u<<0,
    SCROLL_F_CLIP_X=1u<<1,
    SCROLL_F_CLIP_Y=1u<<2,
    SCROLL_F_PORT_X=1u<<3,
    SCROLL_F_PORT_Y=1u<<4
};
static void content_flagged(AsterView *v,uint32_t index,AsterRect r,uint8_t fl)
{
    ViewNode *n=&v->nodes[index];
    if (fl&SCROLL_F_PORT_X) {
        if (reversed(v,index,0)) { r.x-=n->box.padding[VIEW_LEFT]; r.width+=n->box.padding[VIEW_LEFT]; }
        else r.width+=n->box.padding[VIEW_RIGHT];
    }
    if (fl&SCROLL_F_PORT_Y) {
        if (reversed(v,index,1)) { r.y-=n->box.padding[VIEW_TOP]; r.height+=n->box.padding[VIEW_TOP]; }
        else r.height+=n->box.padding[VIEW_BOTTOM];
    }
    include(&n->overflow,r);
}
AsterStatus view_scroll_layout(AsterView *v)
{
    v->scroll_layout_dirty=false;
    ++v->scroll_clamp_gen;
    v->overflow_source=UINT32_MAX;
    for (uint32_t i=1;i<v->count;++i) if (is_root(v,i)) {
        v->overflow_source=i;
        if (dom_is(v->nodes[i].node,"html") && keyword(&v->nodes[i],0,"visible") && keyword(&v->nodes[i],1,"visible"))
            for (uint32_t c=v->nodes[i].first;c!=UINT32_MAX;c=v->nodes[c].next)
                if (view_node_real(&v->nodes[c]) && dom_is(v->nodes[c].node,"body")) { v->overflow_source=c; break; }
        break;
    }
    v->has_user_scrollable=view_user_scrollable(v,0,0) || view_user_scrollable(v,0,1);
    uint8_t stack_flags[1024],*flags=stack_flags;
    if(v->count>sizeof(stack_flags)){
        flags=aster_allocate(v->owner,v->count);
        if(!flags)return ASTER_NOMEM;
    }
    for (size_t i=0;i<v->count;++i) {
        ViewNode *n=&v->nodes[i];
        n->overflow=view_padding_rect(n);
        uint8_t fl=0;
        if(!i){
            fl=SCROLL_F_PORT_X|SCROLL_F_PORT_Y;
        }else if(n->kind!=VIEW_TEXT && n->kind!=VIEW_INLINE){
            if(view_orders_items(n))fl|=SCROLL_F_ORDERS;
            if(!propagated(v,(uint32_t)i)){
                bool base=n->control!=NULL || view_contains_paint(n);
                bool vis_x=keyword(n,0,"visible"),vis_y=keyword(n,1,"visible");
                if(base || !vis_x){
                    fl|=SCROLL_F_CLIP_X;
                    if(!keyword(n,0,"clip") && (n->control || !vis_x)){
                        fl|=SCROLL_F_PORT_X;
                        if(!v->has_user_scrollable && (keyword(n,0,"auto") || keyword(n,0,"scroll")))v->has_user_scrollable=true;
                    }
                }
                if(base || !vis_y){
                    fl|=SCROLL_F_CLIP_Y;
                    if(!keyword(n,1,"clip") && (n->control || !vis_y)){
                        fl|=SCROLL_F_PORT_Y;
                        if(!v->has_user_scrollable && (keyword(n,1,"auto") || keyword(n,1,"scroll")))v->has_user_scrollable=true;
                    }
                }
            }
        }
        flags[i]=fl;
    }
    for (size_t index=v->count;index-->0;) {
        ViewNode *n=&v->nodes[index];
        uint8_t nfl=flags[index];
        for (ViewParagraph *p=n->paragraphs;p;p=p->next) if (!p->empty) {
            AsterTextMetrics m=aster_text_metrics(p->layout); const AsterTextLine *lines=aster_text_lines(p->layout);
            for (size_t line=0;line<m.lines;++line) {
                const AsterTextLine *l=&lines[line]; content_flagged(v,(uint32_t)index,(AsterRect){p->x+l->x,p->y+l->top,l->width,l->height},nfl);
            }
        }
        if(n->kind==VIEW_INLINE || n->kind==VIEW_TEXT) {
            double x,y;view_inline_shift(v,(uint32_t)index,n->positioning_parent,&x,&y);
            if(x || y){
                uint8_t pfl=flags[n->positioning_parent];
                for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next)
                    content_flagged(v,n->positioning_parent,v->fragments[f].rect,pfl);
            }
        }
        if(n->control && n->control->layout){
            AsterTextMetrics m=aster_text_metrics(n->control->layout);
            const AsterTextLine *lines=aster_text_lines(n->control->layout);
            double trailing=view_spin_text_inset(n);
            if(trailing && css_computed_keyword(n->style,CSS_DIRECTION,"rtl"))trailing=0;
            for(size_t j=0;j<m.lines;++j)content_flagged(v,(uint32_t)index,(AsterRect){
                n->x+n->control->x+lines[j].x,n->y+n->control->y+lines[j].top,
                lines[j].width+1+trailing,lines[j].height},nfl);
        }
        if (!index || n->kind==VIEW_TEXT || n->kind==VIEW_INLINE || view_viewport_fixed(v,(uint32_t)index)) continue;
        uint32_t parent=n->positioning_parent;
        if (parent==UINT32_MAX) continue;
        ViewNode *container=&v->nodes[parent];
        uint8_t pfl=flags[parent];
        AsterRect border={n->x,n->y,view_box_border_width(&n->box),view_box_border_height(&n->box)},o=n->overflow;
        /* Margin areas and descendant overflow are separate union members.
         * In particular, neither margins nor end padding may be added again
         * beyond overflow belonging to a descendant's own content. */
        double m[4]; memcpy(m,n->box.margin,sizeof(m));
        if (!(pfl&SCROLL_F_ORDERS)) for (unsigned side=VIEW_RIGHT;side<=VIEW_LEFT;side+=2)
            m[side]=css_computed_keyword(n->style,(CssProperty)(CSS_MARGIN_TOP+side),"auto") ? 0 :
                css_computed_length(n->style,(CssProperty)(CSS_MARGIN_TOP+side),container->box.content_width,0);
        AsterRect margin={border.x-m[VIEW_LEFT],border.y-m[VIEW_TOP],
            fmax(0,border.width+m[VIEW_LEFT]+m[VIEW_RIGHT]),fmax(0,border.height+m[VIEW_TOP]+m[VIEW_BOTTOM])};
        if (nfl&SCROLL_F_CLIP_X) { o.x=border.x; o.width=border.width; }
        if (nfl&SCROLL_F_CLIP_Y) { o.y=border.y; o.height=border.height; }
        if (n->transform) {
            /* Per CSS Overflow 3 §2.2, a transformed box contributes its
             * transformed visual bounds (plus its pre-relative in-flow layout
             * box if in-flow), not the intermediate post-relative pre-transform
             * rect (e.g. left:50%; transform:translateX(-50%)). */
            if (!view_out_of_flow(n)) {
                AsterRect inflow={border.x-n->relative_x,border.y-n->relative_y,border.width,border.height};
                AsterRect inflow_m={margin.x-n->relative_x,margin.y-n->relative_y,margin.width,margin.height};
                if (inflow.width && inflow.height) include(&container->overflow,inflow);
                if ((pfl&SCROLL_F_ORDERS) || !parent) include(&container->overflow,inflow_m);
                if (pfl&(SCROLL_F_PORT_X|SCROLL_F_PORT_Y)) content_flagged(v,parent,inflow_m,pfl);
            }
            AsterRect tb=view_matrix_rect(*n->transform,border);
            AsterRect to=view_matrix_rect(*n->transform,o);
            AsterRect tm=view_matrix_rect(*n->transform,margin);
            if (tb.width && tb.height) include(&container->overflow,tb);
            if ((pfl&SCROLL_F_ORDERS) || !parent) include(&container->overflow,tm);
            if (pfl&(SCROLL_F_PORT_X|SCROLL_F_PORT_Y)) content_flagged(v,parent,tm,pfl);
            include(&container->overflow,to);
        } else {
            if (border.width && border.height) include(&container->overflow,border);
            if ((pfl&SCROLL_F_ORDERS) || !parent) include(&container->overflow,margin);
            if (pfl&(SCROLL_F_PORT_X|SCROLL_F_PORT_Y)) content_flagged(v,parent,margin,pfl);
            include(&container->overflow,o);
        }
    }
    if(flags!=stack_flags)aster_free(v->owner,flags);
    ViewScroll **link=&v->scrolls;
    while (*link) {
        ViewScroll *s=*link; uint32_t i=0;
        while (i<v->count && (!view_node_real(&v->nodes[i]) || v->nodes[i].node!=s->node)) ++i;
        if (i<v->count) {
            double x=view_programmatic_scrollport(v,i,0) ? clamp(v,i,0,s->x) : s->x;
            double old_top=s->anchor_top,delta=0;
            bool anchored=view_scroll_anchor_delta(v,s,i,&delta);
            double y=view_programmatic_scrollport(v,i,1) ? clamp(v,i,1,s->y+delta) : s->y;
            if (x!=s->x || y!=s->y) {
                AsterStatus status=anchored && delta && x==s->x && y==s->y+delta ?
                    view_scroll_anchor_queue(v,s) : view_scroll_queue(v,s->node,true,!s->motion);
                if(status!=ASTER_OK){if(anchored)s->anchor_top=old_top;return status;}
                if (s->motion) s->motion->moved=true;
                s->x=x; s->y=y;
                view_damage_scroll(v,i);v->paint_dirty=true; /* The clamped port exposes different content. */
            }
            s->anchor_suppressed=false;
            if (s->motion) { s->motion->target_x=clamp(v,i,0,s->motion->target_x); s->motion->target_y=clamp(v,i,1,s->motion->target_y); }
        }
        if (s->motion && (i==v->count || (!view_programmatic_scrollport(v,i,0) && !view_programmatic_scrollport(v,i,1)))) {
            end_motion(v,s,true);
        }
        AsterNode *root=s->node; while (root->parent) root=root->parent;
        if (root!=v->document->root || (!s->x && !s->y && !s->motion && !view_scroll_physics_active(s))) {
            if (i<v->count && v->nodes[i].scroll==s) v->nodes[i].scroll=NULL;
            for (size_t k=0;k<v->count;++k) if (v->nodes[k].scroll==s) v->nodes[k].scroll=NULL;
            *link=s->next; end_motion(v,s,true); view_scroll_physics_free(v,s); aster_node_release(s->anchor); aster_node_release(s->node); aster_free(v->owner,s);
        }
        else { if (i<v->count) v->nodes[i].scroll=s; link=&s->next; }
    }
    if(!v->scrolls)v->document->anchor_style_changed=NULL;
    if(v->loading_fragment)v->fragment_geometry_changed=true;
    return view_sticky_layout(v);
}
static uint32_t find(const AsterView *v,const AsterNode *element)
{
    if (!element) return 0;
    if (element->view_slot && element->view_slot<=v->count) {
        uint32_t slot=element->view_slot-1;
        if (view_node_real(&v->nodes[slot]) && v->nodes[slot].node==element) return slot;
    }
    for (uint32_t i=1;i<v->count;++i) if (view_node_real(&v->nodes[i]) && v->nodes[i].node==element) return i;
    return UINT32_MAX;
}
/* Keyboard defaults share the same clamping, events and scroll ownership as
 * wheel and script requests. Coordinates are physical even for reversed flow. */
AsterStatus view_scroll_key(AsterView *v, AsterNode *target, const AsterInput *event)
{
    if (event->modifiers & (ASTER_MOD_CONTROL | ASTER_MOD_META | ASTER_MOD_ALT)) return ASTER_OK;
    enum { LINE, PAGE, EDGE };
    static const struct { const char *key; unsigned axis, step; int direction; } keys[] = {
        {"ArrowLeft",0,LINE,-1}, {"ArrowRight",0,LINE,1}, {"ArrowUp",1,LINE,-1}, {"ArrowDown",1,LINE,1},
        {"PageUp",1,PAGE,-1}, {"PageDown",1,PAGE,1}, {"Home",1,EDGE,-1}, {"End",1,EDGE,1}, {" ",1,PAGE,1}
    };
    size_t k = 0;
    while (k < sizeof(keys)/sizeof(*keys) && strcmp(keys[k].key,event->key)) ++k;
    if (k == sizeof(keys)/sizeof(*keys)) return ASTER_OK;
    int direction = keys[k].direction;
    if (event->modifiers & ASTER_MOD_SHIFT) {
        if (strcmp(event->key," ")) return ASTER_OK;
        direction = -1;
    }
    AsterStatus status = aster_view_update(v);
    if (status != ASTER_OK) return status;
    unsigned axis = keys[k].axis;
    for (uint32_t i = view_scroll_hit_box(v,target); i != UINT32_MAX; i = view_scroll_chain_parent(v,i)) {
        if (!view_user_scrollable(v,i,axis)) {
            if (view_scroll_chain_stops(v,i,axis)) break;
            continue;
        }
        double x,y;
        view_scroll_offset(v,i,&x,&y);
        double old = axis ? y : x;
        AsterRect port = view_padding_rect(&v->nodes[i]);
        double distance = 40;
        if (keys[k].step == PAGE) distance = (axis ? port.height : port.width) * .875;
        if (keys[k].step == EDGE) distance = extent(v,i,axis);
        double at = clamp(v,i,axis,old+direction*distance);
        if (at != old) return aster_view_scroll_to(v,i ? v->nodes[i].node : NULL,axis ? x : at,axis ? at : y);
        if (view_scroll_chain_stops(v,i,axis)) break;
    }
    return ASTER_OK;
}
static bool body_viewport(const AsterView *v,uint32_t i,unsigned axis)
{
    if (!dom_is(v->nodes[i].node,"body") || v->document->mode!=ASTER_QUIRKS) return false;
    uint32_t p=v->nodes[i].parent;
    return p==UINT32_MAX || keyword(&v->nodes[i],axis,"visible") || keyword(&v->nodes[i],axis,"clip") ||
        keyword(&v->nodes[p],axis,"visible") || keyword(&v->nodes[p],axis,"clip");
}
static uint32_t offset_index(const AsterView *v,uint32_t i)
{
    if (is_root(v,i)) return v->document->mode==ASTER_QUIRKS ? UINT32_MAX : 0;
    return i && (body_viewport(v,i,0) || body_viewport(v,i,1)) ? 0 : i;
}
AsterStatus aster_view_scroll_metrics(AsterView *v,AsterNode *element,AsterScrollMetrics *out)
{
    if (!v || !out || (element && (element->document!=v->document || element->type!=ASTER_NODE_ELEMENT))) return ASTER_INVALID;
    *out=(AsterScrollMetrics){0}; AsterStatus status=view_update_for_node(v,element); if (status!=ASTER_OK) return status;
    uint32_t i=find(v,element); if (i==UINT32_MAX || v->nodes[i].kind==VIEW_INLINE) return ASTER_OK;
    uint32_t at=offset_index(v,i); if (at!=UINT32_MAX) view_scroll_offset(v,at,&out->x,&out->y);
    bool root=is_root(v,i) && v->document->mode!=ASTER_QUIRKS;
    out->width=extent(v,root || (i && body_viewport(v,i,0)) ? 0 : i,0);
    out->height=extent(v,root || (i && body_viewport(v,i,1)) ? 0 : i,1);
    return ASTER_OK;
}
static void remove_zero(AsterView *v,ViewNode *n)
{
    ViewScroll *s=n->scroll; if (!s || s->x || s->y || s->motion || view_scroll_physics_active(s)) return;
    ViewScroll **link=&v->scrolls; while (*link!=s) link=&(*link)->next;
    *link=s->next; n->scroll=NULL; view_scroll_physics_free(v,s); aster_node_release(s->anchor); aster_node_release(s->node); aster_free(v->owner,s);
    if(!v->scrolls)v->document->anchor_style_changed=NULL;
}
static AsterStatus move(AsterView *v,uint32_t i,double x,double y,bool complete)
{
    ViewNode *n=&v->nodes[i]; ViewScroll *s=n->scroll;
    bool changed=s ? s->x!=x || s->y!=y : x || y;
    if (!changed && !complete) return ASTER_OK;
    AsterStatus status=view_scroll_queue(v,n->node,changed,complete); if (status!=ASTER_OK) return status;
    if(x!=(s?s->x:0) && v->has_ellipsis && css_computed_keyword(n->style,CSS_TEXT_OVERFLOW,"ellipsis"))v->paint_dirty=true;
    if(changed && s)view_node_assign(&s->anchor,NULL);
    if (s) { s->x=x; s->y=y; if (s->motion && changed) s->motion->moved=true; }
    if(changed&&n->control)v->paint_dirty=true;
    if(changed)view_window_scrolled(v,i);
    if(changed)(void)view_scroll_physics_on_scroll(v,i,x,y);
    if (changed) status=view_paint_scroll(v,i);
    return status;
}
static uint32_t scroll_box_index(const AsterView *v,uint32_t i)
{
    return i==UINT32_MAX || v->nodes[i].kind==VIEW_INLINE ? UINT32_MAX : offset_index(v,i);
}
typedef enum { SCROLL_EXPLICIT,SCROLL_PAN,SCROLL_FRAGMENT } ScrollSource;
const CssComputed *view_scrollport_style(const AsterView *v,uint32_t i)
{
    if(i)return v->nodes[i].style;
    AsterNode *root=v->document->root->first;
    while(root && root->type!=ASTER_NODE_ELEMENT)root=root->next;
    return root && root->view_slot?v->nodes[root->view_slot-1].style:NULL;
}
static AsterStatus scroll_box(AsterView *v,uint32_t i,double x,double y,AsterScrollBehavior behavior,
                              DomScrollCompletion completion,ScrollSource source)
{
    bool finish=source!=SCROLL_PAN;
    if (i==UINT32_MAX) { complete(completion,false,true); return ASTER_OK; }
    AsterStatus status=ASTER_OK;
    if (!view_programmatic_scrollport(v,i,0) && !view_programmatic_scrollport(v,i,1)) { complete(completion,false,true); return ASTER_OK; }
    x=clamp(v,i,0,x); y=clamp(v,i,1,y);
    ViewNode *n=&v->nodes[i]; ViewScroll *s=n->scroll;
    double old_x=s ? s->x : 0,old_y=s ? s->y : 0;
    if (old_x==x && old_y==y) {
        if (s && s->motion) {
            if (s->motion->gesture_end) {
                status=view_scroll_queue(v,n->node,false,true);
                if (status!=ASTER_OK) return status;
            }
            end_motion(v,s,true);
            remove_zero(v,n);
        }
        complete(completion,false,true); return ASTER_OK;
    }
    ViewScroll *fresh=NULL; ViewScrollMotion *motion=NULL;
    if (!s) {
        fresh=aster_allocate(v->owner,sizeof(*fresh)); if (!fresh) return ASTER_NOMEM;
        status=aster_node_retain(n->node); if (status!=ASTER_OK) { aster_free(v->owner,fresh); return status; }
        *fresh=(ViewScroll){.node=n->node}; s=fresh;
    }
    if(behavior==ASTER_SCROLL_AUTO){
        const CssComputed *style=view_scrollport_style(v,i);
        if(style && css_computed_keyword(style,CSS_SCROLL_BEHAVIOR,"smooth"))behavior=ASTER_SCROLL_SMOOTH;
    }
    if (behavior==ASTER_SCROLL_SMOOTH) {
        motion=aster_allocate(v->owner,sizeof(*motion)); if (!motion) status=ASTER_NOMEM;
        else {
            bool gesture_end=s->motion && s->motion->gesture_end;
            *motion=(ViewScrollMotion){.x=old_x,.y=old_y,.target_x=x,.target_y=y,.moved=gesture_end,
                .gesture_end=gesture_end,.start=aster_render_now_ns(v->owner),.completion=completion};
        }
    } else status=view_scroll_queue(v,n->node,true,finish);
    if (status!=ASTER_OK) {
        if (fresh) { aster_node_release(fresh->node); aster_free(v->owner,fresh); }
        aster_free(v->owner,motion); return status;
    }
    if(source!=SCROLL_FRAGMENT && v->loading_fragment && (!i || view_ancestor(n->node,v->loading_fragment)))view_fragment_cancel(v);
    if (source != SCROLL_PAN && s && s->physics) {
        s->physics->mode = VIEW_SCROLL_PHYS_IDLE;
        s->physics->vel_x = s->physics->vel_y = 0.0;
        s->physics->overscroll_x = s->physics->overscroll_y = 0.0;
        s->physics->over_vel_x = s->physics->over_vel_y = 0.0;
        s->physics->pull_x = s->physics->pull_y = 0.0;
        s->physics->has_snap_target = false;
    }
    if (fresh) { fresh->next=v->scrolls; v->scrolls=fresh; n->scroll=fresh; }
    view_node_assign(&s->anchor,NULL);
    end_motion(v,s,true); s->motion=motion;
    if (!motion) {
        if(x!=old_x && v->has_ellipsis && css_computed_keyword(n->style,CSS_TEXT_OVERFLOW,"ellipsis"))v->paint_dirty=true;
        s->x=x; s->y=y;if(n->control)v->paint_dirty=true;
        view_window_scrolled(v,i);
        (void)view_scroll_physics_on_scroll(v,i,x,y);
        status=view_paint_scroll(v,i);
        remove_zero(v,n);
        if (status==ASTER_OK) complete(completion,false,false);
    }
    if (v->owner->config.platform.wake) v->owner->config.platform.wake(v->owner->config.platform.context);
    return status;
}
AsterStatus view_scroll_request(AsterView *v,AsterNode *element,double x,double y,AsterScrollBehavior behavior,DomScrollCompletion completion)
{
    if (!v || behavior>ASTER_SCROLL_SMOOTH || behavior<ASTER_SCROLL_AUTO ||
        (element && (element->document!=v->document || element->type!=ASTER_NODE_ELEMENT))) return ASTER_INVALID;
    AsterStatus status=view_update_for_node(v,element);
    if(status!=ASTER_OK)return status;
    return scroll_box(v,scroll_box_index(v,find(v,element)),x,y,behavior,completion,SCROLL_EXPLICIT);
}
AsterStatus view_scroll_layout_box_by(AsterView *v,uint32_t index,double dx,double dy,bool fragment,
                                      AsterScrollBehavior behavior,DomScrollCompletion completion)
{
    uint32_t i=scroll_box_index(v,index);
    if(i==UINT32_MAX)return ASTER_OK;
    double x,y;
    view_scroll_offset(v,i,&x,&y);
    if(completion.retain)completion.retain(completion.context);
    AsterStatus status=scroll_box(v,i,x+dx,y+dy,behavior,completion,fragment?SCROLL_FRAGMENT:SCROLL_EXPLICIT);
    if(status!=ASTER_OK)complete(completion,false,true);
    return status;
}
uint32_t view_scroll_hit_box(const AsterView *v,AsterNode *hit)
{
    /* SVG descendants share their outer SVG's CSS layout box. */
    for (AsterNode *node=hit; node; node=node->parent) {
        if (node==v->document->root) return 0;
        uint32_t i=find(v,node);
        if (i!=UINT32_MAX) return i;
    }
    return UINT32_MAX;
}

static bool pan_delta(const AsterView *v,uint32_t i,double dx,double dy,double *x,double *y)
{
    CssAffine inverse;
    if (!css_affine_inverse(view_client_matrix(v,i),&inverse)) return false;
    *x=inverse.a*dx+inverse.c*dy;
    *y=inverse.b*dx+inverse.d*dy;
    return true;
}

AsterNode *view_pan_container(const AsterView *v,AsterNode *hit,double dx,double dy,unsigned *axis)
{
    AsterNode *bounce_fallback = NULL;
    unsigned bounce_axis = 0;
    for (uint32_t i=view_scroll_hit_box(v,hit); i!=UINT32_MAX; i=view_scroll_chain_parent(v,i)) {
        double x,y;
        if (!pan_delta(v,i,dx,dy,&x,&y)) continue;
        unsigned direction=fabs(y)>fabs(x);
        if (!view_user_scrollable(v,i,direction) && !view_scroll_chain_stops(v,i,direction)) continue;
        double left,top;
        view_scroll_offset(v,i,&left,&top);
        double old=direction?top:left;
        double offset=clamp(v,i,direction,old+(direction?y:x));
        if (old!=offset || view_scroll_chain_stops(v,i,direction)) {
            *axis=direction;
            return v->nodes[i].node;
        }
        if (!bounce_fallback && view_user_scrollable(v,i,direction) && view_scroll_allows_bounce(v,i,direction)) {
            AsterRect port = view_padding_rect(&v->nodes[i]);
            double limit = extent(v,i,direction) - (direction ? port.height : port.width);
            if (limit > 0.5) {
                bounce_fallback = v->nodes[i].node;
                bounce_axis = direction;
            }
        }
    }
    if (bounce_fallback) {
        *axis = bounce_axis;
        return bounce_fallback;
    }
    return NULL;
}

AsterStatus view_pan_scroll(AsterView *v,AsterNode *container,unsigned axis,double dx,double dy,bool *moved)
{
    *moved=false;
    AsterStatus status=aster_view_update(v);
    if (status!=ASTER_OK) return status;
    AsterNode *element=container==v->document->root?NULL:container;
    uint32_t i=find(v,element);
    if (i==UINT32_MAX || !view_user_scrollable(v,i,axis)) return ASTER_OK;
    double x,y,left,top;
    if (!pan_delta(v,i,dx,dy,&x,&y)) return ASTER_OK;
    view_scroll_offset(v,i,&left,&top);
    double old=axis?top:left;
    double delta=axis?y:x;
    uint32_t sidx=scroll_box_index(v,i);
    ViewScroll *sc=(sidx!=UINT32_MAX)?v->nodes[sidx].scroll:NULL;
    /* If already rubber-band overscrolled, drain overscroll pull before moving logical scroll. */
    if (sc && sc->physics && ((axis ? sc->physics->pull_y : sc->physics->pull_x) != 0.0)) {
        double prev_pull = axis ? sc->physics->pull_y : sc->physics->pull_x;
        if ((prev_pull > 0.0 && delta > 0.0) || (prev_pull < 0.0 && delta < 0.0) || fabs(delta) <= fabs(prev_pull)) {
            status = view_scroll_overscroll_pull(v, sidx, axis, delta);
            *moved = true;
            return status;
        }
        /* Crossed back past zero overscroll: zero out pull and apply remainder normally. */
        delta += prev_pull;
        if (axis) { sc->physics->pull_y = 0.0; sc->physics->overscroll_y = 0.0; }
        else { sc->physics->pull_x = 0.0; sc->physics->overscroll_x = 0.0; }
    }
    double at=clamp(v,i,axis,old+delta);
    if (at==old) {
        if (delta != 0.0 && sidx != UINT32_MAX && view_scroll_allows_bounce(v, sidx, axis)) {
            status = view_scroll_overscroll_pull(v, sidx, axis, delta);
            *moved = true;
        }
        return status;
    }
    status=scroll_box(v,sidx,axis?left:at,axis?at:top,ASTER_SCROLL_INSTANT,(DomScrollCompletion){0},SCROLL_PAN);
    double rem = (old + delta) - at;
    if (status==ASTER_OK && fabs(rem) > 0.5 && sidx != UINT32_MAX && view_scroll_allows_bounce(v, sidx, axis)) {
        status = view_scroll_overscroll_pull(v, sidx, axis, rem);
    }
    /* Paint can fail after the logical offset has been committed. Retrying
     * this input must not apply the same delta a second time. */
    view_scroll_offset(v,i,&left,&top);
    *moved=(axis?top:left)!=old;
    return status;
}

AsterStatus aster_view_scroll(AsterView *v,AsterNode *element,double x,double y,AsterScrollBehavior behavior)
{ return view_scroll_request(v,element,x,y,behavior,(DomScrollCompletion){0}); }
AsterStatus aster_view_scroll_to(AsterView *v,AsterNode *element,double x,double y)
{ return aster_view_scroll(v,element,x,y,ASTER_SCROLL_INSTANT); }
AsterStatus view_scroll_advance(AsterView *v)
{
    const uint64_t duration=UINT64_C(200000000); /* UA-chosen duration, independent of frame rate. */
    uint64_t now=aster_render_now_ns(v->owner);
    for (ViewScroll *s=v->scrolls,*next;s;s=next) {
        next=s->next; ViewScrollMotion *m=s->motion; if (!m) continue;
        uint32_t i=find(v,s->node==v->document->root ? NULL : s->node); if (i==UINT32_MAX) continue;
        double t=now<=m->start ? 0 : fmin(1,(double)(now-m->start)/(double)duration),e=1-(1-t)*(1-t)*(1-t);
        double x=clamp(v,i,0,m->x+(m->target_x-m->x)*e),y=clamp(v,i,1,m->y+(m->target_y-m->y)*e);
        bool changed=x!=s->x || y!=s->y;
        AsterStatus status=move(v,i,x,y,t==1 && (m->moved || changed)); if (status!=ASTER_OK) return status;
        if (t==1) { end_motion(v,s,false); remove_zero(v,&v->nodes[i]); }
    }
    return ASTER_OK;
}
AsterStatus aster_view_scrolling_element(AsterView *v,AsterNode **out)
{
    if (!v || !out) return ASTER_INVALID;
    *out=NULL; AsterStatus status=aster_view_update(v); if (status!=ASTER_OK) return status;
    AsterNode *root=v->document->root->first;
    while (root && root->type!=ASTER_NODE_ELEMENT) root=root->next;
    if (v->document->mode!=ASTER_QUIRKS) { *out=root; return ASTER_OK; }
    if (!root || !dom_is(root,"html")) return ASTER_OK;
    AsterNode *body=root->first; while (body && !dom_is(body,"body")) body=body->next;
    if (!body) return ASTER_OK;
    uint32_t i=find(v,body); if (i==UINT32_MAX) { *out=body; return ASTER_OK; }
    uint32_t parent=v->nodes[i].parent;
    bool potential[2]={false,false};
    for (unsigned axis=0;axis<2;++axis) potential[axis]=parent!=UINT32_MAX &&
        !keyword(&v->nodes[parent],axis,"visible") && !keyword(&v->nodes[i],axis,"visible") && !keyword(&v->nodes[i],axis,"clip");
    if (!potential[0] && !potential[1]) *out=body;
    return ASTER_OK;
}
