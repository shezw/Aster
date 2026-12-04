/* Aster | Disclosure allocation failure, adoption and lifetime | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "test_memory.h"

static AsterStatus fail_close_task(AsterNode *node,bool close,bool opening)
{
    (void)node;(void)close;
    return opening?ASTER_OK:ASTER_NOMEM;
}

int main(void)
{
    bool completed=false;
    for(size_t i=1;i<64 && !completed;++i){
        TestMemory memory={0};
        Aster *owner=test_instance(&memory);
        AsterDocument *document,*destination;
        OK(aster_document_create(owner,&document));
        OK(aster_document_create(owner,&destination));
        size_t nodes=document->node_count;
        memory.fail_at=memory.calls+i;
        AsterNode *details=dom_new(document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"details",NULL,0);
        memory.fail_at=0;
        if(!details){
            CHECK(document->node_count==nodes && !document->shadow_count && !document->details_elements);
        }else{
            CHECK(document->details_elements==1 && document->shadow_count==1);
            AsterNode *summary=dom_flat_first(dom_flat_first(details));
            CHECK(dom_summary_owner(summary)==details && !details->first);
            OK(dom_details_activate(summary));
            OK(dom_adopt(destination,details));
            CHECK(!document->details_elements && !document->shadow_count && destination->details_elements==1);
            OK(dom_details_activate(summary));
            AsterNode *peer=dom_new(destination,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"details",NULL,0);
            AsterNode *group=dom_new(destination,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"div",NULL,0);
            CHECK(group && peer);dom_insert(group,details,NULL);dom_insert(group,peer,NULL);
            OK(aster_node_set_attribute(details,"name","g",1));
            OK(aster_node_set_attribute(peer,"name","g",1));
            OK(aster_node_set_attribute(details,"open","",0));
            destination->toggle_or_close_task=fail_close_task;
            CHECK(aster_node_set_attribute(peer,"open","",0)==ASTER_NOMEM);
            bool open;dom_control_attr(details,"open",&open);CHECK(!open);
            dom_control_attr(peer,"open",&open);CHECK(open);
            dom_discard(group);
            CHECK(!destination->shadow_count && !destination->details_elements);
            completed=true;
        }
        OK(aster_destroy(owner));CHECK(!memory.blocks && !memory.bytes);
    }
    CHECK(completed);
    puts("Disclosure creation rollback, adoption and reclamation passed");
    return 0;
}
