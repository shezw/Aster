/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "internal.h"
uint64_t aster_now_ns(const Aster *a)
{ return a ? a->config.platform.now_ns(a->config.platform.context) : 0; }
static uint64_t add_time(uint64_t a, uint64_t b)
{
    return UINT64_MAX - a < b ? UINT64_MAX : a + b;
}
static void insert_timer(Aster *a, AsterTimer *t)
{
    AsterTimer **p = &a->timers;
    while (*p && (*p)->due <= t->due) p = &(*p)->next;
    t->next = *p;
    *p = t;
}
AsterStatus aster_timer_start(Aster *a, uint64_t delay, uint64_t interval,
                              AsterTask task, void *context, uint64_t *id)
{
    if (!a || !task || !id) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    if (!a->next_timer_id) return ASTER_LIMIT;
    AsterTimer *t = aster_allocate(a, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    *t = (AsterTimer){ .id = a->next_timer_id++, .interval = interval,
                      .task = task, .context = context };
    t->due = add_time(a->config.platform.now_ns(a->config.platform.context), delay);
    *id = t->id;
    insert_timer(a, t);
    aster_wake(a);
    return ASTER_OK;
}
bool aster_timer_cancel(Aster *a, uint64_t id)
{
    if (!a || !id) return false;
    if (a->executing_timer && a->executing_timer->id == id) {
        a->executing_timer->cancelled = true;
        return true;
    }
    AsterTimer **p = &a->timers;
    while (*p && (*p)->id != id) p = &(*p)->next;
    if (!*p) return false;
    AsterTimer *t = *p;
    *p = t->next;
    aster_free(a, t);
    return true;
}
uint64_t aster_render_now_ns(const Aster *a)
{ return a && a->rendering ? a->render_time : aster_now_ns(a); }
static void advance_frame_clock(bool *has_last, uint64_t *last_ns, uint64_t now, uint64_t interval)
{
    if (interval == UINT64_MAX) return;
    if (*has_last && interval > 0) {
        uint64_t next = add_time(*last_ns, interval);
        uint64_t limit = add_time(next, interval);
        if (now >= next && now < limit) {
            *last_ns = next;
            return;
        }
    }
    *last_ns = now;
    *has_last = true;
}
uint64_t aster_view_frame_delay_ns(const Aster *a)
{
    uint64_t interval = aster_get_frame_interval_ns(a);
    if (interval == UINT64_MAX) return UINT64_MAX;
    if (!a->view_frame_has_last) return 0;
    uint64_t now = aster_now_ns(a);
    uint64_t due = add_time(a->view_frame_last_ns, interval);
    return due > now ? due - now : 0;
}
bool aster_view_frame_due(const Aster *a)
{
    if (!a) return false;
    if (a->rendering) return a->render_visual_due;
    uint64_t interval = aster_get_frame_interval_ns(a);
    if (interval == UINT64_MAX) return false;
    if (!a->view_frame_has_last) return true;
    return aster_now_ns(a) >= add_time(a->view_frame_last_ns, interval);
}
void aster_view_frame_mark(Aster *a, uint64_t now)
{
    if (!a) return;
    advance_frame_clock(&a->view_frame_has_last, &a->view_frame_last_ns, now, aster_get_frame_interval_ns(a));
}
uint64_t aster_js_frame_delay_ns(const Aster *a)
{
    uint64_t interval = aster_get_js_frame_interval_ns(a);
    if (interval == UINT64_MAX) return UINT64_MAX;
    if (!a->js_frame_has_last) return 0;
    uint64_t now = aster_now_ns(a);
    uint64_t due = add_time(a->js_frame_last_ns, interval);
    return due > now ? due - now : 0;
}
bool aster_js_frame_due(const Aster *a, uint64_t now)
{
    if (!a) return false;
    uint64_t interval = aster_get_js_frame_interval_ns(a);
    if (interval == UINT64_MAX) return false;
    if (!a->js_frame_has_last) return true;
    return now >= add_time(a->js_frame_last_ns, interval);
}
void aster_js_frame_mark(Aster *a, uint64_t now)
{
    if (!a) return;
    advance_frame_clock(&a->js_frame_has_last, &a->js_frame_last_ns, now, aster_get_js_frame_interval_ns(a));
}
void aster_js_frame_reset(Aster *a)
{
    if (!a) return;
    a->js_frame_has_last = false;
    a->js_frame_last_ns = 0;
}
static uint64_t render_delay(Aster *a)
{
    if(a->rendering)return 0;
    uint64_t delay=a->view_delay?a->view_delay(a->view):UINT64_MAX;
    if(a->script_frame_delay){uint64_t next=a->script_frame_delay(a->script);if(next<delay)delay=next;}
    return delay;
}
static AsterStatus render(Aster *a,size_t *remaining)
{
    if(!a->rendering){
        a->render_requested=false;
        a->render_time=aster_now_ns(a);
        a->render_phase=0;
        a->rendering=true;
        uint64_t interval=aster_get_frame_interval_ns(a);
        a->render_visual_due=interval!=UINT64_MAX &&
            (!a->view_frame_has_last || a->render_time>=add_time(a->view_frame_last_ns,interval));
        a->last_render_visual_due=a->render_visual_due;
    }
    while(a->render_phase<=ASTER_FRAME_RESIZE && !a->closed){
        bool complete=true;AsterStatus status=ASTER_OK;
        if((a->render_phase==ASTER_FRAME_EVENTS || a->render_phase==ASTER_FRAME_LAYOUT) && a->view_pump)
            status=a->view_pump(a->view,a->render_phase,remaining,&complete);
        else if(a->script_frame)status=a->script_frame(a->script,a->render_phase,remaining,&complete);
        if(status!=ASTER_OK && status!=ASTER_INVALID)return status;
        if(!complete)return ASTER_OK;
        ++a->render_phase;
    }
    a->rendering=false;return a->closed?ASTER_CLOSED:ASTER_OK;
}
AsterStatus aster_pump_for(Aster *a, size_t max_tasks, uint64_t task_batch_ns,
                           uint64_t *next_delay)
{
    if (!a || !max_tasks) return ASTER_INVALID;
    if (next_delay) *next_delay = UINT64_MAX;
    if (a->closed) { aster_close(a); return ASTER_CLOSED; }
    if (a->pumping || a->callback_depth) return ASTER_BUSY;
    a->pumping = true;
    ++a->pump_epoch;
    AsterStatus status=ASTER_OK;
    uint64_t pump_start=aster_now_ns(a);
    uint64_t deadline=task_batch_ns==UINT64_MAX?UINT64_MAX:add_time(pump_start,task_batch_ns);
    size_t performed=0,task_limit=max_tasks;bool resumed=a->rendering;
    if(resumed){
        size_t remaining=max_tasks;status=render(a,&remaining);performed=max_tasks-remaining;
        if((status!=ASTER_OK && status!=ASTER_INVALID) || a->rendering || a->closed)goto finish;
    }
    /* A continuously ready input/timer queue must not starve rendering events,
     * including when the caller grants only one callback per pump. */
    if(!resumed && a->view_turn && !render_delay(a))--task_limit;
    for (; performed < task_limit && !a->closed;) {
        if (a->media_pump) a->media_pump(a->media);
        if (a->emb_pump) a->emb_pump(a->emb);
        if (a->script_checkpoint) {
            status=a->script_checkpoint(a->script);
            if (status!=ASTER_OK && status!=ASTER_INVALID) break;
        }
        /* A task can request post-layout delivery during a microtask checkpoint.
         * Give the due rendering opportunity its turn before another task. */
        if(performed && !resumed && a->render_requested && !render_delay(a))break;
        uint64_t now = a->config.platform.now_ns(a->config.platform.context);
        /* Let the host poll between tasks. Always grant one turn for progress
         * and keep the rendering opportunity and microtask checkpoints intact. */
        if(performed && task_batch_ns!=UINT64_MAX && now>=deadline)break;
        AsterTimer *t = a->timers;
        bool timer_ready=t && t->due<=now;
        /* Fair selection between native completions, input and timers. A
         * producer requeuing itself cannot starve another ready task source. */
        unsigned selected=3;
        for (unsigned i=0;i<3;++i) {
            unsigned candidate=(a->task_cursor+i)%3;
            if ((candidate==0 && timer_ready) || (candidate==1 && a->input_head) ||
                (candidate==2 && a->deferred_head)) { selected=candidate; break; }
        }
        if (selected==3) break;
        a->task_cursor=(unsigned char)((selected+1)%3);
        ++performed;
        if (selected==1) {
            uint64_t start=a->update_probe?aster_now_ns(a):0;
            status=aster_input_dispatch_one(a);
            if(a->update_probe)a->update_probe->input_ns+=aster_now_ns(a)-start;
            if (status!=ASTER_OK && status!=ASTER_INVALID) break;
            continue;
        }
        if (selected==2) {
            aster_deferred_dispatch_one(a);
            if(a->task_error!=ASTER_OK){status=a->task_error;a->task_error=ASTER_OK;break;}
            continue;
        }
        a->timers = t->next;
        a->executing_timer = t;
        t->task(a, t->context);
        a->executing_timer = NULL;
        if (t->interval && !t->cancelled && !a->closed) {
            t->due = add_time(a->config.platform.now_ns(a->config.platform.context), t->interval);
            insert_timer(a, t);
        } else aster_free(a, t);
        if(a->task_error!=ASTER_OK){status=a->task_error;a->task_error=ASTER_OK;break;}
    }
    if (a->script_checkpoint && !a->closed && (status==ASTER_OK || status==ASTER_INVALID))
        status=a->script_checkpoint(a->script);
    if (!resumed && (a->view_pump || a->script_frame) && !a->closed && (status==ASTER_OK || status==ASTER_INVALID)) {
        size_t remaining=max_tasks-performed;
        a->view_turn=!remaining;
        status=render(a,&remaining);
        if (a->script_checkpoint && !a->closed && (status==ASTER_OK || status==ASTER_INVALID))
            status=a->script_checkpoint(a->script);
    }
    /* A resumed frame uses this pump's rendering opportunity. Newly queued
     * render work waits for the next pump; unused quota still services input. */
    if(resumed)a->view_turn=false;
finish:
    {
        uint64_t pump_end = aster_now_ns(a);
        a->last_pump_ns = pump_end >= pump_start ? pump_end - pump_start : 0;
    }
    a->pumping = false;
    if (a->closed) aster_close(a);
    if (next_delay && a->timers) {
        uint64_t now = a->config.platform.now_ns(a->config.platform.context);
        *next_delay = a->timers->due > now ? a->timers->due - now : 0;
    }
    if (next_delay && !a->closed) {
        uint64_t delay=render_delay(a); if (delay<*next_delay) *next_delay=delay;
    }
    if (next_delay && (a->input_head || a->deferred_head)) *next_delay=0;
    return a->closed ? ASTER_CLOSED : status==ASTER_INVALID ? ASTER_OK : status;
}

AsterStatus aster_pump(Aster *a, size_t max_tasks, uint64_t *next_delay)
{
    return aster_pump_for(a,max_tasks,UINT64_MAX,next_delay);
}
