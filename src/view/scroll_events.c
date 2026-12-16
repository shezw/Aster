/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "touch_pan.h"
#include "scroll_physics.h"
#include "ui.h"
static ViewScrollEvent *queued(ViewScrollEvent *head,AsterNode *node,bool end)
{ for (;head;head=head->next) if (head->node==node && head->end==end) return head; return NULL; }
static void release(AsterView *v,ViewScrollEvent *event)
{ if (event) { aster_node_release(event->node); aster_free(v->owner,event); } }
static AsterStatus reserve(AsterView *v,AsterNode *node,bool end,ViewScrollEvent **out)
{
    ViewScrollEvent *e=aster_allocate(v->owner,sizeof(*e)); if (!e) return ASTER_NOMEM;
    AsterStatus status=aster_node_retain(node);
    if (status!=ASTER_OK) { aster_free(v->owner,e); return status; }
    *e=(ViewScrollEvent){.node=node,.end=end}; *out=e; return ASTER_OK;
}
static void append(AsterView *v,ViewScrollEvent *event)
{
    if (v->scroll_tail) v->scroll_tail->next=event; else v->scroll_events=event;
    v->scroll_tail=event; event->next=NULL;
}
AsterStatus view_scroll_hold_end(AsterView *v,AsterNode *node,ViewScrollEvent **held)
{
    if (*held || !v->document->script_event) return ASTER_OK;
    return reserve(v,node,true,held);
}
void view_scroll_release_end(AsterView *v,ViewScrollEvent **held,bool notify)
{
    ViewScrollEvent *e=*held;
    if (!e) return;
    *held=NULL;
    if (notify && v->document->script_event && !queued(v->scroll_events,e->node,true)) append(v,e);
    else release(v,e);
}
void view_scroll_events_clear(void *opaque)
{
    AsterView *v=opaque;view_input_forget_scroll_events(v);css_document_style_cancel_events(v->styles);
    while (v->scroll_events) { ViewScrollEvent *e=v->scroll_events; v->scroll_events=e->next; release(v,e); }
    while (v->scroll_batch) { ViewScrollEvent *e=v->scroll_batch; v->scroll_batch=e->next; release(v,e); }
    v->scroll_tail=NULL;v->frame_phase=0;v->window_resize_checked=false;
}
static AsterStatus enqueue(AsterView *v,AsterNode *node,bool changed,bool complete,const ViewScroll *anchor)
{
    if(changed)view_hit_geometry_changed(v);
    if (!v->document->script_event || (!changed && !complete)) return ASTER_OK;
    ViewScrollEvent *scroll=NULL,*end=NULL; AsterStatus status=ASTER_OK;
    ViewPan *pan=complete?view_input_pan_owner(v,node):NULL;
    if (pan) {
        status=view_scroll_hold_end(v,node,&pan->end);
        if (status!=ASTER_OK) return status;
        complete=false;
    }
    ViewScrollEvent *old_scroll=changed?queued(v->scroll_events,node,false):NULL;
    ViewScrollEvent *old_end=complete?queued(v->scroll_events,node,true):NULL;
    if (changed && !old_scroll) status=reserve(v,node,false,&scroll);
    if (status==ASTER_OK && complete && !old_end) status=reserve(v,node,true,&end);
    if (status!=ASTER_OK) { release(v,scroll); release(v,end); return status; }
    if(anchor){
        if(scroll){scroll->anchor_only=true;scroll->anchor_start_y=anchor->y;}
        if(end){end->anchor_only=true;end->anchor_start_y=anchor->y;}
    }else{
        if(old_scroll)old_scroll->anchor_only=false;
        if(old_end)old_end->anchor_only=false;
    }
    if (pan) pan->moved=true;
    if (scroll) append(v,scroll);
    if (end) append(v,end);
    return ASTER_OK;
}
AsterStatus view_scroll_queue(AsterView *v,AsterNode *node,bool changed,bool complete)
{ return enqueue(v,node,changed,complete,NULL); }

AsterStatus view_scroll_anchor_queue(AsterView *v,ViewScroll *s)
{ return enqueue(v,s->node,true,true,s); }

/* Layout may move the anchor twice before scroll notifications are delivered.
 * Coalesce its net displacement without dropping explicit script or input events. */
static AsterStatus settle_anchor_events(AsterView *v)
{
    ViewScrollEvent *event=v->scroll_events;
    while(event && !event->anchor_only)event=event->next;
    if(!event)return ASTER_OK;
    AsterStatus status=aster_view_update(v);
    if(status!=ASTER_OK)return status;
    ViewScrollEvent **link=&v->scroll_events;
    v->scroll_tail=NULL;
    while(*link){
        event=*link;
        if(event->anchor_only){
            const ViewScroll *s=v->scrolls;
            while(s && s->node!=event->node)s=s->next;
            if((s?s->y:0)==event->anchor_start_y){
                *link=event->next;release(v,event);continue;
            }
        }
        v->scroll_tail=event;link=&event->next;
    }
    return ASTER_OK;
}
static AsterStatus deliver(AsterView *v,size_t *remaining)
{
    while (*remaining && v->scroll_batch && !v->owner->closed) {
        ViewScrollEvent *e=v->scroll_batch; v->scroll_batch=e->next;
        AsterStatus status=ASTER_OK;
        if (e->end && v->owner->script_checkpoint) {
            status=v->owner->script_checkpoint(v->owner->script);
            if ((status==ASTER_OK || status==ASTER_INVALID) && aster_turn_yielded(v->owner)) {
                e->next=v->scroll_batch; v->scroll_batch=e;
                return ASTER_OK;
            }
        }
        if ((status==ASTER_OK || status==ASTER_INVALID) && !v->owner->closed && v->document->script_event) {
            --*remaining;
            if (v->owner->turn_ctx) ++v->owner->turn_ctx->tasks_run;
            status=v->document->script_event(v->document->script,e->node,e->end ? "scrollend" : "scroll",e->node->type==ASTER_NODE_DOCUMENT);
        }
        if ((status==ASTER_OK || status==ASTER_INVALID) && !v->owner->closed && v->owner->script_checkpoint)
            status=v->owner->script_checkpoint(v->owner->script);
        release(v,e);
        if (status!=ASTER_OK && status!=ASTER_INVALID) return status;
        if (aster_turn_budget_exhausted(v->owner)) return ASTER_OK;
    }
    return ASTER_OK;
}
static bool viewport_resized(const AsterView *v)
{
    return v->width!=v->reported_width || v->height!=v->reported_height ||
           v->width!=v->reported_visual_width || v->height!=v->reported_visual_height;
}
/* A window resize listener can change the display again. Compare the visual
 * dimensions after that callback. Preserve the order across pump budgets. */
static AsterStatus deliver_resize(AsterView *v,size_t *remaining,bool *done)
{
    AsterDocument *d=v->document;
    *done=false;
    if(!v->window_resize_checked){
        if(v->width!=v->reported_width || v->height!=v->reported_height){
            if(d->script_event && !*remaining)return ASTER_OK;
            v->reported_width=v->width;v->reported_height=v->height;
            if(d->script_event){
                --*remaining;
                if(v->owner->turn_ctx)++v->owner->turn_ctx->tasks_run;
                AsterStatus status=d->script_event(d->script,NULL,"resize",false);
                if(status!=ASTER_OK && status!=ASTER_INVALID)return status;
                if(aster_turn_budget_exhausted(v->owner)){v->window_resize_checked=true;return ASTER_OK;}
            }
        }
        v->window_resize_checked=true;
    }
    if(v->width!=v->reported_visual_width || v->height!=v->reported_visual_height){
        if(d->script_visual_event && !*remaining)return ASTER_OK;
        v->reported_visual_width=v->width;v->reported_visual_height=v->height;
        if(d->script_visual_event && !v->owner->closed){
            --*remaining;
            if(v->owner->turn_ctx)++v->owner->turn_ctx->tasks_run;
            AsterStatus status=d->script_visual_event(d->script,"resize");
            if(status!=ASTER_OK && status!=ASTER_INVALID)return status;
        }
    }
    v->window_resize_checked=false;
    *done=true;return ASTER_OK;
}
AsterStatus view_scroll_pump(void *opaque,unsigned phase,size_t *remaining,bool *complete)
{
    AsterView *v=opaque;*complete=false;if(v->dispatching)return ASTER_BUSY;
    view_ui_tick(v);
    if(phase==ASTER_FRAME_LAYOUT){
        *complete=true;
        bool need_update=v->dirty || v->revision!=v->document->revision ||
            css_document_style_needs_update(v->styles) || v->pending_motion ||
            aster_view_frame_due(v->owner);
        AsterStatus status=need_update?aster_view_update(v):ASTER_OK;
        if(status==ASTER_OK && v->hover_pending && aster_render_now_ns(v->owner)>=v->hover_due){
            if(!*remaining){*complete=false;return ASTER_OK;}
            bool changed=false;
            v->dispatching=true;++v->owner->callback_depth;
            status=view_refresh_hover(v,&changed);
            --v->owner->callback_depth;v->dispatching=false;
            if(changed){
                --*remaining;
                if(status==ASTER_OK && !v->owner->closed)status=aster_view_update(v);
                /* A :hover rule may itself move the hit target. Re-evaluate
                 * at a later frame instead of oscillating inside this one. */
                if(v->hover_pending){
                    uint64_t interval=aster_get_frame_interval_ns(v->owner);
                    uint64_t now=aster_render_now_ns(v->owner);
                    v->hover_due=(interval==UINT64_MAX || UINT64_MAX-now<interval)?UINT64_MAX:now+interval;
                }
            }
        }
        v->frame_ready=status==ASTER_OK;
        return status;
    }
    v->frame_ready=false;
    bool visual_due=aster_view_frame_due(v->owner);
    AsterStatus status=ASTER_OK;v->dispatching=true;++v->owner->callback_depth;
    if(!v->frame_phase){
        bool resized;
        status=deliver_resize(v,remaining,&resized);
        if(status!=ASTER_OK || !resized || v->owner->closed)goto done;
        if(visual_due){
            for (ViewScroll *s=v->scrolls;s;s=s->next) if (s->motion || view_scroll_physics_active(s)) {
                status=aster_view_update(v);
                if (status==ASTER_OK)status=view_scroll_advance(v);
                if (status==ASTER_OK)status=view_scroll_physics_advance(v);
                break;
            }
        }
        if(status==ASTER_OK && !v->scroll_batch)status=settle_anchor_events(v);
        if(status==ASTER_OK){
            if(!v->scroll_batch){v->scroll_batch=v->scroll_events;v->scroll_events=v->scroll_tail=NULL;}
            v->frame_phase=1;
            if(aster_turn_budget_exhausted(v->owner))goto done;
        }
    }
    if(status==ASTER_OK && v->frame_phase==1){
        status=deliver(v,remaining);
        if(!v->scroll_batch)v->frame_phase=2;
        if(status==ASTER_OK && aster_turn_budget_exhausted(v->owner))goto done;
    }
    if(status==ASTER_OK && v->frame_phase==2){
        status=view_frame_styles(v);
        if(status==ASTER_OK)status=css_document_style_dispatch(v->styles,remaining);
        if(status==ASTER_OK && !css_document_style_batch_pending(v->styles)){
            bool has_motion=css_document_style_motion_active(v->styles) || view_ui_motion_active(v);
            if(!has_motion)for(ViewScroll *s=v->scrolls;s;s=s->next)if(s->motion || view_scroll_physics_active(s)){has_motion=true;break;}
            if(has_motion){
                if(visual_due)aster_view_frame_mark(v->owner,aster_render_now_ns(v->owner));
            }else{
                v->owner->view_frame_has_last=false;
            }
            v->frame_phase=0;*complete=true;
        }
    }
done:
    --v->owner->callback_depth;v->dispatching=false;
    return v->owner->closed?ASTER_CLOSED:status;
}
uint32_t view_frame_activity(const void *opaque)
{
    const AsterView *v=opaque;
    uint32_t flags=ASTER_ACTIVITY_NONE;
    if(!v)return flags;
    if(aster_document_visible(v->document))flags|=ASTER_ACTIVITY_VISIBLE;
    if(v->dirty || v->revision!=v->document->revision || v->damage_all || v->damage.width)
        flags|=ASTER_ACTIVITY_DIRTY;
    if(css_document_style_motion_active(v->styles))flags|=ASTER_ACTIVITY_CSS_MOTION;
    for(const ViewScroll *s=v->scrolls;s;s=s->next)if(s->motion || view_scroll_physics_active(s)){flags|=ASTER_ACTIVITY_SCROLL;break;}
    if(view_ui_motion_active(v))flags|=ASTER_ACTIVITY_UI_MOTION;
    return flags;
}
uint64_t view_scroll_delay(void *opaque)
{
    AsterView *v=opaque;
    uint64_t hover=UINT64_MAX;
    if(v->hover_pending && v->hover_due!=UINT64_MAX){
        uint64_t now=aster_now_ns(v->owner);
        if(now>=v->hover_due)return 0;
        hover=v->hover_due-now;
    }
    if(viewport_resized(v) || v->window_resize_checked || css_document_style_events_pending(v->styles))return 0;
    if (v->dirty || v->revision!=v->document->revision || v->scroll_events || v->scroll_batch) return 0;
    uint64_t frame_delay=aster_view_frame_delay_ns(v->owner);
    if(css_document_style_motion_active(v->styles) && hover>frame_delay)hover=frame_delay;
    uint64_t now_d=aster_now_ns(v->owner);
    for (ViewScroll *s=v->scrolls;s;s=s->next) {
        if (s->motion && hover>frame_delay) hover=frame_delay;
        uint64_t pd = view_scroll_physics_delay(v, s, now_d);
        if (pd < hover) hover = pd;
    }
    uint64_t ui=view_ui_delay(v);
    return ui<hover?ui:hover;
}
