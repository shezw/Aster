/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "aster/script.h"
#include "test_memory.h"
static void native(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d,*other;OK(aster_document_create(a,&d));OK(aster_document_create(a,&other));
    AsterNode *e=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"div",NULL,0);CHECK(e);dom_insert(d->root,e,NULL);
    OK(dom_attribute(e,ASTER_NS_NONE,NULL,"id","initial",7));size_t count=d->node_count;
    AsterNode *attr=dom_attribute_node(e,0);CHECK(attr&&d->node_count==count+1);CHECK(attr->data.data==e->attributes[0].value.data);OK(aster_node_retain(attr));
    OK(aster_node_set_data(attr,"new",3));CHECK(aster_node_attribute(e,"id",NULL).length==3);CHECK(dom_attribute_node(e,0)==attr);
    OK(dom_adopt(other,e));CHECK(attr->document==other&&attr->form_owner==e);aster_document_collect(d);CHECK(attr->data.length==3);
    OK(dom_adopt(d,attr));CHECK(!attr->form_owner&&!e->attribute_count);aster_document_collect(other);CHECK(attr->document==d);
    aster_node_release(attr);OK(aster_destroy(a));CHECK(!memory.blocks&&!memory.bytes);
}
static AsterStatus action(AsterNode *e,AsterNode *attr,unsigned op)
{
    if(op==0)return aster_node_set_attribute(e,"id","changed",7);
    if(op==1)return aster_node_set_data(e->attributes[0].node,"changed",7);
    if(op==2||op==5){AsterNode *old;return dom_attribute_attach(e,attr,&old);}
    if(op==3)return dom_adopt(attr->document,e);
    AsterNode *copy=NULL;AsterStatus status=dom_copy(attr->document,e,true,&copy);if(copy)dom_discard(copy);return status;
}
static void failures(void)
{
    size_t positions=0;
    for(unsigned op=0;op<6;++op)for(size_t i=1;i<150;++i){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *d,*other;OK(aster_document_create(a,&d));OK(aster_document_create(a,&other));
        AsterNode *e=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"div",NULL,0);CHECK(e);dom_insert(d->root,e,NULL);
        AsterNamespace ns;OK(dom_namespace(d,"urn:attribute",13,true,&ns));OK(dom_attribute(e,ASTER_NS_NONE,NULL,"id","before",6));OK(dom_attribute(e,ns,"p","key","ns",2));
        AsterNode *old=dom_attribute_node(e,0),*foreign=dom_attribute_node(e,1),*attr=dom_new(other,ASTER_NODE_ATTRIBUTE,ASTER_NS_NONE,"id","after",5);CHECK(old&&foreign&&attr);
        if(op==5){OK(dom_namespace(other,"urn:foreign",11,true,&attr->ns));OK(dom_attribute(e,ASTER_NS_NONE,NULL,"a","",0));OK(dom_attribute(e,ASTER_NS_NONE,NULL,"b","",0));}
        DomNamespace *namespaces=d->namespaces;size_t attributes=e->attribute_count;
        m.fail_at=m.calls+i;AsterStatus status=action(e,attr,op);bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected){CHECK(e->document==d&&old->document==d&&foreign->document==d);CHECK(old->form_owner==e);CHECK(e->attribute_count==attributes&&d->namespaces==namespaces);CHECK(old->data.length==6&&!memcmp(old->data.data,"before",6));}
        OK(action(e,attr,op));OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
        if(!injected){positions+=i-1;break;}CHECK(i<149);
    }
    printf("PASS: Attr mutation/adoption recovery at %zu allocation positions\n",positions);
}
static void script_failures(void)
{
    const char code[]="(()=>{if(document.firstChild)document.removeChild(document.firstChild);const e=document.createElement('div');document.appendChild(e);e.setAttribute('a','one');const a=e.attributes[0];a.value='two';const other=document.implementation.createHTMLDocument();const b=other.createAttributeNS('urn:a','p:b');e.setAttributeNode(b);other.adoptNode(e);const map=e.attributes;a.expando={map};b.value='three';e.removeAttributeNode(b);if(a.ownerDocument!==other||map[0]!==a||b.ownerElement!==null)throw Error('identity');})()";
    size_t required=0;
    for(size_t failure=0;;++failure){
        TestMemory m={0};Aster *owner=test_instance(&m);AsterDocument *d=NULL;OK(aster_document_create(owner,&d));AsterScript *s=NULL;AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&config,&s));
        size_t start=m.calls;if(failure)m.fail_at=start+failure;
        AsterStatus status=aster_script_evaluate(s,code,sizeof(code)-1,"attr-oom.js",false);
        if(!failure){CHECK(status==ASTER_OK);required=m.calls-start;}else CHECK(status==ASTER_OK||status==ASTER_NOMEM);
        m.fail_at=0;aster_script_collect(s);OK(aster_script_evaluate(s,code,sizeof(code)-1,"attr-recovery.js",false));aster_script_collect(s);
        CHECK(aster_document_node_count(d)==1);CHECK(owner->documents==d&&!d->next);
        OK(aster_destroy(owner));CHECK(!m.bytes&&!m.blocks);if(failure==required)break;
    }
    printf("PASS: Attr/NamedNodeMap/adoption/JS graph recovery at %zu allocation positions\n",required);
}
int main(void)
{
    native();failures();script_failures();
    for(unsigned i=0;i<100;++i){TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *d;OK(aster_document_create(a,&d));AsterScript *s;AsterScriptConfig c={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&c,&s));
        const char retained[]="var held=document.createElement('div');held.setAttribute('id','asterAttrRetained');document.appendChild(held);held.attributes[0].expando=123;held=null;";
        OK(aster_script_evaluate(s,retained,sizeof(retained)-1,"attr-retain.js",false));aster_script_collect(s);
        const char check[]="if(asterAttrRetained.attributes[0].expando!==123)throw Error('Attr expando lost');var onlyMap=asterAttrRetained.attributes;asterAttrRetained.remove();";
        OK(aster_script_evaluate(s,check,sizeof(check)-1,"attr-retain-check.js",false));aster_script_collect(s);
        const char check_map[]="if(onlyMap[0].expando!==123||onlyMap[0].ownerElement.attributes!==onlyMap)throw Error('map owner lost');onlyMap=null;";
        OK(aster_script_evaluate(s,check_map,sizeof(check_map)-1,"attr-map-check.js",false));aster_script_collect(s);
        const char code[]="var e=document.createElement('div');e.setAttributeNS('urn:test','p:x','v');var attr=e.attributes[0],map=e.attributes;attr.expando={owner:e};var other=document.implementation.createHTMLDocument();other.adoptNode(e);e=null;other=null;if(map[0]!==attr||attr.ownerElement!==attr.expando.owner)throw Error('identity');attr.value='after';attr.ownerElement.removeAttributeNode(attr);map=null;attr=null;";
        OK(aster_script_evaluate(s,code,sizeof(code)-1,"attr-lifetime.js",false));aster_script_collect(s);CHECK(aster_document_node_count(d)==1);CHECK(a->documents==d&&!d->next);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);}
    printf("PASS: 100 Attr/NamedNodeMap/adoption/expando cycles; AsterNode=%zu DomAttribute=%zu\n",sizeof(AsterNode),sizeof(DomAttribute));return 0;
}
