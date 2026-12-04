/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed_store.h"
#include "document_style_internal.h"
#include "test_memory.h"
#include <math.h>
static const CssComputeEnvironment env={.width=800,.height=480};
static CssComputed *make(Aster *a,const char *source,const CssComputed *initial)
{
    CssSheet *sheet;OK(css_declarations_parse(a,source,strlen(source),&sheet));CssCascade *cascade;
    OK(css_cascade_create(a,&cascade));OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result;OK(css_cascade_resolve(cascade,NULL,&result));CssComputed *s;
    OK(css_computed_create(a,result,NULL,initial,&env,&s));css_cascade_result_destroy(result);css_cascade_destroy(cascade);css_sheet_destroy(sheet);return s;
}
static AsterNode *find(AsterDocument *d,const char *id)
{
    for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView value=aster_node_attribute(n,"id",NULL);
        if(value.length==strlen(id) && !memcmp(value.data,id,value.length))return n;}
    CHECK(false);return NULL;
}
static const CssComputed *get(CssDocumentStyle *styles,AsterNode *node)
{const CssComputed *s;OK(css_document_style_get(styles,node,&s));return s;}
static void document_isolation(Aster *a,TestMemory *memory)
{
    AsterDocument *d;OK(aster_document_create(a,&d));AsterHTMLParser *parser;
    OK(aster_html_parser_create(d,NULL,NULL,&parser));
    const char html[]="<!doctype html><style>"
        ".box{width:20px;color:red;background-color:currentColor}.kid{background-color:inherit}"
        "@keyframes ink{from{color:red}to{color:blue}}.run{animation:ink 2s linear both}"
        "</style><div id=one class=box><span id=kid1 class=kid>A</span></div>"
        "<div id=two class=box><span id=kid2 class=kid>A</span></div>"
        "<div id=flat1 class=box></div><div id=flat2 class=box></div>";
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    CssDocumentStyle *styles;OK(css_document_style_create(d,&env,&styles));OK(css_document_style_flush_at(styles,1));
    AsterNode *one=find(d,"one"),*two=find(d,"two"),*kid1=find(d,"kid1"),*kid2=find(d,"kid2");
    const CssComputed *first=get(styles,one),*second=get(styles,two);
    CHECK(first!=second && first->values==second->values);
    CHECK(get(styles,kid1)->values==get(styles,kid2)->values);
    OK(aster_node_set_attribute(one,"class","box run",7));OK(css_document_style_flush_at(styles,1));
    first=get(styles,one);second=get(styles,two);
    CHECK(first->values!=second->values);CssMotionMask changed;bool structural;
    size_t calls=memory->calls;
    for(unsigned i=1;i<=500;++i)OK(css_document_style_tick(styles,1+(uint64_t)i*1000000,&changed,&structural));
    CHECK(memory->calls==calls);
    CHECK(fabs(first->values[CSS_COLOR].data.color[0]-.75)<.0001);
    CHECK(second->values[CSS_COLOR].data.color[0]==1 && second->values[CSS_COLOR].data.color[2]==0);
    CHECK(fabs(get(styles,kid1)->values[CSS_BACKGROUND_COLOR].data.color[2]-.25)<.0001);
    CHECK(get(styles,kid2)->values[CSS_BACKGROUND_COLOR].data.color[2]==0);
    CHECK(get(styles,find(d,"flat1"))->values==get(styles,find(d,"flat2"))->values);
    OK(aster_node_set_attribute(one,"class","box",3));OK(css_document_style_flush_at(styles,500000001));
    CHECK(get(styles,one)->values==get(styles,two)->values);
    OK(aster_document_destroy(d));
    puts("PASS: equal sibling tables, animated inheritance isolation, static sibling sharing, 500 allocation-free ticks and re-sharing after cancellation");
}
int main(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=memory.bytes;
    CssComputed *initial;OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));CssValuePool pool={0};
    const char *source="color:red;width:20px;border-radius:4px 5px / 6px 7px;font-family:Demo;content:'label'";
    CssComputed *one=make(a,source,initial),*two=make(a,source,initial);
    CHECK(one->values!=two->values && one->values[CSS_FONT_FAMILY].data.text!=two->values[CSS_FONT_FAMILY].data.text);
    size_t private_bytes=memory.bytes;css_computed_intern(one,&pool);css_computed_intern(two,&pool);
    CHECK(one->values==two->values && pool.count==1 && private_bytes-memory.bytes>1800);
    size_t saved=private_bytes-memory.bytes;one->metrics.ex=12;two->metrics.ex=18;
    one->animation_inherited=1;two->animation_inherited=2;
    const CssComputedValue *shared=one->values;size_t held=memory.bytes;
    memory.fail_at=memory.calls+1;CHECK(css_computed_make_writable(two)==ASTER_NOMEM);memory.fail_at=0;
    CHECK(two->values==shared && one->values==shared && memory.bytes==held && pool.count==1);
    OK(css_computed_make_writable(two));CssComputedValue *values=css_computed_mutable_values(two);
    values[CSS_COLOR]=(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.data.color={0,0,1,1}};
    values[CSS_WIDTH].data.number=40;css_computed_intern(two,&pool);
    CHECK(pool.count==2 && one->values[CSS_WIDTH].data.number==20 && two->values[CSS_WIDTH].data.number==40);
    CHECK(one->values[CSS_COLOR].data.color[0]==1 && two->values[CSS_COLOR].data.color[2]==1);
    CHECK(one->metrics.ex==12 && two->metrics.ex==18 && one->animation_inherited==1 && two->animation_inherited==2);
    /* A single-reference entry is removed before in-place edits, then can
     * merge again. The weak index never retains an otherwise unused table. */
    size_t calls=memory.calls;OK(css_computed_make_writable(two));CHECK(memory.calls==calls && pool.count==1);
    values=css_computed_mutable_values(two);values[CSS_COLOR]=one->values[CSS_COLOR];values[CSS_WIDTH]=one->values[CSS_WIDTH];
    css_computed_intern(two,&pool);CHECK(pool.count==1 && one->values==two->values && memory.bytes==held);
    css_value_pool_clear(&pool);CHECK(!pool.count && one->values==two->values);
    OK(css_computed_make_writable(one));css_computed_mutable_values(one)[CSS_WIDTH].data.number=33;
    CHECK(two->values[CSS_WIDTH].data.number==20);css_computed_destroy(one);css_computed_destroy(two);CHECK(!pool.count);
    /* Identical property tables do not merge custom-property environments. */
    one=make(a,"--label:one;color:green",initial);two=make(a,"--label:two;color:green",initial);
    css_computed_intern(one,&pool);css_computed_intern(two,&pool);CHECK(one->values==two->values && one->variables!=two->variables);
    HtmlBuffer x={0},y={0};OK(css_computed_serialize(one,(AsterStringView){"--label",7},NULL,NULL,&x));
    OK(css_computed_serialize(two,(AsterStringView){"--label",7},NULL,NULL,&y));CHECK(strcmp(html_string(&x),html_string(&y)));
    html_buffer_free(a,&x);html_buffer_free(a,&y);css_computed_destroy(one);CHECK(pool.count==1);css_computed_destroy(two);CHECK(!pool.count);
    /* The evaluator's last percentage basis does not participate in identity. */
    one=make(a,"width:clamp(12px, 50% + 10px, 300px)",initial);
    two=make(a,"width:clamp(12px, 50% + 10px, 300px)",initial);
    CHECK(one->values[CSS_WIDTH].kind==CSS_COMPUTED_EXPRESSION);
    CHECK(css_computed_length(one,CSS_WIDTH,100,0)==60 && css_computed_length(two,CSS_WIDTH,400,0)==210);
    CHECK(css_computed_value_equal(one->values+CSS_WIDTH,two->values+CSS_WIDTH));
    css_computed_intern(one,&pool);css_computed_intern(two,&pool);
    CHECK(one->values==two->values && css_computed_length(one,CSS_WIDTH,800,0)==300);
    css_computed_destroy(one);css_computed_destroy(two);CHECK(!pool.count);
    /* A transient current width is not an equality key for expressions. */
    one=make(a,"width:calc(50% + 10px)",initial);two=make(a,"width:calc(25% + 60px)",initial);
    css_computed_intern(one,&pool);css_computed_intern(two,&pool);CHECK(one->values!=two->values);
    CHECK(css_computed_length(one,CSS_WIDTH,200,0)==css_computed_length(two,CSS_WIDTH,200,0));
    CHECK(css_computed_length(one,CSS_WIDTH,400,0)!=css_computed_length(two,CSS_WIDTH,400,0));
    css_computed_destroy(one);css_computed_destroy(two);CHECK(!pool.count);
    css_value_pool_clear(&pool);css_computed_destroy(initial);CHECK(memory.bytes==baseline);
    document_isolation(a,&memory);CHECK(memory.bytes==baseline);
    OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
    printf("PASS: table sharing saved=%zu; COW isolation, OOM rollback, weak ownership, metadata and expression independence\n",saved);
    return 0;
}
