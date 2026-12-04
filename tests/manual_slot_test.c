/* Aster | Manual slot allocation failure and weak DOM ownership | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "test_memory.h"

static AsterNode *element(AsterDocument *d,const char *tag,AsterNode *parent)
{
    AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,tag,NULL,0);
    CHECK(n);
    if(parent)dom_insert(parent,n,NULL);
    return n;
}
static void run(size_t fail_offset,bool *completed)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterDocument *doc;
    OK(aster_document_create(a,&doc));
    AsterNode *host=element(doc,"div",doc->root),*root=NULL;
    OK(dom_attach_shadow(host,&(DomShadow){.manual=true},&root));
    AsterNode *s1=element(doc,"slot",root),*s2=element(doc,"slot",root);
    AsterNode *all[19],*args[20];
    for(size_t i=0;i<19;++i)all[i]=element(doc,"i",host);
    OK(dom_manual_assign(s1,all,1));
    OK(dom_manual_assign(s2,all+1,1));
    args[0]=args[1]=all[0];
    memcpy(args+2,all+1,18*sizeof(*all));
    memory.fail_at=memory.calls+fail_offset;
    AsterStatus status=dom_manual_assign(s2,args,20);
    memory.fail_at=0;
    if(status==ASTER_NOMEM){
        CHECK(dom_flat_first(s1)==all[0] && !dom_flat_next(all[0]));
        CHECK(dom_flat_first(s2)==all[1] && !dom_flat_next(all[1]));
        for(size_t i=2;i<19;++i)CHECK(!dom_assigned_slot(all[i]));
    }else{
        OK(status);*completed=true;
        CHECK(!dom_flat_first(s1) && dom_flat_first(s2)==all[0]);
        for(size_t i=0;i<19;++i){
            CHECK(dom_assigned_slot(all[i])==s2);
            CHECK(dom_flat_next(all[i])==(i+1<19?all[i+1]:NULL));
        }
    }
    /* Keep one endpoint in another document and collect the other one. */
    AsterDocument *other;OK(aster_document_create(a,&other));
    AsterNode *foreign=element(other,"span",other->root);
    OK(dom_manual_assign(s1,&foreign,1));
    OK(aster_document_destroy(other));
    CHECK(!dom_flat_first(s1));
    AsterNode *fresh=element(doc,"slot",NULL);
    OK(dom_manual_assign(fresh,all,1));
    aster_document_collect(doc);
    CHECK(!dom_assigned_slot(all[0]));
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
int main(void)
{
    bool completed=false;
    for(size_t i=1;i<=64 && !completed;++i)run(i,&completed);
    CHECK(completed);puts("Manual slot rollback and endpoint reclamation passed");
    return 0;
}
