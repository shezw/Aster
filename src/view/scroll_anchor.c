/* Aster | CSS Scroll Anchoring | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "computed_store.h"
#include "edit.h"
#include <math.h>

static uint32_t box_index(const AsterView *v,const AsterNode *node)
{
    if(node==v->document->root && v->count)return 0;
    uint32_t slot=node->view_slot;
    return slot && slot<=v->count && v->nodes[slot-1].node==node ? slot-1 : UINT32_MAX;
}
static bool excluded(const AsterView *v,uint32_t i,uint32_t port)
{
    const ViewNode *n=&v->nodes[i];
    if(!n->style)return false;
    return css_computed_keyword(n->style,CSS_OVERFLOW_ANCHOR,"none") ||
        view_fixed(n) || css_computed_keyword(n->style,CSS_POSITION,"sticky") ||
        (view_out_of_flow(n) && n->positioning_parent<port);
}
static bool inside_scroller(const AsterView *v,uint32_t i,uint32_t port)
{
    for(;i!=port;i=v->nodes[i].parent){
        if(i==UINT32_MAX || excluded(v,i,port))return false;
    }
    return !port || !css_computed_keyword(v->nodes[port].style,CSS_OVERFLOW_ANCHOR,"none");
}
static AsterRect anchor_box(const AsterView *v,uint32_t i,uint32_t port)
{
    const ViewNode *n=&v->nodes[i];
    AsterRect r=n->bounds;
    if(n->kind!=VIEW_TEXT && !view_clips(v,i,1)){
        double bottom=fmax(r.y+r.height,n->overflow.y+n->overflow.height);
        /* Unreachable overflow above a horizontal block start cannot move its anchor. */
        r.height=bottom-r.y;
    }
    return view_matrix_rect(view_relative_matrix(v,i,port),r);
}
static double content_top(const AsterView *v,uint32_t i,uint32_t port)
{
    double x,y;view_scroll_offset(v,port,&x,&y);
    return anchor_box(v,i,port).y-view_padding_rect(&v->nodes[port]).y+y;
}
static AsterRect reading_area(const AsterView *v,uint32_t port)
{
    AsterRect r=view_padding_rect(&v->nodes[port]);
    const CssComputed *style=v->nodes[port].style;
    if(!port){
        AsterNode *root=v->document->root->first;
        while(root && root->type!=ASTER_NODE_ELEMENT)root=root->next;
        uint32_t i=root?box_index(v,root):UINT32_MAX;
        if(i!=UINT32_MAX)style=v->nodes[i].style;
    }
    double edges[4];
    view_scroll_edges(style,CSS_SCROLL_PADDING_TOP,r.width,r.height,edges);
    r.x+=edges[VIEW_LEFT];r.y+=edges[VIEW_TOP];
    r.width-=edges[VIEW_LEFT]+edges[VIEW_RIGHT];r.height-=edges[VIEW_TOP]+edges[VIEW_BOTTOM];
    return r;
}
static bool visible(AsterRect a,AsterRect b)
{
    return a.width>0 && a.height>0 && a.x<b.x+b.width && a.x+a.width>b.x &&
        a.y<b.y+b.height && a.y+a.height>b.y;
}
static uint32_t select_anchor(const AsterView *v,uint32_t port)
{
    const ViewNode *scroller=&v->nodes[port];
    if(port && css_computed_keyword(scroller->style,CSS_OVERFLOW_ANCHOR,"none"))return UINT32_MAX;
    AsterRect area=reading_area(v,port);
    if(area.width<=0 || area.height<=0)return UINT32_MAX;
    if(v->focus && (dom_edit_text_field(v->focus) || dom_content_editable(v->focus))){
        uint32_t i=box_index(v,v->focus);
        if(i>port && i<scroller->subtree_end && inside_scroller(v,i,port) && visible(anchor_box(v,i,port),area))return i;
    }
    /* Layout boxes are in preorder. A partially visible candidate wins when
     * none of its descendants qualify, so keep just that subtree as the search range. */
    uint32_t fallback=UINT32_MAX,end=scroller->subtree_end;
    for(uint32_t i=port+1;i<end;){
        const ViewNode *n=&v->nodes[i];
        if(excluded(v,i,port)){i=n->subtree_end;continue;}
        if(!view_node_real(n) || n->kind==VIEW_INLINE || !n->has_bounds){++i;continue;}
        AsterRect r=anchor_box(v,i,port);
        /* A DOM removal can precede replacement of the retained geometry. */
        if(!visible(r,area) || !view_ancestor(scroller->node,n->node)){i=n->subtree_end;continue;}
        if((r.x>=area.x && r.y>=area.y && r.x+r.width<=area.x+area.width && r.y+r.height<=area.y+area.height))return i;
        if(view_clips(v,i,1)){
            if(n->scroll && n->scroll->y)return i;
            double right=fmin(area.x+area.width,r.x+r.width),bottom=fmin(area.y+area.height,r.y+r.height);
            area.x=fmax(area.x,r.x);area.y=fmax(area.y,r.y);
            area.width=right-area.x;area.height=bottom-area.y;
        }
        fallback=i;end=n->subtree_end;++i;
    }
    return fallback;
}
static bool suppression_change(const CssComputed *old,const CssComputed *next)
{
    if(old->values==next->values)return false;
    if(old->values[CSS_POSITION].keyword!=next->values[CSS_POSITION].keyword)return true;
    for(unsigned p=CSS_WIDTH;p<=CSS_PADDING_LEFT;++p)
        if(!css_computed_value_equal(&old->values[p],&next->values[p]))return true;
    if(!css_computed_value_equal(&old->values[CSS_TRANSLATE],&next->values[CSS_TRANSLATE]))return true;
    if(!css_computed_value_equal(&old->values[CSS_ROTATE],&next->values[CSS_ROTATE]))return true;
    if(!css_computed_value_equal(&old->values[CSS_SCALE],&next->values[CSS_SCALE]))return true;
    const CssComputedValue *a=&old->values[CSS_TRANSFORM],*b=&next->values[CSS_TRANSFORM];
    if(css_computed_value_equal(a,b))return false;
    bool equal=false;
    return a->kind!=CSS_COMPUTED_TRANSFORM || b->kind!=CSS_COMPUTED_TRANSFORM ||
        css_transform_equal(a->data.transform,b->data.transform,&equal)!=ASTER_OK || !equal;
}
static void style_changed(void *context,AsterNode *node,const CssComputed *old,const CssComputed *next)
{
    AsterView *v=context;
    if(old->values==next->values)return;
    bool out_old=css_computed_keyword(old,CSS_POSITION,"absolute") || css_computed_keyword(old,CSS_POSITION,"fixed");
    bool out_new=css_computed_keyword(next,CSS_POSITION,"absolute") || css_computed_keyword(next,CSS_POSITION,"fixed");
    for(ViewScroll *s=v->scrolls;s;s=s->next){
        if(!s->anchor || !view_ancestor(s->node,node))continue;
        if(out_old!=out_new || (view_ancestor(node,s->anchor) && suppression_change(old,next))){
            view_node_assign(&s->anchor,NULL);
            s->anchor_suppressed=true;
        }
    }
}
void view_scroll_anchor_prepare(AsterView *v)
{
    /* Sample the retained layout once before style or geometry can change.
     * Wheel/pan events only discard their previous selection. */
    for(ViewScroll *s=v->scrolls;s;s=s->next){
        if(s->anchor || s->anchor_suppressed || !s->y || s->motion)continue;
        uint32_t port=box_index(v,s->node);
        if(port==UINT32_MAX || (v->loading_fragment && view_ancestor(s->node,v->loading_fragment)))continue;
        uint32_t i=select_anchor(v,port);
        if(i==UINT32_MAX)continue;
        view_node_assign(&s->anchor,v->nodes[i].node);
        s->anchor_top=content_top(v,i,port);
        v->document->anchor_style_changed=style_changed;
    }
}
bool view_scroll_anchor_delta(AsterView *v,ViewScroll *s,uint32_t port,double *delta)
{
    if(!s->anchor)return false;
    if(!s->y){view_node_assign(&s->anchor,NULL);return false;}
    uint32_t i=box_index(v,s->anchor);
    if(i==UINT32_MAX || !v->nodes[i].has_bounds || !inside_scroller(v,i,port) ||
       (v->loading_fragment && view_ancestor(s->node,v->loading_fragment))){
        view_node_assign(&s->anchor,NULL);return false;
    }
    double top=content_top(v,i,port);
    *delta=top-s->anchor_top;s->anchor_top=top;return true;
}
