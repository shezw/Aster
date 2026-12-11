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
static void invalidate_input(AsterView *v,unsigned mask)
{
    view_damage_node(v,v->focus);
    v->dirty=true;
    css_document_style_interaction(v->styles,mask);
}
void view_interaction_changed(AsterView *v)
{ invalidate_input(v,UINT8_MAX); }
void view_state_changed(AsterView *v,AsterNode *node,unsigned mask)
{
    if(!node)return;
    unsigned changed=mask;
    if((mask&ASTER_STATE_FOCUS) && dom_name_in(node,"input textarea select")){
        view_damage_node(v,node);v->paint_dirty=true;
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
bool view_focusable(AsterView *v,AsterNode *node)
{
    if(!node||node->document!=v->document||node->type!=ASTER_NODE_ELEMENT||view_disabled(node)||!view_ancestor(v->document->root,node))return false;
    if(!dom_dialog_allows(v->document,node))return false;
    if(!v->document->top_modal && !dom_fullscreen_allows(v->document,node))return false;
    for(AsterNode *p=node;p;p=p->parent){
        if(p->ns==ASTER_NS_HTML && has(p,"inert"))return false;
        if(p->parent && dom_is(p->parent,"details") && !has(p->parent,"open") && !dom_summary_owner(p))return false;
        if(dom_modal(p) || dom_fullscreen(p))break;
    }
    AsterStringView type=aster_node_attribute(node,"type",NULL);
    if(dom_is(node,"input")&&(type.length==6 && (type.data[0]|32)=='h' && (type.data[1]|32)=='i' && (type.data[2]|32)=='d' && (type.data[3]|32)=='d' && (type.data[4]|32)=='e' && (type.data[5]|32)=='n'))return false;
    int32_t ignored;if(!dom_tab_attribute(node,&ignored)&&!dom_default_focus(node) && !dom_is(node,"dialog") && !dom_editing_host(node))return false;
#if SVG_ENABLE
    if(node->ns==ASTER_NS_SVG)return view_svg_focusable(v,node);
#endif
    uint32_t index=node_index(v,node);
    return index!=UINT32_MAX&&v->nodes[index].has_bounds&&css_computed_keyword(v->nodes[index].style,CSS_VISIBILITY,"visible");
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
    AsterView *v=opaque;return v->focus&&v->focus->document==v->document&&view_ancestor(v->document->root,v->focus)?v->focus:NULL;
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
    return v->owner->closed?ASTER_CLOSED:status;
}
AsterStatus aster_view_focus(AsterView *v,AsterNode *node,bool prevent_scroll)
{ return view_focus(v,node,prevent_scroll,-1); }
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
