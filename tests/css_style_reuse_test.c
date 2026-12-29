/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main aster_original_document_style_main
#include "css_document_style_test.c"
#undef main
#include "document_style_internal.h"
typedef struct {AsterNode *hover,*focus;} Interaction;
static uint32_t state(void *opaque,const AsterNode *n)
{Interaction *i=opaque;return (n==i->hover?ASTER_STATE_HOVER:0)|(n==i->focus?ASTER_STATE_FOCUS:0);}
static void snapshot(CssDocumentStyle *s,HtmlBuffer *out)
{
    OK(css_document_style_flush(s));
    for(NodeStyle *n=s->ordered;n;n=n->style_next)for(unsigned p=0;p<CSS_CORE_PROPERTY_COUNT;++p){
        const char *name=css_property_name((CssProperty)p);
        OK(css_computed_serialize(n->computed,(AsterStringView){name,strlen(name)},NULL,NULL,out));
        CHECK(html_buffer_append(s->owner,out,"\n",1));
    }
}
static void compare(CssDocumentStyle *s)
{
    HtmlBuffer cached={0},fresh={0};snapshot(s,&cached);css_document_style_invalidate(s);snapshot(s,&fresh);
    CHECK(cached.length==fresh.length && !memcmp(cached.data,fresh.data,cached.length));
    html_buffer_free(s->owner,&cached);html_buffer_free(s->owner,&fresh);
}
static double width_of(CssDocumentStyle *styles,AsterNode *node)
{
    const CssComputed *computed;
    OK(css_document_style_get(styles,node,&computed));
    return css_computed_length(computed,CSS_WIDTH,240,-1);
}
static void scoped_presentation_hints(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    const char page[]="<!doctype html><style>"
        "@keyframes size{from{--size:41px}to{--size:67px}}"
        "#meter{--size:10px}#kid,#inside,#meter::before{width:var(--size)}"
        "#meter::before{content:'+'}#cell::before{content:'x';width:1rem}"
        ".theme #cell{width:35px}#selector:has(.active) ~ table td{width:52px}"
        "</style><section id=meter><span id=kid></span><table><tr><td id=inside>u</td></tr></table></section>"
        "<div id=selector><b id=flag></b></div>"
        "<table cellpadding=7><tr><td id=cell width=25>t</td></tr></table>"
        "<img id=image width=30 height=40><svg><rect id=shape fill='red'/></svg>";
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));
    OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=240,.height=180};
    CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));
    AsterNode *cell=find(doc->root,NULL,"cell"),*image=find(doc->root,NULL,"image");
    AsterNode *shape=find(doc->root,NULL,"shape"),*meter=find(doc->root,NULL,"meter");
    AsterNode *kid=find(doc->root,NULL,"kid"),*flag=find(doc->root,NULL,"flag");
    CHECK(cell && image && shape && meter && kid && flag);
    CHECK(width_of(styles,cell)==25 && width_of(styles,image)==30 && width_of(styles,kid)==10);
    NodeStyle *outside[]={cell->style_data,image->style_data,shape->style_data};
    uint64_t versions[3];
    for(size_t i=0;i<3;++i)versions[i]=outside[i]->computed_version;
    OK(aster_node_set_attribute(meter,"style","--size:27px",11));
    CHECK(width_of(styles,kid)==27);
    const CssComputed *pseudo;
    OK(css_document_pseudo_get(styles,meter,CSS_PSEUDO_BEFORE,false,&pseudo));
    CHECK(css_computed_length(pseudo,CSS_WIDTH,240,0)==27);
    for(size_t i=0;i<3;++i)CHECK(outside[i]->computed_version==versions[i]);
    compare(styles);
    AsterNode *root=find(doc->root,"html",NULL);
    OK(aster_node_set_attribute(root,"style","font-size:21px",14));
    OK(css_document_pseudo_get(styles,cell,CSS_PSEUDO_BEFORE,false,&pseudo));
    CHECK(css_computed_length(pseudo,CSS_WIDTH,240,0)==21);
    OK(aster_node_set_attribute(root,"class","theme",5));
    CHECK(width_of(styles,cell)==35);
    OK(aster_node_set_attribute(flag,"class","active",6));
    CHECK(width_of(styles,cell)==52);
    compare(styles);
    const char animated[]="animation:size 2s linear -1500ms both paused";
    OK(aster_node_set_attribute(meter,"style",animated,sizeof(animated)-1));
    CHECK(width_of(styles,find(doc->root,NULL,"inside"))==67);
    OK(css_document_pseudo_get(styles,meter,CSS_PSEUDO_BEFORE,false,&pseudo));
    CHECK(css_computed_length(pseudo,CSS_WIDTH,240,0)==67);
    compare(styles);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
}
static void input_state_dependencies(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    const char page[]="<!doctype html><style>"
        "#tab td{width:10px}#tab:focus td{width:17px}"
        "#list i{width:10px;display:block}"
        "#list i:nth-child(2 of :hover,.include){width:22px}"
        "#list:has(+ #target:focus) i:last-child{width:31px}"
        "#target:focus:not(:hover)::before{content:'focus';width:39px}"
        "#between:focus{width:13px}#between.extra{width:42px}"
        "</style><table id=tab><tr><td id=cell>t</td></tr></table>"
        "<div id=list><i id=first></i><i id=second class=include></i>"
        "<i id=third class=include></i></div><div id=target></div><p id=between></p>";
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));
    OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=240,.height=180};
    CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));
    Interaction input={0};
    AsterSelectorContext selectors={.state=state,.context=&input};
    css_document_style_configure(styles,NULL,&selectors);
    AsterNode *first=find(doc->root,NULL,"first"),*second=find(doc->root,NULL,"second");
    AsterNode *third=find(doc->root,NULL,"third"),*target=find(doc->root,NULL,"target");
    AsterNode *cell=find(doc->root,NULL,"cell"),*table=find(doc->root,NULL,"tab");
    AsterNode *between=find(doc->root,NULL,"between");
    CHECK(width_of(styles,second)==10 && width_of(styles,third)==22 && width_of(styles,cell)==10);
    input.hover=first;
    css_document_style_interaction(styles,ASTER_STATE_HOVER);
    CHECK(width_of(styles,second)==22 && width_of(styles,third)==10);
    input.focus=target;
    css_document_style_interaction(styles,ASTER_STATE_FOCUS);
    CHECK(width_of(styles,third)==31);
    const CssComputed *pseudo;
    OK(css_document_pseudo_get(styles,target,CSS_PSEUDO_BEFORE,false,&pseudo));
    CHECK(css_computed_length(pseudo,CSS_WIDTH,240,0)==39);
    input.focus=table;
    css_document_style_interaction(styles,ASTER_STATE_FOCUS);
    CHECK(width_of(styles,third)==10 && width_of(styles,cell)==17);
    input.hover=NULL;input.focus=NULL;
    css_document_style_interaction(styles,ASTER_STATE_HOVER);
    css_document_style_interaction(styles,ASTER_STATE_FOCUS);
    OK(aster_node_set_attribute(between,"class","extra",5));
    CHECK(width_of(styles,between)==42 && width_of(styles,third)==22 && width_of(styles,cell)==10);
    compare(styles);
    /* Highlight styles may be queried for the first time after the input. */
    const char highlight[]="#target:focus::selection{background-color:lime}";
    OK(aster_node_set_data(find(doc->root,"style",NULL)->first,highlight,sizeof(highlight)-1));
    OK(css_document_style_flush(styles));
    input.focus=target;
    css_document_style_interaction(styles,ASTER_STATE_FOCUS);
    OK(css_document_style_flush(styles));
    CssComputedValue colors[2];bool authored=false;
    OK(css_document_selection_colors(styles,target,colors,&authored));
    CHECK(authored && colors[1].kind==CSS_COMPUTED_COLOR && colors[1].data.color[1]==1);
    input.focus=NULL;
    css_document_style_interaction(styles,ASTER_STATE_FOCUS);
    OK(css_document_style_flush(styles));
    OK(css_document_selection_colors(styles,target,colors,&authored));
    CHECK(!authored);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.blocks);
}

static void large_candidate_sheet(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    HtmlBuffer page={0};
    const char start[]="<!doctype html><style>";
    const char end[]="</style><p id=probe></p>";
    CHECK(html_buffer_append(a,&page,start,sizeof(start)-1));
    enum { classes=97, rules=2051 };
    for(unsigned i=0;i<rules;++i){
        char rule[64];
        int len=snprintf(rule,sizeof(rule),".k%u,[data-all]{width:%upx}",i%classes,i);
        CHECK(len>0 && (size_t)len<sizeof(rule) && html_buffer_append(a,&page,rule,(size_t)len));
    }
    CHECK(html_buffer_append(a,&page,end,sizeof(end)-1));
    OK(aster_html_parser_feed(parser,page.data,page.length,true));
    html_buffer_free(a,&page);
    OK(aster_html_parser_destroy(parser));
    AsterNode *node=find(doc->root,NULL,"probe");
    CHECK(node);
    CssComputeEnvironment env={.width=240,.height=280};
    CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));
    /* More distinct subjects than cache slots, across 32 full blocks and
     * a partial tail. Every read must see the last matching declaration. */
    for(unsigned i=0;i<classes*2;++i){
        unsigned key=(i*37)%classes;
        char value[16];
        int len=snprintf(value,sizeof(value),"k%u",key);
        OK(aster_node_set_attribute(node,"class",value,(size_t)len));
        const CssComputed *computed;
        OK(css_document_style_get(styles,node,&computed));
        unsigned last=key+((rules-1-key)/classes)*classes;
        CHECK(css_computed_length(computed,CSS_WIDTH,240,0)==last);
    }
    OK(aster_node_set_attribute(node,"data-all","",0));
    const CssComputed *computed;
    OK(css_document_style_get(styles,node,&computed));
    CHECK(css_computed_length(computed,CSS_WIDTH,240,0)==rules-1);
    css_document_style_destroy(styles);
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
}

static void replaced_rule_blocks(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    const char html[]="<!doctype html><style id=sheet>p{width:1px}</style><p class=a id=probe></p>";
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));
    OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=240,.height=280};
    CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));
    AsterNode *target=find(doc->root,NULL,"probe");
    AsterNode *text=aster_node_first_child(find(doc->root,NULL,"sheet"));
    CHECK(target && text);

    for(unsigned pass=0;pass<128;++pass){
        char source[4096];
        size_t used=0;
        for(unsigned rule=0;rule<70;++rule){
            /* Exercise both sides of the bitmap boundary, preserving source
             * order even when the active classes trade places between sheets. */
            const char *selector=rule==63?".a":rule==64?".b":rule==69?(pass%2?".a":".b"):".miss";
            int n=snprintf(source+used,sizeof(source)-used,"%s{margin:%upx %upx}",selector,pass+1,rule+1);
            CHECK(n>0 && (size_t)n<sizeof(source)-used);
            used+=(size_t)n;
        }
        OK(aster_node_set_data(text,source,used));
        if(!pass){
            /* 67 matching margin shorthands exceed the per-sheet pool. */
            OK(aster_node_set_attribute(target,"class","miss",4));
            const CssComputed *style;
            OK(css_document_style_get(styles,target,&style));
            CHECK(css_computed_length(style,CSS_MARGIN_LEFT,240,0)==69);
        }
        for(unsigned j=0;j<4;++j){
            bool use_a=j%2==0;
            OK(aster_node_set_attribute(target,"class",use_a?"a":"b",1));
            const CssComputed *style;
            OK(css_document_style_get(styles,target,&style));
            unsigned last=(use_a==(pass%2!=0))?70:use_a?64:65;
            CHECK(css_computed_length(style,CSS_MARGIN_TOP,240,0)==pass+1);
            CHECK(css_computed_length(style,CSS_MARGIN_LEFT,240,0)==last);
        }
    }
    css_document_style_destroy(styles);
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
}
static void child_dependencies(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d;OK(aster_document_create(a,&d));
    const char html[]="<!doctype html><style>#p{width:20px;color:red}#p.changed{width:40px}"
        "#p.theme{color:blue}#inherit{width:inherit}</style><div id=p><i id=ordinary></i><i id=inherit></i></div>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(d,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=200,.height=100};
    CssDocumentStyle *s;OK(css_document_style_create(d,&env,&s));OK(css_document_style_flush(s));
    AsterNode *p=find(d->root,NULL,"p");
    NodeStyle *ordinary=find(d->root,NULL,"ordinary")->style_data,*inherit=find(d->root,NULL,"inherit")->style_data;
    uint64_t before=ordinary->computed_version;
    OK(aster_node_set_attribute(p,"class","changed",7));OK(css_document_style_flush(s));
    CHECK(ordinary->computed_version==before && css_computed_length(inherit->computed,CSS_WIDTH,200,0)==40);
    OK(aster_node_set_attribute(p,"class","theme",5));OK(css_document_style_flush(s));
    CHECK(ordinary->computed_version!=before && css_computed_length(inherit->computed,CSS_WIDTH,200,0)==20);
    compare(s);css_document_style_destroy(s);OK(aster_document_destroy(d));OK(aster_destroy(a));CHECK(!memory.blocks);
}
static void scoped_attributes(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    const char html[]="<!doctype html><style>"
        ".on + b i{color:teal}.on ~ b::after{content:'x';width:20px}"
        "b:nth-child(2 of :is(b,.on))::before{content:'y';height:4px}"
        "aside::before{content:'z';color:inherit}.dim b{font-size:13px}"
        ".on i{font-size:2em}section[data-count] i{color:maroon}"
        "</style><section id=group><i id=lead></i><b id=item><i id=kid></i></b>"
        "<b></b></section><aside id=outside></aside>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=240,.height=280};CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));OK(css_document_style_flush(styles));
    AsterNode *lead=find(doc->root,NULL,"lead"),*item=find(doc->root,NULL,"item");
    AsterNode *group=find(doc->root,NULL,"group"),*outside=find(doc->root,NULL,"outside");
    CHECK(lead && item && group && outside);
    for(unsigned i=0;i<16;++i){
        const char *classes=(i&1)?"on":"off";
        OK(aster_node_set_attribute(lead,"class",classes,strlen(classes)));
        OK(aster_node_set_attribute(item,"style",(i&2)?"width:42px":"width:76px",10));
        if(i==0){
            /* First pass sets unused class "off": invalidation set skips group and only scopes item. */
            CHECK(!styles->attribute_scope_overflow && styles->attribute_scope_count==1 && styles->attribute_scopes[0]==item);
        }else{
            /* Subsequent passes toggle ".on" (used in sibling + nth-child rules): group is scoped cleanly. */
            CHECK(!styles->attribute_scope_overflow && styles->attribute_scope_count>=1 && styles->attribute_scopes[0]==group);
        }
        if(i%3==0){
            OK(aster_node_set_attribute(outside,"class",classes,strlen(classes)));
            if(i==0) CHECK(!styles->attribute_scope_overflow && styles->attribute_scope_count==1 && styles->attribute_scopes[0]==item);
            else CHECK(!styles->attribute_scope_overflow && styles->attribute_scope_count>=1 &&
                       (styles->attribute_scopes[0]==outside->parent || styles->attribute_scopes[styles->attribute_scope_count-1]==outside->parent));
        }else if(i%3==1){
            OK(aster_node_set_attribute(group,"title","changed",7));
            CHECK(styles->attribute_revision==doc->revision);
            OK(aster_node_set_attribute(group,"lang","en",2));
            CHECK(styles->attribute_revision!=doc->revision);
        }
        compare(styles);
    }
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
static void pseudo_index_fallback(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    char source[4096];
    size_t used=0;
    for(unsigned rule=0;rule<130;++rule){
        const char *selector=rule==63?"p,p::before":rule==64?"p::before,p::after":
            rule==129?"p::after":".unmatched";
        int n=snprintf(source+used,sizeof(source)-used,"%s{width:%upx}",selector,rule+1);
        CHECK(n>0 && (size_t)n<sizeof(source)-used);
        used+=(size_t)n;
    }
    CssSheet *sheet;
    size_t start=memory.calls;
    OK(css_sheet_parse(a,source,used,&sheet));
    CHECK(sheet->pseudo_blocks);
    size_t calls=memory.calls-start;
    css_sheet_destroy(sheet);
    /* Failure of the final, optional allocation must still return a sheet. */
    memory.fail_at=memory.calls+calls;
    OK(css_sheet_parse(a,source,used,&sheet));
    memory.fail_at=0;
    CHECK(!sheet->pseudo_blocks && sheet->rule_count==130);
    css_sheet_destroy(sheet);

    const char html[]="<style>p{}</style><p></p>";
    AsterDocument *doc;AsterHTMLParser *parser;
    OK(aster_document_create(a,&doc));
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));
    OK(aster_html_parser_destroy(parser));
    AsterNode *style=find(doc->root,"style",NULL);
    CHECK(style);
    OK(aster_node_set_data(aster_node_first_child(style),source,used));
    CssComputeEnvironment env={.width=240,.height=280};
    CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));
    HtmlBuffer indexed={0},fallback={0};
    snapshot(styles,&indexed);
    sheet=((NodeStyle *)style->style_data)->source.sheet;
    CHECK(sheet && sheet->pseudo_blocks);
    aster_free(a,sheet->pseudo_blocks);
    sheet->pseudo_blocks=NULL;
    css_document_style_invalidate(styles);
    snapshot(styles,&fallback);
    CHECK(indexed.length==fallback.length && !memcmp(indexed.data,fallback.data,indexed.length));
    html_buffer_free(a,&indexed);html_buffer_free(a,&fallback);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
static void vis_pe_and_unobserved_attributes(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    const char html[]="<!doctype html><style>"
        ".pane{visibility:hidden;pointer-events:none;color:teal}"
        ".pane.active{visibility:visible;pointer-events:auto}"
        ".child{font-size:14px}.child::after{content:'!';color:red}"
        ".explicit{visibility:visible;pointer-events:auto}"
        "section[aria-selected='true'] .child{color:navy}"
        "</style><section id=p1 class='pane active'><div id=c1 class=child><span id=e1 class=explicit>ok</span></div></section>"
        "<section id=p2 class='pane'><div id=c2 class=child><span id=e2 class=explicit>ok</span></div></section>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=320,.height=240};CssDocumentStyle *styles;
    OK(css_document_style_create(doc,&env,&styles));OK(css_document_style_flush(styles));
    AsterNode *p1=find(doc->root,NULL,"p1"),*p2=find(doc->root,NULL,"p2");
    AsterNode *c1=find(doc->root,NULL,"c1"),*c2=find(doc->root,NULL,"c2");
    CHECK(p1 && p2 && c1 && c2);
    /* Unobserved attributes (tabindex, aria-hidden) must not trigger a style flush. */
    OK(aster_node_set_attribute(p1,"aria-hidden","true",4));
    OK(aster_node_set_attribute(c1,"tabindex","-1",2));
    CHECK(!css_document_style_needs_update(styles));
    compare(styles);
    /* Observed attribute (aria-selected) must trigger a style update. */
    OK(aster_node_set_attribute(p2,"aria-selected","true",4));
    CHECK(css_document_style_needs_update(styles));
    compare(styles);
    /* Disjoint sibling scopes stay scoped without overflow, and visibility/pointer-events
     * toggle preserves geometry_revision while updating inherited children and ::after. */
    uint64_t geom=css_document_geometry_revision(styles);
    OK(aster_node_set_attribute(p1,"class","pane",4));
    OK(aster_node_set_attribute(p2,"class","pane active",11));
    CHECK(!styles->attribute_scope_overflow && styles->attribute_scope_count==2);
    OK(css_document_style_flush(styles));
    CHECK(css_document_geometry_revision(styles)==geom);
    compare(styles);
    /* Same-frame observed + unobserved edit on the same element must still re-cascade. */
    OK(aster_node_set_attribute(p2,"class","pane",4));
    OK(aster_node_set_attribute(p2,"aria-hidden","true",4));
    OK(css_document_style_flush(styles));
    compare(styles);
    /* Unobserved attribute edited while dirty must still preserve reuse on that element. */
    uint64_t ver=((NodeStyle *)c1->style_data)->computed_version;
    css_document_style_interaction(styles,UINT8_MAX);
    OK(aster_node_set_attribute(c1,"tabindex","0",1));
    OK(css_document_style_flush(styles));
    CHECK(((NodeStyle *)c1->style_data)->computed_version==ver);
    compare(styles);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
static void astc_roundtrip(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    const char css[]=".card{width:120px;color:red}.card.active .title{color:blue}"
        ".btn:hover{background-color:green}.card::before{content:'ok'}";
    CssSheet *orig=NULL;OK(css_sheet_parse(a,css,sizeof(css)-1,&orig));
    const char *srcs[1]={css};size_t lens[1]={sizeof(css)-1};CssSheet *sheets[1]={orig};
    unsigned char *bundle=NULL;size_t bundle_size=0;
    OK(css_astc_bundle_serialize(a,srcs,lens,sheets,1,&bundle,&bundle_size));
    CHECK(bundle && bundle_size>64);
    CssSheetCache *cache=NULL;OK(css_sheet_cache_create(a,bundle,bundle_size,&cache));
    CssSheet *loaded=NULL;OK(css_sheet_cache_lookup(cache,a,css,sizeof(css)-1,&loaded));
    CHECK(loaded && loaded->rule_count==orig->rule_count && loaded->declaration_count==orig->declaration_count);
    CHECK(loaded->invalidation && orig->invalidation && loaded->invalidation->count==orig->invalidation->count);
    CssSheet *miss=NULL;CHECK(css_sheet_cache_lookup(cache,a,".other{}",8,&miss)==ASTER_NOT_FOUND && !miss);
    css_sheet_destroy(loaded);css_sheet_cache_destroy(cache);css_sheet_destroy(orig);
    unsigned char bad[64]={0};CssSheetCache *bad_cache=NULL;
    CHECK(css_sheet_cache_create(a,bad,sizeof(bad),&bad_cache)==ASTER_INVALID && !bad_cache);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
static void many_self_scopes(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    const char html[]="<!doctype html><style>.on{background-color:red}.parent b{width:7px}"
        ".ink{color:blue}</style><section id=g>";
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,false));
    const char item[]="<b class=off></b>";
    for(unsigned i=0;i<256;++i)OK(aster_html_parser_feed(parser,item,sizeof(item)-1,false));
    OK(aster_html_parser_feed(parser,"</section>",10,true));
    OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=800,.height=480};
    CssDocumentStyle *s;OK(css_document_style_create(doc,&env,&s));
    OK(css_document_style_flush(s));
    AsterNode *group=find(doc->root,NULL,"g"),*nodes[256];
    CHECK(group);
    AsterNode *child=group->first;
    for(unsigned i=0;i<256;++i){CHECK(child);nodes[i]=child;child=child->next;}
    /* Leave room for the class value but not the optional pointer vector. */
    for(unsigned i=0;i<64;++i)OK(aster_node_set_attribute(nodes[i],"class","on",2));
    size_t limit=a->memory.limit_bytes;
    uint64_t failures=a->memory.allocation_failures;
    a->memory.limit_bytes=a->memory.reserved_bytes+a->memory.live_bytes+128;
    OK(aster_node_set_attribute(nodes[64],"class","on",2));
    a->memory.limit_bytes=limit;
    CHECK(a->memory.allocation_failures>failures && s->attribute_scope_count<=64);
    compare(s);
    for(unsigned i=0;i<65;++i)OK(aster_node_set_attribute(nodes[i],"class","off",3));
    OK(css_document_style_flush(s));
    /* Failure while growing an already promoted batch must also cover the
     * targets that no longer fit in the fixed array. */
    unsigned capacity=s->self_capacity;
    CHECK(capacity>64 && capacity<256);
    for(unsigned i=0;i<capacity;++i)OK(aster_node_set_attribute(nodes[i],"class","on",2));
    failures=a->memory.allocation_failures;
    a->memory.limit_bytes=a->memory.reserved_bytes+a->memory.live_bytes+128;
    OK(aster_node_set_attribute(nodes[capacity],"class","on",2));
    a->memory.limit_bytes=limit;
    CHECK(a->memory.allocation_failures>failures && s->attribute_scope_overflow);
    compare(s);
    for(unsigned i=0;i<=capacity;++i)OK(aster_node_set_attribute(nodes[i],"class","off",3));
    OK(css_document_style_flush(s));
    const unsigned sizes[]={1,32,64,65,96,128,129,255,256};
    for(unsigned k=0;k<sizeof(sizes)/sizeof(*sizes);++k){
        unsigned n=sizes[k];
        struct AsterUpdateProbe probe={0};
        a->update_probe=&probe;
        for(unsigned i=n;i;--i)OK(aster_node_set_attribute(nodes[i-1],"class","on",2));
        OK(aster_node_set_attribute(nodes[n/2],"class","off",3));
        OK(aster_node_set_attribute(nodes[n/2],"class","on",2));
        CHECK(s->attribute_scope_count==n && !s->attribute_scope_overflow);
        OK(css_document_style_flush(s));a->update_probe=NULL;
        CHECK(probe.style_nodes==n && !probe.scope_merges);
        if(n==65 || n==129 || n==256)compare(s);
        for(unsigned i=0;i<n;++i)OK(aster_node_set_attribute(nodes[i],"class","off",3));
        OK(css_document_style_flush(s));
    }
    /* A mixed batch must retain every earlier target, including descendants
     * reached again by inheritance. A removed target must never be accessed. */
    for(unsigned i=0;i<129;++i)OK(aster_node_set_attribute(nodes[i],"class","on",2));
    OK(aster_node_set_attribute(group,"class","ink",3));compare(s);
    for(unsigned i=0;i<129;++i)OK(aster_node_set_attribute(nodes[i],"class","off",3));
    OK(aster_node_set_attribute(group,"class","parent",6));compare(s);
    for(unsigned i=0;i<129;++i)OK(aster_node_set_attribute(nodes[i],"class","on",2));
    OK(aster_node_remove(nodes[3]));compare(s);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
}
int main(void)
{
    many_self_scopes();
    astc_roundtrip();
    scoped_presentation_hints();
    input_state_dependencies();
    large_candidate_sheet();
    replaced_rule_blocks();child_dependencies();scoped_attributes();pseudo_index_fallback();vis_pe_and_unobserved_attributes();
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *doc;OK(aster_document_create(a,&doc));
    const char html[]="<!doctype html><style id=sheet>html{font-size:16px}"
        ".box{width:10rem;color:blue}#one:hover{color:red}#one:focus + .box{width:30px}"
        ".box:not(:hover){background-color:white}:is(#one,.box):hover{border-color:green}"
        "#one:hover span{color:inherit}.box:empty{height:7px}.box:first-child{padding:3px}"
        ".box:before{content:attr(data-caption)}"
        "#abs{position:absolute;display:inline}#abs:hover{display:block}"
        "</style><div id=parent><div class=box id=one data-caption=A><span id=kid>Text</span></div>"
        "<div class=box id=two></div></div><span id=abs>Absolute</span>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    CssComputeEnvironment env={.width=800,.height=480};CssDocumentStyle *styles;OK(css_document_style_create(doc,&env,&styles));
    AsterNode *one=find(doc->root,NULL,"one"),*two=find(doc->root,NULL,"two"),*kid=find(doc->root,NULL,"kid"),*sheet=find(doc->root,NULL,"sheet");CHECK(one&&two&&kid&&sheet);
    Interaction interaction={0};AsterSelectorContext selectors={.state=state,.context=&interaction};css_document_style_configure(styles,NULL,&selectors);OK(css_document_style_flush(styles));
    NodeStyle *record=one->style_data;uint64_t version=record->computed_version;const CssComputed *address=record->computed;
    css_document_style_interaction(styles,UINT8_MAX);OK(css_document_style_flush(styles));CHECK(record->computed_version==version && record->computed==address);
    for(unsigned i=0;i<30;++i){interaction.hover=i%2?one:two;interaction.focus=i%3?one:NULL;css_document_style_interaction(styles,UINT8_MAX);compare(styles);CHECK(record->computed==address);}
    AsterNode *absolute=find(doc->root,NULL,"abs");CHECK(absolute);
    interaction.hover=NULL;css_document_style_interaction(styles,UINT8_MAX);OK(css_document_style_flush(styles));
    CHECK(((NodeStyle *)absolute->style_data)->computed->inline_before_blockification);
    uint64_t geometry=css_document_geometry_revision(styles);interaction.hover=absolute;css_document_style_interaction(styles,UINT8_MAX);OK(css_document_style_flush(styles));
    CHECK(css_document_geometry_revision(styles)>geometry && !((NodeStyle *)absolute->style_data)->computed->inline_before_blockification);compare(styles);
    OK(aster_node_set_attribute(one,"data-caption","changed",7));compare(styles);
    OK(aster_node_set_attribute(one,"style","font-size:22px;width:23px",strlen("font-size:22px;width:23px")));compare(styles);
    OK(aster_node_set_attribute(kid,"class","box",3));compare(styles);
    OK(aster_node_set_attribute(doc->root->first->next,"style","font-size:20px",14));compare(styles);
    env.width=300;css_document_style_configure(styles,&env,NULL);compare(styles);
    /* A failed generation must not reuse rendered/effect state reset during
     * cleanup. Existing exhaustive document-style tests cover every OOM. */
    css_document_style_invalidate(styles);memory.fail_at=memory.calls+1;
    CHECK(css_document_style_flush(styles)==ASTER_NOMEM);memory.fail_at=0;compare(styles);
    css_document_motion_reset(styles);compare(styles);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS style reuse vs forced recomputation, interaction, inherited values, attr(), environment and recovery");return 0;
}
