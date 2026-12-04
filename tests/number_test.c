/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "number.h"
#include "test_memory.h"
#include <math.h>
#include <float.h>
static void value(AsterNode *n,const char *expected)
{AsterStringView v;OK(dom_edit_get(n,&v));CHECK(v.length==strlen(expected)&&!memcmp(v.data,expected,v.length));}
static void conversions(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t baseline=aster_memory_stats(a).live_bytes;
    const double numbers[]={0,-0.,.1,-.1,DBL_MIN,DBL_MAX,0x1p-1074,1e-300,1e300,9007199254740991.,1.2345678901234567};
    for(size_t i=0;i<sizeof(numbers)/sizeof(*numbers);++i){char text[32];size_t count=dom_number_format(numbers[i],text);double result;bool valid;
        OK(dom_number_parse(a,(AsterStringView){text,count},true,&result,&valid));CHECK(valid&&result==numbers[i]);}
    /* Every sampled finite binary64 must round-trip with no heap allocation. */
    uint64_t bits=UINT64_C(0x1234abcd98271);size_t calls=m.calls;
    for(unsigned i=0;i<20000;++i){bits^=bits<<13;bits^=bits>>7;bits^=bits<<17;double n;memcpy(&n,&bits,8);if(!isfinite(n))continue;
        char text[32];double out;bool valid;size_t count=dom_number_format(n,text);
        OK(dom_number_parse(a,(AsterStringView){text,count},true,&out,&valid));CHECK(valid&&out==n);}
    CHECK(m.calls==calls);
    char *slice=malloc(3);CHECK(slice);memcpy(slice,"1.5",3);double out;bool valid;
    OK(dom_number_parse(a,(AsterStringView){slice,3},true,&out,&valid));CHECK(valid&&out==1.5);free(slice);
    OK(dom_number_parse(a,(AsterStringView){"  +12.5e+tail",12},false,&out,&valid));CHECK(valid&&out==12.5);
    OK(dom_number_parse(a,(AsterStringView){"12.5e+tail",9},true,&out,&valid));CHECK(!valid);
    char long_number[1024];memset(long_number,'0',sizeof(long_number));long_number[0]='1';memcpy(long_number+1020,"e-20",4);
    m.fail_at=m.calls+1;CHECK(dom_number_parse(a,(AsterStringView){long_number,sizeof(long_number)},true,&out,&valid)==ASTER_NOMEM);m.fail_at=0;
    OK(dom_number_parse(a,(AsterStringView){long_number,sizeof(long_number)},true,&out,&valid));CHECK(!valid);
    CHECK(aster_memory_stats(a).live_bytes==baseline);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    puts("PASS: 20,000 binary64 round trips, bounded slices, strict/loose syntax, conversion scratch and allocation recovery");
}
static AsterStatus operation(AsterNode *n,unsigned op)
{
    bool changed;switch(op){
    case 0:return dom_number_set(n,30);
    case 1:return dom_number_step(n,1,false);
    case 2:return aster_node_set_attribute(n,"min","40",2);
    case 3:return aster_node_remove_attribute(n,"min");
    case 4:return aster_node_set_attribute(n,"step","3",1);
    case 5:return aster_node_set_attribute(n,"value","22.5",4);
    case 6:{AsterNode *copy=dom_clone_tree(n);if(!copy)return ASTER_NOMEM;dom_discard(copy);return ASTER_OK;}
    case 7:return dom_edit_reset(n);
    default:return dom_edit_user_set(n,"40",2,&changed);
    }
}
static void failures(void)
{
    size_t total=0;
    for(unsigned op=0;op<9;++op)for(size_t position=1;position<200;++position){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"input",NULL,0);CHECK(n);
        OK(aster_node_set_attribute(n,"type","range",5));OK(aster_node_set_attribute(n,"min","10",2));OK(aster_node_set_attribute(n,"value","20",2));value(n,"20");
        m.fail_at=m.calls+position;AsterStatus status=operation(n,op);bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected){value(n,"20");CHECK(!n->edit->user_pending);}
        OK(operation(n,op));OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
        if(!injected){total+=position-1;break;}CHECK(position<199);
    }
    printf("PASS: numeric DOM rollback and retry at %zu allocation positions without JS\n",total);
}
static void user_text(AsterNode *node,const char *text)
{
    bool changed=false;
    uint32_t end=node->edit->length;
    OK(dom_edit_user_replace(node,text,strlen(text),end,end,&changed));
    CHECK(changed);
}

static void number_edit_failures(void)
{
    /* Exercise both the first edit (which saves the committed value) and
     * editing an existing draft whose text differs from its submitted value. */
    for(unsigned draft=0;draft<=1;++draft){
        for(size_t at=1;;++at){
            TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *d;
            OK(aster_document_create(a,&d));
            AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"input",NULL,0);CHECK(n);
            OK(aster_node_set_attribute(n,"type","number",6));
            OK(dom_edit_set(n,"1",1));
            if(draft)user_text(n,".");
            const char *text=draft?"e2":".";
            uint32_t end=n->edit->length;
            uint64_t revision=n->edit->value_revision;
            m.fail_at=m.calls+at;
            bool changed=false;
            AsterStatus st=dom_edit_user_replace(n,text,strlen(text),end,end,&changed);
            bool injected=m.calls>=m.fail_at;m.fail_at=0;
            if(injected){
                CHECK(st==ASTER_NOMEM && !changed);
                value(n,"1");
                CHECK(n->edit->value_revision==revision && n->edit->length==end && n->edit->end==end);
                CHECK(n->edit->user_pending==(bool)draft);
                CHECK(!strcmp(dom_edit_visible(n->edit).data,draft?"1.":"1"));
                user_text(n,text);
            }else CHECK(st==ASTER_OK && changed);
            value(n,draft?"1e2":"1");
            CHECK(!strcmp(dom_edit_visible(n->edit).data,draft?"1.e2":"1."));
            AsterNode *copy=dom_clone_tree(n);CHECK(copy);
            CHECK(!copy->edit->number_draft);
            CHECK(copy->edit->length==copy->edit->value.length);
            dom_discard(copy);
            OK(dom_edit_reset(n));CHECK(!n->edit->number_draft && !n->edit->user_pending);
            OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
            if(!injected)break;
            CHECK(at<32);
        }
    }
}

static void keyboard_step(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *d;
    OK(aster_document_create(a,&d));
    AsterNode *n=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"input",NULL,0);CHECK(n);
    OK(aster_node_set_attribute(n,"type","number",6));
    OK(aster_node_set_attribute(n,"step","any",3));
    OK(dom_edit_set(n,"1.5",3));
    double v;bool apply;
    OK(dom_number_ui_step(n,false,&v,&apply));CHECK(apply && v==2.5);
    OK(dom_number_ui_step(n,true,&v,&apply));CHECK(apply && v==.5);
    CHECK(dom_number_step(n,1,false)==ASTER_UNSUPPORTED);
    OK(aster_node_set_attribute(n,"max","1.7",3));
    OK(dom_number_ui_step(n,false,&v,&apply));CHECK(apply && v==1.7);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
}

int main(void){conversions();failures();number_edit_failures();keyboard_step();return 0;}
