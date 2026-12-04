/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "style.h"
#include "../src/css/supports.h"
#include "test_memory.h"
#include <math.h>
static const CssComputeEnvironment environment={.width=800,.height=480,.initial_font_size=16};
static AsterStatus compute(Aster *a,const char *text,const CssComputed *parent,const CssComputed *initial,CssComputed **out)
{
    *out=NULL;CssSheet *sheet=NULL;CssCascade *cascade=NULL;CssCascadeResult *result=NULL;
    AsterStatus status=css_declarations_parse(a,text,strlen(text),&sheet);
    if(status==ASTER_OK)status=css_cascade_create(a,&cascade);
    if(status==ASTER_OK)status=css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false);
    if(status==ASTER_OK)status=css_cascade_resolve(cascade,parent?parent->variables:NULL,&result);
    if(status==ASTER_OK)status=css_computed_create(a,result,parent,initial,&environment,out);
    css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);return status;
}
static void serialized(const CssComputed *s,const char *property,const char *expected)
{
    HtmlBuffer out={0};OK(css_computed_serialize(s,(AsterStringView){property,strlen(property)},NULL,NULL,&out));
    if(strcmp(html_string(&out),expected))fprintf(stderr,"%s expected %s got %s\n",property,expected,html_string(&out));
    CHECK(!strcmp(html_string(&out),expected));html_buffer_free(s->owner,&out);
}
static void behavior(Aster *a,CssComputed *initial)
{
    CHECK(!initial->svg);serialized(initial,"fill","rgb(0, 0, 0)");serialized(initial,"stroke","none");
    serialized(initial,"stroke-width","1px");serialized(initial,"clip-path","none");
    CssComputed *parent=NULL,*child=NULL,*grandchild=NULL;
    OK(compute(a,"fill:currentColor;stroke:url('#paint') currentColor;color:red;stroke-width:2em;font-size:20px;fill-opacity:40%",NULL,initial,&parent));
    CHECK(parent->svg);serialized(parent,"fill","rgb(255, 0, 0)");serialized(parent,"stroke","url(\"#paint\") rgb(255, 0, 0)");
    serialized(parent,"stroke-width","40px");serialized(parent,"fill-opacity","0.4");
    OK(compute(a,"color:blue;font-size:10px",parent,initial,&child));CHECK(child->svg==parent->svg);
    serialized(child,"fill","rgb(0, 0, 255)");serialized(child,"stroke","url(\"#paint\") rgb(0, 0, 255)");serialized(child,"stroke-width","40px");
    OK(compute(a,"fill:initial;stroke:initial;stroke-width:initial;fill-opacity:initial",child,initial,&grandchild));CHECK(!grandchild->svg);
    css_computed_destroy(grandchild);css_computed_destroy(parent);serialized(child,"stroke","url(\"#paint\") rgb(0, 0, 255)");css_computed_destroy(child);
    OK(compute(a,"fill:red;stop-color:green;stop-opacity:.3;clip-path:url(#cut)",NULL,initial,&parent));
    OK(compute(a,"",parent,initial,&child));CHECK(child->svg && child->svg!=parent->svg);
    serialized(child,"fill","rgb(255, 0, 0)");serialized(child,"stop-color","rgb(0, 0, 0)");serialized(child,"stop-opacity","1");serialized(child,"clip-path","none");
    OK(compute(a,"stop-color:inherit;stop-opacity:inherit;clip-path:inherit",parent,initial,&grandchild));CHECK(grandchild->svg==parent->svg);
    css_computed_destroy(grandchild);css_computed_destroy(child);css_computed_destroy(parent);
    OK(compute(a,"fill:rgb(20 40 60 / 50%);fill-opacity:200%;stroke-opacity:-1;stop-opacity:calc(50% + .1);stroke-width:calc(50% + 2em);stroke-miterlimit:calc(.2)",NULL,initial,&child));
    serialized(child,"fill","rgba(20, 40, 60, 0.5)");serialized(child,"fill-opacity","1");serialized(child,"stroke-opacity","0");serialized(child,"stop-opacity","1");
    serialized(child,"stroke-width","calc(50% + 32px)");CHECK(css_computed_length(child,CSS_STROKE_WIDTH,100,0)==82);serialized(child,"stroke-miterlimit","0.2");css_computed_destroy(child);
    OK(compute(a,"opacity:calc(50% + .1);stop-opacity:calc(50% + 10%);fill-opacity:calc(.2 + .3)",NULL,initial,&child));
    serialized(child,"opacity","1");serialized(child,"stop-opacity","0.6");serialized(child,"fill-opacity","0.5");css_computed_destroy(child);
    OK(compute(a,"stroke-width:3;stroke-linecap:round;stroke-linejoin:bevel;fill-rule:evenodd;clip-rule:evenodd",NULL,initial,&child));
    serialized(child,"stroke-width","3px");CHECK(css_computed_keyword(child,CSS_STROKE_LINECAP,"round"));serialized(child,"stroke-linejoin","bevel");css_computed_destroy(child);
    OK(compute(a,"--paint:url('#a') currentColor;fill:var(--paint);stroke-width:var(--missing,2px);color:#123456",NULL,initial,&parent));
    serialized(parent,"fill","url(\"#a\") rgb(18, 52, 86)");serialized(parent,"stroke-width","2px");
    OK(compute(a,"fill:var(--missing);color:green",parent,initial,&child));serialized(child,"fill","url(\"#a\") rgb(0, 128, 0)");css_computed_destroy(child);
    OK(compute(a,"all:initial",parent,initial,&child));CHECK(!child->svg);css_computed_destroy(child);css_computed_destroy(parent);
    /* Reject unsupported/invalid grammar while retaining earlier valid values. */
    OK(compute(a,"fill:red;fill:url(#a) url(#b);fill:context-fill;stroke-width:2px;stroke-width:-1;stroke-miterlimit:3;stroke-miterlimit:.5;clip-path:url(#a);clip-path:url(#b) red",NULL,initial,&child));
    serialized(child,"fill","rgb(255, 0, 0)");serialized(child,"stroke-width","2px");serialized(child,"stroke-miterlimit","0.5");serialized(child,"clip-path","url(\"#a\")");css_computed_destroy(child);
    bool supported=false;OK(css_supports_property(a,(AsterStringView){"fill",4},(AsterStringView){"red",3},&supported));CHECK(supported);
    /* Appending an optional property family must not widen animation resets. */
    OK(compute(a,"fill:red;stroke:blue;animation:none;transition:none",NULL,initial,&child));
    serialized(child,"fill","rgb(255, 0, 0)");serialized(child,"stroke","rgb(0, 0, 255)");
    CssProperty animation[CSS_PHYSICAL_COUNT];size_t count=css_property_longhands(CSS_ANIMATION,animation);
    CHECK(count==(size_t)(CSS_MOTION_PROPERTY_END-CSS_ANIMATION_NAME));
    for(size_t i=0;i<count;++i)CHECK(animation[i]>=CSS_ANIMATION_NAME && animation[i]<CSS_MOTION_PROPERTY_END);
    css_computed_destroy(child);
}
static void sparse(Aster *a,CssComputed *initial)
{
    CssComputed *nodes[500]={0};size_t base=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<500;++i){OK(css_computed_create(a,NULL,initial,initial,&environment,nodes+i));CHECK(!nodes[i]->svg);}
    size_t plain=aster_memory_stats(a).live_bytes-base;
    for(unsigned i=0;i<500;++i)css_computed_destroy(nodes[i]);CHECK(aster_memory_stats(a).live_bytes==base);
    CssComputed *parent;OK(compute(a,"fill:currentColor;stroke:url(#a) blue;stroke-width:5px",NULL,initial,&parent));
    base=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<500;++i){OK(css_computed_create(a,NULL,parent,initial,&environment,nodes+i));CHECK(nodes[i]->svg==parent->svg);}
    CHECK(aster_memory_stats(a).live_bytes-base==plain);
    for(unsigned i=0;i<500;++i)css_computed_destroy(nodes[i]);css_computed_destroy(parent);
    printf("plain_html_nodes=500 svg_blocks=0 inherited_nodes=500 svg_blocks_shared=1 computed_struct=%zu svg_struct=%zu\n",sizeof(CssComputed),sizeof(SvgComputedStyle));
}
static void faults(Aster *a,TestMemory *memory,CssComputed *initial)
{
    const char *source="fill:url('#gradient') currentColor;stroke:url(#missing) rgba(10,20,30,.5);clip-path:url('#clip');stroke-width:calc(50% + 3em);transition:opacity 1s;animation-name:test";
    CssComputed *parent;OK(compute(a,"color:blue;fill:red;stop-opacity:.4",NULL,initial,&parent));
    size_t base=aster_memory_stats(a).live_bytes,reached=0;
    for(size_t fail=1;fail<3000;++fail){
        memory->fail_at=memory->calls+fail;CssComputed *child=NULL;AsterStatus status=compute(a,source,parent,initial,&child);
        bool injected=memory->calls>=memory->fail_at;memory->fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!child);
        css_computed_destroy(child);CHECK(aster_memory_stats(a).live_bytes==base);
        if(!injected){reached=fail-1;break;}
    }
    CHECK(reached);css_computed_destroy(parent);printf("svg_style_failure_positions=%zu recovered\n",reached);
}
int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=aster_memory_stats(a).live_bytes;
    CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&environment,&initial));
    if(argc==4 && !strcmp(argv[1],"--compute")){
        CssComputed *parent=NULL,*child=NULL;
        OK(compute(a,argv[2],NULL,initial,&parent));OK(compute(a,argv[3],parent,initial,&child));
        for(CssProperty p=CSS_SVG_PROPERTY_BEGIN;p<CSS_PHYSICAL_COUNT;++p){
            const char *name=css_property_name(p);HtmlBuffer value={0};
            OK(css_computed_serialize(child,(AsterStringView){name,strlen(name)},NULL,NULL,&value));
            printf("%s\t%s\n",name,html_string(&value));html_buffer_free(a,&value);
        }
        css_computed_destroy(child);css_computed_destroy(parent);
    }else {CHECK(argc==1);behavior(a,initial);sparse(a,initial);faults(a,&memory,initial);}
    css_computed_destroy(initial);
    CHECK(aster_memory_stats(a).live_bytes==baseline);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
