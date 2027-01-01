/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style.h"
#include "media.h"
#include "selector_internal.h"
#include "test_memory.h"
#include <math.h>
static AsterNode *find(AsterNode *root,const char *tag,const char *id)
{
    for (AsterNode *n=aster_node_first_child(root);n;n=aster_node_next_sibling(n)) {
        AsterStringView value=aster_node_attribute(n,"id",NULL);
        if (aster_node_type(n)==ASTER_NODE_ELEMENT && (!tag || !strcmp(aster_node_name(n),tag)) &&
            (!id || (value.length==strlen(id) && !memcmp(value.data,id,value.length)))) return n;
        AsterNode *child=find(n,tag,id); if (child) return child;
    }
    return NULL;
}
static void check(CssDocumentStyle *styles,AsterNode *node,bool dark,double width)
{
    const CssComputed *s; OK(css_document_style_get(styles,node,&s));
    CHECK(css_computed_keyword(s,CSS_DISPLAY,"block"));
    CHECK(css_computed_length(s,CSS_WIDTH,300,0)==width && css_computed_length(s,CSS_HEIGHT,0,0)==40);
    CHECK(s->values[CSS_COLOR].data.color[dark ? 0 : 2]==1);
    CHECK(s->values[CSS_BORDER_TOP_COLOR].data.color[dark ? 0 : 2]==1);
}
static void behavior(const char *path)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path));
    AsterDocument *doc; OK(aster_document_create(a,&doc)); OK(aster_document_load(doc,NULL,NULL));
    AsterNode *target=find(aster_document_node(doc),NULL,"target"),*body=find(aster_document_node(doc),"body",NULL),*link=find(aster_document_node(doc),"link",NULL); CHECK(target && body && link);
    CssComputeEnvironment env={.width=800,.height=480}; CssDocumentStyle *styles; OK(css_document_style_create(doc,&env,&styles));
    check(styles,target,false,260); const CssComputed *s; OK(css_document_style_get(styles,target,&s));
    CHECK(css_computed_length(s,CSS_PADDING_LEFT,300,0)==12);
    OK(aster_node_set_attribute(link,"type","TEXT/CSS",8)); check(styles,target,false,260);
    OK(aster_node_set_attribute(link,"disabled","",0)); OK(css_document_style_get(styles,target,&s));
    CHECK(css_computed_keyword(s,CSS_HEIGHT,"auto"));
    OK(aster_node_remove_attribute(link,"disabled")); check(styles,target,false,260);
    const char *range="(40rem < width <= 50rem)";
    OK(aster_node_set_attribute(link,"media",range,strlen(range)));
    check(styles,target,false,260);
    env.width=640;css_document_style_configure(styles,&env,NULL);
    OK(css_document_style_get(styles,target,&s));CHECK(css_computed_keyword(s,CSS_HEIGHT,"auto"));
    env.width=641;css_document_style_configure(styles,&env,NULL);check(styles,target,false,260);
    env.width=800;css_document_style_configure(styles,&env,NULL);
    OK(aster_node_remove_attribute(link,"media"));check(styles,target,false,260);
    size_t calls=memory.calls;
    for (size_t i=0;i<1000;++i) OK(css_document_style_get(styles,target,&s));
    CHECK(memory.calls==calls);
    for (size_t i=0;i<100;++i) {
        OK(aster_node_set_attribute(body,"class",i&1 ? "dark" : "",i&1 ? 4 : 0)); check(styles,target,(i&1)!=0,260);
    }
    OK(aster_node_set_attribute(body,"class","",0)); check(styles,target,false,260); size_t baseline=memory.bytes;
    for (size_t i=0;i<100;++i) { css_document_style_invalidate(styles); check(styles,target,false,260); CHECK(memory.bytes==baseline); }
    env.width=400; css_document_style_configure(styles,&env,NULL); OK(css_document_style_get(styles,target,&s));
    CHECK(css_computed_length(s,CSS_PADDING_LEFT,300,0)==3);
    OK(aster_node_set_attribute(target,"style","width:80px!important;padding:2px",strlen("width:80px!important;padding:2px")));
    check(styles,target,false,80); OK(css_document_style_get(styles,target,&s)); CHECK(css_computed_length(s,CSS_PADDING_LEFT,300,0)==2);
    /* A failed stylesheet emits a resource error; it does not make all
     * computed style reads fail or keep the previous sheet attached. */
    OK(aster_node_set_attribute(link,"href","missing.css",11)); OK(css_document_style_flush(styles));
    OK(css_document_style_get(styles,target,&s));CHECK(css_computed_keyword(s,CSS_HEIGHT,"auto"));
    OK(aster_node_set_attribute(link,"href","styles/base.css",15)); check(styles,target,false,80);
    AsterNode *text=aster_node_first_child(target); const CssComputed *inherited; OK(css_document_style_get(styles,text,&inherited));
    OK(css_document_style_get(styles,target,&s)); CHECK(s==inherited);
    OK(aster_node_retain(target)); OK(aster_node_remove(target)); CHECK(css_document_style_get(styles,target,&s)==ASTER_NOT_FOUND && !s);
    aster_node_release(target); aster_document_collect(doc); OK(css_document_style_flush(styles));
    printf("Document style %s peak: %zu bytes\n",path,aster_memory_stats(a).peak_bytes);
    /* Document destruction owns all CSS caches. */
    OK(aster_document_destroy(doc)); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
}
static void failures(const char *path)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path));
    AsterDocument *doc; OK(aster_document_create(a,&doc)); OK(aster_document_load(doc,NULL,NULL));
    CssComputeEnvironment env={.width=800,.height=480}; size_t baseline=memory.bytes,required=0;
    for (size_t failure=0;;++failure) {
        size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
        CssDocumentStyle *styles=NULL; AsterStatus status=css_document_style_create(doc,&env,&styles);
        if (status==ASTER_OK) status=css_document_style_flush(styles);
        memory.fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        if (status!=ASTER_OK) CHECK(status==ASTER_NOMEM);
        if (styles) { OK(css_document_style_flush(styles)); css_document_style_destroy(styles); }
        CHECK(memory.bytes==baseline);
        if (failure==required) break;
    }
    printf("Document style OOM positions recovered: %zu\n",required);
    OK(aster_document_destroy(doc)); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
}
static void inline_transactions(const char *path)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path));
    AsterDocument *doc; OK(aster_document_create(a,&doc)); OK(aster_document_load(doc,NULL,NULL));
    CssDocumentStyle *styles; OK(css_document_style_acquire(doc,&styles));
    AsterNode *node=find(aster_document_node(doc),NULL,"target"); CHECK(node);
    const char *source="--m:2px 4px;margin:var(--m)"; OK(aster_node_set_attribute(node,"style",source,strlen(source)));
    const CssDeclarationBlock *block; OK(css_document_inline(styles,node,&block));
    CssDeclarationBlock *copy; OK(css_block_clone(block,&copy)); bool changed;
    OK(css_block_set(copy,(AsterStringView){"margin-left",11},(AsterStringView){"10px",4},false,&changed)); CHECK(changed);
    OK(css_document_inline_commit(styles,node,copy)); const CssComputed *computed;
    OK(css_document_style_get(styles,node,&computed)); CHECK(css_computed_length(computed,CSS_MARGIN_TOP,100,0)==2);
    AsterStringView same=aster_node_attribute(node,"style",NULL);
    OK(aster_node_set_attribute(node,"style",same.data,same.length));
    OK(css_document_style_get(styles,node,&computed)); CHECK(css_computed_length(computed,CSS_MARGIN_TOP,100,0)==0);
    /* Test the complete clone/edit/serialize/attribute transaction at every
     * failure position, with the old declaration and raw attribute preserved. */
    OK(aster_node_set_attribute(node,"style","color:red",9)); OK(css_document_inline(styles,node,&block));
    size_t baseline=memory.bytes,required=0;
    for (size_t failure=0;;++failure) {
        size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
        copy=NULL; AsterStatus status=css_block_clone(block,&copy);
        if (status==ASTER_OK) status=css_block_set(copy,(AsterStringView){"margin",6},(AsterStringView){"1px 2px",7},true,&changed);
        if (status==ASTER_OK) { status=css_document_inline_commit(styles,node,copy); if (status==ASTER_OK) copy=NULL; }
        memory.fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        if (status!=ASTER_OK) {
            CHECK(status==ASTER_NOMEM);
            AsterStringView raw=aster_node_attribute(node,"style",NULL); CHECK(raw.length==9 && !memcmp(raw.data,"color:red",9));
            const CssDeclarationBlock *still; OK(css_document_inline(styles,node,&still)); CHECK(still==block);
        }
        css_block_destroy(copy);
        OK(aster_node_set_attribute(node,"style","color:red",9)); OK(css_document_inline(styles,node,&block)); CHECK(memory.bytes==baseline);
        if (failure==required) break;
    }
    printf("Inline CSSOM/DOM transaction OOM positions atomic: %zu\n",required);
    OK(aster_document_destroy(doc)); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
}
static void media_queries(void)
{
    /* 1044 and 1045 straddle a breakpoint used by a public responsive menu. */
    const struct { const char *query; bool at_limit,above; } cases[]={
        {"(width > 1044px)",false,true}, {"(width <= 1044px)",true,false},
        {"(1044px = WIDTH)",true,false}, {"(1044px < width)",false,true},
        {"(1044px <= width < 1045px)",true,false}, {"(1045px > width >= 1044px)",true,false},
        {"(calc(65rem + 4px) <= width <= 1044px)",true,false},
        {"(768px = height)",true,true}, {"(width < -2px)",false,false},
        {"(width) and (orientation:landscape)",true,true},
        {"(width:1044px), print",true,false}, {"only screen and (max-width:1044px)",true,false},
        {"not screen and (min-width:1045px)",true,false}, {"screen and not (width = 1044px)",false,true},
        {"(width > 1044px) or (height < 700px)",false,true},
        {"((width < 1045px) or (height = 10px)) and (width)",true,false},
        {"not (width <= 1044px)",false,true}, {"not (unknown-feature)",false,false},
        {"not fn(1)",false,false}, {"fn(1) or (width)",true,true},
        {"(fn(1) or (width))",true,true}, {"not ((unknown-feature) and (width < 0))",true,true},
        {"(width > = 1044px)",false,false}, {"(width >= 1044px < 1046px)",false,false},
        {"(1044px = width = 1044px)",false,false}, {"(width < height)",false,false},
        {"(width 500px) or (min-width:0)",true,true}, {"(min-width >= 1px)",false,false},
        {"(width = 100%)",false,false}, {"(width) and (height) or (width)",false,false},
        {"screen and (width) or (height)",false,false}, {"not (width) and (height)",false,false},
        {"(width) or",false,false}, {"layer",false,false}, {"not layer",false,false}
    };
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){
        CssSyntax s;const char *source=cases[i].query;
        OK(css_tokenize(a,source,strlen(source),false,&s));
        CssRange r={0,(uint32_t)s.count-1};
        size_t calls=memory.calls;
        for(unsigned above=0;above<=1;++above){
            CssComputeEnvironment env={.width=1044+above,.height=768,.initial_font_size=16};
            bool expected=above ? cases[i].above : cases[i].at_limit;
            if(css_media_matches(&s,r,&env)!=expected){
                fprintf(stderr,"Media query %s at %u px expected %d\n",source,1044+above,expected);
                exit(1);
            }
        }
        CHECK(memory.calls==calls);
        css_syntax_destroy(&s);
    }
    char deep[4096];size_t used=0;
    for(unsigned i=0;i<200;++i){memcpy(deep+used,"(not ",5);used+=5;}
    memcpy(deep+used,"(width)",7);used+=7;
    memset(deep+used,')',200);used+=200;
    CssSyntax s;OK(css_tokenize(a,deep,used,false,&s));
    CssComputeEnvironment env={.width=800,.height=480};
    CssRange range={0,(uint32_t)s.count-1};
    size_t start=memory.calls,bytes=memory.bytes;
    CHECK(css_media_matches(&s,range,&env));
    size_t allocations=memory.calls-start;
    CHECK(allocations>0 && memory.bytes==bytes);
    for(size_t i=1;i<=allocations;++i){
        memory.fail_at=memory.calls+i;
        CHECK(!css_media_matches(&s,range,&env));
        memory.fail_at=0;CHECK(memory.bytes==bytes);
    }
    css_syntax_destroy(&s);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
static void ancestor_candidate(Aster *a,AsterNode *node,const char *text,bool candidate,bool matches)
{
    AsterSelector *selector=NULL;
    OK(aster_selector_compile(a,text,strlen(text),&selector));
    CssAncestorFilter filter={0};
    CHECK(css_selector_may_match_ancestors(selector,node,&filter)==candidate);
    CHECK(aster_selector_matches(selector,node,NULL)==matches);
    aster_selector_destroy(selector);
}
static void ancestor_classes(bool quirks)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;OK(aster_document_create(a,&doc));
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    const char *doctype="<!doctype html>";
    if(!quirks)OK(aster_html_parser_feed(parser,doctype,strlen(doctype),false));
    const char html[]="<style>button{width:1px}.panel button{width:2px}.moved button{width:3px}</style>"
        "<aside class=prior></aside><main class='Panel active'><section><button></button></section></main><div class=moved></div>";
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,false));
    const char branch[]="<div class=far>";
    OK(aster_html_parser_feed(parser,branch,sizeof(branch)-1,false));
    for(unsigned i=0;i<72;++i)OK(aster_html_parser_feed(parser,"<div>",5,false));
    OK(aster_html_parser_feed(parser,"<em>deep</em>",13,true));
    OK(aster_html_parser_destroy(parser));
    AsterNode *root=aster_document_node(doc),*node=find(root,"button",NULL);
    CHECK(node);
    AsterNode *deep=find(root,"em",NULL);
    CHECK(deep);
    ancestor_candidate(a,deep,".far em",true,true);
    ancestor_candidate(a,deep,".absent em",true,false);
    ancestor_candidate(a,node,".absent button",false,false);
    ancestor_candidate(a,node,".panel button",true,quirks);
    ancestor_candidate(a,node,".absent button,.active section > button",true,true);
    ancestor_candidate(a,node,".absent button,button",true,true);
    ancestor_candidate(a,node,".prior + main section button",true,true);
    ancestor_candidate(a,node,":is(.unused,.active) section button",true,true);
    ancestor_candidate(a,node,".active > section:has(button) > button",true,true);
    CssDocumentStyle *styles;OK(css_document_style_acquire(doc,&styles));
    const CssComputed *computed;OK(css_document_style_get(styles,node,&computed));
    CHECK(css_computed_length(computed,CSS_WIDTH,0,0)==(quirks?2:1));
    OK(aster_node_set_attribute(find(root,"main",NULL),"class","panel",5));
    OK(css_document_style_get(styles,node,&computed));
    CHECK(css_computed_length(computed,CSS_WIDTH,0,0)==2);
    OK(aster_node_insert(find(root,"div",NULL),node,NULL));
    OK(css_document_style_get(styles,node,&computed));
    CHECK(css_computed_length(computed,CSS_WIDTH,0,0)==3);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
}
static void document_theme(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    AsterDocument *doc; OK(aster_document_create(a,&doc));
    AsterHTMLParser *parser; OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    const char html[]="<!doctype html><html><body data-aster-theme=celadon>"
        "<button>OK</button><input type=submit><input type=hidden id=hidden>"
        "<textarea style='padding:3px'></textarea><dialog></dialog><div popover></div>";
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true)); OK(aster_html_parser_destroy(parser));
    AsterNode *root=aster_document_node(doc),*element=find(root,"html",NULL);
    CssDocumentStyle *styles; OK(css_document_style_acquire(doc,&styles));
    const CssComputed *s;
    for(unsigned i=0;i<3;++i){
        bool themed=i==1;
        if(themed)OK(aster_node_set_attribute(element,"data-aster-theme","celadon",7));
        if(i==2)OK(aster_node_remove_attribute(element,"data-aster-theme"));
        OK(css_document_style_get(styles,find(root,"button",NULL),&s));
        CHECK(css_document_uses_celadon(styles)==themed);
        CHECK(css_computed_length(s,CSS_PADDING_LEFT,0,0)==(themed?14:6));
        CHECK((s->values[CSS_BOX_SHADOW].kind==CSS_COMPUTED_SHADOW)==themed);
        OK(css_document_style_get(styles,find(root,"input",NULL),&s));
        CHECK(css_computed_length(s,CSS_PADDING_TOP,0,0)==(themed?7:1));
        OK(css_document_style_get(styles,find(root,"textarea",NULL),&s));
        CHECK(css_computed_length(s,CSS_PADDING_LEFT,0,0)==3);
        OK(css_document_style_get(styles,find(root,NULL,"hidden"),&s));
        CHECK(css_computed_keyword(s,CSS_DISPLAY,"none"));
        OK(css_document_style_get(styles,find(root,"dialog",NULL),&s));
        CHECK(css_computed_keyword(s,CSS_DISPLAY,"none"));
        OK(css_document_style_get(styles,find(root,"div",NULL),&s));
        CHECK(css_computed_keyword(s,CSS_DISPLAY,"none"));
    }
    OK(aster_document_destroy(doc)); OK(aster_destroy(a)); CHECK(!memory.blocks && !memory.bytes);
}
int main(int argc,char **argv)
{
    CHECK(argc==2); char path[4096]; media_queries();document_theme();ancestor_classes(false);ancestor_classes(true);
    CHECK(snprintf(path,sizeof(path),"%s/style-app",argv[1])>0); behavior(path); failures(path); inline_transactions(path);
    CHECK(snprintf(path,sizeof(path),"%s/style-app.astp",argv[1])>0); behavior(path); return 0;
}
