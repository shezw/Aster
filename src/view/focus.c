/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include <math.h>
#include <limits.h>
bool view_ancestor(const AsterNode *root,const AsterNode *node)
{ for(;node;node=node->parent?node->parent:dom_shadow_host(node))if(root==node)return true;return false; }
void view_node_assign(AsterNode **slot,AsterNode *node)
{
    if(*slot==node)return;
    if(node)(void)aster_node_retain(node); /* Bounded interaction references, no allocation. */
    aster_node_release(*slot);*slot=node;
}
static uint32_t node_index(AsterView *v,AsterNode *node);
static bool focus_paints_native(AsterView *v,AsterNode *node)
{
    if(!node)return false;
    if(dom_edit_text_field(node) || dom_is(node,"select"))return true;
    if(view_choice(node)){
        uint32_t idx=node_index(v,node);
        if(idx!=UINT32_MAX && view_choice_native(&v->nodes[idx]))return true;
    }
    return false;
}
static void invalidate_input(AsterView *v,unsigned mask)
{
    view_damage_node(v,v->focus);
    if(focus_paints_native(v,v->focus))v->paint_dirty=true;
    v->dirty=true;
    css_document_style_interaction(v->styles,mask);
}
void view_interaction_changed(AsterView *v)
{ invalidate_input(v,UINT8_MAX); }
void view_state_changed(AsterView *v,AsterNode *node,unsigned mask)
{
    if(!node)return;
    unsigned changed=mask;
    if((mask&ASTER_STATE_FOCUS) && focus_paints_native(v,node)){
        view_damage_node(v,node);v->paint_dirty=true;
    }
    if((mask&ASTER_STATE_HOVER) && view_choice(node) && !view_disabled(node)){
        uint32_t idx=node_index(v,node);
        if(idx!=UINT32_MAX && view_choice_native(&v->nodes[idx])){
            view_damage_box(v,idx);v->paint_dirty=true;
        }
    }
    for(AsterNode *n=node;n;n=n->parent ? n->parent : dom_shadow_host(n)){
        if(n->type!=ASTER_NODE_ELEMENT)continue;
        if(!css_document_state_change(v->styles,n,mask)){
            invalidate_input(v,changed);return;
        }
        mask&=ASTER_STATE_ACTIVE|ASTER_STATE_HOVER|ASTER_STATE_FOCUS_WITHIN;
        if(!mask)break;
    }
    if(css_document_style_needs_update(v->styles) && !css_document_local_pending(v->styles))
        v->dirty=true;
}
void view_state_assign(AsterView *v,AsterNode **slot,AsterNode *node,unsigned mask)
{
    if(*slot==node)return;
    view_state_changed(v,*slot,mask);
    view_node_assign(slot,node);
    view_state_changed(v,node,mask);
}
static bool has(const AsterNode *n,const char *name)
{ bool found=false;aster_node_attribute(n,name,&found);return found; }
bool view_disabled(const AsterNode *n){return dom_control_disabled(n);}
int32_t view_tab_index(const AsterNode *n)
{
    int32_t explicit_index;
    if(dom_editing_host(n) && !dom_tab_attribute(n,&explicit_index))return 0;
    return dom_tab_index(n);
}
static uint32_t node_index(AsterView *v,AsterNode *node)
{
    if(node && node->view_slot && node->view_slot<=v->count){uint32_t i=node->view_slot-1;
        if(view_node_real(&v->nodes[i]) && v->nodes[i].node==node)return i;}
    return UINT32_MAX;
}
static bool focus_blocked_by_ancestors(AsterView *v,const AsterNode *node)
{
    if(!node||node->document!=v->document||node->type!=ASTER_NODE_ELEMENT||view_disabled(node)||!view_ancestor(v->document->root,node))return true;
    if(!dom_dialog_allows(v->document,node))return true;
    if(!v->document->top_modal && !dom_fullscreen_allows(v->document,node))return true;
    for(const AsterNode *p=node;p;p=p->parent?p->parent:dom_shadow_host(p)){
        if(p->ns==ASTER_NS_HTML && has(p,"inert"))return true;
        if(p->parent && dom_is(p->parent,"details") && !has(p->parent,"open") && !dom_summary_owner(p))return true;
        if(dom_modal(p) || dom_fullscreen(p))break;
    }
    return false;
}
bool view_focusable(AsterView *v,AsterNode *node)
{
    if(focus_blocked_by_ancestors(v,node))return false;
    AsterStringView type=aster_node_attribute(node,"type",NULL);
    if(dom_is(node,"input")&&(type.length==6 && (type.data[0]|32)=='h' && (type.data[1]|32)=='i' && (type.data[2]|32)=='d' && (type.data[3]|32)=='d' && (type.data[4]|32)=='e' && (type.data[5]|32)=='n'))return false;
    int32_t ignored;if(!dom_tab_attribute(node,&ignored)&&!dom_default_focus(node) && !dom_is(node,"dialog")
#if ENABLE_IFRAME
       && !dom_is(node,"iframe")
#endif
       && !dom_editing_host(node))return false;
#if SVG_ENABLE
    if(node->ns==ASTER_NS_SVG)return view_svg_focusable(v,node);
#endif
    uint32_t index=node_index(v,node);
    return index!=UINT32_MAX&&v->nodes[index].has_bounds&&css_computed_keyword(v->nodes[index].style,CSS_VISIBILITY,"visible");
}
static AsterNode *delegate_focus_inner(AsterView *v,AsterNode *host,unsigned depth)
{
    if(!host || depth>32 || !host->shadow || !host->shadow->delegates_focus || dom_shadow_host(host))return NULL;
    if(v->focus && view_ancestor(host,v->focus) && view_focusable(v,v->focus))return v->focus;
    AsterNode *root=host->shadow->root;
    for(AsterNode *n=root->first;n;){
        if(n->type==ASTER_NODE_ELEMENT){
            if(n->shadow && n->shadow->delegates_focus && !dom_shadow_host(n)){
                AsterNode *inner=delegate_focus_inner(v,n,depth+1);
                if(inner)return inner;
            }
            if(view_focusable(v,n))return n;
        }
        if(!dom_details_closed_content(n)){
            AsterNode *child=dom_flat_first(n);
            if(child){n=child;continue;}
        }
        while(n && n!=root){
            AsterNode *next=dom_flat_next(n);
            if(next){n=next;goto next_node;}
            n=dom_flat_parent(n);
        }
        n=NULL;
    next_node:;
    }
    return NULL;
}
AsterNode *view_focus_delegate(AsterView *v,AsterNode *node)
{
    return delegate_focus_inner(v,node,0);
}
void view_focus_fixup(AsterView *v)
{
    if(!v || !v->focus || v->owner->closed)return;
    AsterNode *cur=v->focus;
    bool keep=!focus_blocked_by_ancestors(v,cur);
    if(keep){
#if SVG_ENABLE
        if(cur->ns==ASTER_NS_SVG)keep=view_svg_focusable(v,cur);
        else
#endif
        {
            uint32_t idx=node_index(v,cur);
            if(idx==UINT32_MAX)keep=v->has_windows;
            else keep=v->nodes[idx].has_bounds && css_computed_keyword(v->nodes[idx].style,CSS_VISIBILITY,"visible");
        }
    }
    if(keep)return;
    unsigned states=ASTER_STATE_FOCUS|ASTER_STATE_FOCUS_WITHIN|(v->focus_visible?ASTER_STATE_FOCUS_VISIBLE:0);
    view_composition_forget(v);
    dom_edit_commit(cur);
    ++v->focus_serial;
    view_state_assign(v,&v->focus,NULL,states);
    view_ime_notify(v);
}
AsterStatus view_dialog_focus(void *opaque,AsterNode *dialog)
{
    AsterView *v=opaque;
    if(!view_ancestor(v->document->root,dialog))return ASTER_OK;
    AsterStatus status=view_update_for_node(v,dialog);
    if(status!=ASTER_OK)return status;
    AsterNode *first=NULL,*target=dialog;
    if(!has(dialog,"autofocus")){
        for(AsterNode *n=dialog->first;n;){
            if(!dom_is(n,"dialog") && view_focusable(v,n)){
                if(!first)first=n;
                if(has(n,"autofocus")){first=n;break;}
            }
            if(n->first && !dom_is(n,"dialog")){n=n->first;continue;}
            while(n!=dialog && !n->next)n=n->parent;
            n=n==dialog?NULL:n->next;
        }
        if(first)target=first;
    }
    return view_focus(v,target,false,-1);
}
AsterNode *view_active(void *opaque)
{
    AsterView *v=opaque;
    return v->focus && !focus_blocked_by_ancestors(v,v->focus)?v->focus:NULL;
}
bool view_has_focus(void *opaque){return ((AsterView *)opaque)->window_focused;}
static double nearest(double start,double end,double low,double high)
{
    if(start<low && end>high)return 0;
    if(start<low)return end-start>high-low?end-high:start-low;
    if(end>high)return end-start>high-low?start-low:end-high;
    return 0;
}
static double alignment_delta(DomScrollAlignment align,bool reverse,double start,double end,double low,double high)
{
    if(align==DOM_SCROLL_NEAREST)return nearest(start,end,low,high);
    if(align==DOM_SCROLL_CENTER)return (start+end-low-high)/2;
    return (align==DOM_SCROLL_START)!=reverse?start-low:end-high;
}
/* Work in each scrollport's CSS coordinates. For nested smooth scrolling,
 * project through the inner destinations chosen by this request. */
static AsterStatus reveal_geometry(AsterView *v,AsterNode *node,const DomScrollIntoOptions *options,
                                   AsterScrollBehavior behavior,DomScrollCompletion completion,bool fragment)
{
    uint32_t target=node_index(v,node);
    AsterRect bounds;
#if SVG_ENABLE
    if(target==UINT32_MAX && node->ns==ASTER_NS_SVG){
        for(AsterNode *p=node->parent;p && target==UINT32_MAX;p=p->parent)target=node_index(v,p);
        CssAffine inverse;
        if(target==UINT32_MAX || !view_svg_node_rect(v,node,&bounds) ||
           !css_affine_inverse(view_client_matrix(v,target),&inverse))return ASTER_OK;
        bounds=view_matrix_rect(inverse,bounds);
    }else
#endif
    {
        if(target==UINT32_MAX || !v->nodes[target].has_bounds)return ASTER_OK;
        bounds=v->nodes[target].bounds;
    }
    for(uint32_t p=view_effect_parent(v,target);p!=UINT32_MAX;p=view_effect_parent(v,p)){
        bool scroll_x=view_programmatic_scrollport(v,p,0),scroll_y=view_programmatic_scrollport(v,p,1);
        if(!scroll_x && !scroll_y)continue;
        CssAffine transform=view_scroll_destination_matrix(v,target,p,completion.context);
        AsterRect r=view_matrix_rect(transform,bounds);
        AsterRect port=p?view_padding_rect(&v->nodes[p]):(AsterRect){0,0,v->width,v->height};
        const CssComputed *style=view_scrollport_style(v,p);
        double margin[4],padding[4];
        view_scroll_edges(v->nodes[target].style,CSS_SCROLL_MARGIN_TOP,r.width,r.height,margin);
        view_scroll_edges(style,CSS_SCROLL_PADDING_TOP,port.width,port.height,padding);
        bool rtl=style && css_computed_keyword(style,CSS_DIRECTION,"rtl");
        double dx=scroll_x?alignment_delta(options->inline_axis,rtl,r.x-margin[3],r.x+r.width+margin[1],
                                          port.x+padding[3],port.x+port.width-padding[1]):0;
        double dy=scroll_y?alignment_delta(options->block,false,r.y-margin[0],r.y+r.height+margin[2],
                                          port.y+padding[0],port.y+port.height-padding[2]):0;
        AsterStatus status=view_scroll_layout_box_by(v,p,dx,dy,fragment,behavior,completion);
        if(status!=ASTER_OK || options->nearest_container)return status;
    }
    return ASTER_OK;
}
AsterStatus view_scroll_into(AsterView *v,AsterNode *node,const DomScrollIntoOptions *options,
                             AsterScrollBehavior behavior,DomScrollCompletion completion)
{
    AsterStatus status=view_update_for_node(v,node);
    return status==ASTER_OK?reveal_geometry(v,node,options,behavior,completion,false):status;
}
static AsterStatus reveal_default(AsterView *v,AsterNode *node,bool fragment)
{
    DomScrollIntoOptions options={fragment?DOM_SCROLL_START:DOM_SCROLL_CENTER,
                                  fragment?DOM_SCROLL_NEAREST:DOM_SCROLL_CENTER,false};
    return reveal_geometry(v,node,&options,ASTER_SCROLL_INSTANT,(DomScrollCompletion){0},fragment);
}
static AsterStatus reveal(AsterView *v,AsterNode *node,bool fragment)
{
    AsterStatus status=view_update_for_node(v,node);
    return status==ASTER_OK?reveal_default(v,node,fragment):status;
}
void view_fragment_cancel(AsterView *v)
{
    v->document->finish_fragment=NULL;v->fragment_geometry_changed=false;
    view_node_assign(&v->loading_fragment,NULL);
}
AsterStatus view_fragment_adjust(AsterView *v)
{
    v->fragment_geometry_changed=false;
    AsterStatus status=reveal_default(v,v->loading_fragment,true);
    if(status!=ASTER_OK)v->fragment_geometry_changed=true;
    return status;
}
static AsterStatus finish_loading_fragment(void *opaque)
{
    AsterView *v=opaque;
    AsterStatus status=aster_view_update(v);
    if(status==ASTER_OK)view_fragment_cancel(v);
    return status;
}
AsterStatus view_fragment(void *opaque,AsterNode *node)
{
    AsterView *v=opaque;
    view_fragment_cancel(v);
    if(!node)return aster_view_scroll_to(v,NULL,0,0);
    AsterStatus status=aster_node_retain(node);
    if(status!=ASTER_OK)return status;
    status=reveal(v,node,true);
    if(status==ASTER_OK && v->document->ready_state<2 && view_ancestor(v->document->root,node)){
        view_node_assign(&v->loading_fragment,node);
        v->document->finish_fragment=finish_loading_fragment;
    }
    if(status==ASTER_OK)status=view_focus(v,view_focusable(v,node)?node:NULL,true,-1);
    if(status==ASTER_OK && !v->focus && view_ancestor(v->document->root,node))
        view_node_assign(&v->focus_start,node);
    aster_node_release(node);
    return status;
}
static AsterStatus focus_event(AsterView *v,AsterNode *node,AsterNode *related,const char *type,bool bubbles)
{
    const DomUIEvent e={.kind=DOM_UI_FOCUS,.related=related,.bubbles=bubbles,.composed=true};
    return view_ui_event(v,node,type,&e,NULL);
}
static bool focus_accepts_typing(const AsterNode *node)
{
    if(dom_edit_text_field(node))return true;
    if(dom_is(node,"input")){
        DomInputType type=dom_input_type(node);
        return type>=DOM_INPUT_DATE && type<=DOM_INPUT_DATETIME;
    }
    return dom_content_editable(node);
}
AsterStatus view_focus(void *opaque,AsterNode *node,bool prevent_scroll,int visible)
{
    AsterView *v=opaque;if(!v||(node&&node->document!=v->document))return ASTER_INVALID;
    AsterStatus status=view_update_for_node(v,node);if(status!=ASTER_OK)return status;
    if(node && node->shadow && node->shadow->delegates_focus && !dom_shadow_host(node)){
        AsterNode *delegated=view_focus_delegate(v,node);
        if(delegated)node=delegated;
    }
    if(node&&!view_focusable(v,node))return ASTER_OK;
    view_node_assign(&v->focus_start,NULL);
    if(v->focus==node){if(node&&visible>=0&&v->focus_visible!=(visible!=0)){v->focus_visible=visible!=0;view_state_changed(v,node,ASTER_STATE_FOCUS_VISIBLE);}return ASTER_OK;}
    if(v->spin_node)view_spin_stop(v);
    view_select_dismiss(v,node);
    AsterNode *old=v->focus;if(old)(void)aster_node_retain(old);if(node)(void)aster_node_retain(node);
    bool was_dispatching=v->dispatching;v->dispatching=true;++v->owner->callback_depth;
    unsigned states=ASTER_STATE_FOCUS|ASTER_STATE_FOCUS_WITHIN;
    uint64_t serial=++v->focus_serial;view_state_assign(v,&v->space_target,NULL,ASTER_STATE_ACTIVE);
    view_state_assign(v,&v->focus,NULL,states|(v->focus_visible?ASTER_STATE_FOCUS_VISIBLE:0));
    v->composition_suppressed=false;
    if(old)status=view_composition_finish(v);
    if(status==ASTER_OK&&old&&v->focus_serial==serial)status=view_editor_commit(v,old);
    if(status==ASTER_OK&&old&&v->focus_serial==serial)status=focus_event(v,old,node,"blur",false);
    if(status==ASTER_OK&&old&&v->focus_serial==serial)status=focus_event(v,old,node,"focusout",true);
    if(status==ASTER_OK&&v->focus_serial==serial&&node){
        status=view_update_for_node(v,node);
        if(status==ASTER_OK&&view_focusable(v,node)){
            v->focus_visible=visible>=0?visible!=0:v->keyboard_focus||focus_accepts_typing(node);
            view_state_assign(v,&v->focus,node,states|(v->focus_visible?ASTER_STATE_FOCUS_VISIBLE:0));
            if(dom_edit_text_field(node) || dom_content_editable(node))
                for(ViewScroll *s=v->scrolls;s;s=s->next)
                    if(view_ancestor(s->node,node))view_node_assign(&s->anchor,NULL);
            status=focus_event(v,node,old,"focus",false);
            if(status==ASTER_OK&&v->focus_serial==serial)status=focus_event(v,node,old,"focusin",true);
            if(status==ASTER_OK&&v->focus_serial==serial&&!prevent_scroll)status=reveal(v,node,false);
        }
    }
    aster_node_release(old);aster_node_release(node);--v->owner->callback_depth;v->dispatching=was_dispatching;
    if(!v->owner->closed)view_ime_notify(v);
    return v->owner->closed?ASTER_CLOSED:status;
}
AsterStatus aster_view_focus(AsterView *v,AsterNode *node,bool prevent_scroll)
{ return view_focus(v,node,prevent_scroll,-1); }
void aster_view_set_navigation_mode(AsterView *v,AsterNavigationMode mode)
{ if(v)v->navigation_mode=mode; }
AsterNavigationMode aster_view_navigation_mode(const AsterView *v)
{ return v?v->navigation_mode:ASTER_NAV_DEFAULT; }
static bool before(int32_t tab,uint32_t index,int32_t other,uint32_t other_index)
{
    uint32_t rank=tab>0?(uint32_t)tab:UINT32_MAX,other_rank=other>0?(uint32_t)other:UINT32_MAX;
    return rank<other_rank||(rank==other_rank&&index<other_index);
}
static AsterNode *focus_next(AsterNode *root,AsterNode *n)
{
    if(!dom_details_closed_content(n)){
        AsterNode *child=dom_flat_first(n);
        if(child)return child;
    }
    while(n && n!=root){
        AsterNode *next=dom_flat_next(n);
        if(next)return next;
        n=dom_flat_parent(n);
    }
    return NULL;
}
static AsterNode *last_descendant(AsterNode *node)
{
    while(node->last)node=node->last;
    return node;
}
static AsterStatus tab_focusable(AsterView *v,AsterNode *node,bool *result)
{
    if(v->has_windows && !node->view_slot){
        AsterStatus status=view_update_for_node(v,node);
        if(status!=ASTER_OK)return status;
    }
    *result=view_focusable(v,node);
    return ASTER_OK;
}
/* A group's tab stop can be outside the layout window. Choose it in DOM
 * order before realizing the other members. The result lasts one key event. */
static AsterStatus radio_tab_stop(AsterView *v,AsterNode *node,bool backwards,AsterNode **stop)
{
    *stop=NULL;
    AsterNode *checked=dom_radio_checked(node);
    bool focusable;
    if(checked && view_tab_index(checked)>=0){
        AsterStatus status=tab_focusable(v,checked,&focusable);
        if(status!=ASTER_OK)return status;
        if(focusable){*stop=checked;return ASTER_OK;}
    }
    AsterNode *root=v->document->root;
    for(AsterNode *p=backwards?last_descendant(root):root->first;p && p!=root;){
        if(dom_radio_group(node,p) && view_tab_index(p)>=0){
            AsterStatus status=tab_focusable(v,p,&focusable);
            if(status!=ASTER_OK)return status;
            if(focusable){*stop=p;break;}
        }
        if(backwards)p=p->prev?last_descendant(p->prev):p->parent;
        else p=dom_subtree_next(p,root);
    }
    return ASTER_OK;
}
AsterStatus view_focus_move(AsterView *v,bool backwards)
{
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    AsterNode *root=v->document->root,*best_node=NULL,*edge_node=NULL;
    AsterNode *radio_group=NULL,*radio_stop=NULL;
    uint32_t current=UINT32_MAX,best=UINT32_MAX,edge=UINT32_MAX,i=0;
    int32_t current_tab=v->focus?view_tab_index(v->focus):0,best_tab=0,edge_tab=0;
    /* SVG descendants have no HTML ViewNode. Sequential focus follows DOM
     * order across both trees, rather than a concatenated SVG/HTML list. */
    AsterNode *start=v->focus?v->focus:v->focus_start;
    for(AsterNode *n=root->first;n;n=focus_next(root,n),++i){if(i==UINT32_MAX)return ASTER_LIMIT;if(n==start){current=i;break;}}
    i=0;
    for(AsterNode *n=root->first;n;n=focus_next(root,n),++i){
        if(i==UINT32_MAX)return ASTER_LIMIT;
        int32_t tab=view_tab_index(n);
        if(tab<0)continue;
        bool eligible=current==UINT32_MAX||(backwards?before(tab,i,current_tab,current):before(current_tab,current,tab,i));
        bool improves_best=eligible&&(best==UINT32_MAX||(backwards?before(best_tab,best,tab,i):before(tab,i,best_tab,best)));
        bool improves_edge=edge==UINT32_MAX||(backwards?before(edge_tab,edge,tab,i):before(tab,i,edge_tab,edge));
        if(!improves_best && !improves_edge)continue;
        if(view_choice(n) && dom_input_type(n)==DOM_INPUT_RADIO){
            if(!dom_radio_group(radio_group,n)){
                radio_group=n;
                status=radio_tab_stop(v,n,backwards,&radio_stop);
                if(status!=ASTER_OK)return status;
            }
            if(n!=radio_stop)continue;
        }else{
            bool focusable;
            status=tab_focusable(v,n,&focusable);
            if(status!=ASTER_OK)return status;
            if(!focusable)continue;
        }
        if(improves_edge){edge=i;edge_tab=tab;edge_node=n;}
        if(improves_best){best=i;best_tab=tab;best_node=n;}
    }
    return view_focus(v,best_node?best_node:edge_node,false,-1);
}

static bool spatial_node_rect(AsterView *v,AsterNode *node,AsterRect *out)
{
#if SVG_ENABLE
    if(node->ns==ASTER_NS_SVG)return view_svg_node_rect(v,node,out) && out->width>0 && out->height>0;
#endif
    uint32_t idx=node_index(v,node);
    if(idx==UINT32_MAX || !v->nodes[idx].has_bounds)return false;
    *out=view_client_bounds(v,idx);
    return isfinite(out->x) && isfinite(out->y) && out->width>0 && out->height>0;
}

static bool spatial_score(AsterRect cur,AsterRect cand,AsterFocusDirection dir,
                          double vw,double vh,double *out_score)
{
    double cx1=cur.x+cur.width*0.5,cy1=cur.y+cur.height*0.5;
    double cx2=cand.x+cand.width*0.5,cy2=cand.y+cand.height*0.5;
    double d_main=0,d_ortho=0,align_bonus=0;
    switch(dir){
    case ASTER_FOCUS_DIR_RIGHT:
        if(!(cx2>cx1+0.5 && cand.x>=cur.x-1.0 && cand.x+cand.width>cur.x+cur.width-1.0))return false;
        d_main=cand.x>=cur.x+cur.width ? cand.x-(cur.x+cur.width) : (cx2-cx1)*0.5;
        {
            double ov=fmin(cur.y+cur.height,cand.y+cand.height)-fmax(cur.y,cand.y);
            if(ov>0){d_ortho=0;align_bonus=-fmin(ov,cur.height)*0.05;}
            else d_ortho=fmax(cand.y-(cur.y+cur.height),cur.y-(cand.y+cand.height));
        }
        break;
    case ASTER_FOCUS_DIR_LEFT:
        if(!(cx2<cx1-0.5 && cand.x+cand.width<=cur.x+cur.width+1.0 && cand.x<cur.x+1.0))return false;
        d_main=cur.x>=cand.x+cand.width ? cur.x-(cand.x+cand.width) : (cx1-cx2)*0.5;
        {
            double ov=fmin(cur.y+cur.height,cand.y+cand.height)-fmax(cur.y,cand.y);
            if(ov>0){d_ortho=0;align_bonus=-fmin(ov,cur.height)*0.05;}
            else d_ortho=fmax(cand.y-(cur.y+cur.height),cur.y-(cand.y+cand.height));
        }
        break;
    case ASTER_FOCUS_DIR_DOWN:
        if(!(cy2>cy1+0.5 && cand.y>=cur.y-1.0 && cand.y+cand.height>cur.y+cur.height-1.0))return false;
        d_main=cand.y>=cur.y+cur.height ? cand.y-(cur.y+cur.height) : (cy2-cy1)*0.5;
        {
            double ov=fmin(cur.x+cur.width,cand.x+cand.width)-fmax(cur.x,cand.x);
            if(ov>0){d_ortho=0;align_bonus=-fmin(ov,cur.width)*0.05;}
            else d_ortho=fmax(cand.x-(cur.x+cur.width),cur.x-(cand.x+cand.width));
        }
        break;
    case ASTER_FOCUS_DIR_UP:
        if(!(cy2<cy1-0.5 && cand.y+cand.height<=cur.y+cur.height+1.0 && cand.y<cur.y+1.0))return false;
        d_main=cur.y>=cand.y+cand.height ? cur.y-(cand.y+cand.height) : (cy1-cy2)*0.5;
        {
            double ov=fmin(cur.x+cur.width,cand.x+cand.width)-fmax(cur.x,cand.x);
            if(ov>0){d_ortho=0;align_bonus=-fmin(ov,cur.width)*0.05;}
            else d_ortho=fmax(cand.x-(cur.x+cur.width),cur.x-(cand.x+cand.width));
        }
        break;
    default:
        return false;
    }
    bool on_screen=cand.x+cand.width>0 && cand.x<vw && cand.y+cand.height>0 && cand.y<vh;
    double offscreen=on_screen?0.0:5000.0;
    /* W3C Spatial Navigation priority: candidates overlapping the travel corridor
     * (d_ortho == 0) belong to Tier 1 and beat off-axis diagonal candidates. */
    double tier_penalty=d_ortho>0.0?2000.0:0.0;
    double euclid=hypot(cx2-cx1,cy2-cy1);
    *out_score=tier_penalty+d_main+3.0*d_ortho+0.1*euclid+align_bonus+offscreen;
    return true;
}

AsterStatus view_focus_spatial(AsterView *v,AsterFocusDirection dir,bool *moved)
{
    if(moved)*moved=false;
    if(!v)return ASTER_INVALID;
    if(dir==ASTER_FOCUS_DIR_NEXT || dir==ASTER_FOCUS_DIR_PREV){
        AsterNode *prev=v->focus;
        v->keyboard_focus=true;
        AsterStatus status=view_focus_move(v,dir==ASTER_FOCUS_DIR_PREV);
        if(status==ASTER_OK && v->focus){
            if(!v->focus_visible){v->focus_visible=true;view_state_changed(v,v->focus,ASTER_STATE_FOCUS_VISIBLE);}
            if(moved)*moved=(v->focus!=prev || prev==NULL);
        }
        return status;
    }
    if(dir>ASTER_FOCUS_DIR_RIGHT)return ASTER_INVALID;
    AsterStatus status=aster_view_update(v);
    if(status!=ASTER_OK)return status;
    AsterNode *root=v->document->root;
    AsterNode *cur=view_active(v);
    AsterRect cur_rect={0};
    bool has_cur=cur && spatial_node_rect(v,cur,&cur_rect);
    AsterNode *best=NULL,*first_vis=NULL,*last_vis=NULL,*first_any=NULL,*last_any=NULL;
    double best_score=INFINITY;
    double vw=(double)v->width,vh=(double)v->height;
    for(AsterNode *n=root->first;n;n=focus_next(root,n)){
        if(n==cur)continue;
        if(view_tab_index(n)<0)continue;
        bool focusable=false;
        status=tab_focusable(v,n,&focusable);
        if(status!=ASTER_OK)return status;
        if(!focusable)continue;
        AsterRect r={0};
        if(!spatial_node_rect(v,n,&r))continue;
        if(!first_any)first_any=n;
        last_any=n;
        bool on_screen=r.x+r.width>0 && r.x<vw && r.y+r.height>0 && r.y<vh;
        if(on_screen){
            if(!first_vis)first_vis=n;
            last_vis=n;
        }
        if(has_cur){
            double score=0;
            if(spatial_score(cur_rect,r,dir,vw,vh,&score) && score<best_score-1e-6){
                best_score=score;
                best=n;
            }
        }
    }
    if(!has_cur){
        bool reverse=(dir==ASTER_FOCUS_DIR_UP || dir==ASTER_FOCUS_DIR_LEFT);
        best=reverse?(last_vis?last_vis:last_any):(first_vis?first_vis:first_any);
    }
    if(!best)return ASTER_OK;
    v->keyboard_focus=true;
    status=view_focus(v,best,false,1);
    if(status==ASTER_OK && moved)*moved=(v->focus==best);
    return status;
}

AsterStatus aster_view_focus_move(AsterView *v,AsterFocusDirection direction,bool *moved)
{
    return view_focus_spatial(v,direction,moved);
}
