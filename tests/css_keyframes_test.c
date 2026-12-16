/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "keyframes.h"
#include "computed_store.h"
#include "filter.h"
#include "transition.h"
#include "test_memory.h"
#include <math.h>
static CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16,.root_font_size=16,.root_line_height=19.2};
static CssComputed *style(Aster *a,const char *text,const CssComputed *parent,const CssComputed *initial)
{
    CssSheet *sheet;OK(css_declarations_parse(a,text,strlen(text),&sheet));CssCascade *cascade;OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result;OK(css_cascade_resolve(cascade,parent?parent->variables:NULL,&result));CssComputed *computed;
    OK(css_computed_create(a,result,parent,initial,&env,&computed));css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);return computed;
}
static CssKeyframeEffect *compile(Aster *a,const char *source,const char *name,const CssComputed *base,const CssComputed *parent,const CssComputed *initial,CssEasing easing)
{
    CssSheet *sheet;OK(css_sheet_parse(a,source,strlen(source),&sheet));uint32_t rule;CHECK(css_keyframes_find(sheet,(AsterStringView){name,strlen(name)},&env,&rule));
    CssKeyframeEffect *effect;OK(css_keyframes_resolve(sheet,rule,base,parent,initial,&env,easing,&effect));css_sheet_destroy(sheet);return effect;
}
static CssComputedValue sample(CssKeyframeEffect *effect,unsigned slot,double progress,const CssComputed *base)
{
    CssComputedValue value;OK(css_keyframes_sample(effect,slot,progress,false,&base->values[css_motion_property(slot)],&base->values[CSS_COLOR],&value));return value;
}
static void number(CssKeyframeEffect *effect,double p,const CssComputed *base,double expected)
{CssComputedValue value=sample(effect,0,p,base);CHECK(value.kind==CSS_COMPUTED_NUMBER);if(fabs(value.data.number-expected)>1e-6)fprintf(stderr,"opacity at%g: %g expected%g\n",p,value.data.number,expected);CHECK(fabs(value.data.number-expected)<1e-6);css_transition_value_release(&value);}
static CssEasing easing(Aster *a,const char *text)
{CssSyntax s;OK(css_tokenize(a,text,strlen(text),false,&s));CssEasing e;CHECK(css_easing_parse(&s,(CssRange){0,(uint32_t)s.count-1},&e));css_syntax_destroy(&s);return e;}
static void behavior(Aster *a,TestMemory *memory)
{
    CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    CssComputed *parent=style(a,"color:green;opacity:.4;font-size:30px",NULL,initial);
    CssComputed *base=style(a,"font-size:20px;opacity:.2;color:red;transform:none;--stop:.4",parent,initial);
    CssEasing linear={.kind=CSS_EASE_LINEAR};
    const char source[]="@keyframes demo {from,25%,50%{opacity:.8}50%{opacity:.6!important;color:blue}"
        "50%{opacity:var(--stop)}to{opacity:.4;transform:translateX(100%);background-color:blue}"
        "from{transform:translateX(calc(50% + 1em));background-color:currentColor}"
        "20%,oops{opacity:0}80%,{opacity:0}150%{opacity:0}from{width:100px}}";
    CssKeyframeEffect *effect=compile(a,source,"demo",base,parent,initial,linear);
    CHECK(css_keyframes_properties(effect)==(15|(1u<<CSS_MOTION_WIDTH_SLOT)));number(effect,.125,base,.8);number(effect,.375,base,.6);number(effect,.75,base,.4);
    CssComputedValue value=sample(effect,1,.5,base);CssAffine m=css_transform_matrix(value.data.transform,200,80);CHECK(fabs(m.e-160)<1e-6);
    m=css_transform_matrix(value.data.transform,40,80);CHECK(fabs(m.e-40)<1e-6);css_transition_value_release(&value);
    value=sample(effect,3,.5,base);CHECK(value.kind==CSS_COMPUTED_COLOR&&fabs(value.data.color[0]-.5)<1e-6&&fabs(value.data.color[2]-.5)<1e-6);
    css_computed_mutable_values(base)[CSS_COLOR]=(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.data.color={0,1,0,1}};value=sample(effect,3,.5,base);CHECK(fabs(value.data.color[1]-.5)<1e-6&&fabs(value.data.color[2]-.5)<1e-6);
    value=sample(effect,CSS_MOTION_WIDTH_SLOT,.25,base);CHECK(value.kind==CSS_COMPUTED_NUMBER && value.data.number==100);
    css_transition_value_release(&value);
    value=sample(effect,CSS_MOTION_WIDTH_SLOT,.75,base);CHECK(value.kind==CSS_COMPUTED_KEYWORD);
    css_transition_value_release(&value);
    size_t calls=memory->calls;
    for(unsigned frame=0;frame<1000;++frame)for(unsigned slot=0;slot<4;++slot){value=sample(effect,slot,(frame%101)/100.0,base);css_transition_value_release(&value);}
    CHECK(memory->calls==calls);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes missing{50%{opacity:1;transform:rotate(720deg)}}","missing",base,parent,initial,linear);
    number(effect,0,base,.2);number(effect,.25,base,.6);number(effect,.75,base,.6);number(effect,1,base,.2);
    css_computed_mutable_values(base)[CSS_OPACITY].data.number=.8;number(effect,.25,base,.9);number(effect,.75,base,.9);
    value=sample(effect,1,.125,base);m=css_transform_matrix(value.data.transform,200,80);CHECK(fabs(m.a+1)<1e-6);css_transition_value_release(&value);
    value=sample(effect,1,.5,base);m=css_transform_matrix(value.data.transform,200,80);CHECK(fabs(m.a-1)<1e-6);css_transition_value_release(&value);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes ease{from{opacity:0;animation-timing-function:steps(2,end)}50%{opacity:1}to{opacity:0}}","ease",base,parent,initial,linear);
    number(effect,.125,base,0);number(effect,.25,base,.5);number(effect,.375,base,.5);number(effect,.75,base,.5);number(effect,1,base,0);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{0%{opacity:0}50%{opacity:var(--missing)}100%{opacity:1}}","x",base,parent,initial,linear);number(effect,.5,base,1);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{from{opacity:inherit;color:currentColor}to{opacity:initial;color:blue}}","x",base,parent,initial,linear);number(effect,.5,base,.7);value=sample(effect,2,0,base);CHECK(fabs(value.data.color[1]-128.0/255)<1e-6);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{from{color:rgba(255,0,0,.5)}to{color:blue}}","x",base,parent,initial,linear);value=sample(effect,2,.5,base);CHECK(fabs(value.data.color[0]-1.0/3)<1e-6&&fabs(value.data.color[2]-2.0/3)<1e-6&&fabs(value.data.color[3]-.75)<1e-6);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes groups{from{opacity:0;animation-timing-function:step-end}from{animation-timing-function:linear}to{opacity:1}}","groups",base,parent,initial,linear);number(effect,.5,base,0);number(effect,1,base,1);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes groups{0%{opacity:.1;animation-timing-function:step-end}0%{opacity:.3}0%{opacity:.6;animation-timing-function:step-end}to{opacity:1}}","groups",base,parent,initial,linear);number(effect,.5,base,.65);css_keyframes_destroy(effect);
    const char named[]="@keyframes x{from{opacity:0}to{opacity:0}}@keyframes \"x\"{from{opacity:.3}to{opacity:.3}}"
        "@keyframes X{from{opacity:.9}}@media(min-width:900px){@keyframes x{from{opacity:1}}}"
        "@supports(display:made-up-layout){@keyframes x{from{opacity:1}}}@keyframes none{from{opacity:1}}@keyframes \"none\"{from{opacity:.6}to{opacity:.6}}"
        "@keyframes initial{from{opacity:1}}@keyframes default{from{opacity:1}}@keyframes 42{from{opacity:1}}";
    effect=compile(a,named,"x",base,parent,initial,linear);number(effect,.5,base,.3);css_keyframes_destroy(effect);
    effect=compile(a,named,"none",base,parent,initial,linear);number(effect,.5,base,.6);css_keyframes_destroy(effect);
    CssSheet *sheet;OK(css_sheet_parse(a,named,sizeof(named)-1,&sheet));uint32_t rule=0;CHECK(!css_keyframes_find(sheet,(AsterStringView){"initial",7},&env,&rule));CHECK(!css_keyframes_find(sheet,(AsterStringView){"default",7},&env,&rule));css_sheet_destroy(sheet);
    OK(css_sheet_parse(a,source,sizeof(source)-1,&sheet));CHECK(css_keyframes_find(sheet,(AsterStringView){"demo",4},&env,&rule));
    size_t baseline=memory->bytes;calls=memory->calls;OK(css_keyframes_resolve(sheet,rule,base,parent,initial,&env,linear,&effect));size_t positions=memory->calls-calls,retained=memory->bytes-baseline;css_keyframes_destroy(effect);CHECK(memory->bytes==baseline&&positions>10&&positions<1000);
    for(size_t failure=1;failure<=positions;++failure){memory->fail_at=memory->calls+failure;
        CHECK(css_keyframes_resolve(sheet,rule,base,parent,initial,&env,linear,&effect)==ASTER_NOMEM);memory->fail_at=0;CHECK(!effect&&memory->bytes==baseline);}
    css_sheet_destroy(sheet);css_computed_destroy(base);css_computed_destroy(parent);css_computed_destroy(initial);
    printf("PASS: keyframe names/offsets/cascade/easing/vars/underlying/currentColor,1000 allocation-free samples,%zu OOM positions clean,retained=%zu cascaded_value=%zu\n",positions,retained,sizeof(CssCascadedValue));
}
static void conditional_groups(Aster *a)
{
    const char source[]="@layer theme{@supports (display:block){"
        "@media (min-width:30em) and (min-height:400px) and (min-resolution:2dppx) and (scripting:enabled){"
        "@keyframes ready{to{opacity:1}}}}}"
        "@supports (unknown:none){@media all{@keyframes missing{to{opacity:0}}}}";
    CssSheet *sheet=NULL;
    OK(css_sheet_parse(a,source,sizeof(source)-1,&sheet));
    CssComputeEnvironment normal={.width=600,.height=480,.initial_font_size=16,.device_pixel_ratio=2,.scripting=true};
    const AsterStringView name={"ready",5};
    uint32_t rule;
    for(int i=0;i<5;++i){
        CssComputeEnvironment other=normal;
        switch(i){
        case 0:other.width=470;break;
        case 1:other.height=390;break;
        case 2:other.initial_font_size=22;break;
        case 3:other.device_pixel_ratio=1;break;
        default:other.scripting=false;break;
        }
        CHECK(css_keyframes_find(sheet,name,&normal,&rule));
        CHECK(!css_keyframes_find(sheet,name,&other,&rule));
        CHECK(!css_keyframes_find(sheet,(AsterStringView){"missing",7},&normal,&rule));
        CHECK(css_keyframes_find(sheet,name,&normal,&rule));
    }
    css_sheet_destroy(sheet);
}

static void live_variables(Aster *a,TestMemory *memory)
{
    CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    CssComputed *parent=style(a,"--local:.9;color:green",NULL,initial);
    CssComputed *base=style(a,"opacity:.2;--amount:.6;--local:initial",parent,initial);
    CssEasing linear={.kind=CSS_EASE_LINEAR};
    const char source[]="@keyframes sample{from{--local:.4;opacity:var(--local);transform:translateX(calc(var(--local,1)*100px))}"
        "to{opacity:var(--amount);transform:translateX(200px)}}";
    CssKeyframeEffect *effect=compile(a,source,"sample",base,parent,initial,linear);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.45);
    CssComputedValue value=sample(effect,1,.25,base);CHECK(fabs(css_transform_matrix(value.data.transform,200,80).e-80)<1e-6);css_transition_value_release(&value);
    size_t calls=memory->calls;
    for(unsigned i=0;i<1000;++i){double p=(10+i%30)/100.0;
        OK(css_keyframes_prepare(effect,base,parent,initial,&env,p,false));number(effect,p,base,.4+.2*p);}
    CHECK(memory->calls==calls);
    size_t baseline=memory->bytes;calls=memory->calls;
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));size_t positions=memory->calls-calls;
    number(effect,.75,base,.7);value=sample(effect,1,.75,base);CHECK(fabs(css_transform_matrix(value.data.transform,200,80).e-175)<1e-6);css_transition_value_release(&value);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.45);
    /* Drop the live transform's old segment before comparing the owned-byte
     * baseline; sample results themselves remain independently refcounted. */
    value=sample(effect,1,.25,base);css_transition_value_release(&value);CHECK(memory->bytes==baseline);
    for(size_t failure=1;failure<=positions;++failure){memory->fail_at=memory->calls+failure;
        CHECK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false)==ASTER_NOMEM);memory->fail_at=0;
        CHECK(memory->bytes==baseline);number(effect,.25,base,.45);
        OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));number(effect,.75,base,.7);
        OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.45);
        value=sample(effect,1,.25,base);css_transition_value_release(&value);CHECK(memory->bytes==baseline);
    }
    for(unsigned i=0;i<100;++i){
        OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));number(effect,.75,base,.7);
        value=sample(effect,1,.75,base);css_transition_value_release(&value);
        OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.45);
        value=sample(effect,1,.25,base);css_transition_value_release(&value);CHECK(memory->bytes==baseline);
    }
    CssComputed *changed=style(a,"opacity:.2;--amount:.8;--local:initial",parent,initial);
    OK(css_keyframes_prepare(effect,changed,parent,initial,&env,.75,false));number(effect,.75,changed,.85);css_computed_destroy(changed);
    css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{from{--a:.3;--b:var(--a);opacity:var(--b)}to{--a:.8;--b:var(--a);opacity:var(--b)}}","x",base,parent,initial,linear);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.3);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));number(effect,.75,base,.8);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{from{--a:var(--b);--b:var(--a);opacity:var(--a,.7)}to{--a:.4;opacity:var(--a)}}","x",base,parent,initial,linear);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.775);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));number(effect,.75,base,.4);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{from{--local:inherit;opacity:var(--local)}to{--local:initial;opacity:var(--local,.1)}}","x",base,parent,initial,linear);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));number(effect,.25,base,.9);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));number(effect,.75,base,.325);css_keyframes_destroy(effect);
    effect=compile(a,"@keyframes x{from{opacity:inherit;color:currentColor}to{opacity:1;color:blue}}","x",base,parent,initial,linear);
    css_computed_mutable_values(parent)[CSS_OPACITY].data.number=.4;OK(css_keyframes_prepare(effect,base,parent,initial,&env,.5,false));number(effect,.5,base,.7);
    css_computed_mutable_values(parent)[CSS_OPACITY].data.number=.8;css_computed_mutable_values(parent)[CSS_COLOR]=(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.data.color={1,0,0,1}};
    calls=memory->calls;OK(css_keyframes_prepare(effect,base,parent,initial,&env,.5,false));number(effect,.5,base,.9);
    value=sample(effect,2,.5,base);CHECK(fabs(value.data.color[0]-.5)<1e-6&&fabs(value.data.color[2]-.5)<1e-6);CHECK(memory->calls==calls);css_keyframes_destroy(effect);
    CssSheet *sheet;OK(css_sheet_parse(a,source,sizeof(source)-1,&sheet));uint32_t rule;
    CHECK(css_keyframes_find(sheet,(AsterStringView){"sample",6},&env,&rule));baseline=memory->bytes;calls=memory->calls;
    OK(css_keyframes_resolve(sheet,rule,base,parent,initial,&env,linear,&effect));size_t compile_positions=memory->calls-calls;
    css_keyframes_destroy(effect);CHECK(memory->bytes==baseline);
    for(size_t failure=1;failure<=compile_positions;++failure){memory->fail_at=memory->calls+failure;
        CHECK(css_keyframes_resolve(sheet,rule,base,parent,initial,&env,linear,&effect)==ASTER_NOMEM);memory->fail_at=0;
        CHECK(!effect&&memory->bytes==baseline);}
    css_sheet_destroy(sheet);
    css_computed_destroy(base);css_computed_destroy(parent);css_computed_destroy(initial);
    printf("PASS: custom track compilation,%zu OOM positions clean,100 full variable-switch cycles stable\n",compile_positions);
    printf("PASS: live custom dependencies, reverse sampling, base changes, cycles,1000 allocation-free prepared samples,%zu transactional update OOM positions clean\n",positions);
}
static void filter_animation(Aster *a,TestMemory *memory)
{
    size_t baseline=memory->bytes;
    CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    CssComputed *parent=style(a,"color:black;font-size:16px",NULL,initial);
    CssComputed *base=style(a,"opacity:1;filter:none",parent,initial);
    CssEasing linear={.kind=CSS_EASE_LINEAR};
    int fslot=css_motion_slot(CSS_FILTER);CHECK(fslot>=0);
    /* Blur fade-in matching desktop fixed-navbar reveal keyframes */
    CssKeyframeEffect *effect=compile(a,"@keyframes reveal{0%{filter:blur(24px);opacity:0}100%{filter:blur(0px);opacity:1}}","reveal",base,parent,initial,linear);
    CHECK((css_keyframes_properties(effect)&((CssMotionMask)1u<<fslot))!=0);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.5,false));
    CssComputedValue v=sample(effect,(unsigned)fslot,.5,base);
    CHECK(v.kind==CSS_COMPUTED_FILTER && v.data.filter && v.data.filter->count==1 && v.data.filter->ops[0].kind==ASTER_FILTER_BLUR && fabs(v.data.filter->ops[0].amount-12.0)<1e-6);
    css_transition_value_release(&v);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,1.0,false));
    v=sample(effect,(unsigned)fslot,1.0,base);
    CHECK(v.kind==CSS_COMPUTED_FILTER && v.data.filter && v.data.filter->count==1 && v.data.filter->ops[0].kind==ASTER_FILTER_BLUR && fabs(v.data.filter->ops[0].amount)<1e-6);
    css_transition_value_release(&v);
    css_keyframes_destroy(effect);
    /* Filter list padding from none -> blur(10px) brightness(2) */
    effect=compile(a,"@keyframes pad{from{filter:none}to{filter:blur(10px) brightness(2)}}","pad",base,parent,initial,linear);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.5,false));
    v=sample(effect,(unsigned)fslot,.5,base);
    CHECK(v.kind==CSS_COMPUTED_FILTER && v.data.filter && v.data.filter->count==2);
    CHECK(v.data.filter->ops[0].kind==ASTER_FILTER_BLUR && fabs(v.data.filter->ops[0].amount-5.0)<1e-6);
    CHECK(v.data.filter->ops[1].kind==ASTER_FILTER_BRIGHTNESS && fabs(v.data.filter->ops[1].amount-1.5)<1e-6);
    css_transition_value_release(&v);
    css_keyframes_destroy(effect);
    /* Incompatible filter list falls back to discrete switch at 0.5 */
    effect=compile(a,"@keyframes disc{from{filter:blur(10px)}to{filter:contrast(2)}}","disc",base,parent,initial,linear);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.25,false));
    v=sample(effect,(unsigned)fslot,.25,base);
    CHECK(v.kind==CSS_COMPUTED_FILTER && v.data.filter && v.data.filter->count==1 && v.data.filter->ops[0].kind==ASTER_FILTER_BLUR && fabs(v.data.filter->ops[0].amount-10.0)<1e-6);
    css_transition_value_release(&v);
    OK(css_keyframes_prepare(effect,base,parent,initial,&env,.75,false));
    v=sample(effect,(unsigned)fslot,.75,base);
    CHECK(v.kind==CSS_COMPUTED_FILTER && v.data.filter && v.data.filter->count==1 && v.data.filter->ops[0].kind==ASTER_FILTER_CONTRAST && fabs(v.data.filter->ops[0].amount-2.0)<1e-6);
    css_transition_value_release(&v);
    css_keyframes_destroy(effect);
    css_computed_destroy(base);css_computed_destroy(parent);css_computed_destroy(initial);
    CHECK(memory->bytes==baseline);
    puts("PASS: CSS_FILTER keyframe interpolation, none-list padding, and discrete fallback");
}
int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    if(argc==1){conditional_groups(a);behavior(a,&memory);live_variables(a,&memory);filter_animation(a,&memory);}
    else{
        CHECK(argc==8&&!strcmp(argv[1],"sample"));CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
        CssComputed *parent=style(a,"color:rgb(0,128,0);opacity:.4;font-size:16px",NULL,initial);
        CssComputed *base=style(a,argv[4],parent,initial);CssKeyframeEffect *effect=compile(a,argv[2],argv[3],base,parent,initial,easing(a,argv[7]));
        int slot=css_motion_slot(css_property_find((AsterStringView){argv[5],strlen(argv[5])}));CHECK(slot>=0);
        double progress=strtod(argv[6],NULL);OK(css_keyframes_prepare(effect,base,parent,initial,&env,progress,false));CssComputedValue ink=base->values[CSS_COLOR],value;
        if(slot>=3 && (css_keyframes_properties(effect)&4))ink=sample(effect,2,progress,base);
        AsterStatus status=css_keyframes_sample(effect,(unsigned)slot,progress,false,&base->values[css_motion_property((unsigned)slot)],&ink,&value);
        if(status==ASTER_NOT_FOUND){value=base->values[css_motion_property((unsigned)slot)];css_transition_value_retain(&value);}else CHECK(status==ASTER_OK);
        if(value.kind==CSS_COMPUTED_NUMBER)printf("%.17g\n",value.data.number);
        else if(value.kind==CSS_COMPUTED_COLOR)printf("[%.9g,%.9g,%.9g,%.9g]\n",(double)value.data.color[0],(double)value.data.color[1],(double)value.data.color[2],(double)value.data.color[3]);
        else{CssAffine m=css_transform_matrix(value.data.transform,200,80);printf("[%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]\n",m.a,m.b,m.c,m.d,m.e,m.f);}
        css_transition_value_release(&value);css_keyframes_destroy(effect);css_computed_destroy(base);css_computed_destroy(parent);css_computed_destroy(initial);
    }
    OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);return 0;
}
