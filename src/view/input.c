/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../dom/editor_commands.h"
#include "../dom/live_range.h"
#include "control.h"
#include "document_selection.h"
#include "ui.h"
#include "touch_pan.h"
#include "scroll_physics.h"
#include "scrollbar.h"
#include <limits.h>
#include <math.h>
struct ViewPointer {
    ViewPointer *next;
    uint64_t id;
    int32_t dom_id;
    AsterPointerType type;
    AsterNode *hover,*down,*aux_down,*capture,*pending,*range,*media_drag,*outside_dialog;
#if ENABLE_IFRAME
    AsterNode *iframe_capture,*iframe_hover;
#endif
    ViewPan pan;
    bool scrollbar;
    int spin_hover;
    double thumb_grab;
    float reported_x,reported_y,reported_pressure;
    uint32_t buttons,selection_anchor;
    int32_t aux_button,last_down_button,click_count;
    uint64_t last_down_ns;
    float last_down_x,last_down_y;
    bool selecting,select_blocked,document_selecting;
    bool primary,suppress_mouse;
};
uint32_t view_input_state(void *opaque,const AsterNode *node)
{
    AsterView *v=opaque;uint32_t state=0;
    if(v->window_focused&&v->focus){if(node==v->focus)state|=ASTER_STATE_FOCUS|(v->focus_visible?ASTER_STATE_FOCUS_VISIBLE:0);
        if(view_ancestor(node,v->focus))state|=ASTER_STATE_FOCUS_WITHIN;}
    if(v->space_target&&view_ancestor(node,v->space_target))state|=ASTER_STATE_ACTIVE;
    for(ViewPointer *p=v->pointers;p;p=p->next){
        if(p->hover&&view_ancestor(node,p->hover))state|=ASTER_STATE_HOVER;
        if(p->down&&(p->buttons&1)&&view_ancestor(node,p->down))state|=ASTER_STATE_ACTIVE;
    }
    return state;
}
int view_spin_hover_part(const AsterView *v,const AsterNode *node)
{
    const ViewPointer *mouse=v->hover_mouse;
    return mouse && mouse->hover==node?mouse->spin_hover:0;
}
bool view_input_pointer_dragging(const AsterView *v,const AsterNode *container)
{
    if(!v || !container)return false;
    for(const ViewPointer *p=v->pointers;p;p=p->next){
        if(p->pan.claimed && p->pan.container==container)return true;
        if((p->buttons&1u) &&
           ((p->down && view_ancestor(container,p->down)) ||
            (p->capture && view_ancestor(container,p->capture))))
            return true;
    }
    return false;
}
static bool node_in_active_skip_effects(const AsterView *v,const ViewPointer *p,const AsterNode *node)
{
    if(!v || !node)return false;
    bool dragging=p && ((p->buttons&1u) || p->pan.claimed);
    for(unsigned k=0;k<v->strip_count;++k){
        uint32_t s=v->strip_nodes[k];
        if(s>=v->count)continue;
        const ViewNode *sn=&v->nodes[s];
        if(!sn->style || !sn->node || !view_aster_skip_effects(sn->style))continue;
        if(!view_ancestor(sn->node,node))continue;
        if(dragging || (sn->style->animation_active & CSS_MOTION_TRANSFORM_MASK) ||
           (sn->scroll && sn->scroll->motion))
            return true;
    }
    if(!dragging && !v->scrolls)return false;
    for(uint32_t i=1;i<v->count;++i){
        const ViewNode *n=&v->nodes[i];
        if(!n->style || !n->node || !view_aster_skip_effects(n->style))continue;
        if(!view_ancestor(n->node,node))continue;
        if(dragging || (n->style->animation_active & CSS_MOTION_TRANSFORM_MASK) ||
           (n->scroll && n->scroll->motion))
            return true;
    }
    return false;
}
static void release_pointer(AsterView *v,ViewPointer *p)
{
    if(v->hover_mouse==p){v->hover_mouse=NULL;v->hover_pending=false;}
    view_pan_finish(v,&p->pan,false);view_node_assign(&p->outside_dialog,NULL);
    dom_edit_commit(p->range);view_node_assign(&p->range,NULL);
    if(p->media_drag){view_media_control_drag_end(v,p->media_drag);view_node_assign(&p->media_drag,NULL);}
    view_node_assign(&p->hover,NULL);view_node_assign(&p->down,NULL);view_node_assign(&p->aux_down,NULL);view_node_assign(&p->capture,NULL);view_node_assign(&p->pending,NULL);
#if ENABLE_IFRAME
    view_node_assign(&p->iframe_capture,NULL);view_node_assign(&p->iframe_hover,NULL);
#endif
    aster_free(v->owner,p);
}
void view_input_forget_scroll_events(AsterView *v)
{
    for (ViewPointer *p=v->pointers; p; p=p->next) {
        view_scroll_release_end(v,&p->pan.end,false);
        p->pan.moved=false;
    }
}
/* An instant scroll request during a pan can change the same box. Its
 * scrollend is due when this contact releases the box. */
ViewPan *view_input_pan_owner(AsterView *v,AsterNode *container)
{
    if (!container) return NULL;
    for (ViewPointer *p=v->pointers;p;p=p->next)
        if (p->pan.container==container) return &p->pan;
    return NULL;
}
static void remove_pointer(AsterView *v,ViewPointer *p)
{
    ViewPointer **link=&v->pointers;
    while (*link!=p) link=&(*link)->next;
    *link=p->next;
    view_state_changed(v,p->hover,ASTER_STATE_HOVER);view_state_changed(v,p->down,ASTER_STATE_ACTIVE);
    release_pointer(v,p);
}
void view_input_clear_hover(AsterView *v)
{
    if(!v)return;
    for(ViewPointer *p=v->pointers;p;p=p->next){
        if(p->hover){
            view_state_assign(v,&p->hover,NULL,ASTER_STATE_HOVER);
            p->spin_hover=0;
        }
    }
    v->hover_mouse=NULL;
}
void view_input_clear(AsterView *v)
{
    view_spin_stop(v);
    view_select_detach(v,NULL);view_media_detach(v,NULL);view_composition_forget(v);v->composition_suppressed=false;dom_edit_commit(v->focus);
    while(v->pointers){ViewPointer *p=v->pointers;v->pointers=p->next;release_pointer(v,p);}
    view_node_assign(&v->focus,NULL);view_node_assign(&v->space_target,NULL);view_node_assign(&v->focus_start,NULL);
    view_ime_notify(v);
}
void view_input_detach(AsterView *v,AsterNode *root)
{
    if(v->spin_node && view_ancestor(root,v->spin_node))view_spin_stop(v);
    view_select_detach(v,root);view_media_detach(v,root);unsigned state_mask=0;
    if(v->focus&&view_ancestor(root,v->focus)){view_composition_forget(v);v->composition_suppressed=false;dom_edit_commit(v->focus);view_node_assign(&v->focus,NULL);++v->focus_serial;state_mask|=ASTER_STATE_FOCUS_WITHIN;}
#if ENABLE_IFRAME
    if(v->focused_iframe && view_ancestor(root,v->focused_iframe))v->focused_iframe=NULL;
#endif
    if(v->focus_start&&view_ancestor(root,v->focus_start))view_node_assign(&v->focus_start,NULL);
    if(v->space_target&&view_ancestor(root,v->space_target)){view_node_assign(&v->space_target,NULL);state_mask|=ASTER_STATE_ACTIVE;}
    for(ViewPointer *p=v->pointers;p;p=p->next){
        if(p->pan.container && view_ancestor(root,p->pan.container))view_pan_finish(v,&p->pan,true);
        if(p->range&&view_ancestor(root,p->range)){dom_edit_commit(p->range);view_node_assign(&p->range,NULL);}
        if(p->media_drag&&view_ancestor(root,p->media_drag)){view_media_control_drag_end(v,p->media_drag);view_node_assign(&p->media_drag,NULL);}
        if(p->hover&&view_ancestor(root,p->hover)){view_node_assign(&p->hover,NULL);state_mask|=ASTER_STATE_HOVER;}
        if(p->down&&view_ancestor(root,p->down)){view_node_assign(&p->down,NULL);p->selecting=false;p->document_selecting=false;state_mask|=ASTER_STATE_ACTIVE;}
        if(p->aux_down&&view_ancestor(root,p->aux_down)){view_node_assign(&p->aux_down,NULL);p->aux_button=-1;}
        if(p->pending&&view_ancestor(root,p->pending))view_node_assign(&p->pending,NULL);
        if(p->capture&&view_ancestor(root,p->capture))view_node_assign(&p->capture,v->document->root);
#if ENABLE_IFRAME
        if(p->iframe_capture && view_ancestor(root,p->iframe_capture))view_node_assign(&p->iframe_capture,NULL);
        if(p->iframe_hover && view_ancestor(root,p->iframe_hover))view_node_assign(&p->iframe_hover,NULL);
#endif
    }
    if(state_mask){
        AsterNode *parent=root->parent ? root->parent : dom_shadow_host(root);
        if(parent)view_state_changed(v,parent,state_mask);
        else view_interaction_changed(v);
    }
    if(state_mask & ASTER_STATE_FOCUS_WITHIN)view_ime_notify(v);
}
AsterStatus view_ui_event(AsterView *v,AsterNode *node,const char *type,const DomUIEvent *event,bool *cancelled)
{
    if(cancelled)*cancelled=false;if(v->owner->closed)return ASTER_CLOSED;
    if(!v->document->script_ui_event){
        if(!node||strcmp(type,"click"))return ASTER_OK;
        for(AsterNode *p=node;p;p=dom_flat_parent(p))if(dom_activation_kind(p)){
            if(dom_is(p,"label")){AsterNode *control=dom_label_control(p);if(control){AsterStatus status=view_focus(v,control,false,-1);if(status!=ASTER_OK)return status;}}
            break;
        }
        return dom_activate_unobserved(node);
    }
    return v->document->script_ui_event(v->document->script,node,type,event,cancelled);
}
static AsterStatus event_offset(void *view,AsterNode *node,double x,double y,double *offset_x,double *offset_y)
{
    AsterView *v=view;
    *offset_x=x;*offset_y=y;
    if(!v || !node || node->type!=ASTER_NODE_ELEMENT || node->document!=v->document)return ASTER_OK;
    AsterStatus status=aster_view_update(v);
    if(status!=ASTER_OK)return status;
#if SVG_ENABLE
    if(node->ns==ASTER_NS_SVG){
        if(view_svg_offset(v,node,&x,&y)){*offset_x=x;*offset_y=y;}
        return ASTER_OK;
    }
#endif
    if(node->view_slot && node->view_slot<=v->count){
        uint32_t i=node->view_slot-1;
        const ViewNode *n=&v->nodes[i];
        if(view_node_real(n) && n->node==node && view_local_point(v,i,&x,&y)){
            *offset_x=x-n->bounds.x-n->box.border[VIEW_LEFT];
            *offset_y=y-n->bounds.y-n->box.border[VIEW_TOP];
        }
    }
    return ASTER_OK;
}

AsterStatus view_image_position(void *view,AsterNode *node,double x,double y,double *local_x,double *local_y)
{
    AsterView *v=view;
    AsterStatus status=event_offset(view,node,x,y,local_x,local_y);
    if(status==ASTER_OK && node->view_slot && node->view_slot<=v->count){
        const ViewNode *n=&v->nodes[node->view_slot-1];
        *local_x-=n->box.padding[VIEW_LEFT];*local_y-=n->box.padding[VIEW_TOP];
    }
    return status;
}

static AsterStatus emit(AsterView *v,ViewPointer *p,AsterNode *node,AsterNode *related,const AsterInput *input,const char *type,DomUIKind kind,bool bubbles,bool cancelable,bool *cancelled)
{
    DomUIEvent e={.kind=kind,.input=input,.related=related,.pointer_id=p?p->dom_id:-1,.primary=p&&p->primary,.is_composing=view_composition_active(v),
        .bubbles=bubbles,.cancelable=cancelable,.composed=strcmp(type,"pointerenter")&&strcmp(type,"pointerleave")&&strcmp(type,"mouseenter")&&strcmp(type,"mouseleave")};
    if(input&&kind==DOM_UI_COMPOSITION)e.data=(AsterStringView){input->text,input->text_length};
    if(input){
        if(kind==DOM_UI_MOUSE || kind==DOM_UI_POINTER || kind==DOM_UI_WHEEL){
            double sx=0,sy=0;if(v->count)view_scroll_offset(v,0,&sx,&sy);
            e.page_x=input->x+sx;e.page_y=input->y+sy;e.resolve_offset=event_offset;
        }
        if(!strcmp(type,"mousedown")||!strcmp(type,"mouseup")||!strcmp(type,"click")||!strcmp(type,"auxclick")||!strcmp(type,"dblclick"))
            e.detail=p?(p->click_count>0?p->click_count:1):0;
    }
    return view_ui_event(v,node,type,&e,cancelled);
}
AsterStatus view_capture(void *opaque,AsterNode *node,int32_t id,unsigned mode,bool *has)
{
    AsterView *v=opaque;*has=false;ViewPointer *p=v->pointers;while(p&&p->dom_id!=id)p=p->next;
    if(!p || p->scrollbar || (p->pan.claimed && !p->capture))return mode?ASTER_NOT_FOUND:ASTER_OK;
    *has=p->pending==node;if(!mode)return ASTER_OK;
    if(mode==1){if(node->document!=v->document||!view_ancestor(v->document->root,node))return ASTER_INVALID;
        if(p->buttons)view_node_assign(&p->pending,node);
    }else if(mode==2&&*has)view_node_assign(&p->pending,NULL);
    return ASTER_OK;
}
static AsterStatus capture_pending(AsterView *v,ViewPointer *p,const AsterInput *e)
{
    if(p->capture==p->pending)return ASTER_OK;
    AsterNode *old=p->capture,*next=p->pending;if(old)(void)aster_node_retain(old);if(next)(void)aster_node_retain(next);
    view_node_assign(&p->capture,next);AsterStatus status=ASTER_OK;
    if(old)status=emit(v,p,old,NULL,e,"lostpointercapture",DOM_UI_POINTER,true,false,NULL);
    if(status==ASTER_OK&&next&&p->capture==next)status=emit(v,p,next,NULL,e,"gotpointercapture",DOM_UI_POINTER,true,false,NULL);
    aster_node_release(old);aster_node_release(next);return status;
}
static AsterStatus boundary_kind(AsterView *v,ViewPointer *p,AsterNode **old,size_t old_count,AsterNode **next,size_t next_count,const AsterInput *e,bool mouse)
{
    size_t a=old_count,b=next_count;while(a&&b&&old[a-1]==next[b-1]){--a;--b;}
    AsterNode *from=old_count?old[0]:NULL,*to=next_count?next[0]:NULL;DomUIKind kind=mouse?DOM_UI_MOUSE:DOM_UI_POINTER;AsterStatus status=ASTER_OK;
    if(from)status=emit(v,p,from,to,e,mouse?"mouseout":"pointerout",kind,true,true,NULL);
    for(size_t i=0;i<a&&status==ASTER_OK;++i)status=emit(v,p,old[i],to,e,mouse?"mouseleave":"pointerleave",kind,false,false,NULL);
    if(to&&status==ASTER_OK)status=emit(v,p,to,from,e,mouse?"mouseover":"pointerover",kind,true,true,NULL);
    for(size_t i=b;i&&status==ASTER_OK;--i)status=emit(v,p,next[i-1],from,e,mouse?"mouseenter":"pointerenter",kind,false,false,NULL);
    return status;
}
static AsterStatus boundary(AsterView *v,ViewPointer *p,AsterNode *node,const AsterInput *e)
{
    if(e && e->type==ASTER_POINTER_MOVE &&
       (node_in_active_skip_effects(v,p,node) || node_in_active_skip_effects(v,p,p->hover)))
        return ASTER_OK;
    if(p->type==ASTER_POINTER_MOUSE){
        int part=view_spin_hit(v,node,e->x,e->y);
        if(part!=p->spin_hover || (part && p->hover!=node)){
            if(p->spin_hover)view_damage_node(v,p->hover);
            if(part)view_damage_node(v,node);
            p->spin_hover=part;
            v->paint_dirty=true;
        }
    }
    if(p->hover==node)return ASTER_OK;
    AsterNode *old[258],*next[258];size_t a=0,b=0;AsterStatus status=ASTER_OK;
    for(AsterNode *n=p->hover;n;n=n->parent?n->parent:dom_shadow_host(n)){if(n->type!=ASTER_NODE_ELEMENT)continue;if(a==258){status=ASTER_LIMIT;break;}(void)aster_node_retain(n);old[a++]=n;}
    for(AsterNode *n=node;n;n=n->parent?n->parent:dom_shadow_host(n)){if(n->type!=ASTER_NODE_ELEMENT)continue;if(b==258){status=ASTER_LIMIT;break;}(void)aster_node_retain(n);next[b++]=n;}
    if(status==ASTER_OK){view_state_assign(v,&p->hover,node,ASTER_STATE_HOVER);status=boundary_kind(v,p,old,a,next,b,e,false);}
    if(status==ASTER_OK&&p->primary)status=boundary_kind(v,p,old,a,next,b,e,true);
    for(size_t i=0;i<a;++i)aster_node_release(old[i]);for(size_t i=0;i<b;++i)aster_node_release(next[i]);return status;
}
static AsterNode *common(AsterNode *a,AsterNode *b)
{ for(AsterNode *n=a;n;n=n->parent?n->parent:dom_shadow_host(n))if(view_ancestor(n,b))return n;return NULL; }
void view_hit_geometry_changed(AsterView *v)
{
    ++v->document->intersection_generation;
    if(v->hover_mouse)v->hover_pending=true;
}
/* Layout and scrolling can move a target under a stationary pointer. Emit
 * only boundary events, through the same path as physical pointer input. */
AsterStatus view_refresh_hover(AsterView *v,bool *changed)
{
    *changed=false;
    ViewPointer *p=v->hover_mouse;
    v->hover_pending=false;
    if(!p || p->capture || p->scrollbar || view_ui_modal(v->ui))return ASTER_OK;
    AsterNode *target=view_select_hit(v,p->reported_x,p->reported_y);
    AsterStatus status=target?ASTER_OK:aster_view_hit_test(v,p->reported_x,p->reported_y,&target);
    if(status!=ASTER_OK){v->hover_pending=true;return status;}
    if(p->hover==target)return ASTER_OK;
    if(node_in_active_skip_effects(v,p,target) || node_in_active_skip_effects(v,p,p->hover))
        return ASTER_OK;
    AsterInput event={.type=ASTER_POINTER_MOVE,.button=-1,.buttons=p->buttons,.pointer_id=p->id,
        .pointer_type=ASTER_POINTER_MOUSE,.x=p->reported_x,.y=p->reported_y,.pressure=p->reported_pressure,
        .modifiers=v->input_modifiers,.timestamp_ns=aster_now_ns(v->owner)};
    *changed=true;
    return boundary(v,p,target,&event);
}
static bool disabled_target(AsterNode *node)
{ for(;node;node=dom_flat_parent(node))if(view_disabled(node))return true;return false; }
static AsterStatus begin_pan(AsterView *v,ViewPointer *p,AsterNode *target,AsterNode *container,const AsterInput *e)
{
    p->pan.claimed=true;
    p->pan.armed=false;
    p->selecting=false;
    p->buttons=0;
    view_state_assign(v,&p->down,NULL,ASTER_STATE_ACTIVE);
    view_node_assign(&p->pan.container,container);
    AsterInput cancel=*e;
    cancel.type=ASTER_POINTER_CANCEL;
    cancel.x=p->reported_x;
    cancel.y=p->reported_y;
    cancel.pressure=p->reported_pressure;
    cancel.buttons=0;
    cancel.button=-1;
    AsterStatus status=emit(v,p,target,NULL,&cancel,"pointercancel",DOM_UI_POINTER,true,false,NULL);
    if (status==ASTER_OK) status=boundary(v,p,NULL,&cancel);
    view_node_assign(&p->pending,NULL);
    if (status==ASTER_OK) status=capture_pending(v,p,&cancel);
    else view_node_assign(&p->capture,NULL);
    if (p->range) {
        dom_edit_commit(p->range);
        view_node_assign(&p->range,NULL);
    }
    if (status==ASTER_OK) status=view_pan_drag(v,&p->pan,e);
    return status;
}

static AsterStatus scrollbar_move(AsterView *v,ViewPointer *p,const AsterInput *e,bool first)
{
    if (!p->pan.container || (!first && p->thumb_grab<0)) return ASTER_OK;
    AsterStatus status=aster_view_update(v);
    if (status!=ASTER_OK) return status;
    uint32_t i=view_scroll_hit_box(v,p->pan.container);
    unsigned axis=p->pan.axis;
    ViewScrollbar bar;
    if (i==UINT32_MAX || !view_scrollbar_geometry(v,i,axis,&bar) || !bar.travel) return ASTER_OK;
    double x=e->x,y=e->y,left,top;
    if (i && !view_local_point(v,i,&x,&y)) return ASTER_OK;
    double along=axis?y-bar.track.y:x-bar.track.x;
    view_scroll_offset(v,i,&left,&top);
    double offset=axis?top:left;
    if (first) {
        double distance=along-bar.position;
        if (distance>=0 && distance<bar.thumb_length) {
            p->thumb_grab=distance/bar.thumb_length;
            return ASTER_OK;
        }
        offset+=(distance<0?-1:1)*bar.page*.875;
    } else offset=bar.minimum+(bar.maximum-bar.minimum)*(along-p->thumb_grab*bar.thumb_length)/bar.travel;
    return aster_view_scroll_to(v,i?p->pan.container:NULL,axis?left:offset,axis?offset:top);
}

static AsterStatus scrollbar_down(AsterView *v,ViewPointer *p,AsterNode *target,const AsterInput *e,bool *handled)
{
    uint32_t i=view_scroll_hit_box(v,target);
    if (i==UINT32_MAX) return ASTER_OK;
    unsigned axis;double along;
    if (i==v->nodes[0].first && view_scrollbar_hit(v,0,e->x,e->y,&axis,&along)) i=0;
    else if (!view_scrollbar_hit(v,i,e->x,e->y,&axis,&along)) return ASTER_OK;
    *handled=true;
    p->scrollbar=true;
    p->thumb_grab=-1;
    p->pan.axis=axis;
    p->pan.last_x=e->x;p->pan.last_y=e->y;
    AsterNode *node=v->nodes[i].node;
    if (!view_input_pan_owner(v,node)) view_node_assign(&p->pan.container,node);
    AsterStatus status=boundary(v,p,NULL,e);
    if (status==ASTER_OK) status=scrollbar_move(v,p,e,true);
    return status;
}

/* A click on ::backdrop targets its originating dialog. Its CSS border box
 * distinguishes that click from a click on the element's padding. */
static AsterNode *outside_dialog(AsterView *v,AsterNode *hit,const AsterInput *e)
{
    DomDialog *dialog=v->document->dialogs;
    while(dialog && !dom_dialog_open(&dialog->node))dialog=dialog->older;
    if(!dialog || strcmp(dom_dialog_closed_by(&dialog->node),"any"))return NULL;
    if(hit && view_ancestor(&dialog->node,hit)){
        if(hit!=&dialog->node)return NULL;
        AsterRect box;
        if(aster_view_node_rect(v,hit,&box)!=ASTER_OK ||
           (e->x>=box.x && e->x<box.x+box.width && e->y>=box.y && e->y<box.y+box.height))return NULL;
    }
    return &dialog->node;
}
static AsterStatus pointer(AsterView *v,const AsterInput *e)
{
    ViewPointer *p=v->pointers;size_t count=0;bool touch=false;
    for(;p;p=p->next){++count;touch|=p->type==ASTER_POINTER_TOUCH;if(p->type==e->pointer_type&&(p->type==ASTER_POINTER_MOUSE||p->id==e->pointer_id))break;}
    if(!p){
        if(e->type==ASTER_POINTER_UP||e->type==ASTER_POINTER_CANCEL||e->type==ASTER_POINTER_LEAVE_VIEW)return ASTER_OK;
        /* Count all records, including those after a matched identifier. */
        count=0;touch=false;for(ViewPointer *q=v->pointers;q;q=q->next){++count;touch|=q->type==ASTER_POINTER_TOUCH;}
        if(count>=33||v->next_pointer==INT32_MAX)return ASTER_LIMIT;
        p=aster_allocate(v->owner,sizeof(*p));if(!p)return ASTER_NOMEM;
        *p=(ViewPointer){.next=v->pointers,.id=e->pointer_id,.dom_id=e->pointer_type==ASTER_POINTER_MOUSE?1:v->next_pointer++,
            .type=e->pointer_type,.aux_button=-1,.last_down_button=-1,.primary=e->pointer_type==ASTER_POINTER_MOUSE||!touch};v->pointers=p;
    }
    if(e->type==ASTER_POINTER_ENTER_VIEW || e->type==ASTER_POINTER_LEAVE_VIEW){
        bool inside=e->type==ASTER_POINTER_ENTER_VIEW;
        v->hover_mouse=inside?p:NULL;v->hover_due=0;v->hover_pending=inside;
        p->reported_x=e->x;p->reported_y=e->y;
        if(inside || p->capture || p->scrollbar)return ASTER_OK;
        return boundary(v,p,NULL,e);
    }
    if(p->scrollbar){
        bool release=e->type==ASTER_POINTER_CANCEL || (e->type==ASTER_POINTER_UP && !(e->buttons&1));
        AsterStatus bar_status=ASTER_OK;
        if((e->type==ASTER_POINTER_MOVE || (release && e->type==ASTER_POINTER_UP)) &&
           (e->x!=p->pan.last_x || e->y!=p->pan.last_y)){
            bar_status=scrollbar_move(v,p,e,false);
            if(bar_status==ASTER_OK){p->pan.last_x=e->x;p->pan.last_y=e->y;}
        }
        if(release){view_pan_finish(v,&p->pan,true);remove_pointer(v,p);}
        return bar_status;
    }
    if(p->pan.claimed){
        AsterStatus pan_status=ASTER_OK;
        if(e->type==ASTER_POINTER_MOVE)return view_pan_drag(v,&p->pan,e);
        if(e->type==ASTER_POINTER_UP||e->type==ASTER_POINTER_CANCEL){
            if(e->type==ASTER_POINTER_UP && (p->pan.last_x!=e->x || p->pan.last_y!=e->y))
                pan_status=view_pan_drag(v,&p->pan,e);
            view_pan_finish(v,&p->pan,true);
            remove_pointer(v,p);
        }
        return pan_status;
    }
    uint32_t previous_buttons=p->buttons;p->buttons=e->type==ASTER_POINTER_CANCEL?0:e->buttons;
    if((previous_buttons^p->buttons)&1u)view_state_changed(v,p->down,ASTER_STATE_ACTIVE);
    AsterStatus status=capture_pending(v,p,e);if(status!=ASTER_OK)return status;
    AsterNode *target=p->capture;if(!target)target=view_select_hit(v,e->x,e->y);if(!target)status=aster_view_hit_test(v,e->x,e->y,&target);if(status!=ASTER_OK)return status;
    if(!target && p->down && (e->type==ASTER_POINTER_MOVE || e->type==ASTER_POINTER_UP || e->type==ASTER_POINTER_CANCEL))
        target=v->document->root;
    if(target && !dom_dialog_allows(v->document,target))status=aster_view_hit_test(v,e->x,e->y,&target);
    if(status!=ASTER_OK)return status;
#if ENABLE_IFRAME
    /* Pointer capture into an active iframe (crucial for slider/puzzle drag like xiaoyunque.com):
     * keep forwarding pointermove/pointerup/pointercancel even if cursor leaves iframe bounds. */
    if(p->iframe_capture){
        AsterNode *cap=p->iframe_capture;
        (void)aster_node_retain(cap);
        AsterStatus ist=view_iframe_forward_pointer(v,cap,e);
        if(e->type==ASTER_POINTER_CANCEL || (e->type==ASTER_POINTER_UP && !e->buttons))
            view_node_assign(&p->iframe_capture,NULL);
        aster_node_release(cap);
        return ist;
    }
    if(target && dom_is(target,"iframe")){
        if(p->iframe_hover && p->iframe_hover!=target){
            AsterInput leave={.type=ASTER_POINTER_LEAVE_VIEW,.pointer_id=e->pointer_id,.pointer_type=e->pointer_type};
            (void)view_iframe_forward_pointer(v,p->iframe_hover,&leave);
        }
        view_node_assign(&p->iframe_hover,target);
        if(e->type==ASTER_POINTER_DOWN){
            v->focused_iframe=target;
            (void)view_focus(v,target,true,-1);
            view_node_assign(&p->iframe_capture,target);
        }
        return view_iframe_forward_pointer(v,target,e);
    }
    if(p->iframe_hover){
        AsterInput leave={.type=ASTER_POINTER_LEAVE_VIEW,.pointer_id=e->pointer_id,.pointer_type=e->pointer_type};
        (void)view_iframe_forward_pointer(v,p->iframe_hover,&leave);
        view_node_assign(&p->iframe_hover,NULL);
    }
    if(e->type==ASTER_POINTER_DOWN)v->focused_iframe=NULL;
#endif
    if(target)(void)aster_node_retain(target);
    if(e->type==ASTER_POINTER_DOWN && e->button==0)
        view_node_assign(&p->outside_dialog,outside_dialog(v,target,e));
    if(target && p->type==ASTER_POINTER_MOUSE && e->type==ASTER_POINTER_DOWN && !previous_buttons && e->button==0 &&
       !p->capture && !view_select_hit(v,e->x,e->y)){
        bool handled=false;
        status=scrollbar_down(v,p,target,e,&handled);
        if(handled || status!=ASTER_OK) goto done;
    }
    if(target && p->type==ASTER_POINTER_TOUCH && e->type==ASTER_POINTER_DOWN && !previous_buttons){
        status=view_pan_prepare(v,&p->pan,target,e);
        if(status!=ASTER_OK){remove_pointer(v,p);goto done;}
    }
    if(target && (e->type==ASTER_POINTER_MOVE || e->type==ASTER_POINTER_UP) && p->pan.armed && (previous_buttons&1)){
        AsterNode *container=view_pan_choose(v,&p->pan,p->down,e);
        if(container){
            /* Two contacts may drag distinct panels. A panel tracks one contact. */
            status=begin_pan(v,p,target,view_input_pan_owner(v,container)?NULL:container,e);
            if(e->type==ASTER_POINTER_UP){view_pan_finish(v,&p->pan,true);remove_pointer(v,p);}
            goto done;
        }
    }
    p->reported_x=e->x;p->reported_y=e->y;p->reported_pressure=e->pressure;
    if(p->type==ASTER_POINTER_MOUSE){
        v->hover_mouse=e->type==ASTER_POINTER_CANCEL?NULL:p;
        v->hover_pending=false;v->hover_due=0;
    }
    status=boundary(v,p,target,e);if(status!=ASTER_OK)goto done;
    if(e->type==ASTER_POINTER_DOWN){
        v->keyboard_focus=false;view_select_dismiss(v,target);p->select_blocked=false;
        if(!previous_buttons){
            uint64_t ts=e->timestamp_ns?e->timestamp_ns:aster_now_ns(v->owner);
            const uint64_t dbl_ns=UINT64_C(500000000);
            if(p->click_count>0 && p->last_down_button==e->button && ts>=p->last_down_ns &&
               (ts-p->last_down_ns)<=dbl_ns && fabsf(e->x-p->last_down_x)<=4.0f && fabsf(e->y-p->last_down_y)<=4.0f){
                if(p->click_count<INT32_MAX)++p->click_count;
            }else p->click_count=1;
            p->last_down_ns=ts;p->last_down_x=e->x;p->last_down_y=e->y;p->last_down_button=e->button;
        }
        if(e->button==0){view_state_assign(v,&p->down,target,ASTER_STATE_ACTIVE);}
        else if(e->button>0){view_node_assign(&p->aux_down,target);p->aux_button=e->button;}
        if(p->type==ASTER_POINTER_TOUCH&&!previous_buttons)view_node_assign(&p->pending,target);
        bool cancelled=false;
        if(target)status=emit(v,p,target,NULL,e,previous_buttons?"pointermove":"pointerdown",DOM_UI_POINTER,true,true,&cancelled);
        if(!previous_buttons)p->suppress_mouse=cancelled;
        if(status==ASTER_OK&&target&&p->primary&&!p->suppress_mouse&&!disabled_target(target)){
            cancelled=false;status=emit(v,p,target,NULL,e,"mousedown",DOM_UI_MOUSE,true,true,&cancelled);
            if(status==ASTER_OK&&!cancelled&&e->button==0){
                status=aster_view_update(v);
                AsterNode *focus=target;
                while(focus){
                    if(focus->shadow && focus->shadow->delegates_focus && !dom_shadow_host(focus)){
                        AsterNode *delegated=view_focus_delegate(v,focus);
                        if(delegated){focus=delegated;break;}
                    }
                    if(view_focusable(v,focus))break;
                    focus=dom_flat_parent(focus);
                }
                if(status==ASTER_OK)status=view_focus(v,focus,true,-1);
                if(status==ASTER_OK&&focus==target&&v->focus==target&&dom_edit_text_field(target)){
                    int spin=p->type==ASTER_POINTER_MOUSE && !previous_buttons?view_spin_hit(v,target,e->x,e->y):0;
                    if(spin){
                        status=view_spin_start(v,target,spin);
                        if(status==ASTER_OK && v->spin_node==target && !p->pending)view_node_assign(&p->pending,target);
                    }else{
                        p->selection_anchor=target->edit?target->edit->start:0;p->selecting=true;
                        status=view_editor_point(v,target,e,(e->modifiers&ASTER_MOD_SHIFT)!=0,&p->selection_anchor);
                    }
                }else if(status==ASTER_OK && p->type==ASTER_POINTER_MOUSE && !p->capture &&
                         (!v->owner->config.disable_page_text_selection || dom_content_editable(target))){
                    status=view_selection_pointer(v,target,e,(e->modifiers&ASTER_MOD_SHIFT)!=0,&p->document_selecting);
                    if(status==ASTER_OK && focus && view_contenteditable_usable(v,focus) &&
                       (!v->document->selection || !view_ancestor(focus,v->document->selection->start.node))){
                        DomPoint end_pt={focus,dom_point_length(focus)};
                        status=dom_selection_points(v->document,end_pt,end_pt);
                    }
                }
            }
        }
        p->select_blocked=cancelled||p->suppress_mouse;
        if(status==ASTER_OK&&!cancelled&&!p->suppress_mouse&&e->button==0&&view_range_usable(v,target)){
            bool in_use=false;for(ViewPointer *q=v->pointers;q;q=q->next)if(q!=p&&q->range==target)in_use=true;
            if(!in_use){view_node_assign(&p->range,target);status=view_range_point(v,target,e,true);
                if(status==ASTER_OK&&p->range&&!p->pending)view_node_assign(&p->pending,target);}
        }
        if(status==ASTER_OK&&!cancelled&&p->primary&&e->button==0&&(view_media_audio(target)||view_media_video_controls(target))){
            if(view_media_control_drag_start(v,target,e)){
                view_node_assign(&p->media_drag,target);
                if(!p->pending)view_node_assign(&p->pending,target);
            }
        }
    }else if(e->type==ASTER_POINTER_MOVE){
        if(p->type==ASTER_POINTER_MOUSE && v->spin_node)view_spin_move(v,e->x,e->y);
        view_select_hover(v,e);
        if(target)status=emit(v,p,target,NULL,e,"pointermove",DOM_UI_POINTER,true,true,NULL);
        if(status==ASTER_OK&&target&&p->primary&&!p->suppress_mouse)status=emit(v,p,target,NULL,e,"mousemove",DOM_UI_MOUSE,true,true,NULL);
        if(status==ASTER_OK&&p->selecting&&p->down&&(p->buttons&1))status=view_editor_point(v,p->down,e,true,&p->selection_anchor);
        if(status==ASTER_OK && p->document_selecting && (p->buttons&1))status=view_selection_pointer(v,target,e,true,&p->document_selecting);
        if(status==ASTER_OK&&p->range&&(p->buttons&1))status=view_range_point(v,p->range,e,false);
        if(status==ASTER_OK&&p->media_drag&&(p->buttons&1))status=view_media_control_drag_move(v,p->media_drag,e);
    }else{
        if(e->type==ASTER_POINTER_UP && e->button==0 && p->document_selecting)status=view_selection_pointer(v,target,e,true,&p->document_selecting);
        p->document_selecting=false;p->selecting=false;
        bool cancel=e->type==ASTER_POINTER_CANCEL;AsterNode *down=p->down,*aux_down=p->aux_down,*captured=p->capture;
        if(down)(void)aster_node_retain(down);if(aux_down)(void)aster_node_retain(aux_down);if(captured)(void)aster_node_retain(captured);
        if(status==ASTER_OK && target)status=emit(v,p,target,NULL,e,cancel?"pointercancel":p->buttons?"pointermove":"pointerup",DOM_UI_POINTER,true,!cancel,NULL);
        if(status==ASTER_OK&&!cancel&&target&&p->primary&&!p->suppress_mouse&&!disabled_target(target))status=emit(v,p,target,NULL,e,"mouseup",DOM_UI_MOUSE,true,true,NULL);
        if((cancel || e->button==0) && p->type==ASTER_POINTER_MOUSE && v->spin_node){
            AsterNode *spin=v->spin_node;(void)aster_node_retain(spin);
            view_spin_stop(v);
            if(status==ASTER_OK && !cancel)status=view_editor_commit(v,spin);
            else dom_edit_commit(spin);
            aster_node_release(spin);
        }
        if((cancel||!p->buttons)&&p->range){
            AsterNode *range=p->range;(void)aster_node_retain(range);view_node_assign(&p->range,NULL);
            if(status==ASTER_OK&&!cancel)status=view_editor_commit(v,range);else dom_edit_commit(range);
            aster_node_release(range);
        }
        bool had_media_drag=false;
        if((cancel||!p->buttons)&&p->media_drag){
            had_media_drag=true;
            view_media_control_drag_end(v,p->media_drag);
            view_node_assign(&p->media_drag,NULL);
        }
        if(cancel||!p->buttons){view_node_assign(&p->pending,NULL);if(status==ASTER_OK)status=capture_pending(v,p,e);}
        if(e->button==0||cancel){
            /* The primary-button edge above already invalidated :active.
             * Clearing the click target cannot change it again with the button up. */
            if(p->buttons&1)view_state_assign(v,&p->down,NULL,ASTER_STATE_ACTIVE);
            else view_node_assign(&p->down,NULL);
        }
        if(cancel || (e->button>0 && e->button==p->aux_button)){
            view_node_assign(&p->aux_down,NULL);
            p->aux_button=-1;
        }
        AsterNode *click=captured?captured:common(down,target);
        if(status==ASTER_OK&&!cancel&&e->button==0&&down&&click&&click->document==v->document&&view_ancestor(v->document->root,click)&&!disabled_target(click))
        {
            (void)aster_node_retain(click);
            bool was_open=view_select_popup_target(v)==click;
            bool cancelled=false;status=emit(v,p,click,NULL,e,"click",DOM_UI_POINTER,true,true,&cancelled);
            if(status==ASTER_OK&&!cancelled&&p->primary&&view_value_field(click)&&dom_input_type(click)!=DOM_INPUT_COLOR)
                status=view_field_open(v,click,e);
            if(status==ASTER_OK&&!cancelled&&!p->select_blocked&&(was_open||view_select_popup_target(v)!=click)&&(p->primary||view_select_list(click)))status=view_select_click(v,click,e);
            if(status==ASTER_OK&&!cancelled&&!had_media_drag&&p->primary&&(view_media_audio(click)||view_media_video_controls(click)))status=view_media_control_click(v,click,e);
            if(status==ASTER_OK&&!cancelled){
                AsterNode *invoker=NULL,*ptarget=NULL;
                for(AsterNode *c=click;c;c=dom_flat_parent(c)){
                    if(dom_is(c,"button") || (dom_is(c,"input") && dom_input_type(c)>=DOM_INPUT_SUBMIT && dom_input_type(c)<=DOM_INPUT_BUTTON)){
                        ptarget=dom_popover_target_get(c,true);
                        if(ptarget){invoker=c;break;}
                    }
                }
                if(invoker){
                    if(dom_popover_state(ptarget)!=DOM_POPOVER_NONE){
                        AsterStringView act=aster_node_attribute(invoker,"popovertargetaction",NULL);
                        int force=-1;
                        if(act.length==4 && !memcmp(act.data,"show",4))force=1;
                        else if(act.length==4 && !memcmp(act.data,"hide",4))force=0;
                        status=dom_popover_toggle_source(ptarget,force,invoker,NULL);
                    }
                }else if(v->document->popovers){
                    status=dom_popover_light_dismiss(v->document,click);
                }
            }
            if(status==ASTER_OK&&p->primary&&p->click_count>=2&&(p->click_count%2)==0&&
               click->document==v->document&&view_ancestor(v->document->root,click)&&!disabled_target(click)){
                status=emit(v,p,click,NULL,e,"dblclick",DOM_UI_MOUSE,true,true,NULL);
            }
            aster_node_release(click);
        }
        if(status==ASTER_OK&&!cancel&&e->button>0&&aux_down){
            AsterNode *aux_click=captured?captured:common(aux_down,target);
            if(aux_click&&aux_click->document==v->document&&view_ancestor(v->document->root,aux_click)&&!disabled_target(aux_click)){
                (void)aster_node_retain(aux_click);
                status=emit(v,p,aux_click,NULL,e,"auxclick",DOM_UI_POINTER,true,true,NULL);
                if(status==ASTER_OK&&e->button==2&&aux_click->document==v->document&&view_ancestor(v->document->root,aux_click)&&!disabled_target(aux_click))
                    status=emit(v,p,aux_click,NULL,e,"contextmenu",DOM_UI_POINTER,true,true,NULL);
                aster_node_release(aux_click);
            }
        }
        AsterNode *outside=p->outside_dialog;
        if(status==ASTER_OK && !cancel && e->button==0 && outside && outside==outside_dialog(v,target,e))
            status=dom_dialog_close(outside,NULL,true);
        view_node_assign(&p->outside_dialog,NULL);
        bool had_capture=captured!=NULL;
        aster_node_release(down);aster_node_release(aux_down);aster_node_release(captured);
        if(cancel||!p->buttons)p->suppress_mouse=false;
        if(p->type==ASTER_POINTER_MOUSE&&!p->buttons&&status==ASTER_OK){
            if(had_capture){
                AsterNode *real=NULL;status=aster_view_hit_test(v,e->x,e->y,&real);
                if(status==ASTER_OK){
                    bool changed=p->hover!=real;
                    status=boundary(v,p,real,e);
                    if(status==ASTER_OK && !changed && !v->dirty && v->revision==v->document->revision)
                        v->hover_pending=false;
                }
            }else if(v->dirty || v->revision!=v->document->revision || css_document_style_needs_update(v->styles)){
                v->hover_pending=true;v->hover_due=0;
            }
        }
        if(p->type==ASTER_POINTER_TOUCH){
            if(status==ASTER_OK)status=boundary(v,p,NULL,e);
            remove_pointer(v,p);
        }
    }
done:aster_node_release(target);return status;
}
static AsterStatus cancel_contacts(AsterView *v,const AsterInput *focus)
{
    AsterStatus result=ASTER_OK;
    for(ViewPointer *p=v->pointers,*next;p;p=next){
        next=p->next;
        if(p->type!=ASTER_POINTER_TOUCH && !p->scrollbar && !(p->type==ASTER_POINTER_MOUSE && v->spin_node))continue;
        AsterInput cancel={.type=ASTER_POINTER_CANCEL,.pointer_type=p->type,.pointer_id=p->id,
            .timestamp_ns=focus->timestamp_ns,.x=p->reported_x,.y=p->reported_y,.button=-1};
        AsterStatus status=pointer(v,&cancel);
        if(result==ASTER_OK)result=status;
    }
    return result;
}
static AsterNode *key_target(AsterView *v)
{
    AsterNode *target=view_active(v);if(target)return target;
    AsterNode *root=v->document->root->first;while(root&&root->type!=ASTER_NODE_ELEMENT)root=root->next;
    if(root&&dom_is(root,"html"))for(AsterNode *n=root->first;n;n=n->next)if(dom_name_in(n,"body frameset"))return n;
    return root;
}
static bool button_target(AsterNode *n)
{ return n&&(dom_is(n,"button")||dom_summary_owner(n)||view_choice(n)||view_input_button(n))&&!view_disabled(n); }
static AsterStatus radio_key(AsterView *v,AsterNode *node,const AsterInput *e)
{
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    bool backwards=!strcmp(e->key,"ArrowLeft")||!strcmp(e->key,"ArrowUp");
    uint32_t current=UINT32_MAX,chosen=UINT32_MAX,edge=UINT32_MAX;
    for(uint32_t i=1;i<v->count;++i)if(v->nodes[i].node==node&&view_node_real(&v->nodes[i])){current=i;break;}
    for(uint32_t i=1;i<v->count;++i){ViewNode *n=&v->nodes[i];if(!view_node_real(n)||!dom_radio_group(node,n->node)||!view_focusable(v,n->node))continue;
        if(edge==UINT32_MAX||backwards)edge=i;
        if((backwards?i<current:i>current)&&(chosen==UINT32_MAX||backwards))chosen=i;
    }
    if(chosen==UINT32_MAX)chosen=edge;if(chosen==UINT32_MAX)return ASTER_OK;
    AsterNode *target=v->nodes[chosen].node;(void)aster_node_retain(target);
    status=view_focus(v,target,false,-1);
    if(status==ASTER_OK&&view_active(v)==target&&dom_radio_group(node,target)&&!view_disabled(target))status=emit(v,NULL,target,NULL,e,"click",DOM_UI_POINTER,true,true,NULL);
    aster_node_release(target);return status;
}
void aster_view_set_key_default(AsterView *v,AsterViewKeyDefault action,void *context)
{
    if(v){v->key_default=action;v->key_default_context=context;}
}
static DomEditCommand clipboard_key(AsterView *v,const AsterInput *e)
{
    if(e->type!=ASTER_KEY_DOWN || view_composition_active(v) || !e->key[0] || e->key[1])return DOM_COMMAND_UNKNOWN;
    const char *platform=v->owner->config.platform.platform_name;
    unsigned primary=platform && !strncmp(platform,"Mac",3)?ASTER_MOD_META:ASTER_MOD_CONTROL;
    if((e->modifiers&(ASTER_MOD_ALT|ASTER_MOD_SHIFT|ASTER_MOD_CONTROL|ASTER_MOD_META))!=primary)return DOM_COMMAND_UNKNOWN;
    unsigned char key=html_lower((unsigned char)e->key[0]);
    return key=='c'?DOM_COMMAND_COPY:key=='x'?DOM_COMMAND_CUT:key=='v'?DOM_COMMAND_PASTE:DOM_COMMAND_UNKNOWN;
}
static bool spatial_arrow(const AsterInput *e,AsterFocusDirection *out)
{
    if(e->modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_ALT|ASTER_MOD_META))return false;
    if(!strcmp(e->key,"ArrowUp")){*out=ASTER_FOCUS_DIR_UP;return true;}
    if(!strcmp(e->key,"ArrowDown")){*out=ASTER_FOCUS_DIR_DOWN;return true;}
    if(!strcmp(e->key,"ArrowLeft")){*out=ASTER_FOCUS_DIR_LEFT;return true;}
    if(!strcmp(e->key,"ArrowRight")){*out=ASTER_FOCUS_DIR_RIGHT;return true;}
    return false;
}
static AsterStatus keyboard(AsterView *v,const AsterInput *e)
{
    AsterNode *popup=view_select_popup_target(v);
    AsterNode *node=popup?popup:key_target(v);if(node)(void)aster_node_retain(node);bool cancelled=false;
    if(e->type==ASTER_KEY_DOWN && !(e->modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_ALT|ASTER_MOD_META)) &&
       strcmp(e->key,"Control") && strcmp(e->key,"Alt") && strcmp(e->key,"Meta")){
        v->keyboard_focus=true;
        if(v->focus && !v->focus_visible){v->focus_visible=true;view_state_changed(v,v->focus,ASTER_STATE_FOCUS_VISIBLE);}
    }
    DomEditCommand shortcut=clipboard_key(v,e);
    v->document->clipboard_shortcut=shortcut;
    AsterStatus status=emit(v,NULL,node,NULL,e,e->type==ASTER_KEY_DOWN?"keydown":"keyup",DOM_UI_KEYBOARD,true,true,&cancelled);
    v->document->clipboard_shortcut=DOM_COMMAND_UNKNOWN;
    if(status==ASTER_OK && !v->owner->closed && !cancelled && e->type==ASTER_KEY_DOWN &&
       (!strcmp(e->key,"Escape") || !strcmp(e->key,"GoBack")) && !view_composition_active(v)){
        if(popup){view_select_dismiss(v,NULL);cancelled=true;}
        else status=dom_dialog_escape(v->document,&cancelled);
        if(status==ASTER_OK && !cancelled && !strcmp(e->key,"GoBack") && v->document->popovers){
            status=dom_popover_light_dismiss(v->document,NULL);
            cancelled=true;
        }
    }
    if(status==ASTER_OK && !v->owner->closed && !cancelled && e->type==ASTER_KEY_DOWN && v->key_default && !view_composition_active(v))
        status=v->key_default(v->key_default_context,e,&cancelled);
    if(status==ASTER_OK && !cancelled && !v->owner->closed && shortcut!=DOM_COMMAND_UNKNOWN){
        status=dom_edit_command_run(v->document,shortcut,true,&cancelled);
        if(status==ASTER_OK && shortcut==DOM_COMMAND_PASTE && v->focus && view_editor_usable(v,v->focus,false))
            status=view_editor_reveal(v,v->focus);
    }
    v->text_cancelled=e->type==ASTER_KEY_DOWN&&cancelled;
    if(status==ASTER_OK&&!cancelled&&e->type==ASTER_KEY_DOWN){
        AsterFocusDirection sdir=ASTER_FOCUS_DIR_UP;
        bool is_arrow=spatial_arrow(e,&sdir);
        bool is_select=!strcmp(e->key,"Select");
        if(!strcmp(e->key,"Tab")){view_select_dismiss(v,NULL);status=view_focus_move(v,(e->modifiers&ASTER_MOD_SHIFT)!=0);}
        else if(!strcmp(e->key,"NavigateNext") || !strcmp(e->key,"NavigatePrevious")){
            view_select_dismiss(v,NULL);
            status=view_focus_spatial(v,!strcmp(e->key,"NavigatePrevious")?ASTER_FOCUS_DIR_PREV:ASTER_FOCUS_DIR_NEXT,NULL);
        }
        else if((button_target(node)||dom_activation_kind(node)==7)&&((!view_choice(node)&&!strcmp(e->key,"Enter")) || is_select))
            status=emit(v,NULL,node,NULL,e,"click",DOM_UI_POINTER,true,true,NULL);
        else if(button_target(node)&&!strcmp(e->key," ")&&!e->repeat){view_state_assign(v,&v->space_target,node,ASTER_STATE_ACTIVE);}
        else if(view_choice(node)&&dom_input_type(node)==DOM_INPUT_RADIO&&is_arrow)status=radio_key(v,node,e);
        else if(node&&dom_is(node,"select")&&(popup||view_select_popup_target(v)!=node)){
            if(is_select && !popup)status=view_select_open(v,node);
            else status=view_select_key(v,node,e);
        }
        else if(view_range(node))status=view_range_key(v,node,e);
        else if(view_value_field(node) && (!strcmp(e->key,"Enter") || !strcmp(e->key," ") || is_select ||
                ((e->modifiers&ASTER_MOD_ALT) && !strcmp(e->key,"ArrowDown"))))
            status=view_field_open(v,node,e);
        else if(view_editor_usable(v,node,false) || view_contenteditable_usable(v,node)){
            bool is_ce=view_contenteditable_usable(v,node);
            bool vertical_escape=!is_ce && v->navigation_mode==ASTER_NAV_SPATIAL && is_arrow &&
                (sdir==ASTER_FOCUS_DIR_UP || sdir==ASTER_FOCUS_DIR_DOWN) &&
                !dom_is(node,"textarea") && dom_input_type(node)!=DOM_INPUT_NUMBER &&
                !view_composition_active(v);
            if(vertical_escape){
                status=view_focus_spatial(v,sdir,NULL);
            }else{
                bool enter=!is_ce && !strcmp(e->key,"Enter") && dom_is(node,"input") && !view_composition_active(v);
                status=view_editor_key(v,node,e);
                if(status==ASTER_OK && enter && view_editor_usable(v,node,false)){
                    AsterNode *button=dom_form_default_button(node->form_owner);
                    if(button && !dom_control_disabled(button))
                        status=emit(v,NULL,button,NULL,e,"click",DOM_UI_POINTER,true,true,NULL);
                    else if(!button && node->form_owner) status=dom_form_implicit(node->form_owner);
                }
            }
        }
        else if(v->navigation_mode==ASTER_NAV_SPATIAL && is_arrow && !view_composition_active(v)){
            bool moved=false;
            status=view_focus_spatial(v,sdir,&moved);
            if(status==ASTER_OK && !moved && key_target(v)==node)status=view_scroll_key(v,node,e);
        }
        else if(!view_composition_active(v) && key_target(v)==node && !(button_target(node)&&!strcmp(e->key," ")))
            status=view_scroll_key(v,node,e);
    }
    if(e->type==ASTER_KEY_UP&&!strcmp(e->key," ")){
        AsterNode *pressed=v->space_target;bool activate=pressed&&pressed==node&&button_target(node);
        view_state_assign(v,&v->space_target,NULL,ASTER_STATE_ACTIVE);
        if(status==ASTER_OK&&!cancelled&&activate)status=emit(v,NULL,node,NULL,e,"click",DOM_UI_POINTER,true,true,NULL);
    }
    aster_node_release(node);return status;
}
static AsterStatus wheel(AsterView *v,const AsterInput *e)
{
    AsterNode *target=view_select_hit(v,e->x,e->y);AsterStatus status=target?ASTER_OK:aster_view_hit_test(v,e->x,e->y,&target);if(status!=ASTER_OK)return status;
    if(!target)return ASTER_OK;
#if ENABLE_IFRAME
    if(dom_is(target,"iframe"))return view_iframe_forward_wheel(v,target,e);
#endif
    (void)aster_node_retain(target);bool cancelled=false;status=emit(v,NULL,target,NULL,e,"wheel",DOM_UI_WHEEL,true,true,&cancelled);
    if(status==ASTER_OK&&!cancelled&&target->document==v->document&&view_ancestor(v->document->root,target)){
        bool handled=false;status=view_select_wheel(v,target,e,&handled);if(status!=ASTER_OK||handled){aster_node_release(target);return status;}
        status=aster_view_update(v);
        double dx=e->delta_x,dy=e->delta_y;
        uint32_t index=status==ASTER_OK ? view_scroll_hit_box(v,target) : UINT32_MAX;
        for(uint32_t i=index;status==ASTER_OK&&i!=UINT32_MAX&&(dx||dy);i=view_scroll_chain_parent(v,i)){
            bool x=dx && view_user_scrollable(v,i,0),y=dy && view_user_scrollable(v,i,1);
            bool stop_x=dx && view_scroll_chain_stops(v,i,0),stop_y=dy && view_scroll_chain_stops(v,i,1);
            if(!x && stop_x)dx=0;
            if(!y && stop_y)dy=0;
            if(!x&&!y)continue;
            AsterNode *n=i?v->nodes[i].node:NULL;AsterScrollMetrics before,after;status=aster_view_scroll_metrics(v,n,&before);
            /* If a scroll-snap spring is already gliding to a card, ignore tiny stray
             * momentum tail ticks (< 3px) so the spring isn't cancelled mid-flight. */
            bool ignore_tail = false;
            if(status==ASTER_OK && v->nodes[i].scroll && v->nodes[i].scroll->physics &&
               v->nodes[i].scroll->physics->mode==VIEW_SCROLL_PHYS_SPRING &&
               v->nodes[i].scroll->physics->has_snap_target &&
               fabs(x?dx:0.0) + fabs(y?dy:0.0) < 3.0) {
                ignore_tail = true;
            }
            if(status==ASTER_OK && !ignore_tail)status=aster_view_scroll_to(v,n,before.x+(x?dx:0),before.y+(y?dy:0));
            if(status==ASTER_OK)status=aster_view_scroll_metrics(v,n,&after);
            if(status==ASTER_OK){
                if(!ignore_tail && after.x!=before.x)(void)view_scroll_wheel_snap_arm(v,i,0,after.x-before.x);
                if(!ignore_tail && after.y!=before.y)(void)view_scroll_wheel_snap_arm(v,i,1,after.y-before.y);
                /* Axis lock: when horizontal wheel dominates on a horizontal scroller,
                 * don't leak minor diagonal dy jitter up to the outer vertical page. */
                if(after.x!=before.x && fabs(dx)>fabs(dy)*1.2)dy=0;
                if(after.y!=before.y && fabs(dy)>fabs(dx)*1.2)dx=0;
                if(after.x!=before.x || stop_x || (x && ignore_tail))dx=0;
                if(after.y!=before.y || stop_y || (y && ignore_tail))dy=0;
            }
        }
    }
    aster_node_release(target);return status;
}
AsterStatus view_input(void *opaque,const AsterInput *e)
{
    AsterView *v=opaque;if(v->dispatching||v->busy)return ASTER_BUSY;
    if(e->type==ASTER_VIEWPORT_HIDDEN || e->type==ASTER_VIEWPORT_SHOWN){
        if(e->type==ASTER_VIEWPORT_HIDDEN && v->spin_node){
            AsterStatus status=cancel_contacts(v,e);
            if(status!=ASTER_OK)return status;
        }
        return aster_document_set_visibility(v->document,e->type==ASTER_VIEWPORT_SHOWN);
    }
    v->input_modifiers=e->modifiers;
    bool used=false;AsterStatus status=view_ui_input(v,e,&used);
    if(status!=ASTER_OK || used)return status;
    status=aster_view_update(v);if(status!=ASTER_OK)return status;
    v->dispatching=true;++v->owner->callback_depth;
    if((e->type==ASTER_POINTER_DOWN && e->pointer_type==ASTER_POINTER_MOUSE) ||
       (e->type==ASTER_POINTER_UP && e->pointer_type!=ASTER_POINTER_MOUSE) ||
       (e->type==ASTER_KEY_DOWN && !e->repeat && strcmp(e->key,"Escape") &&
        !(e->modifiers&(ASTER_MOD_ALT|ASTER_MOD_META|ASTER_MOD_CONTROL))))
        dom_notify_activation(v->document);
    if(e->type<=ASTER_POINTER_CANCEL || e->type==ASTER_POINTER_ENTER_VIEW || e->type==ASTER_POINTER_LEAVE_VIEW)status=pointer(v,e);
    else if(e->type==ASTER_WHEEL)status=wheel(v,e);
    else if(e->type==ASTER_KEY_DOWN||e->type==ASTER_KEY_UP){
#if ENABLE_IFRAME
        bool iframe_handled=false;
        status=view_iframe_forward_key_or_text(v,e,&iframe_handled);
        if(!iframe_handled)
#endif
        status=keyboard(v,e);
    }else if(e->type==ASTER_TEXT_INPUT){
#if ENABLE_IFRAME
        bool iframe_handled=false;
        status=view_iframe_forward_key_or_text(v,e,&iframe_handled);
        if(!iframe_handled)
#endif
        {AsterNode *n=view_select_popup_target(v);if(!n)n=key_target(v);if(n)(void)aster_node_retain(n);if(!v->text_cancelled){
            if(view_value_field(n))status=view_field_open(v,n,e);
            else status=dom_is(n,"select")?view_select_text(v,n,e):view_editor_text(v,n,e);
        }v->text_cancelled=false;aster_node_release(n);}
    }
    else if(e->type==ASTER_VIEWPORT_RESIZE)status=aster_view_resize(v,e->width,e->height);
    else if(e->type==ASTER_FOCUS_IN||e->type==ASTER_FOCUS_OUT){
        v->text_cancelled=false;v->window_focused=e->type==ASTER_FOCUS_IN;view_interaction_changed(v);
        if(!v->window_focused){view_select_dismiss(v,NULL);view_node_assign(&v->space_target,NULL);status=cancel_contacts(v,e);if(status==ASTER_OK)status=view_composition_finish(v);}
        if(status!=ASTER_OK)goto done;
        const DomUIEvent event={.kind=DOM_UI_FOCUS};status=view_ui_event(v,NULL,v->window_focused?"focus":"blur",&event,NULL);
    }else if(e->type>=ASTER_COMPOSITION_START&&e->type<=ASTER_COMPOSITION_END){
#if ENABLE_IFRAME
        bool iframe_handled=false;
        status=view_iframe_forward_key_or_text(v,e,&iframe_handled);
        if(!iframe_handled)
#endif
        {AsterNode *target=key_target(v);if(target)(void)aster_node_retain(target);
        if(view_control_supported(target)||view_contenteditable_usable(v,target)||view_composition_active(v))status=view_composition_input(v,target,e);
        else {const char *names[]={"compositionstart","compositionupdate","compositionend"};status=emit(v,NULL,target,NULL,e,names[e->type-ASTER_COMPOSITION_START],DOM_UI_COMPOSITION,true,e->type==ASTER_COMPOSITION_START,NULL);}
        aster_node_release(target);}
    }
done:
    --v->owner->callback_depth;v->dispatching=false;
    if(!v->owner->closed)view_ime_notify(v);
    return v->owner->closed?ASTER_CLOSED:status;
}
