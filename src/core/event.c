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
    t->next = NULL;
    if (!a->timers) {
        a->timers = a->timers_tail = t;
        return;
    }
    if (a->timers_tail && a->timers_tail->due <= t->due) {
        a->timers_tail->next = t;
        a->timers_tail = t;
        return;
    }
    AsterTimer **p = &a->timers;
    while (*p && (*p)->due <= t->due) p = &(*p)->next;
    t->next = *p;
    *p = t;
    if (!t->next) a->timers_tail = t;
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
    AsterTimer *prev = NULL, **p = &a->timers;
    while (*p && (*p)->id != id) { prev = *p; p = &(*p)->next; }
    if (!*p) return false;
    AsterTimer *t = *p;
    *p = t->next;
    if (a->timers_tail == t) a->timers_tail = prev;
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
void aster_turn_budget_init(AsterTurnBudget *budget)
{
    if (!budget) return;
    *budget = (AsterTurnBudget){
        .max_tasks = 64,
        .max_microtasks = 0,
        .time_budget_ns = 0,
        .prioritize_input = true
    };
}
const char *aster_turn_state_string(AsterTurnState state)
{
    static const char *const names[] = {
        "complete", "yielded", "limit exceeded", "closed", "busy", "error"
    };
    return (unsigned)state < sizeof(names) / sizeof(names[0]) ? names[state] : "unknown";
}
bool aster_turn_yielded(const Aster *a)
{
    return a && a->turn_ctx && a->turn_ctx->yielded;
}
bool aster_turn_budget_exhausted(const Aster *a)
{
    const AsterTurnContext *tc = a ? a->turn_ctx : NULL;
    if (!tc) return false;
    if (tc->yielded) return true;
    if (tc->max_microtasks > 0 && tc->microtasks_run >= tc->max_microtasks) return true;
    if (tc->turn_deadline_ns != UINT64_MAX &&
        a->config.platform.now_ns(a->config.platform.context) >= tc->turn_deadline_ns)
        return true;
    return false;
}
bool aster_turn_input_pending(const Aster *a)
{
    return a && a->input_head != NULL;
}
uint64_t aster_turn_remaining_ns(const Aster *a)
{
    const AsterTurnContext *tc = a ? a->turn_ctx : NULL;
    if (!tc || tc->turn_deadline_ns == UINT64_MAX) return UINT64_MAX;
    uint64_t now = a->config.platform.now_ns(a->config.platform.context);
    return tc->turn_deadline_ns > now ? tc->turn_deadline_ns - now : 0;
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
        if(a->render_phase<=ASTER_FRAME_RESIZE && aster_turn_budget_exhausted(a))return ASTER_OK;
    }
    a->rendering=false;return a->closed?ASTER_CLOSED:ASTER_OK;
}
static AsterStatus pump_core(Aster *a, size_t max_tasks, uint64_t task_batch_ns,
                             AsterTurnContext *turn_ctx, uint64_t *next_delay,
                             uint32_t *out_pending)
{
    if (!a || !max_tasks) return ASTER_INVALID;
    if (next_delay) *next_delay = UINT64_MAX;
    if (out_pending) *out_pending = ASTER_TURN_PENDING_NONE;
    if (a->closed) { aster_close(a); return ASTER_CLOSED; }
    if (a->pumping || a->callback_depth) return ASTER_BUSY;
    a->pumping = true;
    a->turn_ctx = turn_ctx;
    ++a->pump_epoch;
    AsterStatus status=ASTER_OK;
    uint64_t pump_start=aster_now_ns(a);
    if (turn_ctx) {
        turn_ctx->turn_start_ns = pump_start;
        turn_ctx->turn_deadline_ns = (turn_ctx->time_budget_ns == 0 || turn_ctx->time_budget_ns == UINT64_MAX)
            ? UINT64_MAX : add_time(pump_start, turn_ctx->time_budget_ns);
    }
    uint64_t deadline=task_batch_ns==UINT64_MAX?UINT64_MAX:add_time(pump_start,task_batch_ns);
    size_t performed=0,task_limit=max_tasks;bool resumed=a->rendering;
    if(resumed){
        if (a->script_checkpoint && a->script_checkpoint_pending && a->script_checkpoint_pending(a->script)) {
            status = a->script_checkpoint(a->script);
            if ((status != ASTER_OK && status != ASTER_INVALID) || a->closed ||
                (turn_ctx && turn_ctx->yielded))
                goto finish;
            if (turn_ctx && turn_ctx->microtasks_run > 0 && aster_turn_budget_exhausted(a))
                goto finish;
        }
        size_t remaining=max_tasks;status=render(a,&remaining);performed=max_tasks-remaining;
        if (turn_ctx) turn_ctx->tasks_run = performed;
        if((status!=ASTER_OK && status!=ASTER_INVALID) || a->rendering || a->closed ||
           (turn_ctx && turn_ctx->yielded))goto finish;
    }
    /* A continuously ready input/timer queue must not starve rendering events,
     * including when the caller grants only one callback per pump. Under a turn
     * budget, a deferred due render claims this turn ahead of ordinary tasks
     * once any incomplete microtask checkpoint has drained. */
    if (!resumed && a->view_turn) {
        if (!render_delay(a)) {
            if (turn_ctx) task_limit = 0;
            else --task_limit;
        } else if (turn_ctx) {
            a->view_turn = false;
        }
    }
    /* Never let a continuous stream of ready timers starve an idle callback
     * whose explicit options.timeout has already expired. */
    if (!resumed && task_limit > 0 && a->script_idle && a->script_idle_delay) {
        bool idle_timed_out = false;
        (void)a->script_idle_delay(a->script, &idle_timed_out);
        if (idle_timed_out) --task_limit;
    }
    for (; performed < task_limit && !a->closed;) {
        if (a->media_pump) a->media_pump(a->media);
#if ASTER_RTC_ENABLE
        if (a->rtc_pump) a->rtc_pump(a->rtc);
#endif
        if (a->emb_pump) a->emb_pump(a->emb);
        if (a->script_checkpoint) {
            status=a->script_checkpoint(a->script);
            if (status!=ASTER_OK && status!=ASTER_INVALID) break;
            if (turn_ctx && turn_ctx->yielded) break;
        }
        /* A task can request post-layout delivery during a microtask checkpoint.
         * Give the due rendering opportunity its turn before another task. */
        if(performed && !resumed && a->render_requested && !render_delay(a))break;
        uint64_t now = a->config.platform.now_ns(a->config.platform.context);
        /* Let the host poll between tasks. Always grant one turn for progress
         * and keep the rendering opportunity and microtask checkpoints intact. */
        if (turn_ctx) {
            if ((performed > 0 || turn_ctx->microtasks_run > 0) && aster_turn_budget_exhausted(a))
                break;
        } else if (performed && task_batch_ns!=UINT64_MAX && now>=deadline) {
            break;
        }
        AsterTimer *t = a->timers;
        bool timer_ready=t && t->due<=now;
        /* Bounded input priority under turn budgets: prioritize waiting user
         * input ahead of ready timers/deferred completions for up to 4
         * consecutive dispatches so heavy timer storms never starve clicks,
         * typing, or wheel scrolls, while anti-starvation guarantees forward
         * progress for timers/deferred under continuous input floods. */
        unsigned selected=3;
        if (turn_ctx && turn_ctx->prioritize_input && a->input_head &&
            (a->input_streak < 4u || (!timer_ready && !a->deferred_head))) {
            selected = 1;
            if (a->input_streak < 4u) ++a->input_streak;
        } else {
            if (!a->input_head) a->input_streak = 0;
            else if (turn_ctx && turn_ctx->prioritize_input && (timer_ready || a->deferred_head))
                a->input_streak = 0;
            for (unsigned i=0;i<3;++i) {
                unsigned candidate=(a->task_cursor+i)%3;
                if (turn_ctx && turn_ctx->prioritize_input && candidate == 1 && (timer_ready || a->deferred_head))
                    continue;
                if ((candidate==0 && timer_ready) || (candidate==1 && a->input_head) ||
                    (candidate==2 && a->deferred_head)) { selected=candidate; break; }
            }
            if (selected == 3 && a->input_head) selected = 1;
        }
        if (selected==3) {
            bool more_native = (a->media_pending && a->media_pending(a->media));
#if ASTER_RTC_ENABLE
            if (a->rtc_pending && a->rtc_pending(a->rtc)) more_native = true;
#endif
            if (more_native) {
                ++performed;
                if (turn_ctx) turn_ctx->tasks_run = performed;
                continue;
            }
            break;
        }
        a->task_cursor=(unsigned char)((selected+1)%3);
        ++performed;
        if (turn_ctx) turn_ctx->tasks_run = performed;
        if (selected==1) {
            uint64_t start=a->update_probe?aster_now_ns(a):0;
            status=aster_input_dispatch_one(a);
            if(a->update_probe)a->update_probe->input_ns+=aster_now_ns(a)-start;
            if (status!=ASTER_OK && status!=ASTER_INVALID) break;
            /* Fast input-to-paint handoff: after draining waiting input, if a
             * visual frame is already due, yield out of the ordinary task loop
             * so render() runs immediately ahead of background timers. */
            if (turn_ctx && turn_ctx->prioritize_input && !a->input_head &&
                !resumed && !a->closed && !render_delay(a) && aster_view_frame_due(a))
                break;
            continue;
        }
        if (selected==2) {
            aster_deferred_dispatch_one(a);
            if(a->task_error!=ASTER_OK){status=a->task_error;a->task_error=ASTER_OK;break;}
            continue;
        }
        a->timers = t->next;
        if (!a->timers) a->timers_tail = NULL;
        a->executing_timer = t;
        t->task(a, t->context);
        a->executing_timer = NULL;
        if (t->interval && !t->cancelled && !a->closed) {
            t->due = add_time(a->config.platform.now_ns(a->config.platform.context), t->interval);
            insert_timer(a, t);
        } else aster_free(a, t);
        if(a->task_error!=ASTER_OK){status=a->task_error;a->task_error=ASTER_OK;break;}
    }
    if (a->script_checkpoint && !a->closed && (status==ASTER_OK || status==ASTER_INVALID) &&
        !(turn_ctx && turn_ctx->yielded))
        status=a->script_checkpoint(a->script);
    if (!resumed && (a->view_pump || a->script_frame) && !a->closed &&
        (status==ASTER_OK || status==ASTER_INVALID)) {
        bool skip_render = (turn_ctx && turn_ctx->yielded) ||
                           (turn_ctx && (performed > 0 || turn_ctx->microtasks_run > 0) &&
                            aster_turn_budget_exhausted(a));
        if (skip_render) {
            if (!render_delay(a)) a->view_turn = true;
        } else {
            size_t remaining=max_tasks-performed;
            size_t before=remaining;
            a->view_turn=!remaining;
            status=render(a,&remaining);
            performed+=before-remaining;
            if (turn_ctx) turn_ctx->tasks_run = performed;
            if (a->script_checkpoint && !a->closed && (status==ASTER_OK || status==ASTER_INVALID) &&
                !(turn_ctx && turn_ctx->yielded))
                status=a->script_checkpoint(a->script);
        }
    }
    /* A resumed frame uses this pump's rendering opportunity. Newly queued
     * render work waits for the next pump; unused quota still services input. */
    if(resumed)a->view_turn=false;
    /* Cooperative idle callbacks (requestIdleCallback): run expired-timeout
     * callbacks even under load (never starve), and run regular idle callbacks
     * only when no input, ready timers, deferred tasks, microtasks, or due
     * render remain, bounded by next timer/frame/turn deadline and 50 ms cap. */
    if (a->script_idle && a->script_idle_delay && !a->closed &&
        (status==ASTER_OK || status==ASTER_INVALID) &&
        !(turn_ctx && turn_ctx->yielded) &&
        !(a->script_checkpoint_pending && a->script_checkpoint_pending(a->script)) &&
        performed < max_tasks) {
        bool idle_budget_hit = turn_ctx && (performed > 0 || turn_ctx->microtasks_run > 0) &&
                               aster_turn_budget_exhausted(a);
        if (!idle_budget_hit) {
            bool has_timed_out = false;
            uint64_t idelay = a->script_idle_delay(a->script, &has_timed_out);
            uint64_t now = aster_now_ns(a);
            bool timer_ready = a->timers && a->timers->due <= now;
            uint64_t rdelay = render_delay(a);
            bool truly_idle = !timer_ready && !a->input_head && !a->deferred_head &&
                              !a->rendering && rdelay > 0;
            if (has_timed_out || (idelay == 0 && truly_idle)) {
                uint64_t idle_budget = 0;
                if (truly_idle) {
                    idle_budget = UINT64_C(50000000);
                    if (a->timers) {
                        uint64_t tdelay = a->timers->due > now ? a->timers->due - now : 0;
                        if (tdelay < idle_budget) idle_budget = tdelay;
                    }
                    if (rdelay < idle_budget) idle_budget = rdelay;
                    if (turn_ctx && turn_ctx->turn_deadline_ns != UINT64_MAX) {
                        uint64_t trem = turn_ctx->turn_deadline_ns > now ? turn_ctx->turn_deadline_ns - now : 0;
                        if (trem < idle_budget) idle_budget = trem;
                    }
                }
                /* Avoid spinning empty micro-slices (< 1 ms) right before a due
                 * frame or timer unless an idle callback's timeout has expired. */
                if (has_timed_out || idle_budget >= UINT64_C(1000000)) {
                    size_t remaining = max_tasks - performed;
                    size_t before = remaining;
                    status = a->script_idle(a->script, &remaining, add_time(now, idle_budget), !truly_idle);
                    performed += before - remaining;
                    if (turn_ctx) turn_ctx->tasks_run = performed;
                    if (a->script_checkpoint && !a->closed && (status==ASTER_OK || status==ASTER_INVALID) &&
                        !(turn_ctx && turn_ctx->yielded))
                        status = a->script_checkpoint(a->script);
                }
            }
        }
    }
#if ENABLE_IFRAME
    if (a->iframe_pump && !a->closed && (status==ASTER_OK || status==ASTER_INVALID)) {
        AsterStatus ist = a->iframe_pump(a->iframe_doc, max_tasks);
        if (ist != ASTER_OK && ist != ASTER_INVALID && status == ASTER_OK) status = ist;
    }
#endif
finish:
    {
        uint64_t pump_end = aster_now_ns(a);
        uint64_t elapsed = pump_end >= pump_start ? pump_end - pump_start : 0;
        a->last_pump_ns = elapsed;
        if (turn_ctx) turn_ctx->elapsed_ns = elapsed;
    }
    a->turn_ctx = NULL;
    a->pumping = false;
    if (a->closed) aster_close(a);
    uint64_t delay = UINT64_MAX;
    uint32_t pending = ASTER_TURN_PENDING_NONE;
    if (!a->closed && (next_delay || out_pending)) {
        uint64_t now = a->config.platform.now_ns(a->config.platform.context);
        if (a->script_checkpoint_pending && a->script_checkpoint_pending(a->script)) {
            pending |= ASTER_TURN_PENDING_MICROTASKS;
            delay = 0;
        }
        if (a->timers) {
            uint64_t tdelay = a->timers->due > now ? a->timers->due - now : 0;
            if (tdelay < delay) delay = tdelay;
            if (tdelay == 0) pending |= ASTER_TURN_PENDING_TASKS;
        }
        if (a->input_head) {
            delay = 0;
            pending |= ASTER_TURN_PENDING_TASKS | ASTER_TURN_PENDING_INPUT;
        }
        if (a->deferred_head) {
            delay = 0;
            pending |= ASTER_TURN_PENDING_TASKS;
        }
        uint64_t rdelay = render_delay(a);
        if (rdelay < delay) delay = rdelay;
        if (a->rendering || rdelay == 0) pending |= ASTER_TURN_PENDING_RENDER;
#if ENABLE_IFRAME
        if (a->iframe_delay) {
            uint64_t fdelay = a->iframe_delay(a->iframe_doc);
            if (fdelay < delay) delay = fdelay;
            if (fdelay == 0) pending |= ASTER_TURN_PENDING_TASKS;
        }
#endif
        if (a->media_pending && a->media_pending(a->media)) {
            delay = 0;
            pending |= ASTER_TURN_PENDING_TASKS;
        }
#if ASTER_RTC_ENABLE
        if (a->rtc_pending && a->rtc_pending(a->rtc)) {
            delay = 0;
            pending |= ASTER_TURN_PENDING_TASKS;
        }
#endif
        if (a->script_idle_delay) {
            bool has_timed_out = false;
            uint64_t idelay = a->script_idle_delay(a->script, &has_timed_out);
            if (has_timed_out) {
                delay = 0;
                pending |= ASTER_TURN_PENDING_IDLE;
            } else if (idelay == 0) {
                /* Only request an immediate zero-delay turn for non-timed-out
                 * idle callbacks if there is at least 1 ms before the next
                 * scheduled timer/frame; otherwise wait cleanly for that event. */
                if (delay >= UINT64_C(1000000)) {
                    delay = 0;
                    pending |= ASTER_TURN_PENDING_IDLE;
                } else if (delay == 0) {
                    pending |= ASTER_TURN_PENDING_IDLE;
                }
            } else if (idelay < delay) {
                delay = idelay;
            }
        }
    }
    if (next_delay) *next_delay = delay;
    if (out_pending) *out_pending = pending;
    return a->closed ? ASTER_CLOSED : status==ASTER_INVALID ? ASTER_OK : status;
}

AsterStatus aster_pump_for(Aster *a, size_t max_tasks, uint64_t task_batch_ns,
                           uint64_t *next_delay)
{
    return pump_core(a, max_tasks, task_batch_ns, NULL, next_delay, NULL);
}

AsterStatus aster_pump(Aster *a, size_t max_tasks, uint64_t *next_delay)
{
    return aster_pump_for(a,max_tasks,UINT64_MAX,next_delay);
}

AsterTurnState aster_pump_turn(Aster *a, const AsterTurnBudget *budget,
                               AsterTurnReport *report)
{
    AsterTurnReport local = {0};
    local.next_delay_ns = UINT64_MAX;
    if (!a || !budget || !budget->max_tasks) {
        local.status = ASTER_INVALID;
        local.state = ASTER_TURN_ERROR;
        if (report) *report = local;
        return ASTER_TURN_ERROR;
    }
    AsterTurnContext tc = {
        .max_microtasks = budget->max_microtasks,
        .time_budget_ns = budget->time_budget_ns,
        .turn_deadline_ns = UINT64_MAX,
        .prioritize_input = budget->prioritize_input
    };
    uint64_t next_delay = UINT64_MAX;
    uint32_t pending = ASTER_TURN_PENDING_NONE;
    AsterStatus st = pump_core(a, budget->max_tasks, UINT64_MAX, &tc, &next_delay, &pending);
    local.status = st;
    local.pending = pending;
    local.tasks_run = tc.tasks_run;
    local.microtasks_run = tc.microtasks_run;
    local.inputs_run = tc.inputs_run;
    local.elapsed_ns = tc.elapsed_ns;
    local.max_input_latency_ns = tc.max_input_latency_ns;
    local.next_delay_ns = next_delay;
    local.had_script_exception = tc.had_exception;
    if (st == ASTER_CLOSED) local.state = ASTER_TURN_CLOSED;
    else if (st == ASTER_LIMIT) local.state = ASTER_TURN_LIMIT;
    else if (st == ASTER_BUSY) local.state = ASTER_TURN_BUSY;
    else if (st != ASTER_OK) local.state = ASTER_TURN_ERROR;
    else if (tc.yielded || pending != ASTER_TURN_PENDING_NONE) local.state = ASTER_TURN_YIELDED;
    else local.state = ASTER_TURN_COMPLETE;
    if (report) *report = local;
    return local.state;
}
