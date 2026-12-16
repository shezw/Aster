/* Aster | Scrollport layout and CSS realization | 2026-11-24
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include <math.h>

/* Fixed outer dimensions make an independent row measurable with its contents
 * absent. Ordinary CSS needs an independent flow, a paint clip and a
 * containing block for positioned descendants. Its styles stay live. */
bool view_window_candidate(void *opaque,AsterNode *node,const CssComputed *s,const CssComputed *parent,
                           CssWindowCursor *cursor,bool *hint)
{
    AsterView *v=opaque;
    bool automatic=s->values[CSS_CONTENT_VISIBILITY].keyword==CSS_CONTENT_AUTO;
    bool transparent=s->values[CSS_CONTENT_VISIBILITY].keyword==CSS_CONTENT_VISIBLE &&
        s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER && css_computed_keyword(parent,CSS_POSITION,"absolute") &&
        css_computed_keyword(s,CSS_DISPLAY,"flow-root") &&
        css_computed_keyword(s,CSS_OVERFLOW_X,"clip") && css_computed_keyword(s,CSS_OVERFLOW_Y,"clip") &&
        (!css_computed_keyword(s,CSS_TRANSFORM,"none") || !css_computed_keyword(s,CSS_TRANSLATE,"none") ||
         !css_computed_keyword(s,CSS_ROTATE,"none") || !css_computed_keyword(s,CSS_SCALE,"none"));
    if((!automatic && !transparent) || node->ns!=ASTER_NS_HTML ||
       (automatic && !css_computed_keyword(s,CSS_DISPLAY,"block")) ||
       s->values[CSS_WIDTH].kind>CSS_COMPUTED_PERCENT || s->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
       !css_computed_keyword(s,CSS_MIN_WIDTH,"auto") || !css_computed_keyword(s,CSS_MAX_WIDTH,"none") ||
       !css_computed_keyword(s,CSS_MIN_HEIGHT,"auto") || !css_computed_keyword(s,CSS_MAX_HEIGHT,"none") ||
       !css_computed_keyword(s,CSS_FLOAT,"none") ||
       !(css_computed_keyword(s,CSS_POSITION,"relative") || css_computed_keyword(s,CSS_POSITION,"static")) ||
       !css_computed_keyword(parent,CSS_DISPLAY,"block") || parent->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
       parent->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
       !(css_computed_keyword(parent,CSS_OVERFLOW_Y,"auto") || css_computed_keyword(parent,CSS_OVERFLOW_Y,"scroll")))return false;
    /* The filter output can reach the scrollport from outside the row bounds. */
    if(s->values[CSS_FILTER].kind==CSS_COMPUTED_FILTER)return false;
#if BACKDROP_FILTER_ENABLE
    if(s->values[CSS_BACKDROP_FILTER].kind==CSS_COMPUTED_FILTER)return false;
#endif

    /* Seed the first window of an unscrolled, simple block flow in the same
     * cascade pass. The layout engine verifies every shell using its final
     * geometry. Unusual flow and existing offsets use that check directly. */
    if(!node->prev){
        cursor->bottom=0;
    }else if(node->prev!=cursor->previous){
        if(node->prev!=cursor->spacer || !cursor->spacer_style)return true;
        const CssComputed *ss=cursor->spacer_style;
        ViewBox sbox;
        if(!css_computed_keyword(ss,CSS_DISPLAY,"block") ||
           ss->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
           !css_computed_keyword(ss,CSS_FLOAT,"none") ||
           !(css_computed_keyword(ss,CSS_POSITION,"static") || css_computed_keyword(ss,CSS_POSITION,"relative")) ||
           view_box_width(ss,parent->values[CSS_WIDTH].data.number,parent->values[CSS_HEIGHT].data.number,
                          0,0,false,false,&sbox)!=ASTER_OK || sbox.margin[VIEW_TOP] || sbox.margin[VIEW_BOTTOM])
            return true;
        cursor->bottom=view_box_border_height(&sbox);
    }
    if(cursor->bottom>parent->values[CSS_HEIGHT].data.number+v->overscan_pixels)return true;
    if(v->scrolls || !css_computed_keyword(s,CSS_TOP,"auto") || !css_computed_keyword(s,CSS_BOTTOM,"auto"))return true;
    ViewBox box;
    if(view_box_width(s,parent->values[CSS_WIDTH].data.number,parent->values[CSS_HEIGHT].data.number,
                      0,0,false,false,&box)!=ASTER_OK || box.margin[VIEW_TOP] || box.margin[VIEW_BOTTOM])return true;
    cursor->previous=node;
    *hint=cursor->bottom<parent->values[CSS_HEIGHT].data.number+v->overscan_pixels;
    cursor->bottom+=view_box_border_height(&box);
    return true;
}
/* Compare independent row boxes in the scrollport's coordinate system, after
 * clamping the current offset. Keep the overlap across consecutive windows. */
bool view_window_refresh(AsterView *v,uint32_t port)
{
    if(!v->has_windows)return false;
    bool changed=false;
    double low=-INFINITY,high=INFINITY;
    for(uint32_t i=1;i<v->count;++i){
        ViewNode *n=&v->nodes[i];int state=css_document_window_state(n->node);
        if(state<0 || !view_node_real(n) || (port && port!=n->parent))continue;
        ViewNode *parent=&v->nodes[n->parent];
        double x,y;view_scroll_offset(v,n->parent,&x,&y);
        double start=parent->y+parent->box.border[VIEW_TOP]+y;
        double height=parent->box.content_height+parent->box.padding[VIEW_TOP]+parent->box.padding[VIEW_BOTTOM];
        double margin=v->overscan_pixels;
        /* A transformed row can enter the viewport independently of its flow slot. */
        AsterRect box={n->x,n->y,view_box_border_width(&n->box),view_box_border_height(&n->box)};
        if(n->transform)box=view_matrix_rect(*n->transform,box);
        bool open=box.y+box.height>start-margin && box.y<start+height+margin;
        if(!open && v->focus)open=view_ancestor(n->node,v->focus);
        if(!open && v->window_query)open=view_ancestor(n->node,v->window_query);
        changed|=css_document_window_set(v->styles,n->node,open);
        if(port && !open){
            /* Bound the offsets for which every actually visible row is already open. */
            double top=box.y-parent->y-parent->box.border[VIEW_TOP];
            if(top+box.height<=y)low=fmax(low,top+box.height);
            else high=fmin(high,top-height);
        }
    }
    v->window_port=port;v->window_low=low;v->window_high=high;
    return changed;
}
void view_window_scrolled(AsterView *v,uint32_t port)
{
    if(!v->has_windows || !port)return;
    if(v->window_port==port){
        double x,y;view_scroll_offset(v,port,&x,&y);
        if(y>=v->window_low && y<=v->window_high)return;
    }
    if(view_window_refresh(v,port))v->window_pending=v->dirty=v->paint_dirty=true;
}
static void measure_disclosure(AsterView *v,AsterNode *node)
{
    if(node && node->document->details_elements){
        for(AsterNode *p=node;p;p=dom_flat_parent(p)){
            if(dom_details_closed_content(p) && !((DomSlot *)p)->measure_details){
                ((DomSlot *)p)->measure_details=true;
                v->window_pending=v->dirty=true;
            }
        }
    }
}
AsterStatus view_update_for_node(AsterView *v,AsterNode *node)
{
    if(v->busy)return ASTER_BUSY;
    AsterNode *previous=v->window_query;
    v->window_query=node;
    measure_disclosure(v,node);
    for(AsterNode *p=node;p;p=p->parent?p->parent:dom_shadow_host(p)){
        if(css_document_window_set(v->styles,p,true))v->window_pending=v->dirty=true;
        if((v->has_hidden_layout_dirty || v->has_deferred_card_layout) && p->view_slot && p->view_slot<=v->count &&
           (v->nodes[p->view_slot-1].hidden_layout_dirty || v->nodes[p->view_slot-1].deferred_card_layout)){
            v->window_pending=v->dirty=v->paint_dirty=true;
            v->covered_revision=0;
        }
    }
    AsterStatus status=aster_view_update(v);
    v->window_query=previous;
    return status;
}

AsterStatus view_update_for_box(AsterView *v,AsterNode *node)
{
    /* A virtualized row already has its outer box. A direct child of details
     * can instead be assigned to a skipped content slot below its DOM parent. */
    if(dom_is(node->parent,"details"))measure_disclosure(v,node);
    return view_update_for_node(v,node->parent);
}
