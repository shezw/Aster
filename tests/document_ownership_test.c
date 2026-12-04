/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "live_range.h"
#include "aster/script.h"
#include "document_style.h"
#include "test_memory.h"
static void log_message(void *context,bool error,const char *text,size_t length)
{ (void)context; if (error) fprintf(stderr,"JS: %.*s\n",(int)length,text); }
static void evaluate(AsterScript *s,const char *source)
{ OK(aster_script_evaluate(s,source,strlen(source),"ownership.js",false)); }
static void parse(AsterDocument *d,const char *source)
{
    AsterHTMLParser *p; AsterHTMLOptions options={.scripting=true};
    OK(aster_html_parser_create(d,NULL,&options,&p));
    OK(aster_html_parser_feed(p,source,strlen(source),true)); OK(aster_html_parser_destroy(p));
}
static AsterScript *script(AsterDocument *d,bool logging)
{
    AsterScript *s; AsterScriptConfig config={.stack_limit=1024*1024,.log=logging ? log_message : NULL};
    OK(aster_script_create(d,&config,&s)); return s;
}
static size_t documents(Aster *a)
{ size_t count=0; for (AsterDocument *d=a->documents;d;d=d->next) ++count; return count; }
static void lifetimes(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    AsterScript *s=script(d,true); parse(d,"<!doctype html><body>");
    evaluate(s,"function assert(v){if(!v)throw Error('ownership assertion')}"
        "function churn(){const d=document.implementation.createHTMLDocument('local'),n=d.createElement('div');"
        "d.memo={value:42};n.style.color='red';n.style.self=n.style;d.body.appendChild(n);"
        "n.innerHTML='<b>text</b>';n.addEventListener('event',()=>d.title);n.loop=d;"
        "document.body.appendChild(n);d.adoptNode(n);assert(n.firstChild.ownerDocument===d);"
        "assert(n.style.color==='red');const copy=document.importNode(n,true);assert(copy.firstChild.ownerDocument===document)}");
    size_t baseline=0;
    for (size_t i=0;i<102;++i) {
        evaluate(s,"churn()"); aster_script_collect(s); CHECK(documents(a)==1);
        if (i==1) baseline=memory.bytes; else if (i>1) CHECK(memory.bytes==baseline);
    }
    evaluate(s,"globalThis.held=(()=>{const d=document.implementation.createHTMLDocument();"
        "d.memo={value:42};const n=d.createElement('div');n.owner=d;return n})()");
    aster_script_collect(s); CHECK(documents(a)==2);
    evaluate(s,"assert(held.ownerDocument===held.owner && held.ownerDocument.memo.value===42)");
    AsterDocument *foreign=a->documents; CHECK(foreign!=d); AsterNode *retained=NULL;
    for (AsterNode *n=foreign->nodes;n;n=n->all_next) if (dom_is(n,"div")) retained=n;
    CHECK(retained); OK(aster_node_retain(retained));
    evaluate(s,"held=null"); aster_script_collect(s); CHECK(documents(a)==2);
    CHECK(retained->document==foreign); aster_node_release(retained); aster_script_collect(s); CHECK(documents(a)==1);
    OK(aster_script_destroy(s)); OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks==1);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("100 inert-document create/adopt/import/GC cycles: stable heap; JS and C roots preserved");
}
static void allocation_failures(void)
{
    const char *source="exercise()"; size_t required=0;
    for (size_t failure=0;;++failure) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
        AsterScript *s=script(d,getenv("ASTER_TEST_TRACE")!=NULL); parse(d,"<!doctype html><body>");
        evaluate(s,"function exercise(){const a=document.implementation.createHTMLDocument('title');"
            "const b=document.implementation.createHTMLDocument(),n=a.createElement('div');"
            "n.setAttributeNS('urn:two','b:value','x');n.innerHTML='<span>text</span>';n.style.color='red';"
            "const t=a.createElement('template');t.innerHTML='<div><template><b>nested</b></template></div>';n.appendChild(t);"
            "n.appendChild(a.createElementNS('urn:one','a:item'));a.body.appendChild(n);const copy=b.importNode(n,true);b.adoptNode(n);"
            "if(copy.ownerDocument!==b || n.firstChild.ownerDocument!==b || n.style.color!=='red' || t.content.ownerDocument===b ||"
            "t.content.firstChild.ownerDocument!==t.content.ownerDocument)throw Error('ownership')}");
        size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
        AsterStatus status=aster_script_evaluate(s,source,strlen(source),"faults.js",false);
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        else CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        memory.fail_at=0; aster_script_collect(s);
        evaluate(s,"exercise()"); aster_script_collect(s); CHECK(documents(a)==1);
        OK(aster_script_destroy(s)); OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks==1);
        OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (failure==required) break;
    }
    printf("Document factory/import/adoption: %zu allocation failure positions recovered\n",required);
}
static void native_adoption(void)
{
    for (unsigned copy=0;copy<2;++copy) {
        size_t required=0;
        for (size_t failure=0;;++failure) {
            TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *from,*to;
            OK(aster_document_create(a,&from)); OK(aster_document_create(a,&to));
            AsterNamespace element,attribute,occupied;
            OK(dom_namespace(from,"urn:element",11,true,&element)); OK(dom_namespace(from,"urn:attribute",13,true,&attribute));
            OK(dom_namespace(to,"urn:occupied",12,true,&occupied)); DomNamespace *original=to->namespaces;
            AsterNode *n=dom_new(from,ASTER_NODE_ELEMENT,element,"item",NULL,0); CHECK(n); dom_insert(from->root,n,NULL);
            OK(dom_attribute(n,attribute,"a","value","kept",4)); OK(aster_node_set_attribute(n,"style","color:red",9));
            CssDocumentStyle *styles; const CssDeclarationBlock *block; OK(css_document_style_acquire(from,&styles));
            OK(css_document_inline(styles,n,&block));
            size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
            AsterNode *result=n; AsterStatus status=copy ? dom_copy(to,n,true,&result) : dom_adopt(to,n);
            if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
            memory.fail_at=0;
            if (status!=ASTER_OK) {
                CHECK(status==ASTER_NOMEM && n->document==from && n->parent==from->root && to->namespaces==original);
                if (copy) OK(dom_copy(to,n,true,&result)); else OK(dom_adopt(to,n));
            }
            CHECK(result->document==to && result->ns!=occupied && result->attributes[0].ns!=occupied);
            CHECK(aster_node_namespace_uri(result).length==11);
            if (copy) CHECK(n->document==from && n->parent==from->root);
            else { const CssDeclarationBlock *moved; OK(css_document_style_acquire(to,&styles));
                OK(css_document_inline(styles,n,&moved)); CHECK(moved==block); }
            OK(aster_document_destroy(from)); OK(aster_document_destroy(to)); CHECK(aster_memory_stats(a).live_blocks==1);
            OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
            if (failure==required) break;
        }
        printf("Native %s: %zu failure positions preserve source and namespace mappings\n",copy ? "copy" : "adopt",required);
    }
}
static void parser_adoption(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    AsterScript *s=script(d,true); AsterHTMLParser *p; AsterHTMLOptions options={.scripting=true};
    OK(aster_html_parser_create(d,NULL,&options,&p));
    const char *before="<!doctype html><body><div id=move><b>before<script>"
        "globalThis.foreign=document.implementation.createHTMLDocument();"
        "globalThis.moved=document.getElementById('move');foreign.adoptNode(moved);"
        "moved=null;foreign=null;</script>";
    OK(aster_html_parser_feed(p,before,strlen(before),false));
    aster_script_collect(s); CHECK(documents(a)==2);
    AsterDocument *other=a->documents; CHECK(other!=d);
    AsterNode *moved=NULL;
    for (AsterNode *n=other->nodes;n;n=n->all_next) if (dom_is(n,"div")) moved=n;
    CHECK(moved); OK(aster_node_retain(moved));
    const char *after="text<!--comment--><i>inside</i></b></div><p>tail";
    OK(aster_html_parser_feed(p,after,strlen(after),true));
    for (AsterNode *n=other->nodes;n;n=n->all_next) {
        CHECK(n->document==other);
        if (n->parent) CHECK(n->parent->document==other);
        if (dom_is(n,"div")) moved=n;
    }
    CHECK(moved); char *serialized; size_t length; OK(aster_node_serialize(moved,true,&serialized,&length));
    CHECK(strstr(serialized,"text<!--comment--><i>inside</i>")); aster_free(a,serialized);
    aster_node_release(moved); OK(aster_html_parser_destroy(p)); aster_script_collect(s); CHECK(documents(a)==1);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Parser resumes into an adopted open element across GC, without mixed-document children");
}
static void native_parser_ownership(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *from,*to;
    OK(aster_document_create(a,&from)); OK(aster_document_create(a,&to));
    AsterHTMLParser *p; OK(aster_html_parser_create(from,NULL,NULL,&p));
    const char *source="<!doctype html><div>before";
    OK(aster_html_parser_feed(p,source,strlen(source),false));
    AsterNode *n=NULL; for (AsterNode *it=from->nodes;it;it=it->all_next) if (dom_is(it,"div")) n=it;
    CHECK(n); OK(aster_node_insert(to->root,n,NULL));
    CHECK(aster_document_destroy(to)==ASTER_BUSY); aster_document_collect(to);
    OK(aster_html_parser_feed(p,"after",5,false));
    CHECK(n->first && n->first->document==to && n->first->data.length==11);
    OK(aster_html_parser_destroy(p)); OK(aster_document_destroy(to)); OK(aster_document_destroy(from));
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Native document destruction refuses live foreign parser roots");
}
static void template_native_lifetimes(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    size_t baseline=0;
    for (size_t i=0;i<102;++i) {
        AsterNode *t,*child; OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"template",NULL,0,&t));
        AsterDocument *inert=t->template_content->document; CHECK(inert!=d && inert==d->template_document);
        OK(aster_node_create(inert,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"template",NULL,0,&child));
        OK(aster_node_insert(t->template_content,child,NULL)); CHECK(child->template_content->document==inert);
        aster_node_release(child); aster_node_release(t); aster_document_collect(d);
        CHECK(d->node_count==1 && inert->node_count==1 && documents(a)==2);
        if (i==1) baseline=memory.bytes; else if (i>1) CHECK(memory.bytes==baseline);
    }
    AsterNode *t,*child; OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"template",NULL,0,&t));
    AsterDocument *inert=t->template_content->document;
    OK(aster_node_create(inert,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,"kept",4,&child));
    OK(aster_node_insert(t->template_content,child,NULL)); aster_node_release(t); aster_document_collect(d);
    CHECK(child->parent->template_host==t && t->document==d);
    CHECK(aster_document_destroy(inert)==ASTER_BUSY); OK(aster_document_destroy(d));
    CHECK(documents(a)==1 && inert->template_owner==NULL && child->parent->template_host==NULL);
    CHECK(child->data.length==4 && !memcmp(child->data.data,"kept",4));
    aster_node_release(child); aster_document_collect(inert); CHECK(!documents(a));
    CHECK(aster_memory_stats(a).live_blocks==1); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("100 native template cycles stable; retained contents survive host-document destruction");
}
static void template_script_lifetimes(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    AsterScript *s=script(d,true); parse(d,"<!doctype html><body>");
    evaluate(s,"function assert(v){if(!v)throw Error('template ownership')}"
        "function templates(){const a=document.implementation.createHTMLDocument(),b=document.implementation.createHTMLDocument();"
        "const t=a.createElement('template');t.innerHTML='<div><template><b>text</b></template></div>';"
        "t.content.memo={host:t};b.adoptNode(t);const c=a.importNode(t,true);"
        "assert(c.content.ownerDocument!==a && c.content.firstChild.ownerDocument===c.content.ownerDocument);"
        "assert(t.content.memo.host===t);}");
    size_t baseline=0;
    for (size_t i=0;i<102;++i) {
        evaluate(s,"templates()"); aster_script_collect(s); CHECK(documents(a)==1);
        if (i==1) baseline=memory.bytes; else if (i>1) CHECK(memory.bytes==baseline);
    }
    evaluate(s,"globalThis.inertHeld=(()=>{const d=document.implementation.createHTMLDocument(),t=d.createElement('template');"
        "const inert=t.content.ownerDocument;inert.memo=42;return inert})()");
    aster_script_collect(s); AsterDocument *held=a->documents;
    CHECK(documents(a)==2 && held->inert_template && !held->template_owner);
    evaluate(s,"assert(inertHeld.memo===42 && inertHeld.createElement('template').content.ownerDocument===inertHeld);inertHeld=null");
    aster_script_collect(s); CHECK(documents(a)==1);
    evaluate(s,"globalThis.cached=document.createElement('template').content.ownerDocument;cached.memo=17;cached=null");
    aster_script_collect(s); CHECK(documents(a)==2);
    evaluate(s,"assert(document.createElement('template').content.ownerDocument.memo===17)");
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("100 JS template clone/adopt/import cycles stable; shared inert-document identity survives GC");
}
static void template_adoption_failures(void)
{
    for (unsigned existing=0;existing<2;++existing) {
        size_t required=0;
        for (size_t failure=0;;++failure) {
            TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *from,*to;
            OK(aster_document_create(a,&from)); OK(aster_document_create(a,&to));
            AsterNode *t=dom_new(from,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"template",NULL,0); CHECK(t); dom_insert(from->root,t,NULL);
            AsterDocument *inert=t->template_content->document,*destination=NULL;
            AsterNamespace item,attribute;
            OK(dom_namespace(inert,"urn:item",8,true,&item)); OK(dom_namespace(inert,"urn:attr",8,true,&attribute));
            AsterNode *nested=dom_new(inert,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"template",NULL,0); CHECK(nested);
            dom_insert(t->template_content,nested,NULL);
            AsterNode *child=dom_new(inert,ASTER_NODE_ELEMENT,item,"item",NULL,0); CHECK(child); dom_insert(nested->template_content,child,NULL);
            OK(dom_attribute(child,attribute,"a","value","kept",4)); OK(aster_node_set_attribute(child,"style","color:red",9));
            CssDocumentStyle *styles; const CssDeclarationBlock *block; OK(css_document_style_acquire(inert,&styles));
            OK(css_document_inline(styles,child,&block));
            DomNamespace *namespaces=NULL;
            if (existing) { OK(dom_template_document(to,&destination)); AsterNamespace occupied;
                OK(dom_namespace(destination,"urn:occupied",12,true,&occupied)); namespaces=destination->namespaces; }
            size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
            AsterStatus status=dom_adopt(to,t);
            if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
            memory.fail_at=0;
            if (status!=ASTER_OK) {
                CHECK(status==ASTER_NOMEM && t->document==from && t->parent==from->root && t->template_content->document==inert);
                CHECK(to->template_document==destination);
                if (destination) CHECK(destination->namespaces==namespaces);
                CHECK(child->document==inert && child->ns==item && child->attributes[0].ns==attribute);
                OK(dom_adopt(to,t));
            }
            destination=to->template_document; CHECK(destination && destination!=inert);
            CHECK(t->document==to && t->template_content->document==destination && nested->document==destination);
            CHECK(nested->template_content->document==destination && child->document==destination);
            const CssDeclarationBlock *moved; OK(css_document_style_acquire(destination,&styles));
            OK(css_document_inline(styles,child,&moved)); CHECK(moved==block);
            OK(aster_document_destroy(from)); OK(aster_document_destroy(to)); CHECK(aster_memory_stats(a).live_blocks==1);
            OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
            if (failure==required) break;
        }
        printf("Template adoption into %s inert document: %zu OOM positions rollback and recover\n",existing ? "existing" : "new",required);
    }
}
static void relative_mutation_failures(void)
{
    size_t required=0;
    for(size_t failure=0;;++failure){
        TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *doc;
        OK(aster_document_create(a,&doc));
        AsterNode *parent=dom_new(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"div",NULL,0);
        AsterNode *wrapper=dom_new(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"span",NULL,0);
        AsterNode *child=dom_new(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"i",NULL,0);
        CHECK(parent && wrapper && child);
        dom_insert(doc->root,parent,NULL);dom_insert(parent,wrapper,NULL);dom_insert(wrapper,child,NULL);
        DomTreeArgument args[]={{.node=child},{.text={"part",4}}};
        size_t start=memory.calls;if(failure)memory.fail_at=start+failure;
        AsterStatus status=dom_edit_nodes(wrapper,DOM_REPLACE_WITH,args,2);
        if(!failure){CHECK(status==ASTER_OK);required=memory.calls-start;}
        else{
            CHECK(status==ASTER_NOMEM && wrapper->parent==parent);
            memory.fail_at=0;
            DomTreeArgument retry[]={{.node=child},{.text={"part",4}}};
            OK(dom_edit_nodes(wrapper,DOM_REPLACE_WITH,retry,2));
        }
        CHECK(!wrapper->parent && parent->first==child && child->next==parent->last);
        CHECK(parent->last->type==ASTER_NODE_TEXT && !strcmp(html_string(&parent->last->data),"part"));
        OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_blocks==1);
        OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
        if(failure==required)break;
    }
    printf("Relative variadic mutation: %zu allocation failure positions recovered\n",required);
}
static void clone_document_failures(void)
{
    size_t required=0;
    for(size_t failure=0;;++failure){
        TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *source,*copy=NULL;
        OK(aster_document_create(a,&source));
        parse(source,"<!doctype html><title>Original</title><template><b>inside</b></template><p>tail");
        AsterNode *root=source->root->last;
        size_t start=memory.calls;if(failure)memory.fail_at=start+failure;
        AsterStatus status=dom_clone_document(source,true,&copy);
        if(!failure)required=memory.calls-start;
        else{
            CHECK(status==ASTER_NOMEM && copy==NULL && source->root->last==root);
            memory.fail_at=0;
            OK(dom_clone_document(source,true,&copy));
        }
        CHECK(copy && copy->root->last!=root && copy->root->last->document==copy);
        CHECK(copy->template_document && copy->template_document!=source->template_document);
        OK(aster_document_destroy(copy));OK(aster_document_destroy(source));
        CHECK(aster_memory_stats(a).live_blocks==1);OK(aster_destroy(a));
        CHECK(!memory.blocks && !memory.bytes);
        if(failure==required)break;
    }
    printf("Deep document clone: %zu allocation failure positions recovered\n",required);
}
static void range_contents_failures(void)
{
    for (DomRangeContents mode=DOM_RANGE_DELETE;mode<=DOM_RANGE_COPY;++mode) {
        size_t required=0;
        for (size_t failure=0;;++failure) {
            TestMemory memory={0};
            Aster *a=test_instance(&memory);
            AsterDocument *doc;
            OK(aster_document_create(a,&doc));
            parse(doc,"<body><p id=x>abcd</p><b><span>mid</span></b><i>xyz</i>");
            AsterNode *body=doc->root->last->last;
            CHECK(dom_is(body,"body"));
            AsterNode *left=body->first->first,*middle=body->first->next,*right=body->last->first;
            AsterNode *fragment=mode==DOM_RANGE_DELETE?NULL:dom_new(doc,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
            CHECK(mode==DOM_RANGE_DELETE || fragment);
            DomLiveRange *r=dom_range_new(doc);
            CHECK(r);
            DomPoint start={left,2},end={right,1};
            dom_range_assign(r,start,end);
            size_t calls=memory.calls,bytes=memory.bytes,nodes=doc->node_count;
            if (failure) memory.fail_at=calls+failure;
            AsterStatus st=dom_range_contents(r,mode,fragment,NULL,NULL);
            if (!failure) { CHECK(st==ASTER_OK); required=memory.calls-calls; }
            else {
                CHECK(st==ASTER_NOMEM && middle->parent==body && (!fragment || !fragment->first));
                CHECK(memory.bytes==bytes && doc->node_count==nodes);
                CHECK(!strcmp(html_string(&left->data),"abcd") && !strcmp(html_string(&right->data),"xyz"));
                CHECK(r->start.node==left && r->start.offset==2 && r->end.node==right && r->end.offset==1);
                memory.fail_at=0;
                OK(dom_range_contents(r,mode,fragment,NULL,NULL));
            }
            if (mode==DOM_RANGE_COPY) {
                CHECK(middle->parent==body && fragment->first->next!=middle);
                CHECK(r->start.node==left && r->end.node==right);
            } else {
                CHECK(r->start.node==body && r->end.node==body && r->start.offset==1 && r->end.offset==1);
                CHECK(!strcmp(html_string(&left->data),"ab") && !strcmp(html_string(&right->data),"yz"));
                CHECK(middle->parent==fragment);
                if (fragment) CHECK(fragment->first->next==middle);
            }
            dom_range_free(r);
            OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_blocks==1);
            OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
            if (failure==required) break;
        }
        printf("Range contents mode %d: %zu allocation failure positions recovered\n",(int)mode,required);
    }
}

static void range_deep_boundary(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    AsterNode *container=dom_new(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"section",NULL,0);
    CHECK(container);dom_insert(doc->root,container,NULL);
    AsterNode *tip=container;
    const size_t depth=1024;
    for (size_t level=0;level<depth;++level) {
        AsterNode *child=dom_new(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"i",NULL,0);
        CHECK(child);dom_insert(tip,child,NULL);tip=child;
    }
    AsterNode *text=dom_new(doc,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,"ab",2);
    CHECK(text);dom_insert(tip,text,NULL);
    AsterNode *fragment=dom_new(doc,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
    DomLiveRange *r=dom_range_new(doc);
    CHECK(fragment && r);
    dom_range_assign(r,(DomPoint){text,1},(DomPoint){container,1});
    OK(dom_range_contents(r,DOM_RANGE_EXTRACT,fragment,NULL,NULL));
    AsterNode *copy=fragment->first;
    for (size_t level=0;level<depth;++level) { CHECK(dom_is(copy,"i"));copy=copy->first; }
    CHECK(copy!=text && !strcmp(html_string(&copy->data),"b") && !strcmp(html_string(&text->data),"a"));
    CHECK(r->start.node==container && r->end.node==container && r->end.offset==1);
    dom_range_free(r);
    OK(aster_document_destroy(doc));OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
    puts("Range extraction preserved 1024 partial ancestor shells");
}

int main(void)
{
    range_deep_boundary();range_contents_failures();
    relative_mutation_failures(); clone_document_failures(); lifetimes(); native_adoption(); parser_adoption(); native_parser_ownership(); allocation_failures();
    template_native_lifetimes(); template_script_lifetimes(); template_adoption_failures(); return 0;
}
