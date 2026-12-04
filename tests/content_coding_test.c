/* Aster | HTTP coding allocation and raw response contract | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "test_memory.h"
#include "net_internal.h"

/* zlib(gzip(2049 ASCII q bytes)) */
static const unsigned char wire[]={0x78, 0x9c, 0x93, 0xef, 0xe6, 0x60, 0x0, 0x1, 0xa6, 0xff, 0xda, 0x3a, 0x32, 0xac, 0x8b, 0x13, 0x44, 0x7a, 0x9a, 0x2, 0xd, 0xb8, 0xdc, 0xe, 0x76, 0x30, 0x33, 0x28, 0xdd, 0x9, 0x39, 0xc5, 0x8, 0x94, 0x5, 0x0, 0x8e, 0x2a, 0x8, 0x93};

int main(void)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    NetSystem system={.owner=a};
    AsterHttpHeader encoding={"content-encoding","gzip, deflate"};
    size_t base=aster_memory_stats(a).live_bytes;
    for(size_t failure=1;failure<=100;++failure){
        HttpRequest req={.system=&system,.response_limit=2049,.code=200,.fields=&encoding,.response_fields=1};
        AsterStatus status=ASTER_OK;
        CHECK(net_buffer_append(a,&req.body,wire,sizeof(wire),2049,&status));
        OK(http_decode_content(&req));
        CHECK(req.body.length==sizeof(wire) && !memcmp(req.body.data,wire,sizeof(wire)));
        req.web_request=true;
        memory.fail_at=memory.calls+failure;
        status=http_decode_content(&req);
        bool failed=memory.calls>=memory.fail_at;
        memory.fail_at=0;
        CHECK(status==(failed?ASTER_NOMEM:ASTER_OK));
        if(!failed){
            CHECK(req.body.length==2049);
            for(size_t j=0;j<req.body.length;++j)CHECK(req.body.data[j]=='q');
        }
        net_buffer_free(a,&req.body);
        CHECK(aster_memory_stats(a).live_bytes==base);
        if(!failed){printf("verified %zu decoder allocation failures\n",failure-1);break;}
        CHECK(failure<100);
    }
    OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
    return 0;
}
