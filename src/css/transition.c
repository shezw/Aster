/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "transition.h"
#include "web_playback.h"
#include "interpolation.h"
#include "computed_value.h"
#include "computed_store.h"
#include "internal.h"
#include <math.h>
#include <assert.h>
typedef struct {
    CssComputedValue from,reversing_start;
    CssProperty property;
    CssTransformList *live;
    CssAnimationClock clock;
    CssAnimationTiming timing;
    CssEasing easing;
    double shortening;
    uint64_t generation;
    CssPlaybackToken *token;
    CssAnimationPhase phase;
    bool pending_present;
    uint64_t created_pump;
} TransitionRun;
struct CssTransition { Aster *owner;CssComputedValue end,underlying;TransitionRun *run; };
static const CssMotionList *list(const CssComputed *s,CssProperty p)
{ return s->motion?s->motion->values[p-CSS_CORE_PROPERTY_COUNT]:NULL; }
bool css_transition_match(const CssComputed *s,CssProperty property,CssTransitionParameters *out)
{
    if(!s || !out)return false;
    const CssMotionList *names=list(s,CSS_TRANSITION_PROPERTY);size_t matched=SIZE_MAX;
    for(size_t i=0;i<css_motion_count(names);++i){
        CssProperty p=css_motion_transition_property(names,i);
        if(p==CSS_ALL || p==property)matched=i;
        else if(p<CSS_PROPERTY_COUNT){CssProperty properties[CSS_LONGHAND_COUNT];size_t count=css_property_longhands(p,properties);
            for(size_t j=0;j<count;++j)if(css_box_physical(properties[j],css_computed_rtl(s))==property){matched=i;break;}}
    }
    if(matched==SIZE_MAX)return false;
    *out=(CssTransitionParameters){css_motion_number(list(s,CSS_TRANSITION_DURATION),CSS_TRANSITION_DURATION,matched),
        css_motion_number(list(s,CSS_TRANSITION_DELAY),CSS_TRANSITION_DELAY,matched),
        css_motion_easing(list(s,CSS_TRANSITION_TIMING_FUNCTION),matched),0};
    return true;
}
void css_transition_value_retain(CssComputedValue *v)
{ css_value_retain(v); }
void css_transition_value_release(CssComputedValue *v)
{ css_value_release(v); }
static bool equal(const CssComputedValue *a,const CssComputedValue *b,AsterStatus *status)
{
    if((a->kind==CSS_COMPUTED_TRANSFORM && !a->data.transform && b->kind==CSS_COMPUTED_KEYWORD) ||
        (b->kind==CSS_COMPUTED_TRANSFORM && !b->data.transform && a->kind==CSS_COMPUTED_KEYWORD))return true;
    if(a->kind!=b->kind)return false;
    if(a->kind==CSS_COMPUTED_TRANSFORM){bool same=false;*status=css_transform_equal(a->data.transform,b->data.transform,&same);return same;}
    if(a->kind==CSS_COMPUTED_COLOR){if(a->keyword!=b->keyword || a->modifier!=b->modifier)return false;for(unsigned i=0;i<4;++i)if(a->data.color[i]!=b->data.color[i])return false;return true;}
    if(a->kind==CSS_COMPUTED_KEYWORD)return a->keyword==b->keyword;
    return css_computed_value_equal(a,b);
}
static CssTransformList *transform(const CssComputedValue *v)
{ return v->kind==CSS_COMPUTED_TRANSFORM?v->data.transform:NULL; }
static bool transitionable(CssProperty p,const CssComputedValue *from,const CssComputedValue *to,double w,double h)
{
    if(p==CSS_OPACITY)return from->kind==CSS_COMPUTED_NUMBER && to->kind==CSS_COMPUTED_NUMBER;
    if(p==CSS_WIDTH || p==CSS_HEIGHT)return css_size_interpolable(from) && css_size_interpolable(to);
    if(p==CSS_FILTER)return css_filter_interpolable(from,to);
    if(p!=CSS_TRANSLATE && css_motion_slot(p)>=2)return from->kind==CSS_COMPUTED_COLOR && to->kind==CSS_COMPUTED_COLOR;
    if(p!=CSS_TRANSFORM && p!=CSS_TRANSLATE)return false;
    if((from->kind!=CSS_COMPUTED_TRANSFORM && from->kind!=CSS_COMPUTED_KEYWORD) ||
        (to->kind!=CSS_COMPUTED_TRANSFORM && to->kind!=CSS_COMPUTED_KEYWORD))return false;
    return css_transform_transitionable(transform(from),transform(to),w,h);
}
static void run_destroy(Aster *owner,TransitionRun *run)
{
    if(!run)return;css_transition_value_release(&run->from);css_transition_value_release(&run->reversing_start);
    css_playback_retire(&run->token,NAN);
    css_transform_release(run->live);aster_free(owner,run);
}
void css_transition_destroy(CssTransition *t)
{ if(t){run_destroy(t->owner,t->run);css_transition_value_release(&t->end);css_transition_value_release(&t->underlying);aster_free(t->owner,t);} }
void css_transition_base(const CssTransition *t,CssComputedValue *out)
{ *out=t->underlying;css_transition_value_retain(out); }
void css_transition_underlying(CssTransition *t,const CssComputedValue *value)
{if(t){CssComputedValue next=*value;css_transition_value_retain(&next);css_transition_value_release(&t->underlying);t->underlying=next;}}
bool css_transition_running(const CssTransition *t){return t && t->run;}
void css_transition_commit_present(CssTransition *t,uint64_t presented_ns)
{
    if(!t || !t->run || !t->run->pending_present)return;
    t->run->pending_present=false;
    const uint64_t lead_ns=UINT64_C(16000000);
    if(t->run->clock.running && t->run->timing.delay>=0 && presented_ns>t->run->clock.anchor_ns+lead_ns){
        t->run->clock.anchor_ns=presented_ns-lead_ns;
    }
}
static CssAnimationSample timing(const TransitionRun *r,uint64_t now)
{ return css_timing_sample(&r->timing,css_animation_clock_time(&r->clock,now)); }
static double progress(const TransitionRun *r,CssAnimationSample s)
{ return css_easing_sample(&r->easing,s.progress,s.before); }
static AsterStatus sample_value(const CssTransition *t,CssAnimationSample s,CssComputedValue *out)
{
    TransitionRun *r=t->run;double p=progress(r,s);
    if(r->property==CSS_WIDTH || r->property==CSS_HEIGHT)return css_size_interpolate(t->owner,&r->from,&t->end,p,out);
    if(r->property==CSS_FILTER)return css_filter_interpolate(t->owner,&r->from,&t->end,p,out);
    if(r->live){css_transform_live_progress(r->live,p);*out=(CssComputedValue){.kind=CSS_COMPUTED_TRANSFORM,.data.transform=r->live};}
    else {bool valid=css_motion_interpolate(&r->from,&t->end,p,out);assert(valid);(void)valid;}
    css_transition_value_retain(out);return ASTER_OK;
}
static void event(CssTransitionChanges *out,const TransitionRun *r,unsigned kind,double elapsed)
{
    assert(out->count<sizeof(out->ordered)/sizeof(*out->ordered));
    double local=kind==CSS_TRANSITION_END?fmax(0,r->timing.delay+r->timing.duration):r->timing.delay;
    CssAnimationEventTime scheduled=kind==CSS_TRANSITION_CANCEL?(CssAnimationEventTime){0,NAN}:css_animation_clock_event(&r->clock,local);
    out->ordered[out->count++]=(CssTransitionEvent){kind,elapsed,scheduled,r->generation};out->events|=kind;
    if(kind==CSS_TRANSITION_START)out->start_elapsed=elapsed;
    else if(kind==CSS_TRANSITION_END)out->end_elapsed=elapsed;
    else if(kind==CSS_TRANSITION_CANCEL)out->cancel_elapsed=elapsed;
}
static double initial_elapsed(const TransitionRun *r)
{ return fmax(0,fmin(r->timing.duration,-r->timing.delay)); }
static void phase_events(TransitionRun *r,CssAnimationSample s,CssTransitionChanges *changes)
{
    if(r->phase==CSS_PHASE_BEFORE && s.phase!=CSS_PHASE_BEFORE){event(changes,r,CSS_TRANSITION_START,initial_elapsed(r));}
    if(s.phase==CSS_PHASE_AFTER && r->phase!=CSS_PHASE_AFTER){event(changes,r,CSS_TRANSITION_END,r->timing.duration);}
    r->phase=s.phase;
}
AsterStatus css_transition_sample(CssTransition *t,uint64_t now,CssComputedValue *out,CssTransitionChanges *changes)
{
    *changes=(CssTransitionChanges){0};*out=(CssComputedValue){0};if(!t)return ASTER_OK;
    if(t->run){TransitionRun *r=t->run;
        if(r->pending_present){
            if(r->created_pump && r->created_pump==t->owner->pump_epoch)now=r->clock.anchor_ns;
            else if(now>r->clock.anchor_ns)r->pending_present=false;
        }
        CssAnimationSample s=timing(r,now);
        if(s.phase!=CSS_PHASE_AFTER){
            AsterStatus status=sample_value(t,s,out);if(status==ASTER_OK)phase_events(r,s,changes);return status;
        }
        phase_events(r,s,changes);
        /* Freeze readers still retaining the live value at the finished end. */
        if(r->live)css_transform_live_progress(r->live,1);
        css_playback_retire(&r->token,fmax(0,r->timing.duration+r->timing.delay)/1e6);
        run_destroy(t->owner,r);t->run=NULL;
    }
    *out=t->end;css_transition_value_retain(out);return ASTER_OK;
}
static AsterStatus snapshot(Aster *a,const CssComputedValue *value,double w,double h,CssComputedValue *out)
{
    *out=*value;
    if(value->kind==CSS_COMPUTED_TRANSFORM){out->data.transform=NULL;return css_transform_snapshot(a,value->data.transform,w,h,&out->data.transform);}
    css_transition_value_retain(out);return ASTER_OK;
}
static void cancel(CssTransition **slot,uint64_t now,CssTransitionChanges *changes)
{
    CssTransition *t=*slot;if(!t)return;
    if(t->run){CssAnimationSample s=timing(t->run,now);phase_events(t->run,s,changes);
        if(s.phase!=CSS_PHASE_AFTER){event(changes,t->run,CSS_TRANSITION_CANCEL,s.active_time);}}
    css_transition_destroy(t);*slot=NULL;
}
AsterStatus css_transition_reconcile(Aster *a,CssTransition **slot,CssProperty property,
    const CssComputedValue *before,const CssComputedValue *after,const CssTransitionParameters *params,
    uint64_t now,double w,double h,CssTransitionChanges *changes)
{
    if(!a || !slot || !after || !changes || (*slot && (*slot)->owner!=a) || !isfinite(w) || !isfinite(h) || w<0 || h<0 ||
        (params && (!isfinite(params->duration) || params->duration<0 || !isfinite(params->delay))))return ASTER_INVALID;
    *changes=(CssTransitionChanges){0};
    CssTransition *old=*slot;
    if(!before || !params){cancel(slot,now,changes);return ASTER_OK;}
    CssComputedValue current={0};CssAnimationSample time={0};bool running=old && old->run;
    if(running){
        time=timing(old->run,now);
        if(time.phase==CSS_PHASE_AFTER){CssTransitionChanges completed;css_transition_sample(old,now,&current,&completed);
            *changes=completed;css_transition_value_release(&current);running=false;}
    }
    AsterStatus status=ASTER_OK;if(old && equal(&old->end,after,&status))return ASTER_OK;
    if(status!=ASTER_OK)return status;
    double combined=params->duration+params->delay;
    if(combined<=0){cancel(slot,now,changes);return ASTER_OK;}
    if(running){status=sample_value(old,time,&current);if(status!=ASTER_OK)return status;}else {current=*before;css_transition_value_retain(&current);}
    CssComputedValue start={0};status=snapshot(a,&current,w,h,&start);css_transition_value_release(&current);
    if(status!=ASTER_OK)return status;
    bool unchanged=equal(&start,after,&status);if(status!=ASTER_OK){css_transition_value_release(&start);return status;}
    if(unchanged || !transitionable(property,&start,after,w,h)){
        css_transition_value_release(&start);cancel(slot,now,changes);return ASTER_OK;
    }
    bool reverse=running && equal(&old->run->reversing_start,after,&status);
    if(status!=ASTER_OK){css_transition_value_release(&start);return status;}
    CssTransition *next=aster_allocate(a,sizeof(*next));if(!next){css_transition_value_release(&start);return ASTER_NOMEM;}
    *next=(CssTransition){.owner=a,.end=*after,.underlying=*after};css_transition_value_retain(&next->end);css_transition_value_retain(&next->underlying);
    TransitionRun *r=aster_allocate(a,sizeof(*r));
    if(!r){css_transition_value_release(&start);css_transition_destroy(next);return ASTER_NOMEM;}
    *r=(TransitionRun){.property=property,.from=start,.reversing_start=start,.clock={.anchor_ns=now,.running=true},
        .timing={.duration=params->duration,.delay=params->delay,.iterations=1,.fill=CSS_FILL_BOTH},
        .easing=params->easing,.generation=params->generation,.shortening=1,.phase=CSS_PHASE_BEFORE,
        .pending_present=params->delay>=0,.created_pump=a->pumping?a->pump_epoch:0};
    css_transition_value_retain(&r->reversing_start);next->run=r;
    if(reverse){
        double old_p=progress(old->run,time);
        r->shortening=fmax(0,fmin(1,fabs(old_p*old->run->shortening+1-old->run->shortening)));
        r->timing.duration*=r->shortening;if(r->timing.delay<0)r->timing.delay*=r->shortening;
        css_transition_value_release(&r->reversing_start);r->reversing_start=old->end;css_transition_value_retain(&r->reversing_start);
        /* Preserve instantaneous physical momentum when retargeting spring transitions. */
        if(r->easing.kind==CSS_EASE_SPRING && old->run->timing.duration>0){
            double dp_dt=css_easing_derivative(&old->run->easing,time.progress)/(old->run->timing.duration/1e9);
            double span=fmax(0.05,fabs(old_p));
            double v0=-dp_dt/span;
            r->easing.data.spring.velocity=fmax(-60.0,fmin(60.0,v0));
        }
    }else if(running && r->easing.kind==CSS_EASE_SPRING && old->run->timing.duration>0){
        /* Forward/retarget interruption: carry velocity forward into spring oscillator. */
        double dp_dt=css_easing_derivative(&old->run->easing,time.progress)/(old->run->timing.duration/1e9);
        r->easing.data.spring.velocity=fmax(-60.0,fmin(60.0,dp_dt));
    }
    if(property==CSS_TRANSFORM || property==CSS_TRANSLATE)status=css_transform_live_create(a,transform(&r->from),transform(&next->end),&r->live);
    if(status!=ASTER_OK){css_transition_destroy(next);return status;}
    /* Commit only after all allocations succeed. Retargeting never retains an
     * old mutable interpolation container, even when its readers outlive it. */
    cancel(slot,now,changes);*slot=next;event(changes,r,CSS_TRANSITION_RUN,initial_elapsed(r));
    phase_events(r,timing(r,now),changes);return ASTER_OK;
}

bool css_transition_playback(CssTransition *transition,CssPlaybackToken ***slot,uint64_t now,uint64_t *generation,double *current_ms,double *end_ms)
{
    TransitionRun *run=transition?transition->run:NULL;
    if(!run)return false;
    *slot=&run->token;
    *generation=run->generation;
    *end_ms=fmax(0,run->timing.delay+run->timing.duration)/1e6;
    *current_ms=fmin(*end_ms,css_animation_clock_time(&run->clock,now)/1e6);
    return true;
}

bool css_transition_stop(CssTransition *transition,uint64_t generation,uint64_t now,CssTransitionChanges *changes)
{
    TransitionRun *run=transition?transition->run:NULL;
    if(!run || run->generation!=generation)return false;
    *changes=(CssTransitionChanges){0};
    CssAnimationSample sample=timing(run,now);
    phase_events(run,sample,changes);
    if(sample.phase!=CSS_PHASE_AFTER)event(changes,run,CSS_TRANSITION_CANCEL,sample.active_time);
    run_destroy(transition->owner,run);
    transition->run=NULL;
    /* Keep the endpoint to avoid starting the same transition on the next
     * style flush. A new after-change value still starts a new generation. */
    return true;
}
