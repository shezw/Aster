/* Aster | A S T E R | Scriptless HTML pattern validity and allocation lifetime
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "test_memory.h"
#include "validation.h"
#include "edit.h"

static AsterNode *control(Aster *owner,const char *rule,const char *value)
{
    AsterDocument *d;
    AsterNode *n;
    OK(aster_document_create(owner,&d));
    OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"input",NULL,0,&n));
    OK(aster_node_set_attribute(n,"pattern",rule,strlen(rule)));
    OK(dom_edit_set(n,value,strlen(value)));
    return n;
}
static void expect(AsterNode *n,bool mismatch)
{
    unsigned flags;
    OK(dom_control_flags(n,DOM_PATTERN_MISMATCH,&flags));
    CHECK(!!flags==mismatch);
}
int main(void)
{
    TestMemory m={0};
    Aster *owner=test_instance(&m);
    AsterNode *n=control(owner,"a|ab","ab");
    expect(n,false);
    size_t calls=m.calls;
    for(int i=0;i<100;++i)expect(n,false);
    CHECK(m.calls==calls);
    OK(aster_node_set_attribute(n,"pattern","(",1));
    expect(n,false);
    calls=m.calls;
    expect(n,false);
    CHECK(m.calls==calls);
    OK(aster_node_set_attribute(n,"pattern","",0));
    expect(n,true);
    bool valid;
    OK(dom_check_validity(n,false,false,&valid));CHECK(!valid);
    OK(aster_node_set_attribute(n,"pattern","x",1));
    owner->config.pattern_stack_limit_bytes=1;
    unsigned limited=0;
    CHECK(dom_control_flags(n,DOM_PATTERN_MISMATCH,&limited)==ASTER_LIMIT);
    owner->config.pattern_stack_limit_bytes=0;
    expect(n,true);
    OK(aster_node_remove_attribute(n,"pattern"));
    expect(n,false);
    aster_node_release(n);
    OK(aster_destroy(owner));
    CHECK(!m.bytes && !m.blocks);

    /* Fail each ordinary allocation used to prepare this Unicode rule.
     * A failed compile must be retryable, just like a failed match buffer. */
    const char *rule="([A-Z]+)-([0-9]+)";
    for(size_t position=1;;++position){
        CHECK(position<256);
        owner=test_instance(&m);
        n=control(owner,rule,"AB-12");
        m.fail_at=m.calls+position;
        unsigned flags=0;
        AsterStatus status=dom_control_flags(n,DOM_PATTERN_MISMATCH,&flags);
        bool injected=m.calls>=m.fail_at;
        m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        expect(n,false);
        OK(dom_edit_set(n,"wrong",5));
        expect(n,true);
        aster_node_release(n);
        OK(aster_destroy(owner));
        CHECK(!m.bytes && !m.blocks);
        if(!injected)break;
    }
    /* Exercise both heap scratch paths with an ordinary multi-field value. */
    char long_value[3*96+1];
    for(size_t i=0;i<96;++i)memcpy(long_value+3*i,"中",3);
    long_value[sizeof(long_value)-1]=0;
    owner=test_instance(&m);
    n=control(owner,"(.)(.)(.)(.)(.)(.)(.)(.)(.+)",long_value);
    expect(n,false);
    for(size_t offset=1;offset<=2;++offset){
        size_t live=m.bytes;
        m.fail_at=m.calls+offset;
        unsigned flags;
        CHECK(dom_control_flags(n,DOM_PATTERN_MISMATCH,&flags)==ASTER_NOMEM);
        m.fail_at=0;
        CHECK(m.bytes==live);
        expect(n,false);
    }
    aster_node_release(n);
    OK(aster_destroy(owner));
    CHECK(!m.bytes && !m.blocks);
    puts("Native pattern validation, cached queries and allocation recovery passed");
    return 0;
}
