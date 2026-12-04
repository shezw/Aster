/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "timing.h"
#include <math.h>
double css_timing_active_duration(const CssAnimationTiming *t)
{ return t->duration==0 || t->iterations==0?0:t->duration*t->iterations; }
CssAnimationSample css_timing_effect_sample(const CssAnimationTiming *t,double local,double end_delay,double iteration_start,bool backwards)
{
    CssAnimationSample s={.active_time=NAN,.iteration=NAN,.progress=NAN};
    if(!t || !(t->duration>=0) || !isfinite(t->delay) ||
        isnan(t->iterations) || t->iterations<0 || t->direction<CSS_DIRECTION_NORMAL || t->direction>CSS_DIRECTION_ALTERNATE_REVERSE ||
        t->fill<CSS_FILL_NONE || t->fill>CSS_FILL_BOTH || isnan(local))return s;
    double duration=css_timing_active_duration(t),end=fmax(t->delay+duration+end_delay,0);
    double begin=fmax(fmin(t->delay,end),0);
    double after=fmax(fmin(t->delay+duration,end),0);
    s.phase=local<begin || (backwards && local==begin)?CSS_PHASE_BEFORE:
        local>after || (!backwards && local==after)?CSS_PHASE_AFTER:CSS_PHASE_ACTIVE;
    if(s.phase==CSS_PHASE_BEFORE){
        if(!(t->fill&CSS_FILL_BACKWARDS))return s;
        s.active_time=fmax(local-t->delay,0);
    }else if(s.phase==CSS_PHASE_AFTER){
        if(!(t->fill&CSS_FILL_FORWARDS))return s;
        s.active_time=fmax(fmin(local-t->delay,duration),0);
    }else s.active_time=local-t->delay;
    double overall=t->duration==0?(s.phase==CSS_PHASE_BEFORE?0:t->iterations):s.active_time/t->duration;
    overall+=iteration_start;
    double progress=isinf(overall)?fmod(iteration_start,1):fmod(overall,1);
    if(progress==0 && s.phase!=CSS_PHASE_BEFORE && s.active_time==duration && t->iterations!=0)progress=1;
    s.iteration=s.phase==CSS_PHASE_AFTER && isinf(t->iterations)?INFINITY:floor(overall)-(progress==1?1:0);
    s.reverse=t->direction==CSS_DIRECTION_REVERSE;
    if(t->direction>=CSS_DIRECTION_ALTERNATE && isfinite(s.iteration))
        s.reverse=(fmod(s.iteration,2)!=0)!=(t->direction==CSS_DIRECTION_ALTERNATE_REVERSE);
    s.before=(s.phase==CSS_PHASE_BEFORE && !s.reverse) || (s.phase==CSS_PHASE_AFTER && s.reverse);
    s.progress=s.reverse?1-progress:progress;s.in_effect=true;return s;
}
CssAnimationSample css_timing_sample(const CssAnimationTiming *t,double local)
{
    if(t && !isfinite(t->duration))return (CssAnimationSample){.active_time=NAN,.iteration=NAN,.progress=NAN};
    return css_timing_effect_sample(t,local,0,0,false);
}
double css_animation_clock_time(const CssAnimationClock *c,uint64_t now)
{ return c->held_time+(c->running && now>c->anchor_ns?(double)(now-c->anchor_ns):0); }
void css_animation_clock_running(CssAnimationClock *c,uint64_t now,bool running)
{
    if(c->running==running)return;
    c->held_time=css_animation_clock_time(c,now);c->anchor_ns=now;c->running=running;
}

CssAnimationEventTime css_animation_clock_event(const CssAnimationClock *c,double local)
{ return (CssAnimationEventTime){c->anchor_ns,c->running && isfinite(local)?local-c->held_time:NAN}; }
int css_animation_event_time_compare(CssAnimationEventTime a,CssAnimationEventTime b)
{
    if(isnan(a.offset) || isnan(b.offset))return isnan(a.offset)?(isnan(b.offset)?0:-1):1;
    double delta=a.anchor>=b.anchor?(double)(a.anchor-b.anchor):-(double)(b.anchor-a.anchor);
    delta+=a.offset-b.offset;return (delta>0)-(delta<0);
}
