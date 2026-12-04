/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "selector_internal.h"
#include "dom_internal.h"
#include "test_memory.h"
#include "../src/svg/instance.h"
static AsterNode *id(AsterDocument *d,const char *name)
{
    for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView v=aster_node_attribute(n,"id",NULL);
        if(v.length==strlen(name) && !memcmp(v.data,name,v.length))return n;}
    CHECK(false);return NULL;
}
static uint32_t hover(void *context,const AsterNode *node){(void)context;(void)node;return ASTER_STATE_HOVER;}
static void match(Aster *a,AsterNode *n,const CssSelectorTree *tree,const char *source,bool expected)
{
    AsterSelector *selector=NULL;OK(aster_selector_compile(a,source,strlen(source),&selector));uint64_t value=0;
    AsterSelectorContext context={.scope=(AsterNode *)(tree?tree->root:n->document->root),.state=hover};
    AsterStatus status=ASTER_OK;
    bool actual=css_rule_specificity(selector,n,&context,NULL,tree,CSS_PSEUDO_NONE,NULL,NULL,&value,&status);
    CHECK(status==ASTER_OK);
    if(actual!=expected)fprintf(stderr,"selector %s on %s expected %d got %d\n",source,html_string(&n->name),expected,actual);
    CHECK(actual==expected);aster_selector_destroy(selector);
}
static void value(const CssComputed *style,const char *name,const char *expected)
{
    HtmlBuffer text={0};OK(css_computed_serialize(style,(AsterStringView){name,strlen(name)},NULL,NULL,&text));
    if(strcmp(html_string(&text),expected))fprintf(stderr,"%s expected %s got %s\n",name,expected,html_string(&text));
    CHECK(!strcmp(html_string(&text),expected));html_buffer_free(style->owner,&text);
}
static void styles(Aster *a,TestMemory *memory,AsterDocument *d)
{
    CssDocumentStyle *styles=NULL;OK(css_document_style_acquire(d,&styles));
    AsterNode *icon=id(d,"icon"),*leaf=id(d,"leaf"),*host=id(d,"host"),*host2=id(d,"host2"),*symbol=id(d,"symbol");
    const CssComputed *h1,*h2,*original;OK(css_document_style_get(styles,host,&h1));OK(css_document_style_get(styles,host2,&h2));
    OK(css_document_style_get(styles,leaf,&original));value(original,"fill","rgb(0, 128, 0)");value(original,"stroke-width","32px");
    CssSelectorTree first={.root=icon,.host=host},second={.root=icon,.host=host2},symbol_tree={.root=symbol,.host=host};
    CssComputed *i1=NULL,*i2=NULL,*l1=NULL,*l2=NULL,*sym=NULL;
    OK(svg_instance_style(styles,icon,&first,h1,&i1));OK(svg_instance_style(styles,icon,&second,h2,&i2));
    OK(svg_instance_style(styles,leaf,&first,i1,&l1));OK(svg_instance_style(styles,leaf,&second,i2,&l2));
    value(l1,"fill","rgb(18, 52, 86)");value(l2,"fill","rgb(255, 0, 0)");
    value(l1,"stroke","rgb(0, 0, 255)");value(l2,"stroke","rgb(255, 0, 0)");
    value(l1,"stroke-width","40px");value(l2,"stroke-width","20px");
    const CssComputed *same;OK(css_document_style_get(styles,leaf,&same));CHECK(same==original);value(same,"fill","rgb(0, 128, 0)");
    OK(svg_instance_style(styles,symbol,&symbol_tree,h1,&sym));value(sym,"display","inline");value(sym,"width","30px");
    OK(css_document_style_get(styles,symbol,&same));value(same,"display","none");
    css_computed_destroy(i2);css_computed_destroy(l2);css_computed_destroy(sym);css_computed_destroy(l1);
    size_t count=0;
    for(size_t offset=0;offset<=count;++offset){
        size_t start=memory->calls;memory->fail_at=offset?start+offset:0;CssComputed *temporary=NULL;
        AsterStatus status=svg_instance_style(styles,leaf,&first,i1,&temporary);memory->fail_at=0;
        if(!offset)count=memory->calls-start;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);css_computed_destroy(temporary);temporary=NULL;
        OK(svg_instance_style(styles,leaf,&first,i1,&temporary));value(temporary,"fill","rgb(18, 52, 86)");css_computed_destroy(temporary);
    }
    css_computed_destroy(i1);
    printf("PASS instance-local inherited color/variables/relative units, source unchanged, symbol display, %zu allocation failures/retries\n",count);
    (void)a;
}
int main(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=aster_memory_stats(a).live_bytes;
    AsterDocument *d=NULL;OK(aster_document_create(a,&d));AsterHTMLParser *parser=NULL;OK(aster_html_parser_create(d,NULL,NULL,&parser));
    const char source[]="<!doctype html><style>#icon{stroke:currentColor}.leaf{fill:var(--paint,currentColor);stroke-width:2em}"
        ".outside .leaf{fill:green}#host{color:blue;fill:currentColor;font-size:20px;--paint:#123456}#host2{color:red;font-size:10px}"
        "</style><svg><g class=outside lang=ar dir=rtl><circle />"
        "<g id=icon class=icon><rect id=leaf class=leaf /><rect id=last lang=fr /><use id=inner /></g><path /></g>"
        "<g lang=en dir=ltr><use id=host /><use id=host2 /></g>"
        "<symbol id=symbol width=30 height=20 style='display:none!important'></symbol></svg>";
    OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true));OK(aster_html_parser_destroy(parser));
    AsterNode *icon=id(d,"icon"),*leaf=id(d,"leaf"),*last=id(d,"last"),*host=id(d,"host"),*inner=id(d,"inner");
    CssSelectorTree tree={.root=icon,.host=host},single={.root=leaf,.host=host},nested={.root=leaf,.host=inner,.parent=&tree};
    const struct {AsterNode *node;const CssSelectorTree *tree;const char *selector;bool expected;} cases[]={
        {leaf,NULL,".outside .leaf",true},{leaf,&tree,".outside .leaf",false},
        {leaf,&tree,".icon > .leaf",true},{leaf,&tree,"svg .leaf",false},
        {icon,NULL,"circle + g",true},{icon,&tree,"circle + g",false},
        {icon,NULL,"g:first-child",false},{icon,&tree,"g:first-child",true},
        {icon,&tree,"g:only-child",true},{icon,&tree,"g:nth-child(1)",true},
        {icon,&tree,"g:nth-last-child(1)",true},{icon,&tree,"g:only-of-type",true},
        {icon,&tree,"g:nth-child(2)",false},{icon,&tree,":scope",false},{icon,&tree,":root",false},
        {leaf,&tree,"rect:first-child",true},{last,&tree,"rect:nth-child(2)",true},
        {leaf,&single,"rect:only-child",true},{leaf,&single,"g > rect",false},
        {last,&tree,"rect:nth-last-of-type(1)",true},
        {leaf,&tree,":is(.outside .leaf,.icon > .leaf)",true},
        {leaf,&tree,":not(.outside .leaf)",true},{leaf,&tree,":where(.outside .leaf)",false},
        {leaf,&single,":nth-child(1 of .leaf)",true},{leaf,&single,":nth-child(1 of .icon > .leaf)",false},
        {leaf,NULL,":lang(ar)",true},{leaf,&tree,":lang(ar)",false},{leaf,&tree,":lang(en)",true},
        {last,&tree,":lang(fr)",true},{leaf,&tree,":dir(ltr)",true},{leaf,&tree,":dir(rtl)",false},
        {leaf,&nested,":lang(en)",true},{leaf,&nested,":lang(ar)",false},{leaf,&nested,":dir(ltr)",true},
        {leaf,NULL,":hover",true},{leaf,&tree,":hover",false}
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i)match(a,cases[i].node,cases[i].tree,cases[i].selector,cases[i].expected);
    printf("PASS %zu SVG instance selector boundary cases; public DOM tree untouched\n",sizeof(cases)/sizeof(*cases));
    CHECK(icon->prev && icon->next && icon->parent);CHECK(leaf->next==last);
    styles(a,&memory,d);
    OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
