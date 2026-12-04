/* Aster | Native cookie session boundaries and registered upstream vectors | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "test_memory.h"

typedef struct {const char *bytes;size_t size;} VectorInput;
typedef struct {const char *name,*reader,*expected;bool dom;size_t count;const VectorInput *fields;} CookieVector;
#include "cookie_vectors.inc"

static uint64_t clock_ns;
static uint64_t now(void *ctx){(void)ctx;return clock_ns;}
static int64_t wall(void *ctx){(void)ctx;return INT64_C(1795564800000);}
static void write_script(NetSystem *s,const char *url,const char *text)
{OK(net_cookie_document_set(s->owner,url,text,strlen(text)));}
static void read_script(NetSystem *s,const char *url,const char *expected)
{
    char *value=NULL;OK(net_cookie_document_get(s->owner,url,&value));
    if(strcmp(value?value:"",expected))fprintf(stderr,"cookie mismatch: %s expected [%s] got [%s]\n",url,expected,value?value:"");
    CHECK(!strcmp(value?value:"",expected));aster_free(s->owner,value);
}
static void receive(NetSystem *s,const char *url,const WebCookieRequest *context,const char *text,size_t size)
{
    HttpRequest r={.system=s,.response_fields=1};r.url.original=(char *)url;
    OK(cookie_bind(&r,context));
    if(r.cookie_enabled){
        char *data=aster_allocate(s->owner,12+size);CHECK(data);memcpy(data,"set-cookie",11);
        memcpy(data+11,text,size);data[11+size]=0;
        HeaderOffset offset={0,11};r.offsets=&offset;r.headers=(NetBuffer){data,12+size,12+size};
        OK(cookie_response_headers(&r));aster_free(s->owner,data);
    }
    aster_free(s->owner,r.cookie_top_host);
}
static void request(NetSystem *s,const char *url,const WebCookieRequest *context,const char *expected)
{
    HttpRequest r={.system=s};r.url.original=(char *)url;OK(cookie_bind(&r,context));
    if(r.cookie_enabled)OK(cookie_request_header(&r));
    CHECK(r.output.length==strlen(expected) && (!r.output.length || !memcmp(r.output.data,expected,r.output.length)));
    aster_free(s->owner,r.cookie_top_host);net_buffer_free(s->owner,&r.output);
}
static void vectors(NetSystem *s)
{
    size_t failures=0,transport=0;
    for(size_t i=0;i<sizeof(upstream)/sizeof(upstream[0]);++i){
        const CookieVector *v=&upstream[i];char reader[512];
        snprintf(reader,sizeof(reader),"http://shop.web-platform.test%s",v->reader);
        const char *url="http://shop.web-platform.test/cookies/resources/cookie.py";
        WebCookieRequest c={.document_url=reader,.credentials=COOKIE_SAME_ORIGIN};
        bool wire_case=false;
        for(size_t j=0;j<v->count;++j){
            const VectorInput *field=&v->fields[j];
            if(!v->dom && (memchr(field->bytes,0,field->size) || memchr(field->bytes,'\r',field->size) ||
                           memchr(field->bytes,'\n',field->size)))wire_case=true;
            if(v->dom)OK(net_cookie_document_set(s->owner,reader,field->bytes,field->size));
            else receive(s,url,&c,field->bytes,field->size);
        }
        char *value=NULL;OK(net_cookie_document_get(s->owner,reader,&value));
        /* These inputs need the HTTP message parser's reject/normalize result.
         * This test calls the field consumer directly. Count them separately. */
        if(wire_case){++transport;CHECK(!value);}
        else if(strcmp(value?value:"",v->expected)){++failures;fprintf(stderr,"WPT vector %zu: %s; expected [%s], got [%s]\n",i,v->name,v->expected,value?value:"");}
        aster_free(s->owner,value);cookie_jar_clear(s);
    }
    size_t total=sizeof(upstream)/sizeof(upstream[0]);
    printf("Upstream cookie vectors: %zu/%zu at field layer, %zu require HTTP framing (total %zu)\n",
           total-transport-failures,total-transport,transport,total);
    CHECK(!failures);
}
static void session_rules(NetSystem *s,TestMemory *memory)
{
    const char *url="https://shop.example.co.uk/shop/item",*sibling="https://pay.example.co.uk/shop/item";
    CHECK(cookie_urls_same_site(url,sibling) && !cookie_urls_same_origin(url,sibling));
    CHECK(!cookie_urls_same_site(url,"http://shop.example.co.uk"));
    CHECK(!cookie_urls_same_site("https://one.github.io","https://two.github.io"));
    CHECK(!cookie_urls_same_site("https://a.foo.ck","https://b.foo.ck"));
    CHECK(cookie_urls_same_site("https://www.ck","https://a.www.ck"));
    CHECK(cookie_urls_same_origin(url,"https://SHOP.example.co.uk:443/"));
    write_script(s,url,"root=r; Path=/; Domain=.example.co.uk");
    write_script(s,url,"first=one");write_script(s,url,"second=two");write_script(s,url,"first=new");
    write_script(s,url,"bad=x; Domain=co.uk");
    read_script(s,url,"first=new; second=two; root=r");read_script(s,sibling,"root=r");
    read_script(s,"https://shop.example.co.uk/shopping","root=r");
    memory->fail_at=memory->calls+1;
    CHECK(net_cookie_document_set(s->owner,url,"first=lost",10)==ASTER_NOMEM);memory->fail_at=0;
    read_script(s,url,"first=new; second=two; root=r");
    write_script(s,url,"first=; Max-Age=0");write_script(s,url,"second=brief; Max-Age=2");
    clock_ns+=UINT64_C(3000000000);read_script(s,url,"root=r");
    cookie_jar_clear(s);
    WebCookieRequest same={.document_url=url,.credentials=COOKIE_INCLUDE};
    const char secret[]="service=r; Path=/; HttpOnly; Secure; SameSite=Strict";
    receive(s,url,&same,secret,sizeof(secret)-1);
    write_script(s,url,"service=wrong; Path=/; Secure");write_script(s,url,"service=; Path=/; Max-Age=0");
    read_script(s,url,"");request(s,url,&same,"Cookie: service=r\r\n");
    WebCookieRequest other={.document_url="https://news.example.org/",.credentials=COOKIE_INCLUDE};
    request(s,url,&other,"");
    write_script(s,url,"loose=y; Secure; Path=/; SameSite=None");
    request(s,url,&other,"Cookie: loose=y\r\n");
    const char partition[]="part=p; Secure; Path=/; SameSite=None; Partitioned";
    receive(s,url,&other,partition,sizeof(partition)-1);
    request(s,url,&other,"Cookie: loose=y; part=p\r\n");read_script(s,url,"loose=y");
    other.credentials=COOKIE_SAME_ORIGIN;request(s,url,&other,"");
    same.credentials=COOKIE_OMIT;request(s,url,&same,"");
    cookie_jar_clear(s);
    write_script(s,url,"__Host-pref=1; Secure; Path=/");write_script(s,url,"__Host-pref=2; Secure; Domain=example.co.uk; Path=/");
    write_script(s,url,"__Http-pref=js; Secure");write_script(s,url,"__Host-bad=1; Secure");
    read_script(s,url,"__Host-pref=1");
}
static void capacity(NetSystem *s)
{
    char url[80],field[40],*value=NULL;
    cookie_jar_clear(s);
    for(unsigned i=0;i<181;++i){
        ++clock_ns;
        snprintf(field,sizeof(field),"p%03u=1",i);
        write_script(s,"https://shop.example.com/",field);
    }
    OK(net_cookie_document_get(s->owner,"https://shop.example.com/",&value));
    CHECK(value && !strncmp(value,"p001=1; ",8) && strstr(value,"p180=1") && !strstr(value,"p000"));
    aster_free(s->owner,value);cookie_jar_clear(s);
    for(unsigned i=0;i<1025;++i){
        ++clock_ns;
        snprintf(url,sizeof(url),"https://collection-%u.test/",i/125);
        snprintf(field,sizeof(field),"p%04u=1",i);
        write_script(s,url,field);
    }
    OK(net_cookie_document_get(s->owner,"https://collection-0.test/",&value));
    CHECK(value && !strncmp(value,"p0001=1; ",9) && !strstr(value,"p0000"));
    aster_free(s->owner,value);
    OK(net_cookie_document_get(s->owner,"https://collection-8.test/",&value));
    CHECK(value && strstr(value,"p1024=1"));aster_free(s->owner,value);
}
static void domain_suffixes(void)
{
    const struct { const char *host,*candidate; bool valid; } cases[]={
        {"example.com","example.com",true},{"a.example.com","example.com",true},
        {"a.example.com","com",false},{"a.example.com","b.example.com",false},
        {"a.example.com","ample.com",false},{"a.example.com.","example.com",false},
        {"a.example.com.","example.com.",true},{"a.example.com.","com.",false},
        {"a.example.co.uk","example.co.uk",true},{"a.example.co.uk","co.uk",false},
        {"a.example.github.io","example.github.io",true},{"a.example.github.io","github.io",false},
        {"a.test.ck","test.ck",false},{"x.www.ck","www.ck",true},
        {"127.0.0.1","127.0.0.1",true},{"127.0.0.1","0.0.1",false},
        {"[::1]","[::1]",true},{"[::1]","[::2]",false},{"localhost","localhost",true}
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i)
        CHECK(net_registrable_suffix(cases[i].host,cases[i].candidate)==cases[i].valid);
}
int main(void)
{
    domain_suffixes();
    TestMemory memory={0};Aster *a=test_instance(&memory);NetSystem s={.owner=a};a->network=&s;
    s.limits.header_bytes=8192;a->config.platform.now_ns=now;a->config.platform.wall_time_ms=wall;
    vectors(&s);session_rules(&s,&memory);capacity(&s);cookie_jar_clear(&s);
    a->network=NULL;OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
    puts("PASS: site, path, credentials, ordering, expiry, protected cookies, partition, allocation failure and cleanup");
    return 0;
}
