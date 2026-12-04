/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "aster/script.h"
#include "test_memory.h"
static const char source[]="<?xml version='1.0'?><!DOCTYPE r [<!ENTITY value 'expanded'>]><r xmlns='urn:r' xmlns:p='urn:p'>"
    "<p:Item p:A='value'><!--c--><?pi x?><![CDATA[a<b]]>&value;</p:Item>"
    "<template xmlns='http://www.w3.org/1999/xhtml'><p:Item p:A='template'/><template><p:Nested/></template></template></r>";
static void native_failures(void)
{
    size_t required=0;
    for (size_t failure=0;;++failure) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d)); d->xml_kind=1;
        size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
        AsterNode *fragment=NULL; AsterStatus status=dom_xml_parse(d,NULL,source,sizeof(source)-1,&fragment);
        if (status!=ASTER_OK && status!=ASTER_NOMEM) fprintf(stderr,"parse failure=%zu status=%s\n",failure,aster_status_string(status));
        HtmlBuffer output={0};
        if (status==ASTER_OK) status=dom_xml_serialize(fragment,true,true,&output);
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        else { if (status!=ASTER_OK && status!=ASTER_NOMEM) fprintf(stderr,"failure=%zu status=%s\n",failure,aster_status_string(status)); CHECK(status==ASTER_OK || status==ASTER_NOMEM); }
        memory.fail_at=0; html_buffer_free(a,&output); dom_discard(fragment);
        fragment=NULL; OK(dom_xml_parse(d,NULL,source,sizeof(source)-1,&fragment));
        OK(dom_xml_serialize(fragment,true,true,&output)); CHECK(strstr(output.data,"expanded"));
        html_buffer_free(a,&output); dom_discard(fragment);
        OK(aster_document_destroy(d)); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (failure==required) break;
    }
    printf("XML parse/namespace/serialization: %zu allocation failure positions recovered\n",required);
}
static void log_error(void *context,bool error,const char *text,size_t length)
{ (void)context; if (error) fprintf(stderr,"JS: %.*s\n",(int)length,text); }
static void evaluate(AsterScript *s,const char *text)
{ OK(aster_script_evaluate(s,text,strlen(text),"xml-test.js",false)); }
static void script_lifetimes(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    AsterScript *s; AsterScriptConfig config={.stack_limit=1024*1024,.log=log_error}; OK(aster_script_create(d,&config,&s));
    evaluate(s,"function churn(){const d=new DOMParser().parseFromString('<r xmlns=\"urn:r\"><x/></r>','application/xml');"
        "const n=d.documentElement;n.innerHTML='<a>text</a><![CDATA[cdata]]>';d.memo=n;n.memo=d;"
        "const copy=document.importNode(n,true);const other=document.implementation.createDocument(null,'r');"
        "other.adoptNode(copy);new XMLSerializer().serializeToString(other);n.innerHTML='<broken';}"
        "function run(){try{churn()}catch(e){if(e.name!=='SyntaxError')throw e}}");
    size_t baseline=0;
    for (size_t i=0;i<102;++i) { evaluate(s,"run()"); aster_script_collect(s); if (i==1) baseline=memory.bytes; else if (i>1) CHECK(memory.bytes==baseline); }
    OK(aster_script_destroy(s)); OK(aster_document_destroy(d)); OK(aster_destroy(a)); CHECK(!memory.bytes);
    puts("100 XML parse/serialize/import/adopt/error cycles: stable heap");
}
static AsterStatus entropy_failure(void *context,void *data,size_t length)
{ (void)context; (void)data; (void)length; return ASTER_IO; }
static void failures(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d)); d->xml_kind=1;
    AsterNode *n=NULL; size_t before=memory.bytes;
    const char *bad="<r xmlns:p='urn:temporary'><template xmlns='http://www.w3.org/1999/xhtml'>"
        "<p:x p:attr='v'/><template><p:nested/></template></template><bad></r>";
    for (size_t i=0;i<100;++i) CHECK(dom_xml_parse(d,NULL,bad,strlen(bad),&n)==ASTER_CORRUPT);
    CHECK(memory.bytes==before && !d->namespaces && !d->template_document);
    AsterNode *template=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"template",NULL,0); CHECK(template);
    before=memory.bytes;
    for (size_t i=0;i<100;++i) CHECK(dom_xml_parse(d,NULL,bad,strlen(bad),&n)==ASTER_CORRUPT);
    CHECK(memory.bytes==before && !d->namespaces && !d->template_document->namespaces);
    dom_discard(template); dom_document_destroy(d->template_document); before=memory.bytes;
    const char *external="<!DOCTYPE r [<!ENTITY x SYSTEM 'file:///not-readable'>]><r>&x;</r>";
    CHECK(dom_xml_parse(d,NULL,external,strlen(external),&n)==ASTER_CORRUPT);
    a->config.platform.random_bytes=entropy_failure;
    CHECK(dom_xml_parse(d,NULL,"<r/>",4,&n)==ASTER_IO); CHECK(!n && memory.bytes==before);
    a->config.platform.random_bytes=NULL;
    CHECK(dom_xml_parse(d,NULL,"<r/>",4,&n)==ASTER_UNSUPPORTED);
    OK(aster_document_destroy(d)); OK(aster_destroy(a)); CHECK(!memory.bytes);
    puts("XML malformed input, external entity and host entropy failures cleanly reported");
}
static void script_failures(void)
{
    size_t required=0;
    for (size_t failure=0;;++failure) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
        AsterScript *s; AsterScriptConfig config={.stack_limit=1024*1024}; OK(aster_script_create(d,&config,&s));
        evaluate(s,"function exercise(){const d=new DOMParser().parseFromString('<r xmlns=\"urn:r\"><x/></r>','text/xml');"
            "d.documentElement.innerHTML='<a><![CDATA[value]]></a>';"
            "const copy=document.importNode(d.documentElement,true);d.adoptNode(copy);"
            "new XMLSerializer().serializeToString(copy);"
            "document.implementation.createDocument('urn:two','p:r',document.implementation.createDocumentType('r','',''));}");
        size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
        AsterStatus status=aster_script_evaluate(s,"exercise()",10,"xml-oom.js",false);
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        else CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        memory.fail_at=0; aster_script_collect(s); evaluate(s,"exercise()"); aster_script_collect(s);
        CHECK(((AsterDocument *)a->documents)==d && !d->next);
        OK(aster_script_destroy(s)); OK(aster_document_destroy(d)); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (failure==required) break;
    }
    printf("XML JS factory/parser/import/serializer: %zu allocation failure positions recovered\n",required);
}
static void invalid_namespace_output(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d)); d->xml_kind=1;
    const char *prefixes[]={"xml","other","xmlns","p"};
    const char *values[]={"urn:wrong","http://www.w3.org/XML/1998/namespace","urn:wrong",""};
    for (size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);++i) {
        AsterNode *root=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_NONE,"root",NULL,0); CHECK(root);
        OK(dom_attribute(root,ASTER_NS_XMLNS,"xmlns",prefixes[i],values[i],strlen(values[i])));
        HtmlBuffer output={0}; CHECK(dom_xml_serialize(root,true,true,&output)==ASTER_CORRUPT);
        html_buffer_free(a,&output); dom_discard(root);
    }
    OK(aster_document_destroy(d)); OK(aster_destroy(a)); CHECK(!memory.bytes);
    puts("Reserved and unbound namespace declarations reject strict XML output");
}
static void queued_script_adoption(void)
{
    for (unsigned async=0;async<2;++async) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
        AsterScript *s; AsterScriptConfig config={.stack_limit=1024*1024,.log=log_error}; OK(aster_script_create(d,&config,&s));
        char html[1024]; snprintf(html,sizeof(html),"<!doctype html><body>"
            "<script>globalThis.ran=false</script><script type=module %s id=move>globalThis.ran=true</script>"
            "<script>const other=document.implementation.createDocument(null,'root');"
            "other.adoptNode(document.getElementById('move'))</script>",async ? "async" : "");
        AsterHTMLParser *parser; AsterHTMLOptions options={.scripting=true}; OK(aster_html_parser_create(d,NULL,&options,&parser));
        OK(aster_html_parser_feed(parser,html,strlen(html),true)); OK(aster_html_parser_destroy(parser));
        uint64_t delay; OK(aster_pump(a,100,&delay)); evaluate(s,"if(ran)throw Error('adopted queued script executed')");
        OK(aster_script_destroy(s)); OK(aster_document_destroy(d)); OK(aster_destroy(a)); CHECK(!memory.bytes);
    }
    puts("Queued deferred and async modules adopted into XML do not execute");
}
int main(void) { native_failures(); script_lifetimes(); failures(); script_failures(); invalid_namespace_output(); queued_script_adoption(); return 0; }
