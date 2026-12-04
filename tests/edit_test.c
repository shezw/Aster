/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "edit.h"
#include "aster/script.h"
#include "test_memory.h"
static void value(AsterNode *n,const char *expected)
{AsterStringView v;OK(dom_edit_get(n,&v));CHECK(v.length==strlen(expected)&&!memcmp(v.data,expected,v.length));}
static AsterStatus operation(AsterNode *n,unsigned op)
{
    bool changed;switch(op){
    case 0:return dom_edit_set(n,"X😀Y",6);
    case 1:return dom_edit_replace(n,"XYZ",3,1,2,0,&changed);
    case 2:return aster_node_set_attribute(n,"type","checkbox",8);
    case 3:return aster_node_set_attribute(n,"type","url",3);
    case 4:return aster_node_remove_attribute(n,"type");
    case 5:{AsterNode *copy=dom_clone_tree(n);if(!copy)return ASTER_NOMEM;dom_discard(copy);return ASTER_OK;}
    case 6:return aster_node_set_attribute(n,"value","new",3);
    default:return dom_edit_reset(n);
    }
}
static void failures(void)
{
    size_t total=0;
    for(unsigned op=0;op<8;++op)for(size_t position=1;position<200;++position){
        TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"input",NULL,0);CHECK(n);
        OK(aster_node_set_attribute(n,"value"," A\nB ",5));value(n," AB ");
        if(op==4)OK(aster_node_set_attribute(n,"type","url",3));
        bool changed;OK(dom_edit_selection(n,1,2,2,&changed));
        memory.fail_at=memory.calls+position;AsterStatus status=operation(n,op);bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected){value(n,op==4?"AB":" AB ");CHECK(n->edit->start==1&&n->edit->end==2);}
        OK(operation(n,op));OK(aster_document_destroy(d));OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
        if(!injected){total+=position-1;break;}CHECK(position<199);
    }
    printf("PASS: native value/range/type/attribute/clone OOM recovery at %zu allocation positions\n",total);
}
static void evaluate(AsterScript *s,const char *code){OK(aster_script_evaluate(s,code,strlen(code),"controls-test.js",false));}
static void lifecycles(void)
{
    for(unsigned run=0;run<100;++run){
        TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d;OK(aster_document_create(a,&d));AsterScript *s;AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&config,&s));
        evaluate(s,"var n=document.createElement('input'), events=[]; n.onselect=e=>events.push([e.type,e.isTrusted,e.bubbles,e.cancelable]);n.onselectionchange=e=>events.push([e.type,e.isTrusted,e.bubbles,e.cancelable]);n.value='abc';n.setSelectionRange(0,2);n.setSelectionRange(1,2);n.setSelectionRange(1,2);if(events.length)throw Error('synchronous event');");
        uint64_t delay;OK(aster_pump(a,64,&delay));
        evaluate(s,"if(JSON.stringify(events)!==JSON.stringify([['selectionchange',true,true,false],['select',true,true,false],['select',true,true,false]]))throw Error(JSON.stringify(events));events=[];n.defaultValue='original';n.value='changed';n.cloneNode(true);var d=document.implementation.createHTMLDocument();d.adoptNode(n);n.setSelectionRange(0,1);");
        /* Tear down with pending tasks and a node adopted into an inert document. */
        OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
    }
    puts("PASS: 100 full document/realm lifecycles, trusted deferred/coalesced events and pending-task destruction");
}
static void event_failures(void)
{
    for(size_t position=1;position<=4;++position){
        TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d;OK(aster_document_create(a,&d));AsterScript *s;AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&config,&s));
        evaluate(s,"var n=document.createElement('input');n.value='abc';");uint64_t delay;OK(aster_pump(a,64,&delay));
        AsterNode *n=NULL;for(AsterNode *p=d->nodes;p;p=p->all_next)if(dom_is(p,"input")){n=p;break;}CHECK(n);
        memory.fail_at=memory.calls+position;bool changed;OK(dom_edit_selection(n,0,1,0,&changed));CHECK(changed);CHECK(memory.calls>=memory.fail_at);memory.fail_at=0;
        CHECK(aster_script_checkpoint(s)==ASTER_NOMEM);OK(aster_pump(a,64,&delay));OK(dom_edit_selection(n,1,2,0,&changed));OK(aster_pump(a,64,&delay));
        OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
    }
    puts("PASS: event record/timer OOM recovery and cancellation at all four queue allocations");
}
static void joined_unicode(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"input",NULL,0);CHECK(n);
    OK(dom_edit_set(n,"😀",4));bool changed;OK(dom_edit_replace(n,"\xed\xb8\x80",3,1,2,3,&changed));value(n,"😀");
    OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
}
int main(void)
{joined_unicode();failures();lifecycles();event_failures();printf("DomEdit=%zu bytes, AsterNode=%zu bytes before allocator metadata\n",sizeof(struct DomEdit),sizeof(AsterNode));return 0;}
