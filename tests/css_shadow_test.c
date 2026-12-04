/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shadow.h"
#include "computed.h"
#include "computed_store.h"
#include "test_memory.h"
static CssComputed *initial;
static CssComputed *compute(Aster *a,const char *body,const CssComputed *parent)
{
    char source[4096];int n=snprintf(source,sizeof(source),"*{%s}",body);CHECK(n>0&&(size_t)n<sizeof(source));
    CssSheet *sheet;OK(css_sheet_parse(a,source,(size_t)n,&sheet));CssCascade *cascade;OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result;OK(css_cascade_resolve(cascade,parent?parent->variables:NULL,&result));
    CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16,.root_font_size=16};CssComputed *out;
    OK(css_computed_create(a,result,parent,initial,&env,&out));css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);return out;
}
static void serialized(const CssComputed *s,const char *want)
{HtmlBuffer out={0};OK(css_computed_serialize(s,(AsterStringView){"box-shadow",10},NULL,NULL,&out));
 if(strcmp(html_string(&out),want))fprintf(stderr,"want=%s actual=%s\n",want,html_string(&out));CHECK(!strcmp(html_string(&out),want));html_buffer_free(s->owner,&out);}
static void syntax(Aster *a)
{
    const char *valid[]={"none","1px 2px","0 0 red","inset blue 1em -2px 3px -4px","1px 2px 3px 4px red inset","1px 2px,rgba(10,20,30,.5) 2em -3vh calc(1px - 10px)","currentColor calc(1em + 2px) -2px"};
    const char *invalid[]={"","1px","red","inset","1px 2px -1px","1px 2px 3px 4px 5px","red blue 1px 2px","inset 1px 2px inset","1px red 2px","1px 2px red 3px","1px inset 2px","none,1px 2px","1px 2px,","1% 2px","1px 2px 3%","1deg 2px","1px 2px / 3px","auto","1px 2px none","1px 2px 2"};
    for(unsigned group=0;group<2;++group){const char *const *items=group?invalid:valid;size_t count=group?sizeof(invalid)/sizeof(*invalid):sizeof(valid)/sizeof(*valid);
        for(size_t i=0;i<count;++i){CssSyntax s={0};OK(css_tokenize(a,items[i],strlen(items[i]),false,&s));bool value=css_shadow_valid(&s,(CssRange){0,(uint32_t)s.count-1});
            if(value!=(group==0))fprintf(stderr,"shadow syntax: %s accepted=%d\n",items[i],value);CHECK(value==(group==0));css_syntax_destroy(&s);}}
}
static void values(Aster *a)
{
    CssComputed *s=compute(a,"font-size:20px;color:blue;--s:inset 1em -2px 3px -4px;box-shadow:var(--s),rgba(255,0,0,.5) 0 0 calc(2px - 4px)",NULL);
    CHECK(s->values[CSS_BOX_SHADOW].kind==CSS_COMPUTED_SHADOW);CssShadowList *list=s->values[CSS_BOX_SHADOW].data.shadow;
    CHECK(list->count==2&&list->items[0].inset&&list->items[0].current_color&&list->items[0].lengths[0]==20&&list->items[0].lengths[3]==-4);
    CHECK(!list->items[1].inset&&list->items[1].lengths[2]==0);
    serialized(s,"rgb(0, 0, 255) 20px -2px 3px -4px inset, rgba(255, 0, 0, 0.5) 0px 0px 0px 0px");
    CssComputed *child=compute(a,"font-size:10px;color:red;box-shadow:inherit",s);css_computed_destroy(s);
    serialized(child,"rgb(255, 0, 0) 20px -2px 3px -4px inset, rgba(255, 0, 0, 0.5) 0px 0px 0px 0px");
    s=compute(a,"box-shadow:initial",child);serialized(s,"none");css_computed_destroy(s);
    s=compute(a,"box-shadow:2px 3px red;box-shadow:1px 2px -3px",NULL);serialized(s,"rgb(255, 0, 0) 2px 3px 0px 0px");css_computed_destroy(s);css_computed_destroy(child);
    CssComputed *x=compute(a,"box-shadow:2px 3px",NULL),*y=compute(a,"box-shadow:currentcolor 2px 3px",NULL);
    CHECK(css_shadow_equal(x->values[CSS_BOX_SHADOW].data.shadow,y->values[CSS_BOX_SHADOW].data.shadow));
    CssValuePool pool={0};css_computed_intern(x,&pool);css_computed_intern(y,&pool);CHECK(x->value_block==y->value_block);
    css_computed_destroy(x);css_computed_destroy(y);css_value_pool_clear(&pool);
}
static void failures(Aster *a,TestMemory *m)
{
    CssSyntax syntax={0};const char *source="inset red 1em -2px 3px 4px,1px 2px currentcolor";
    OK(css_tokenize(a,source,strlen(source),false,&syntax));CssRange r={0,(uint32_t)syntax.count-1};CssNumericContext ctx={.font_size=20};
    size_t stable=m->bytes,required=0;
    for(size_t offset=0;offset<=required+1;++offset){CssShadowList *list=NULL;size_t begin=m->calls;m->fail_at=offset?begin+offset:0;
        AsterStatus status=css_shadow_compute(a,&syntax,r,&ctx,&list);bool injected=offset&&m->calls>=m->fail_at;m->fail_at=0;
        if(!offset)required=m->calls-begin;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!list);
        css_shadow_release(list);CHECK(m->bytes==stable);
    }
    css_syntax_destroy(&syntax);printf("shadow list allocation failures covered=%zu\n",required);
}
int main(void)
{TestMemory m={0};Aster *a=test_instance(&m);CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16};OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
 size_t base=m.bytes;syntax(a);failures(a,&m);
 for(unsigned i=0;i<100;++i){values(a);CHECK(m.bytes==base);}css_computed_destroy(initial);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
 puts("PASS box-shadow syntax, variables, computed units, currentColor/inheritance, serialization, interning and failure cleanup");return 0;}
