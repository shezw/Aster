/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/document.h"
#include "test_memory.h"
typedef struct {size_t calls;AsterStatus status;} Result;
static void loaded(AsterDocument *d,AsterStatus status,void *context)
{Result *r=context;++r->calls;r->status=status;CHECK(aster_document_destroy(d)==ASTER_BUSY);}
static Aster *instance(TestMemory *m,const char *path,AsterDocument **d)
{Aster *a=test_instance(m);OK(aster_mount(a,path));OK(aster_document_create(a,d));return a;}
static void run(Aster *a,Result *r)
{for(unsigned i=0;i<10 && !r->calls;++i)OK(aster_pump(a,100,NULL));CHECK(r->calls==1);}
int main(int argc,char **argv)
{
    CHECK(argc==2);
    for(unsigned i=0;i<100;++i){
        TestMemory m={0};AsterDocument *d;Aster *a=instance(&m,argv[1],&d);
        AsterResourceLoadOptions source={.url="index.html"};Result r={0};
        OK(aster_document_load_async(d,&source,NULL,loaded,&r));CHECK(!r.calls);
        CHECK(aster_document_load_async(d,&source,NULL,loaded,&r)==ASTER_BUSY);
        CHECK(aster_document_load(d,NULL,NULL)==ASTER_BUSY);run(a,&r);CHECK(r.status==ASTER_OK);
        char *text;size_t length;OK(aster_node_serialize(aster_document_node(d),false,&text,&length));
        CHECK(strstr(text,"Aster"));aster_free(a,text);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    }
    for(size_t offset=1;offset<=96;++offset){
        TestMemory m={0};AsterDocument *d;Aster *a=instance(&m,argv[1],&d);Result r={0};
        AsterResourceLoadOptions source={.url="index.html"};m.fail_at=m.calls+offset;
        AsterStatus status=aster_document_load_async(d,&source,NULL,loaded,&r);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        if(status==ASTER_OK){run(a,&r);CHECK(r.status==ASTER_OK || r.status==ASTER_NOMEM);}
        m.fail_at=0;OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    }
    TestMemory m={0};AsterDocument *d;Aster *a=instance(&m,argv[1],&d);Result r={0};
    AsterResourceLoadOptions source={.url="index.html"};OK(aster_document_load_async(d,&source,NULL,loaded,&r));
    CHECK(aster_document_load_cancel(d));run(a,&r);CHECK(r.status==ASTER_CANCELLED && !aster_document_load_cancel(d));
    r=(Result){0};OK(aster_document_load_async(d,&source,NULL,loaded,&r));run(a,&r);CHECK(r.status==ASTER_OK);
    OK(aster_document_destroy(d));OK(aster_document_create(a,&d));r=(Result){0};
    OK(aster_document_load_async(d,&source,NULL,loaded,&r));OK(aster_document_destroy(d));OK(aster_pump(a,100,NULL));CHECK(!r.calls);
    OK(aster_document_create(a,&d));OK(aster_document_load_async(d,&source,NULL,loaded,&r));OK(aster_destroy(a));CHECK(!r.calls && !m.blocks);
    puts("PASS asynchronous HTML: 100 lifecycles, cancellation/retry, pending destroy, 96 OOM positions");return 0;
}
