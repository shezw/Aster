/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "image.h"
#include "image_resource.h"
#include "net.h"
#include "test_memory.h"
#include <time.h>
static void wait_image(Aster *a,AsterDocument *d)
{
    uint64_t end=aster_now_ns(a)+UINT64_C(5000000000);
    while(d->pending_images && aster_now_ns(a)<end){
        AsterStatus status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        if(d->pending_images)nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
    CHECK(!d->pending_images && !aster_network_stats(a).requests);
}
static AsterNode *image(AsterDocument *d)
{AsterNode *n;OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"img",NULL,0,&n));return n;}
static void src(AsterNode *n,const char *base,const char *name)
{char url[512];CHECK(snprintf(url,sizeof(url),"%s%s",base,name)<(int)sizeof(url));OK(aster_node_set_attribute(n,"src",url,strlen(url)));}
typedef struct {unsigned calls;AsterStatus status;} Completion;
static void completed(DomImageLoad *load,AsterStatus status,void *context)
{(void)load;Completion *c=context;++c->calls;c->status=status;}
static void shared(Aster *a,const char *base)
{
    AsterDocument *d;OK(aster_document_create(a,&d));Completion first={0},second={0};DomImageLoad *x,*y;
    DomImageOptions options={.base=base,.url={"slow.png?shared",15},.block_document_load=true};
    OK(dom_image_load_create(d,&options,completed,&first,&x));OK(dom_image_load_create(d,&options,completed,&second,&y));
    AsterNode *n=image(d);src(n,base,"slow.png?shared");OK(aster_pump(a,100,NULL));
    CHECK(d->pending_images==3&&aster_network_stats(a).requests==1&&a->resource_loads);
    dom_image_load_release(x);wait_image(a,d);CHECK(!first.calls&&second.calls==1&&second.status==ASTER_OK);
    CHECK(dom_image_asset_bitmap(dom_image_load_asset(y))==dom_image_bitmap(n));
    /* An allowed cached URL cannot bypass a later consumer's policy check. */
    a->config.policy.remote_resources=false;first=(Completion){0};OK(dom_image_load_create(d,&options,completed,&first,&x));
    CHECK(!dom_image_load_asset(x));wait_image(a,d);CHECK(first.status==ASTER_DENIED);a->config.policy.remote_resources=true;
    dom_image_load_release(x);dom_image_load_release(y);aster_node_release(n);OK(aster_document_destroy(d));
    for(unsigned action=0;action<2;++action){OK(aster_document_create(a,&d));first=(Completion){0};second=(Completion){0};
        OK(dom_image_load_create(d,&options,completed,&first,&x));OK(dom_image_load_create(d,&options,completed,&second,&y));OK(aster_pump(a,100,NULL));
        CHECK(aster_network_stats(a).requests==1);
        if(!action){dom_image_load_release(x);CHECK(aster_network_stats(a).requests==1);dom_image_load_release(y);CHECK(!d->pending_images&&!d->images);}
        OK(aster_document_destroy(d));CHECK(!first.calls&&!second.calls&&!aster_network_stats(a).requests&&!a->resource_loads);}
    puts("PASS shared HTTP: one in-flight request, independent cancellation, img/background resource identity, policy before cache, pending document teardown");
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,argv[1]));
    OK(aster_posix_network_install(a,NULL,NULL));size_t baseline=aster_memory_stats(a).live_bytes;
    shared(a,argv[2]);CHECK(aster_memory_stats(a).live_bytes==baseline);
    for(unsigned i=0;i<100;++i){
        AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=image(d),*other=image(d);
        const char *name=i%2?"progressive.jpg":"pixels.png";
        src(n,argv[2],name);wait_image(a,d);CHECK(aster_bitmap_size(dom_image_bitmap(n)).width==(i%2?32:2));
        src(other,argv[2],name);CHECK(dom_image_bitmap(n)==dom_image_bitmap(other));wait_image(a,d);
        aster_node_release(n);aster_node_release(other);aster_document_collect(d);
        CHECK(!d->images && !d->pending_images);OK(aster_document_destroy(d));
        CHECK(aster_memory_stats(a).live_bytes==baseline && !a->resource_loads);
    }
    for(size_t offset=1;offset<=96;++offset){
        AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=image(d);src(n,argv[2],"pixels.png");
        m.fail_at=m.calls+offset;wait_image(a,d);bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(dom_image_complete(n));CHECK((dom_image_bitmap(n)!=NULL)==!injected);
        aster_node_release(n);OK(aster_document_destroy(d));
        CHECK(aster_memory_stats(a).live_bytes==baseline && !a->resource_loads);
    }
    /* Cancel an in-flight transfer by replacement, adoption, and destruction. */
    for(unsigned action=0;action<4;++action){
        AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=image(d);src(n,argv[2],"slow.png");
        OK(aster_pump(a,100,NULL));CHECK(a->resource_loads && d->pending_images);
        if(action==0){src(n,argv[2],"wide.png");wait_image(a,d);CHECK(aster_bitmap_size(dom_image_bitmap(n)).width==80);}
        else if(action==1){AsterDocument *inert;OK(aster_document_create(a,&inert));inert->script_created=true;
            OK(dom_adopt(inert,n));CHECK(!d->pending_images && !a->resource_loads);aster_node_release(n);n=NULL;OK(aster_document_destroy(inert));}
        if(n)aster_node_release(n);
        if(action<3){OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline && !a->resource_loads);}
        else aster_close(a);
    }
    CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS HTTP PNG/JPEG:100 cache/GC lifecycles,96 OOM positions,replacement,adoption,pending destroy and close");return 0;
}
