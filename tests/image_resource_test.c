/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image_resource.h"
#include "../src/resource/data_url.h"
#include "image.h"
#include "background_resource.h"
#include "background.h"
#include "test_memory.h"
typedef struct {TestMemory memory;size_t opens;} State;
typedef struct {size_t count;AsterStatus status;DomImageLoad *cancel;Aster *close;bool release;unsigned tag,*order,*next;} Done;
static AsterStatus open_file(void *context,const char *path,void **out,uint64_t *size)
{State *s=context;++s->opens;return aster_posix_platform().file_open(NULL,path,out,size);}
static void completed(DomImageLoad *load,AsterStatus status,void *context)
{
    Done *d=context;++d->count;d->status=status;if(d->order)d->order[(*d->next)++]=d->tag;
    if(d->cancel){dom_image_load_release(d->cancel);d->cancel=NULL;}
    if(d->release)dom_image_load_release(load);
    if(d->close)aster_close(d->close);
}
static DomImageLoad *request(AsterDocument *d,const char *base,const char *url,bool block,Done *done)
{
    DomImageOptions options={.base=base,.url={url,strlen(url)},.block_document_load=block};DomImageLoad *r;
    OK(dom_image_load_create(d,&options,completed,done,&r));CHECK(!done->count);return r;
}
static void pump(Aster *a){OK(aster_pump(a,256,NULL));}
static AsterNode *image(AsterDocument *d,const char *source)
{AsterNode *n;OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"img",NULL,0,&n));OK(aster_node_set_attribute(n,"src",source,strlen(source)));return n;}
static void sharing(Aster *a,State *state,bool directory)
{
    AsterDocument *d;OK(aster_document_create(a,&d));size_t opens=state->opens;unsigned order[2]={0},next=0;
    Done first={.tag=1,.order=order,.next=&next},second={.tag=2,.order=order,.next=&next};
    DomImageLoad *x=request(d,"styles/theme.css","../pixels.png",true,&first),*y=request(d,"index.html","pixels.png",true,&second);
    AsterNode *n=image(d,"pixels.png");CHECK(d->pending_images==3&&!dom_image_load_asset(x)&&!dom_image_bitmap(n));pump(a);
    CHECK(first.count==1&&second.count==1&&first.status==ASTER_OK&&second.status==ASTER_OK&&!d->pending_images);
    CHECK(next==2&&order[0]==1&&order[1]==2);
    CHECK(dom_image_load_asset(x)==dom_image_load_asset(y));CHECK(dom_image_asset_bitmap(dom_image_load_asset(x))==dom_image_bitmap(n));
    if(directory)CHECK(state->opens==opens+1);
    Done cached={0};DomImageLoad *z=request(d,"file:///index.html","file:///pixels.png",true,&cached);
    CHECK(dom_image_load_asset(z)==dom_image_load_asset(x));CHECK(d->pending_images==1);pump(a);CHECK(cached.count==1);
    dom_image_load_release(x);dom_image_load_release(y);dom_image_load_release(z);CHECK(d->images);
    aster_node_release(n);aster_document_collect(d);CHECK(!d->images&&!d->image_loads);
    /* Reverse direction: an img decode is reused by a subsequent background. */
    n=image(d,"wide.png");pump(a);Done background={0};x=request(d,"styles/a.css","../wide.png",false,&background);
    CHECK(dom_image_asset_bitmap(dom_image_load_asset(x))==dom_image_bitmap(n));CHECK(!d->pending_images);pump(a);CHECK(background.status==ASTER_OK);
    dom_image_load_release(x);aster_node_release(n);OK(aster_document_destroy(d));
}
static void cancellation(Aster *a,State *state,bool directory)
{
    AsterDocument *d;OK(aster_document_create(a,&d));size_t before=state->opens;Done first={0},second={0};
    DomImageLoad *x=request(d,NULL,"pixels.png",true,&first),*y=request(d,NULL,"pixels.png",true,&second);
    dom_image_load_release(x);CHECK(d->pending_images==1);pump(a);CHECK(!first.count&&second.count==1&&second.status==ASTER_OK);dom_image_load_release(y);
    if(directory)CHECK(state->opens==before+1);before=state->opens;first=(Done){0};
    x=request(d,NULL,"image-0.png",true,&first);dom_image_load_release(x);pump(a);CHECK(!first.count&&!d->pending_images&&!d->images&&!d->image_loads);
    CHECK(state->opens==before);
    /* First completion cancels the second already queued callback. */
    first=(Done){.release=true};second=(Done){0};x=request(d,NULL,"pixels.png",true,&first);y=request(d,NULL,"pixels.png",true,&second);first.cancel=y;
    pump(a);CHECK(first.count==1&&!second.count&&!d->pending_images&&!d->image_loads&&!d->images);
    /* Document destruction owns abandoned handles, before or after decode. */
    first=(Done){0};(void)request(d,NULL,"image-0.png",true,&first);OK(aster_document_destroy(d));pump(a);CHECK(!first.count);
    OK(aster_document_create(a,&d));first=(Done){0};x=request(d,NULL,"pixels.png",true,&first);pump(a);CHECK(first.count==1);
    DomImageAsset *retained=dom_image_load_asset(x);OK(dom_image_asset_retain(retained));OK(aster_document_destroy(d));
    CHECK(aster_bitmap_size(dom_image_asset_bitmap(retained)).width==2);dom_image_asset_release(retained);
}
static void policy_and_errors(Aster *a)
{
    AsterDocument *d;OK(aster_document_create(a,&d));Done done={0};DomImageLoad *local=request(d,NULL,"pixels.png",true,&done);pump(a);CHECK(done.status==ASTER_OK);
    a->config.policy.remote_to_local=false;Done denied={0};DomImageLoad *r=request(d,"https://host.test/styles.css","file:///pixels.png",true,&denied);
    CHECK(!dom_image_load_asset(r));pump(a);CHECK(denied.status==ASTER_DENIED);dom_image_load_release(r);
    a->config.policy.local_files=false;denied=(Done){0};r=request(d,"index.html","pixels.png",false,&denied);pump(a);CHECK(denied.status==ASTER_DENIED);dom_image_load_release(r);
    a->config.policy.local_files=true;a->config.policy.remote_to_local=true;
    const char *paths[]={"","missing.png","invalid.png","https://host.test/image.png"};
    const AsterStatus expected[]={ASTER_INVALID,ASTER_NOT_FOUND,ASTER_CORRUPT,ASTER_DENIED};a->config.policy.network=false;
    for(unsigned i=0;i<4;++i){Done failed={0};r=request(d,"index.html",paths[i],true,&failed);pump(a);CHECK(failed.count==1&&failed.status==expected[i]);dom_image_load_release(r);}
    a->config.policy.network=true;dom_image_load_release(local);CHECK(!d->images&&!d->image_loads&&!d->pending_images);OK(aster_document_destroy(d));
}
static void failures(Aster *a,State *state)
{
    TestMemory *m=&state->memory;AsterDocument *d;OK(aster_document_create(a,&d));size_t stable=m->bytes,positions=0;
    for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;Done done={0};DomImageLoad *r=NULL;
        DomImageOptions options={.base="styles/theme.css",.url={"../wide.png",11},.block_document_load=true};
        AsterStatus status=dom_image_load_create(d,&options,completed,&done,&r);
        if(status==ASTER_OK)status=aster_pump(a,256,NULL);
        if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"image resource OOM %zu/%zu status=%s callback=%zu\n",fail,positions,aster_status_string(status),done.count);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(r){CHECK(done.count==1);CHECK(done.status==(injected?ASTER_NOMEM:ASTER_OK));}else CHECK(!done.count);
        dom_image_load_release(r);CHECK(!d->images&&!d->image_loads&&!d->pending_images&&!a->resource_loads&&m->bytes==stable);
    }
    printf("shared image create/decode/delivery OOM positions=%zu\n",positions);OK(aster_document_destroy(d));
}
static void css_sources(Aster *a)
{
    AsterDocument *d;OK(aster_document_create(a,&d));CssSyntax syntax={0};CssBackgroundList *value=NULL;
    const char *source="url(../pixels.png), none, linear-gradient(red,blue)";
    OK(css_tokenize(a,source,strlen(source),false,&syntax));HtmlBuffer base={0};CHECK(html_buffer_append(a,&base,"styles/theme.css",16));syntax.base=&base;
    CssNumericContext context={.font_size=16,.percent_basis=1};
    OK(css_background_compute(a,CSS_BACKGROUND_IMAGE,false,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&context,d->root,&value));
    Done done={0};DomImageLoad *r=NULL;
    CHECK(css_background_resource_load(d,value->images,1,completed,&done,&r)==ASTER_INVALID&&!r);
    CHECK(css_background_resource_load(d,value->images,2,completed,&done,&r)==ASTER_INVALID&&!r);
    CHECK(css_background_resource_load(d,value->images,3,completed,&done,&r)==ASTER_INVALID&&!r);
    OK(css_background_resource_load(d,value->images,0,completed,&done,&r));
    css_background_release(value);css_syntax_destroy(&syntax);html_buffer_free(a,&base);
    AsterNode *n=image(d,"pixels.png");pump(a);CHECK(done.count==1&&done.status==ASTER_OK);
    CHECK(dom_image_asset_bitmap(dom_image_load_asset(r))==dom_image_bitmap(n));dom_image_load_release(r);
    /* This image is cached locally, but the consuming remote sheet must still
     * be denied. The absolute computed file URL alone cannot make that choice. */
    source="url(file:///pixels.png)";OK(css_tokenize(a,source,strlen(source),false,&syntax));
    CHECK(html_buffer_append(a,&base,"https://host.test/styles.css",strlen("https://host.test/styles.css")));syntax.base=&base;
    OK(css_background_compute(a,CSS_BACKGROUND_IMAGE,false,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&context,d->root,&value));
    a->config.policy.remote_to_local=false;done=(Done){0};OK(css_background_resource_load(d,value->images,0,completed,&done,&r));
    css_background_release(value);css_syntax_destroy(&syntax);html_buffer_free(a,&base);pump(a);CHECK(done.status==ASTER_DENIED&&!dom_image_load_asset(r));
    dom_image_load_release(r);a->config.policy.remote_to_local=true;aster_node_release(n);OK(aster_document_destroy(d));
}
static void inline_payload(Aster *a)
{
    static const struct {const char *url,*want;} values[]={
        {"data:,A%2BB#omitted","A+B"},{"data:,a?b","a?b"},{"data:,x%z","x%z"},
        {"data:;base64,QQ==","A"},{"data:;BaSe64,QQ","A"},{"data:; base64,Q%51%20==","A"},
        {"data:;base64,QUI=","AB"},{"data:;base64,QUJD","ABC"},
        {"data:;base64,A",NULL},{"data:;base64,A===",NULL},{"data:;base64,QQ=",NULL},
        {"data:;base64,QQ==Q",NULL},{"data:;base64,QU-D",NULL},{"data:image/png",NULL}
    };
    size_t base=aster_memory_stats(a).live_bytes;
    HtmlBuffer bytes={0};AsterStringView type={0};
    for(size_t i=0;i<sizeof(values)/sizeof(*values);++i){
        AsterStatus status=web_data_url_decode(a,values[i].url,&bytes,&type);
        if(values[i].want)CHECK(status==ASTER_OK && bytes.length==strlen(values[i].want) &&
                                !memcmp(html_string(&bytes),values[i].want,bytes.length));
        else CHECK(status==ASTER_CORRUPT && !bytes.data && !bytes.length);
        html_buffer_free(a,&bytes);
    }
    size_t old_limit=a->config.resource_limit_bytes;
    a->config.resource_limit_bytes=1;
    OK(web_data_url_decode(a,"data:;base64,QQ==",&bytes,&type));
    CHECK(bytes.length==1 && *bytes.data=='A');html_buffer_free(a,&bytes);
    CHECK(web_data_url_decode(a,"data:;base64,QUI=",&bytes,&type)==ASTER_LIMIT && !bytes.data && !bytes.length);
    a->config.resource_limit_bytes=old_limit;
    CHECK(aster_memory_stats(a).live_bytes==base);
}
int main(int argc,char **argv)
{
    CHECK(argc==2);State state={0};Aster *a=test_instance(&state.memory);a->config.platform.file_open=open_file;OK(aster_mount(a,argv[1]));
    size_t stable=state.memory.bytes;bool directory=strstr(argv[1],".astp")==NULL;
    inline_payload(a);
    for(unsigned i=0;i<100;++i){sharing(a,&state,directory);cancellation(a,&state,directory);CHECK(state.memory.bytes==stable);}
    policy_and_errors(a);css_sources(a);failures(a,&state);CHECK(state.memory.bytes==stable);
    AsterDocument *d;OK(aster_document_create(a,&d));Done closing={.close=a};(void)request(d,NULL,"pixels.png",true,&closing);
    CHECK(aster_pump(a,256,NULL)==ASTER_CLOSED);CHECK(closing.count==1);OK(aster_destroy(a));CHECK(!state.memory.bytes&&!state.memory.blocks);
    puts("PASS shared images: pending/decoded img sharing, FIFO callbacks, consumer cancellation, document teardown, policy before cache, 100 cycles, OOM");return 0;
}
