/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "select.h"
#include "aster/script.h"
#include "test_memory.h"
static AsterNode *option(AsterDocument *d,const char *text)
{AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"option",NULL,0),*t=dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,strlen(text));CHECK(n&&t);dom_insert(n,t,NULL);return n;}
static AsterStatus operation(AsterNode *select,AsterNode *extra,unsigned op)
{
    if(op==0){AsterNode *text=dom_select_item(select,2)->first;return dom_select_value_set(select,text->data.data,text->data.length);}
    if(op==1)return dom_select_length_set(select,8);
    if(op==2)return dom_select_replace(select,7,extra);
    if(op==3){HtmlBuffer text={0};AsterStatus status=dom_option_string(dom_select_item(select,2),0,&text);html_buffer_free(select->document->owner,&text);return status;}
    AsterNode *copy=dom_clone_tree(select);if(!copy)return ASTER_NOMEM;dom_discard(copy);return ASTER_OK;
}
static void failures(void)
{
    size_t total=0;
    for(unsigned op=0;op<5;++op)for(size_t position=1;position<200;++position){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *d;OK(aster_document_create(a,&d));
        AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"select",NULL,0);CHECK(n);dom_insert(d->root,n,NULL);
        dom_insert(n,option(d,"A"),NULL);dom_insert(n,option(d,"BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"),NULL);dom_insert(n,option(d,"CCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCC"),NULL);
        AsterNode *extra=option(d,"extra");dom_select_index_set(n,1);size_t nodes=d->node_count;
        m.fail_at=m.calls+position;AsterStatus status=operation(n,extra,op);bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected){CHECK(dom_select_index(n)==1);CHECK(dom_select_count(n)==3);CHECK(d->node_count==nodes);}
        OK(operation(n,extra,op));if(op==0)CHECK(dom_select_index(n)==2);if(op==1||op==2)CHECK(dom_select_count(n)==8);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
        if(!injected){total+=position-1;break;}CHECK(position<199);
    }
    printf("PASS: native select transaction recovery at %zu allocation positions\n",total);
}
static void lifetime(void)
{
    for(unsigned i=0;i<100;++i){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *d;OK(aster_document_create(a,&d));AsterScript *s;AsterScriptConfig c={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&c,&s));
        const char source[]="var sel=document.createElement('select');sel.add(new Option('A'));sel.add(new Option('B'));var opts=sel.options,chosen=sel.selectedOptions;sel[4]=new Option('E');opts.selectedIndex=4;if(chosen[0]!==sel[4])throw Error('collection');var other=document.implementation.createHTMLDocument();other.adoptNode(sel);sel=null;chosen=null;if(opts[4].ownerDocument!==other)throw Error('owner');opts.length=0;opts=null;other=null;";
        OK(aster_script_evaluate(s,source,sizeof(source)-1,"select-lifetime.js",false));aster_script_collect(s);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    }
    puts("PASS: 100 select collection/GC/adoption/teardown cycles");
}
int main(void){failures();lifetime();printf("AsterNode=%zu bytes, no per-node select allocation\n",sizeof(AsterNode));return 0;}
