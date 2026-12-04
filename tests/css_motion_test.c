/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed.h"
#include "interpolation.h"
#include "capabilities.h"
#include "block_internal.h"
#include "test_memory.h"
#include <math.h>
static CssComputed *compute(Aster *a,const char *text,const CssComputed *parent)
{
    CssSheet *sheet;OK(css_declarations_parse(a,text,strlen(text),&sheet));CssCascade *cascade;OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result;OK(css_cascade_resolve(cascade,parent?parent->variables:NULL,&result));
    CssComputeEnvironment env={.width=800,.height=480};CssComputed *out;OK(css_computed_create(a,result,parent,NULL,&env,&out));
    css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);return out;
}
static void serialized(const CssComputed *style,const char *name,const char *expected)
{
    HtmlBuffer out={0};OK(css_computed_serialize(style,(AsterStringView){name,strlen(name)},NULL,NULL,&out));
    if(strcmp(html_string(&out),expected))fprintf(stderr,"%s: expected %s, got %s\n",name,expected,html_string(&out));
    CHECK(!strcmp(html_string(&out),expected));html_buffer_free(style->owner,&out);
}
static void grammar(Aster *a)
{
    const char *bad[][2]={{"transition-property","none, opacity"},{"transition-property","opacity, none"},{"transition-property","\"opacity\""},
        {"transition-duration","-1s"},{"transition-duration","0"},{"transition-duration","2s,"},{"animation-delay","1s 2s"},
        {"animation-name","a b"},{"animation-name","default"},{"animation-name","unset, foo"},{"animation-iteration-count","-1"},
        {"animation-iteration-count","1s"},{"animation-direction","reversed"},{"animation-play-state","stop"},{"animation-fill-mode","none, all"},
        {"transition","-1s -2s opacity"},{"transition","none 1s, opacity 2s"},{"transition","opacity 1s, none 2s"},
        {"transition","opacity 1s 2s 3s"},{"transition","opacity transform 1s"},{"transition","opacity 1s,"},
        {"animation","-1s -2s Fade"},{"animation","1s -2 Fade"},{"animation","1s ease linear Fade"},
        {"animation","Fade 1s,,Bar 2s"},{"animation","initial Fade"},{"animation","1s default"}};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);++i){
        CssProperty p=css_property_find((AsterStringView){bad[i][0],strlen(bad[i][0])});CssSyntax s={0};
        OK(css_tokenize(a,bad[i][1],strlen(bad[i][1]),false,&s));CssExpansion out;
        CHECK(!css_expand(p,&s,(CssRange){0,(uint32_t)s.count-1},&out));css_syntax_destroy(&s);
    }
    for(CssProperty p=CSS_ANIMATION_NAME;p<CSS_MOTION_PROPERTY_END;++p)CHECK(css_property_supported(p));
    CHECK(css_property_supported(CSS_TRANSITION) && css_property_supported(CSS_ANIMATION));
}
static void roundtrip(Aster *a,const CssComputed *style,CssProperty shorthand)
{
    const char *name=css_property_name(shorthand);HtmlBuffer out={0},text={0};
    OK(css_computed_serialize(style,(AsterStringView){name,strlen(name)},NULL,NULL,&out));CHECK(out.length);
    CHECK(html_buffer_append(a,&text,name,strlen(name)) && html_buffer_append(a,&text,":",1) && html_buffer_append(a,&text,out.data,out.length));
    CssComputed *copy=compute(a,html_string(&text),NULL);CssProperty properties[CSS_LONGHAND_COUNT];size_t count=css_property_longhands(shorthand,properties);
    for(size_t i=0;i<count;++i){const char *p=css_property_name(properties[i]);HtmlBuffer left={0},right={0};
        OK(css_computed_serialize(style,(AsterStringView){p,strlen(p)},NULL,NULL,&left));
        OK(css_computed_serialize(copy,(AsterStringView){p,strlen(p)},NULL,NULL,&right));
        if(strcmp(html_string(&left),html_string(&right)))fprintf(stderr,"roundtrip %s => %s: %s != %s\n",name,html_string(&out),html_string(&left),html_string(&right));
        CHECK(!strcmp(html_string(&left),html_string(&right)));html_buffer_free(a,&left);html_buffer_free(a,&right);}
    css_computed_destroy(copy);html_buffer_free(a,&text);html_buffer_free(a,&out);
}
static void shorthands(Aster *a,TestMemory *memory)
{
    CssComputed *s=compute(a,"transition:OPACITY 100ms ease-in -50ms, 2s UnknownProp;animation:1s Fade, calc(-1s) ease 100ms 2 reverse both paused Spin",NULL);
    serialized(s,"transition-property","opacity, UnknownProp");serialized(s,"transition-duration","0.1s, 2s");
    serialized(s,"transition-delay","-0.05s, 0s");serialized(s,"animation-name","Fade, Spin");
    serialized(s,"animation-duration","1s, 0s");serialized(s,"animation-iteration-count","1, 2");
    serialized(s,"animation-play-state","running, paused");roundtrip(a,s,CSS_TRANSITION);roundtrip(a,s,CSS_ANIMATION);css_computed_destroy(s);
    const char *names[]={"ease","linear","normal","reverse","alternate","alternate-reverse","none","forwards","backwards","both","running","paused","infinite","Hello world","","inherit","initial"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i){char css[256];snprintf(css,sizeof(css),"animation:1s \"%s\"",names[i]);s=compute(a,css,NULL);roundtrip(a,s,CSS_ANIMATION);css_computed_destroy(s);}
    s=compute(a,"transition:linear ease 1s;animation:3s none backwards",NULL);
    serialized(s,"transition-property","ease");serialized(s,"transition-timing-function","linear");
    serialized(s,"animation-name","backwards");serialized(s,"animation-fill-mode","none");roundtrip(a,s,CSS_TRANSITION);roundtrip(a,s,CSS_ANIMATION);css_computed_destroy(s);
    s=compute(a,"--motion:1s Fade, 2s Spin;animation:var(--motion);animation-duration:300ms,400ms;transition:opacity 1s;transition:-1s -2s transform",NULL);
    serialized(s,"animation-name","Fade, Spin");serialized(s,"animation-duration","0.3s, 0.4s");serialized(s,"transition-property","opacity");roundtrip(a,s,CSS_ANIMATION);css_computed_destroy(s);
    s=compute(a,"animation:2s Fade;animation:var(--missing)",NULL);CHECK(!s->motion);css_computed_destroy(s);
    s=compute(a,"animation:-1s Fade;transition:-2s 300ms opacity",NULL);
    serialized(s,"animation-name","Fade");serialized(s,"animation-duration","0s");serialized(s,"animation-delay","-1s");
    serialized(s,"transition-duration","0.3s");serialized(s,"transition-delay","-2s");roundtrip(a,s,CSS_ANIMATION);roundtrip(a,s,CSS_TRANSITION);css_computed_destroy(s);
    s=compute(a,"animation-name:a,b;animation-duration:1s;transition-property:opacity;transition-duration:1s,2s",NULL);
    serialized(s,"animation","");serialized(s,"transition","");css_computed_destroy(s);
    /* Exercise the same entry serializer used by the enabled CSSOM bindings. */
    const char *value="100ms Fade, 2s ease 1s 3 reverse both paused Spin";CssSyntax syntax={0};
    OK(css_tokenize(a,value,strlen(value),false,&syntax));CssExpansion expansion;size_t calls=memory->calls;
    CHECK(css_expand(CSS_ANIMATION,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&expansion));CHECK(memory->calls==calls && expansion.count==8);
    CssValueArena arena={.syntax=syntax};CssDeclarationBlock block={.owner=a};HtmlBuffer parts[8]={0};
    for(size_t i=0;i<8;++i){CssBlockEntry entry={.arena=&arena,.assignment=expansion.entries[i]};OK(css_entry_serialize(&block,&entry,false,&parts[i]));}
    CHECK(!strcmp(html_string(&parts[0]),"Fade, Spin"));CHECK(!strcmp(html_string(&parts[1]),"100ms, 2s"));
    size_t baseline=memory->bytes,required=0;
    for(size_t fail=0;;++fail){HtmlBuffer out={0};size_t start=memory->calls;memory->fail_at=fail?start+fail:0;
        AsterStatus status=css_motion_join(a,CSS_ANIMATION,parts,8,&out);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-start;}else CHECK(status==ASTER_NOMEM);
        html_buffer_free(a,&out);CHECK(memory->bytes==baseline);if(fail==required)break;}
    for(size_t i=0;i<8;++i)html_buffer_free(a,&parts[i]);css_syntax_destroy(&syntax);
    puts("Motion shorthand projection, ambiguity, roundtrip, variable override and serialization OOM verified");
}
static void styles(Aster *a)
{
    CssComputed *empty=compute(a,"",NULL);CHECK(!empty->motion);
    CssComputed *initial=compute(a,"transition-duration:0ms;animation-name:none;animation-timing-function:ease;animation-direction:normal;animation-fill-mode:none;animation-iteration-count:1;animation-play-state:running",NULL);
    CHECK(!initial->motion);serialized(initial,"animation-delay","0s");serialized(initial,"transition-property","all");
    CssComputed *parent=compute(a,"font-size:20px;--duration:100ms, 2s;transition-duration:var(--duration);transition-delay:-100ms,1s;transition-property:OPACITY, --Custom, UnknownProp;"
        "animation-name:Spin,\"none\",none;animation-duration:calc(-1s),calc(1em / 1px * 1s);animation-timing-function:steps(4,start),cubic-bezier(.2,calc(1em / 1px),.8,1);"
        "animation-iteration-count:2.5,infinite;animation-direction:alternate-reverse,normal;animation-fill-mode:both,backwards;animation-play-state:paused,running",NULL);
    CHECK(parent->motion);serialized(parent,"transition-duration","0.1s, 2s");serialized(parent,"transition-delay","-0.1s, 1s");
    serialized(parent,"transition-property","opacity, --Custom, UnknownProp");serialized(parent,"animation-name","Spin, \"none\", none");
    serialized(parent,"animation-duration","0s, 20s");serialized(parent,"animation-timing-function","steps(4, start), cubic-bezier(0.2, 20, 0.8, 1)");
    serialized(parent,"animation-iteration-count","2.5, infinite");serialized(parent,"animation-direction","alternate-reverse, normal");
    serialized(parent,"animation-fill-mode","both, backwards");serialized(parent,"animation-play-state","paused, running");
    CssComputed *child=compute(a,"font-size:10px;animation-duration:inherit;animation-name:inherit;transition-duration:unset",parent);
    CHECK(child->motion->values[CSS_ANIMATION_NAME-CSS_CORE_PROPERTY_COUNT]==parent->motion->values[CSS_ANIMATION_NAME-CSS_CORE_PROPERTY_COUNT]);
    CssMotionList *durations=child->motion->values[CSS_ANIMATION_DURATION-CSS_CORE_PROPERTY_COUNT];
    CHECK(css_motion_count(durations)==2 && css_motion_number(durations,CSS_ANIMATION_DURATION,3)==20e9);
    css_computed_destroy(parent);serialized(child,"animation-name","Spin, \"none\", none");serialized(child,"animation-duration","0s, 20s");serialized(child,"transition-duration","0s");
    CssComputed *reset=compute(a,"animation-name:go;animation-duration:1s;all:initial",child);CHECK(!reset->motion);
    css_computed_destroy(reset);css_computed_destroy(child);css_computed_destroy(initial);css_computed_destroy(empty);
    parent=compute(a,"opacity:.5!important;transform:var(--missing)!important;color:inherit!important;background-color:blue",NULL);
    CHECK(parent->animation_important==7);
    child=compute(a,"opacity:inherit;transform:inherit;color:inherit",parent);CHECK(!child->animation_important);
    css_computed_destroy(child);css_computed_destroy(parent);
    printf("Sparse motion lists: computed style %zu bytes, optional block %zu bytes, sharing/reset/destruction verified\n",sizeof(CssComputed),sizeof(CssMotionStyle));
}
static void failures(Aster *a,TestMemory *memory)
{
    const char *text="transition:opacity 1s,transform 2s;animation:a 1s steps(4,start) infinite,\"b\" 2s ease infinite";
    CssSheet *sheet;OK(css_declarations_parse(a,text,strlen(text),&sheet));CssCascade *cascade;OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result;OK(css_cascade_resolve(cascade,NULL,&result));CssComputeEnvironment env={.width=800,.height=480};
    CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    size_t baseline=memory->bytes,required=0;
    for(size_t fail=0;;++fail){
        size_t start=memory->calls;memory->fail_at=fail?start+fail:0;CssComputed *style=NULL;
        AsterStatus status=css_computed_create(a,result,NULL,initial,&env,&style);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-start;}else CHECK(status==ASTER_NOMEM && !style);
        css_computed_destroy(style);CHECK(memory->bytes==baseline);if(fail==required)break;
    }
    CssComputed *parent;OK(css_computed_create(a,result,NULL,initial,&env,&parent));
    const char *inherit="animation-name:inherit;animation-timing-function:inherit;transition-duration:inherit";
    CssSheet *child_sheet;OK(css_declarations_parse(a,inherit,strlen(inherit),&child_sheet));css_cascade_reset(cascade);
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&child_sheet->syntax,child_sheet->declarations,child_sheet->declaration_count,0,false));
    CssCascadeResult *child_result;OK(css_cascade_resolve(cascade,parent->variables,&child_result));baseline=memory->bytes;
    for(size_t fail=0;;++fail){
        size_t start=memory->calls;memory->fail_at=fail?start+fail:0;CssComputed *child=NULL;
        AsterStatus status=css_computed_create(a,child_result,parent,initial,&env,&child);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-start;}else CHECK(status==ASTER_NOMEM && !child);
        css_computed_destroy(child);CHECK(memory->bytes==baseline);if(fail==required)break;
    }
    serialized(parent,"animation-name","a, b");
    const char *props[]={"animation-name","animation-timing-function","transition-duration","animation","transition"};
    for(size_t i=0;i<sizeof(props)/sizeof(*props);++i)for(size_t fail=0;;++fail){
        HtmlBuffer out={0};size_t start=memory->calls;memory->fail_at=fail?start+fail:0;
        AsterStatus status=css_computed_serialize(parent,(AsterStringView){props[i],strlen(props[i])},NULL,NULL,&out);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-start;}else CHECK(status==ASTER_NOMEM);
        html_buffer_free(a,&out);CHECK(memory->bytes==baseline);if(fail==required)break;
    }
    css_computed_destroy(parent);css_cascade_result_destroy(child_result);css_sheet_destroy(child_sheet);
    css_computed_destroy(initial);css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);
    puts("Sparse motion construction, inherited-reference and serialization allocation failures cleaned");
}
static void specified(Aster *a,const char *name,const char *text,const char *target)
{
    CssSyntax syntax={0};OK(css_tokenize(a,text,strlen(text),false,&syntax));
    CssProperty source=css_property_find((AsterStringView){name,strlen(name)}),p=css_property_find((AsterStringView){target,strlen(target)});
    CssExpansion expansion;HtmlBuffer out={0},parts[8]={0};
    if(css_expand(source,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&expansion)){
        CHECK(expansion.count<=8);CssValueArena arena={.syntax=syntax};CssDeclarationBlock block={.owner=a};
        for(size_t i=0;i<expansion.count;++i){CssBlockEntry entry={.arena=&arena,.assignment=expansion.entries[i]};
            OK(css_entry_serialize(&block,&entry,false,&parts[i]));
            if(entry.assignment.property==p)CHECK(html_buffer_append(a,&out,html_string(&parts[i]),parts[i].length));}
        if(p==source && p>=CSS_LONGHAND_COUNT){
            if(css_wide(&syntax,(CssRange){0,(uint32_t)syntax.count-1}))CHECK(html_buffer_append(a,&out,html_string(&parts[0]),parts[0].length));
            else OK(css_motion_join(a,p,parts,expansion.count,&out));}
    }
    puts(html_string(&out));html_buffer_free(a,&out);for(size_t i=0;i<8;++i)html_buffer_free(a,&parts[i]);css_syntax_destroy(&syntax);
}
static void modern_color_transition(Aster *owner)
{
    CssComputed *left=compute(owner,"color:oklab(60% none 0.04 / 50%)",NULL);
    CssComputed *right=compute(owner,"color:oklch(80% 0.2 180)",NULL);
    CssComputedValue midpoint;
    CHECK(css_motion_interpolate(&left->values[CSS_COLOR],&right->values[CSS_COLOR],0.5,&midpoint));
    CHECK(midpoint.keyword==CSS_OKLAB && midpoint.modifier==0);
    CHECK(fabs(midpoint.data.color[0]-0.73333333)<1e-6);
    CHECK(fabs(midpoint.data.color[1]+0.2)<1e-6);
    CHECK(fabs(midpoint.data.color[2]-0.01333333)<1e-6);
    CHECK(midpoint.data.color[3]==0.75f);
    css_computed_destroy(left);
    css_computed_destroy(right);
}

int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    if(argc==5 && !strcmp(argv[1],"--specified"))specified(a,argv[2],argv[3],argv[4]);
    else if(argc==3){CssComputed *s=compute(a,argv[1],NULL);HtmlBuffer out={0};OK(css_computed_serialize(s,(AsterStringView){argv[2],strlen(argv[2])},NULL,NULL,&out));puts(html_string(&out));html_buffer_free(a,&out);css_computed_destroy(s);}
    else{CHECK(argc==1);modern_color_transition(a);grammar(a);styles(a);shorthands(a,&memory);failures(a,&memory);}
    aster_destroy(a);CHECK(memory.bytes==0 && memory.blocks==0);return 0;
}
