/* Aster | Stylesheet admission under network contention | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/net.h"
#include "aster/resource.h"
#include "document_style_internal.h"
#include "test_memory.h"

#define SECOND UINT64_C(1000000000)
#define BASE "http://css.test/"
#define LINK(id) "<link id='" id "' rel=stylesheet href='" BASE id "'>"

typedef struct {
    unsigned live,peak,opened,closed,children,redirects,loads,errors;
    uint64_t first_sheet,last_sheet;
} Site;
typedef struct {
    Aster *owner;
    uint64_t ready;
    char reply[256];
    size_t length,offset;
} Wire;
static uint64_t now;
static uint64_t clock_ns(void *context){(void)context;return now;}

static AsterStatus start(void *context,Aster *a,const char *host,uint16_t port,void **out)
{
    Site *site=context;
    CHECK(!strcmp(host,"css.test") && port==80);
    Wire *w=aster_allocate(a,sizeof(*w));if(!w)return ASTER_NOMEM;
    *w=(Wire){.owner=a};*out=w;++site->opened;
    if(++site->live>site->peak)site->peak=site->live;
    return ASTER_OK;
}
static AsterStatus poll_wire(void *context,void *wire){(void)context;(void)wire;return ASTER_OK;}
static AsterStatus write_wire(void *context,void *wire,const void *data,size_t length,size_t *sent)
{
    Site *site=context;Wire *w=wire;char request[512],path[48];
    CHECK(length<sizeof(request));memcpy(request,data,length);request[length]=0;
    CHECK(sscanf(request,"GET /%47s",path)==1);
    CHECK(strcmp(path,"removed") && strcmp(path,"old") && strcmp(path,"public-short"));
    *sent=length;
    const char *body="p{color:green}";
    unsigned delay=4;const char *headers="200 OK\r\nContent-Type: text/css";
    if(!strcmp(path,"occupied"))delay=19;
    else{
        if(!site->first_sheet)site->first_sheet=now;
        site->last_sheet=now;
        if(!strcmp(path,"imports"))body="@import '/child';";
        if(!strcmp(path,"child"))++site->children;
        if(!strcmp(path,"redirect")){
            headers="302 Found\r\nLocation: /late";body="";delay=9;
        }else if(!strcmp(path,"late")){delay=9;++site->redirects;}
    }
    w->ready=now+delay*SECOND;
    int n=snprintf(w->reply,sizeof(w->reply),"HTTP/1.1 %s\r\nConnection: close\r\nContent-Length: %zu\r\n\r\n%s",
                   headers,strlen(body),body);
    CHECK(n>0 && (size_t)n<sizeof(w->reply));w->length=(size_t)n;
    return ASTER_OK;
}
static AsterStatus read_wire(void *context,void *wire,void *dest,size_t capacity,size_t *size)
{
    (void)context;Wire *w=wire;*size=0;
    if(!w->length || now<w->ready)return ASTER_BUSY;
    if(w->offset==w->length)return ASTER_EOF;
    *size=w->length-w->offset;if(*size>capacity)*size=capacity;
    memcpy(dest,w->reply+w->offset,*size);w->offset+=*size;return ASTER_OK;
}
static void close_wire(void *context,void *wire)
{
    Site *site=context;Wire *w=wire;CHECK(site->live);--site->live;++site->closed;aster_free(w->owner,w);
}
static AsterNode *find_id(AsterDocument *d,const char *id)
{
    for(AsterNode *n=d->nodes;n;n=n->all_next){
        AsterStringView v=dom_control_attr(n,"id",NULL);
        if(v.length==strlen(id) && !memcmp(v.data,id,v.length))return n;
    }
    return NULL;
}
static AsterStatus event(void *context,AsterNode *node,const char *name,const DomUIEvent *detail,bool *cancel)
{
    (void)detail;(void)cancel;Site *site=context;AsterStringView id=dom_control_attr(node,"id",NULL);
    CHECK(id.length && strcmp(id.data,"removed"));
    if(!strcmp(id.data,"redirect")){CHECK(!strcmp(name,"error"));++site->errors;}
    else{CHECK(!strcmp(name,"load"));++site->loads;}
    return ASTER_OK;
}
typedef struct {AsterStatus expected;unsigned count;AsterResourceLoad *load;} PublicLoad;
static void finish(Aster *a,const AsterResourceLoadResult *r,void *context)
{
    (void)a;PublicLoad *load=context;CHECK(r->status==load->expected && !load->count);
    ++load->count;aster_resource_load_release(load->load);
}
static void document_subresources(void)
{
    now=1;
    Site site={0};
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    a->config.platform.now_ns=clock_ns;
    AsterNetTransport transport={&site,start,poll_wire,read_wire,write_wire,close_wire,NULL};
    AsterNetLimits limits;
    aster_net_limits_init(&limits);
    limits.requests=1;
    OK(aster_network_configure(a,&transport,&limits));
    AsterDocument *d;
    OK(aster_document_create(a,&d));
    PublicLoad blocker={.expected=ASTER_OK},script={.expected=ASTER_OK},image={.expected=ASTER_OK};
    PublicLoad explicit={.expected=ASTER_TIMEOUT},cancelled={.expected=ASTER_CANCELLED};
    AsterResourceLoadOptions opts={.url=BASE "occupied",.timeout_ns=30*SECOND};
    OK(aster_resource_load(a,&opts,finish,&blocker,&blocker.load));
    opts=(AsterResourceLoadOptions){.url=BASE "script"};
    OK(dom_load_subresource(d,&opts,"script",finish,&script,&script.load));
    opts.url=BASE "image";
    OK(dom_load_subresource(d,&opts,"img",finish,&image,&image.load));
    opts.url=BASE "removed";
    OK(dom_load_subresource(d,&opts,"img",finish,&cancelled,&cancelled.load));
    opts.url=BASE "public-short";opts.timeout_ns=4*SECOND;
    OK(dom_load_subresource(d,&opts,"css",finish,&explicit,&explicit.load));
    OK(aster_pump(a,100,NULL));
    CHECK(aster_resource_load_cancel(cancelled.load));
    while(!blocker.count || !script.count || !image.count || !explicit.count || !cancelled.count){
        now+=SECOND/20;
        CHECK(now<35*SECOND);
        OK(aster_pump(a,100,NULL));
    }
    CHECK(site.opened==3 && site.peak==1 && site.first_sheet>19*SECOND && site.last_sheet>23*SECOND);
    aster_close(a);
    CHECK(!site.live && site.opened==site.closed);
    OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
}

static void run(unsigned slots)
{
    now=1;Site site={0};TestMemory memory={0};Aster *a=test_instance(&memory);a->config.platform.now_ns=clock_ns;
    AsterNetTransport transport={&site,start,poll_wire,read_wire,write_wire,close_wire,NULL};
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.requests=slots;OK(aster_network_configure(a,&transport,&limits));
    PublicLoad held={.expected=ASTER_OK},short_load={.expected=ASTER_TIMEOUT};
    if(slots==1){
        AsterResourceLoadOptions opts={.url=BASE "occupied",.timeout_ns=30*SECOND};
        OK(aster_resource_load(a,&opts,finish,&held,&held.load));
        opts.url=BASE "public-short";opts.timeout_ns=4*SECOND;
        OK(aster_resource_load(a,&opts,finish,&short_load,&short_load.load));
    }
    AsterDocument *d;OK(aster_document_create(a,&d));
    const char page[]="<!doctype html>" LINK("a") LINK("imports") LINK("b") LINK("redirect")
        LINK("c") LINK("removed") LINK("old") "<p>ready</p>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(d,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));OK(aster_html_parser_destroy(parser));
    d->script=&site;d->script_ui_event=event;OK(css_document_resources_update(d));
    OK(aster_node_remove(find_id(d,"removed")));
    OK(aster_node_set_attribute(find_id(d,"old"),"href",BASE "new",strlen(BASE "new")));
    OK(css_document_resources_update(d));
    while(css_document_resources_pending(d,false) || (slots==1 && (!held.count || !short_load.count))){
        now+=SECOND/20;CHECK(now<100*SECOND);
        OK(aster_pump(a,100,NULL));OK(css_document_resources_update(d));
    }
    CHECK(site.loads==5 && site.errors==1 && site.children==1 && site.redirects==1);
    CHECK(site.peak==(slots==1?1:2) && site.last_sheet>15*SECOND);
    if(slots==1)CHECK(site.first_sheet>19*SECOND && held.count==1 && short_load.count==1);
    d->script=NULL;d->script_ui_event=NULL;
    aster_close(a);CHECK(!site.live && site.opened==site.closed);
    CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
}
int main(void)
{
    run(1);run(4);document_subresources();
    puts("PASS queued sheets, document cap, removal, replacement, imports and redirect deadline");
    return 0;
}
