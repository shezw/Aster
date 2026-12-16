/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "transition.h"
#include "computed_value.h"
#include "filter.h"
#include "test_memory.h"
#include <math.h>
static CssComputed *compute(Aster *a,const char *text)
{
    CssSheet *sheet;OK(css_declarations_parse(a,text,strlen(text),&sheet));CssCascade *cascade;OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result;OK(css_cascade_resolve(cascade,NULL,&result));
    CssComputeEnvironment env={.width=800,.height=480};CssComputed *out;OK(css_computed_create(a,result,NULL,NULL,&env,&out));
    css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);return out;
}
static void near(double a,double b)
{ if(fabs(a-b)>1e-8)fprintf(stderr,"expected %.17g got %.17g\n",b,a);CHECK(isfinite(a) && fabs(a-b)<1e-8); }
static CssComputedValue number(double n){return (CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.data.number=n};}
static CssComputedValue take(CssTransition *t,uint64_t now,unsigned events)
{
    CssComputedValue v;CssTransitionChanges c;OK(css_transition_sample(t,now,&v,&c));CHECK(c.events==events);return v;
}
static double opacity(CssTransition *t,uint64_t now,unsigned events)
{ CssComputedValue v=take(t,now,events);CHECK(v.kind==CSS_COMPUTED_NUMBER);return v.data.number; }
static void parameters(Aster *a)
{
    CssComputed *s=compute(a,"transition-property:opacity, all, opacity;transition-duration:1s,2s;transition-delay:10ms,20ms,30ms;transition-timing-function:linear,ease");
    CssTransitionParameters p;CHECK(css_transition_match(s,CSS_OPACITY,&p));near(p.duration,1e9);near(p.delay,3e7);CHECK(p.easing.kind==CSS_EASE_LINEAR);
    CHECK(css_transition_match(s,CSS_TRANSFORM,&p));near(p.duration,2e9);near(p.delay,2e7);CHECK(p.easing.kind==CSS_EASE);css_computed_destroy(s);
    s=compute(a,"transition:border-color 1s, border-left-color 2s;transition-delay:1ms");
    CHECK(css_transition_match(s,CSS_BORDER_TOP_COLOR,&p));near(p.duration,1e9);
    CHECK(css_transition_match(s,CSS_BORDER_LEFT_COLOR,&p));near(p.duration,2e9);CHECK(!css_transition_match(s,CSS_OPACITY,&p));css_computed_destroy(s);
    s=compute(a,"transition-property:none");CHECK(!css_transition_match(s,CSS_OPACITY,&p));css_computed_destroy(s);
    s=compute(a,"");CHECK(css_transition_match(s,CSS_OPACITY,&p));near(p.duration,0);near(p.delay,0);css_computed_destroy(s);
}
static void sizes(Aster *a,TestMemory *memory)
{
    size_t baseline=memory->bytes;CssTransition *t=NULL;
    CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};
    CssComputed *from=compute(a,"width:min(50%, 120px)"),*to=compute(a,"width:20px");
    CssTransitionChanges changes;CssComputedValue value;
    OK(css_transition_reconcile(a,&t,CSS_WIDTH,&from->values[CSS_WIDTH],&to->values[CSS_WIDTH],&p,0,0,0,&changes));
    size_t live=memory->bytes;
    memory->fail_at=memory->calls+1;
    CHECK(css_transition_sample(t,500,&value,&changes)==ASTER_NOMEM);
    memory->fail_at=0;CHECK(memory->bytes==live && css_transition_running(t));
    value=take(t,500,0);CHECK(value.kind==CSS_COMPUTED_LENGTH_BLEND);
    near(css_length_resolve(&value.data.length,200),60);near(css_length_resolve(&value.data.length,400),70);
    HtmlBuffer buffer={0};OK(css_value_serialize(to,CSS_WIDTH,&value,&buffer));
    char declaration[256];snprintf(declaration,sizeof(declaration),"width:%s",html_string(&buffer));
    CssComputed *copy=compute(a,declaration);
    near(css_computed_length(copy,CSS_WIDTH,200,0),60);near(css_computed_length(copy,CSS_WIDTH,400,0),70);
    css_computed_destroy(copy);html_buffer_free(a,&buffer);
    OK(css_transition_reconcile(a,&t,CSS_WIDTH,&value,&from->values[CSS_WIDTH],&p,500,0,0,&changes));
    CHECK(changes.events==(CSS_TRANSITION_CANCEL|CSS_TRANSITION_RUN|CSS_TRANSITION_START));
    css_transition_value_release(&value);
    value=take(t,750,0);near(css_length_resolve(&value.data.length,200),80);
    near(css_length_resolve(&value.data.length,400),95);css_transition_value_release(&value);
    value=take(t,1000,CSS_TRANSITION_END);css_transition_value_release(&value);
    css_transition_destroy(t);t=NULL;
    CssComputedValue automatic={.kind=CSS_COMPUTED_KEYWORD};
    OK(css_transition_reconcile(a,&t,CSS_HEIGHT,&automatic,&to->values[CSS_WIDTH],&p,0,0,0,&changes));
    CHECK(!t && !changes.events);
    css_computed_destroy(from);css_computed_destroy(to);CHECK(memory->bytes==baseline);
}
static void lifecycle(Aster *a,TestMemory *memory)
{
    CssTransition *t=NULL;CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};
    CssComputedValue zero=number(0),one=number(1),half=number(.5);CssTransitionChanges c;size_t baseline=memory->bytes;
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,NULL,&one,&p,0,100,50,&c));CHECK(!t && !c.events);
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));CHECK(c.events==(CSS_TRANSITION_RUN|CSS_TRANSITION_START));
    printf("One running opacity transition allocator footprint: %zu bytes\n",memory->bytes-baseline);
    near(opacity(t,250,0),.25);
    /* Same endpoint preserves its clock and old parameters. */
    CssTransitionParameters changed={.duration=10000,.delay=1000,.easing={.kind=CSS_EASE}};
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&half,&one,&changed,250,100,50,&c));CHECK(!c.events);near(opacity(t,500,0),.5);
    /* Reversal shortens to the distance already travelled. */
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&half,&zero,&p,500,100,50,&c));CHECK(c.events==(CSS_TRANSITION_CANCEL|CSS_TRANSITION_RUN|CSS_TRANSITION_START));near(c.cancel_elapsed,500);
    near(opacity(t,750,0),.25);
    /* A second reversal uses the previous shortening factor. */
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&half,&one,&p,750,100,50,&c));near(opacity(t,1125,0),.625);
    CssComputedValue value;css_transition_sample(t,1500,&value,&c);near(value.data.number,1);CHECK(c.events==CSS_TRANSITION_END);near(c.end_elapsed,750);CHECK(!css_transition_running(t));
    size_t completed=memory->bytes;CHECK(completed<baseline+256);printf("One completed opacity endpoint allocator footprint: %zu bytes\n",completed-baseline);
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&half,&one,&p,1700,100,50,&c));CHECK(!c.events && !css_transition_running(t));
    /* Removing the matching property clears completed bookkeeping too. */
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&one,&one,NULL,1700,100,50,&c));CHECK(!t && memory->bytes==baseline);
    p.delay=200;OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));CHECK(c.events==CSS_TRANSITION_RUN);
    near(opacity(t,100,0),0);near(opacity(t,200,CSS_TRANSITION_START),0);near(opacity(t,1200,CSS_TRANSITION_END),1);css_transition_destroy(t);t=NULL;
    p.delay=-200;OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));near(c.start_elapsed,200);near(opacity(t,0,0),.2);
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,&half,&zero,&p,300,100,50,&c));near(c.start_elapsed,100);near(opacity(t,300,0),.4);near(opacity(t,700,CSS_TRANSITION_END),0);css_transition_destroy(t);t=NULL;
    p.duration=0;p.delay=100;OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));CHECK(c.events==CSS_TRANSITION_RUN);
    near(opacity(t,99,0),0);near(opacity(t,100,CSS_TRANSITION_START|CSS_TRANSITION_END),1);css_transition_destroy(t);t=NULL;
    p.duration=100;p.delay=-100;OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));CHECK(!t);
    p.delay=100;OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));
    OK(css_transition_reconcile(a,&t,CSS_OPACITY,NULL,&one,&p,50,100,50,&c));CHECK(!t && c.events==CSS_TRANSITION_CANCEL);near(c.cancel_elapsed,0);
    p.delay=0;p.duration=1000000;OK(css_transition_reconcile(a,&t,CSS_OPACITY,&zero,&one,&p,0,100,50,&c));
    size_t calls=memory->calls,bytes=memory->bytes;for(uint64_t i=0;i<10000;++i)near(opacity(t,i,0),i/1000000.);
    CHECK(memory->calls==calls && memory->bytes==bytes);css_transition_destroy(t);CHECK(memory->bytes==baseline);
    puts("Running opacity: list matching, delay, zero duration, cancellation, completion, repeated reversal, 10000 allocation-free ticks");
}
static void transforms(Aster *a,TestMemory *memory)
{
    CssComputed *s=compute(a,"transform:translateX(0%) rotate(0deg)"),*e=compute(a,"transform:translateX(100%) rotate(720deg)"),
        *end=compute(a,"transform:translateX(25%) rotate(1080deg)");
    CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};CssTransitionChanges c;CssTransition *t=NULL;
    size_t baseline=memory->bytes;OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));
    CssComputedValue shared=take(t,250,0);CHECK(css_transform_is_live(shared.data.transform));
    CssAffine m=css_transform_matrix(shared.data.transform,100,50);near(m.e,25);near(m.a,-1);
    size_t calls=memory->calls,bytes=memory->bytes;
    for(uint64_t i=0;i<10000;++i){CssComputedValue v=take(t,i%1000,0);css_transition_value_release(&v);}
    CHECK(memory->calls==calls && memory->bytes==bytes);
    /* A retained consumer reads the same mutable object, no node replacement. */
    CssComputedValue current=take(t,750,0);CHECK(current.data.transform==shared.data.transform);css_transition_value_release(&current);
    m=css_transform_matrix(shared.data.transform,200,50);near(m.e,150);near(m.a,-1);
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&end->values[CSS_TRANSFORM],&p,750,100,50,&c));
    current=take(t,1250,0);m=css_transform_matrix(current.data.transform,200,50);near(m.e,100);near(m.a,0);near(m.b,1);css_transition_value_release(&current);
    /* The previous consumer is frozen at interruption and is not retained by
     * the replacement effect. It may safely outlive source styles. */
    m=css_transform_matrix(shared.data.transform,200,50);near(m.e,150);near(m.a,-1);
    css_transition_destroy(t);css_transition_value_release(&shared);CHECK(memory->bytes==baseline);
    css_computed_destroy(s);css_computed_destroy(e);css_computed_destroy(end);
    s=compute(a,"transform:matrix(0,0,0,1,0,0)");e=compute(a,"transform:translateX(100px)");t=NULL;
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));CHECK(!t);
    css_computed_destroy(s);css_computed_destroy(e);
    s=compute(a,"transform:translateX(0%)");e=compute(a,"transform:translateX(100%)");end=compute(a,"transform:translateX(25%)");t=NULL;
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&end->values[CSS_TRANSFORM],&p,250,100,50,&c));
    CHECK(!t && c.events==CSS_TRANSITION_CANCEL);css_computed_destroy(s);css_computed_destroy(e);css_computed_destroy(end);
    s=compute(a,"transform:translateX(0px)");e=compute(a,"transform:translateX(calc(100% + 20px))");end=compute(a,"transform:translateX(calc(25% + 5px))");t=NULL;
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&end->values[CSS_TRANSFORM],&p,250,100,50,&c));
    CHECK(!t && c.events==CSS_TRANSITION_CANCEL);css_computed_destroy(s);css_computed_destroy(e);css_computed_destroy(end);
    s=compute(a,"transform:none");e=compute(a,"transform:translateX(100px)");p.duration=0;p.delay=300;t=NULL;
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));
    p.delay=200;OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&s->values[CSS_TRANSFORM],&p,100,100,50,&c));
    CHECK(css_transition_running(t));current=take(t,299,0);css_transition_value_release(&current);
    current=take(t,300,CSS_TRANSITION_START|CSS_TRANSITION_END);CHECK(current.kind==CSS_COMPUTED_KEYWORD);css_transition_value_release(&current);
    css_transition_destroy(t);t=NULL;p.duration=1000;p.delay=300;
    OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));
    p.delay=0;OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&s->values[CSS_TRANSFORM],&p,100,100,50,&c));
    CHECK(c.events==(CSS_TRANSITION_CANCEL|CSS_TRANSITION_RUN|CSS_TRANSITION_START|CSS_TRANSITION_END));
    current=take(t,100,0);css_transition_value_release(&current);CHECK(!css_transition_running(t));
    css_transition_destroy(t);css_computed_destroy(s);css_computed_destroy(e);
    puts("Running transform: shared live readout, percentages, full turns, interruption ownership and singular eligibility");
}
static void failures(Aster *a,TestMemory *memory)
{
    CssComputed *s=compute(a,"transform:translateX(min(100%,80px)) rotate(0deg)"),*e=compute(a,"transform:translateX(max(25%,20px)) rotate(720deg)"),
        *end=compute(a,"transform:translateX(25%) rotate(1080deg)");
    CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};CssTransitionChanges c;size_t baseline=memory->bytes,required=0;
    for(size_t fail=0;;++fail){CssTransition *t=NULL;OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&e->values[CSS_TRANSFORM],&p,0,100,50,&c));
        size_t bytes=memory->bytes,calls=memory->calls;memory->fail_at=fail?calls+fail:0;
        AsterStatus status=css_transition_reconcile(a,&t,CSS_TRANSFORM,&s->values[CSS_TRANSFORM],&end->values[CSS_TRANSFORM],&p,750,100,50,&c);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-calls;}
        else{CHECK(status==ASTER_NOMEM && memory->bytes==bytes);CssComputedValue v=take(t,750,0);CssAffine m=css_transform_matrix(v.data.transform,100,50);near(m.e,38.75);near(m.a,-1);css_transition_value_release(&v);}
        css_transition_destroy(t);CHECK(memory->bytes==baseline);if(fail==required)break;
    }
    printf("Interrupted transition OOM positions preserve previous effect: %zu\n",required);
    css_computed_destroy(s);css_computed_destroy(e);css_computed_destroy(end);
}
static void repeated_interruptions(Aster *a,TestMemory *memory)
{
    size_t baseline=memory->bytes,peak=0;CssComputed *start=compute(a,"transform:translateX(min(50%,30px)) rotate(0deg)");
    CssTransition *t=NULL;CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};CssTransitionChanges c;
    for(uint64_t i=0;i<1000;++i){CssComputed *target=compute(a,i%2?"transform:translateX(min(50%,30px)) rotate(0deg)":"transform:translateX(max(25%,10px)) rotate(730deg)");
        OK(css_transition_reconcile(a,&t,CSS_TRANSFORM,&start->values[CSS_TRANSFORM],&target->values[CSS_TRANSFORM],&p,i*137,100,50,&c));
        css_computed_destroy(target);if(memory->bytes>peak)peak=memory->bytes;
        /* Includes one full source style. No interruption history is retained. */
        CHECK(memory->bytes-baseline<8192);
    }
    css_computed_destroy(start);printf("1000 reparsed transition interruptions: max current allocator footprint %zu bytes (includes source style)\n",peak-baseline);
    css_transition_destroy(t);CHECK(memory->bytes==baseline);
}
static void colors(Aster *a,TestMemory *memory)
{
    static const struct {const char *from,*to;float expected[4];unsigned missing;} cases[]={
        {"red","blue",{.5,0,.5,1},0},
        {"red","rgb(0 0 255 / .5)",{2.f/3,0,1.f/3,.75},0},
        {"rgb(none 0 0)","rgb(200 100 0)",{200.f/255,50.f/255,0,1},0},
        {"rgb(255 0 0 / none)","rgb(0 0 255 / .5)",{.5,0,.5,.5},0},
        {"rgb(255 0 0 / none)","rgb(0 0 255 / none)",{.5,0,.5,0},8},
        {"rgb(none 0 none)","rgb(none 100 none)",{0,50.f/255,0,1},5},
        {"hsl(none none none / none)","blue",{0,0,1,1},0},
        {"hwb(0 0% 0% / none)","rgb(0 0 255 / .5)",{.5,0,.5,.5},0},
        {"rgba(255,0,0,0)","rgba(0,0,255,0)",{0,0,0,0},0}};
    size_t baseline=memory->bytes;
    for(size_t n=0;n<sizeof(cases)/sizeof(*cases);++n){
        char text[256];snprintf(text,sizeof(text),"color:%s",cases[n].from);CssComputed *from=compute(a,text);
        snprintf(text,sizeof(text),"color:%s",cases[n].to);CssComputed *to=compute(a,text);
        CssTransition *t=NULL;CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};CssTransitionChanges c;
        OK(css_transition_reconcile(a,&t,CSS_COLOR,&from->values[CSS_COLOR],&to->values[CSS_COLOR],&p,0,100,50,&c));CHECK(t);
        size_t calls=memory->calls;CssComputedValue v=take(t,500,0);CHECK(v.kind==CSS_COMPUTED_COLOR && v.modifier==cases[n].missing);
        for(unsigned i=0;i<4;++i)CHECK(fabs(v.data.color[i]-cases[n].expected[i])<1e-6);
        CHECK(memory->calls==calls);css_transition_value_release(&v);css_transition_destroy(t);css_computed_destroy(from);css_computed_destroy(to);
        CHECK(memory->bytes==baseline);
    }
    puts("Legacy color transitions: premultiplied sRGB, missing components, cross-space alpha and allocation-free sample");
}
static CssComputed *endpoint(Aster *a,const char *property,const char *value)
{ char text[1024];CHECK(snprintf(text,sizeof(text),"%s:%s",property,value)>0);return compute(a,text); }
static CssTransitionParameters params(Aster *a,char **v)
{ char text[1024];CHECK(snprintf(text,sizeof(text),"transition:all %ss %ss %s",v[0],v[1],v[2])>0);CssComputed *s=compute(a,text);CssTransitionParameters p;CHECK(css_transition_match(s,CSS_OPACITY,&p));css_computed_destroy(s);return p; }
static void sequence(Aster *a,char **v)
{
    CssProperty p=css_property_find((AsterStringView){v[0],strlen(v[0])});CHECK(css_motion_slot(p)>=0);
    CssComputed *from=endpoint(a,v[0],v[1]),*to=endpoint(a,v[0],v[2]),*end=endpoint(a,v[0],v[7]);
    CssTransitionParameters first=params(a,v+3),second=params(a,v+8);CssTransition *t=NULL;CssTransitionChanges c;
    uint64_t interrupt=(uint64_t)llround(strtod(v[6],NULL)*1e9),later=(uint64_t)llround(strtod(v[11],NULL)*1e9);
    OK(css_transition_reconcile(a,&t,p,&from->values[p],&to->values[p],&first,0,100,50,&c));
    CssComputedValue before=to->values[p];css_transition_value_retain(&before);
    if(t){css_transition_value_release(&before);css_transition_sample(t,interrupt,&before,&c);}
    OK(css_transition_reconcile(a,&t,p,&before,&end->values[p],&second,interrupt,100,50,&c));css_transition_value_release(&before);
    CssComputedValue value=end->values[p];css_transition_value_retain(&value);
    if(t){css_transition_value_release(&value);css_transition_sample(t,interrupt+later,&value,&c);}
    printf("{\"active\":%s,\"value\":",css_transition_running(t)?"true":"false");
    if(p==CSS_OPACITY)printf("%.17g",value.data.number);
    else if(p==CSS_WIDTH || p==CSS_HEIGHT){
        HtmlBuffer buffer={0};OK(css_value_serialize(end,p,&value,&buffer));printf("\"%s\"",html_string(&buffer));html_buffer_free(a,&buffer);
    }
    else if(css_motion_slot(p)>=2)printf("[%.9g,%.9g,%.9g,%.9g]",value.data.color[0],value.data.color[1],value.data.color[2],value.data.color[3]);
    else{CssAffine m=css_transform_matrix(value.kind==CSS_COMPUTED_TRANSFORM?value.data.transform:NULL,100,50);printf("[%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]",m.a,m.b,m.c,m.d,m.e,m.f);}
    puts("}");css_transition_value_release(&value);css_transition_destroy(t);css_computed_destroy(from);css_computed_destroy(to);css_computed_destroy(end);
}
static void filters(Aster *a,TestMemory *memory)
{
    size_t baseline=memory->bytes;
    CssComputed *from=compute(a,"filter:blur(20px)");
    CssComputed *to=compute(a,"filter:none");
    CssTransition *t=NULL;CssTransitionParameters p={.duration=1000,.easing={.kind=CSS_EASE_LINEAR}};CssTransitionChanges c;
    OK(css_transition_reconcile(a,&t,CSS_FILTER,&from->values[CSS_FILTER],&to->values[CSS_FILTER],&p,0,100,50,&c));CHECK(t);
    CssComputedValue v=take(t,500,0);
    CHECK(v.kind==CSS_COMPUTED_FILTER && v.data.filter && v.data.filter->count==1 && v.data.filter->ops[0].kind==ASTER_FILTER_BLUR && fabs(v.data.filter->ops[0].amount-10.0)<1e-6);
    css_transition_value_release(&v);
    v=take(t,1000,CSS_TRANSITION_END);
    CHECK(v.kind==CSS_COMPUTED_KEYWORD && v.keyword==to->values[CSS_FILTER].keyword);
    css_transition_value_release(&v);
    css_transition_destroy(t);css_computed_destroy(from);css_computed_destroy(to);
    CHECK(memory->bytes==baseline);
    puts("PASS: CSS_FILTER transition interpolation to none without leaks");
}
int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    if(argc==13)sequence(a,argv+1);
    else{CHECK(argc==1);parameters(a);sizes(a,&memory);colors(a,&memory);filters(a,&memory);lifecycle(a,&memory);transforms(a,&memory);failures(a,&memory);repeated_interruptions(a,&memory);}
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
