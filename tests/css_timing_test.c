/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "timing.h"
#include "easing.h"
#include "test_memory.h"
#include <math.h>
static void close_to(double actual,double expected)
{ if(fabs(actual-expected)>1e-9)fprintf(stderr,"expected %.17g, got %.17g\n",expected,actual);CHECK(isfinite(actual) && fabs(actual-expected)<=1e-9); }
static CssAnimationSample sample(CssAnimationTiming t,double time,CssAnimationPhase phase,bool effect,double iteration,double progress)
{
    CssAnimationSample s=css_timing_sample(&t,time);CHECK(s.phase==phase && s.in_effect==effect);
    if(effect){close_to(s.progress,progress);if(isinf(iteration))CHECK(isinf(s.iteration));else close_to(s.iteration,iteration);}
    else CHECK(isnan(s.progress) && isnan(s.iteration) && isnan(s.active_time));
    return s;
}
static void behavior(void)
{
    CssAnimationTiming t={.duration=1e9,.delay=.25e9,.iterations=2};
    sample(t,0,CSS_PHASE_BEFORE,false,0,0);
    sample(t,.25e9,CSS_PHASE_ACTIVE,true,0,0);
    sample(t,.75e9,CSS_PHASE_ACTIVE,true,0,.5);
    sample(t,1.25e9,CSS_PHASE_ACTIVE,true,1,0);
    sample(t,2.25e9,CSS_PHASE_AFTER,false,0,0);
    t.fill=CSS_FILL_BOTH;
    CHECK(sample(t,0,CSS_PHASE_BEFORE,true,0,0).before);
    CHECK(!sample(t,.25e9,CSS_PHASE_ACTIVE,true,0,0).before);
    CHECK(!sample(t,2.25e9,CSS_PHASE_AFTER,true,1,1).before);
    t.direction=CSS_DIRECTION_REVERSE;
    CHECK(!sample(t,0,CSS_PHASE_BEFORE,true,0,1).before);
    CHECK(sample(t,2.25e9,CSS_PHASE_AFTER,true,1,0).before);
    t.direction=CSS_DIRECTION_ALTERNATE;
    sample(t,.75e9,CSS_PHASE_ACTIVE,true,0,.5);
    sample(t,1.25e9,CSS_PHASE_ACTIVE,true,1,1);
    CHECK(sample(t,2.25e9,CSS_PHASE_AFTER,true,1,0).before);
    t.direction=CSS_DIRECTION_ALTERNATE_REVERSE;
    sample(t,1.25e9,CSS_PHASE_ACTIVE,true,1,0);
    sample(t,2.25e9,CSS_PHASE_AFTER,true,1,1);
    t.direction=CSS_DIRECTION_NORMAL;t.delay=-.5e9;
    sample(t,0,CSS_PHASE_ACTIVE,true,0,.5);
    sample(t,-.25e9,CSS_PHASE_BEFORE,true,0,.25);
    sample(t,1.5e9,CSS_PHASE_AFTER,true,1,1);
    t.iterations=2.5;sample(t,2e9,CSS_PHASE_AFTER,true,2,.5);
    t.iterations=0;sample(t,0,CSS_PHASE_AFTER,true,0,0);
    t.duration=0;t.delay=.25e9;t.iterations=2.5;
    sample(t,0,CSS_PHASE_BEFORE,true,0,0);
    sample(t,.25e9,CSS_PHASE_AFTER,true,2,.5);
    t.iterations=INFINITY;t.direction=CSS_DIRECTION_ALTERNATE_REVERSE;
    sample(t,.25e9,CSS_PHASE_AFTER,true,INFINITY,1);
    t.duration=1e9;sample(t,1000000.75e9,CSS_PHASE_ACTIVE,true,1000000,.5);
    t.duration=.1*1e9;t.delay=0;t.iterations=3;t.direction=CSS_DIRECTION_NORMAL;t.fill=CSS_FILL_NONE;
    sample(t,.3*1e9,CSS_PHASE_AFTER,false,0,0);
    t.fill=CSS_FILL_FORWARDS;sample(t,.4e9,CSS_PHASE_AFTER,true,2,1);
    t.delay=-.5e9;t.iterations=INFINITY;t.direction=CSS_DIRECTION_REVERSE;
    sample(t,2.3e9,CSS_PHASE_ACTIVE,true,28,1);
    t.delay=.25e9;t.direction=CSS_DIRECTION_NORMAL;
    sample(t,2.3e9,CSS_PHASE_ACTIVE,true,20,.5);
    t.iterations=-1;sample(t,0,CSS_PHASE_IDLE,false,0,0);
    t.iterations=1;sample(t,NAN,CSS_PHASE_IDLE,false,0,0);
    puts("Timing: phases, delay, exact endpoints, iterations, direction, fill and before flag");
}
static void clocks(void)
{
    uint64_t epoch=UINT64_MAX-UINT64_C(1000000000);
    CssAnimationClock clock={.anchor_ns=epoch,.running=true};
    close_to(css_animation_clock_time(&clock,epoch+17),17);
    css_animation_clock_running(&clock,epoch+25,false);
    close_to(css_animation_clock_time(&clock,epoch+1000),25);
    css_animation_clock_running(&clock,epoch+2000,false);
    close_to(css_animation_clock_time(&clock,epoch+3000),25);
    css_animation_clock_running(&clock,epoch+4000,true);
    close_to(css_animation_clock_time(&clock,epoch+4010),35);
    css_animation_clock_running(&clock,epoch+5000,true);
    close_to(css_animation_clock_time(&clock,epoch+5010),1035);
    /* Animation may be initially paused before the first frame. */
    clock=(CssAnimationClock){0};css_animation_clock_running(&clock,epoch,true);
    close_to(css_animation_clock_time(&clock,epoch+1),1);
    puts("Clock: pause/resume/idempotence/initial pause and nanoseconds at long uptime");
}
static void event_times(void)
{
    uint64_t anchor=UINT64_MAX-10000;
    CssAnimationClock a={.anchor_ns=anchor,.running=true},b={.anchor_ns=anchor+10,.running=true};
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,11),css_animation_clock_event(&b,0))>0);
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,9),css_animation_clock_event(&b,0))<0);
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,10),css_animation_clock_event(&b,0))==0);
    css_animation_clock_running(&a,anchor+100,false);
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,0),css_animation_clock_event(&b,-100))<0);
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,0),(CssAnimationEventTime){0,NAN})==0);
    css_animation_clock_running(&a,anchor+1000,true);
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,110),css_animation_clock_event(&b,1000))==0);
    CHECK(css_animation_event_time_compare(css_animation_clock_event(&a,INFINITY),css_animation_clock_event(&b,0))<0);
}
static void json_number(double n)
{ if(isnan(n))fputs("null",stdout);else if(isinf(n))fputs("\"infinity\"",stdout);else printf("%.17g",n); }
int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    if(argc==8){
        CssAnimationTiming t={.duration=strtod(argv[1],NULL)*1e9,.delay=strtod(argv[2],NULL)*1e9,
            .iterations=strtod(argv[3],NULL),.direction=(CssPlaybackDirection)atoi(argv[4]),.fill=(CssFillMode)atoi(argv[5])};
        CssSyntax syntax={0};OK(css_tokenize(a,argv[7],strlen(argv[7]),false,&syntax));CssEasing e;
        CHECK(css_easing_parse(&syntax,(CssRange){0,(uint32_t)syntax.count-1},&e));
        CssAnimationSample s=css_timing_sample(&t,strtod(argv[6],NULL)*1e9);
        fputc('[',stdout);json_number(s.in_effect?css_easing_sample(&e,s.progress,s.before):NAN);fputc(',',stdout);json_number(s.iteration);puts("]");
        css_syntax_destroy(&syntax);
    }else{CHECK(argc==1);behavior();clocks();event_times();}
    aster_destroy(a);CHECK(memory.bytes==0 && memory.blocks==0);return 0;
}
