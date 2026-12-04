/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/input.h"
#include "test_memory.h"
#include <math.h>
typedef struct {
    uint8_t record[4096]; size_t length, offset, count, touches, timers;
    uint64_t ids[2]; bool down[2], close_on_event;
} Replay;
static void event(Aster *a, const AsterInput *e, void *context)
{
    Replay *r=context;
    if (r->close_on_event) { aster_close(a); return; }
    uint8_t bytes[512]; size_t size;
    OK(aster_input_encode(e,bytes,sizeof(bytes),&size));
    CHECK(r->offset+size<=r->length);
    CHECK(memcmp(r->record+r->offset,bytes,size)==0); r->offset+=size; ++r->count;
    if (e->type<=ASTER_POINTER_CANCEL && e->pointer_type==ASTER_POINTER_TOUCH) {
        size_t index=e->pointer_id==r->ids[0] ? 0 : 1; CHECK(e->pointer_id==r->ids[index]);
        if (e->type==ASTER_POINTER_DOWN) { CHECK(!r->down[index]); r->down[index]=true; ++r->touches; }
        if (e->type==ASTER_POINTER_MOVE) CHECK(r->down[index] && r->touches==2);
        if (e->type==ASTER_POINTER_UP || e->type==ASTER_POINTER_CANCEL) { CHECK(r->down[index]); r->down[index]=false; --r->touches; }
    }
}
static void timestamp(Aster *a,const AsterInput *e,void *context)
{ (void)a;*(uint64_t *)context=e->timestamp_ns; }
static void timer(Aster *a, void *context)
{ (void)a; ++((Replay *)context)->timers; }
static void append(Replay *r, AsterInput input)
{
    input.timestamp_ns=1234567890123+r->length;
    size_t bytes; OK(aster_input_encode(&input,r->record+r->length,sizeof(r->record)-r->length,&bytes));
    r->length+=bytes;
}
int main(void)
{
    TestMemory m={0}; Aster *a=test_instance(&m); size_t base=aster_memory_stats(a).live_bytes;
    Replay replay={.ids={UINT64_C(0xfedcba9876543210),UINT64_C(0x123456789abcdef0)}};
    AsterInput pointer={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,
        .pointer_id=replay.ids[0],.x=123.25f,.y=44.5f,.pressure=.5f,.buttons=1};
    append(&replay,pointer); pointer.pointer_id=replay.ids[1]; append(&replay,pointer);
    pointer.type=ASTER_POINTER_MOVE; pointer.x=150.5f; pointer.button=-1; append(&replay,pointer);
    pointer.pointer_id=replay.ids[0]; pointer.x=100; append(&replay,pointer);
    pointer.type=ASTER_POINTER_UP; pointer.buttons=0; pointer.button=0; append(&replay,pointer);
    pointer.pointer_id=replay.ids[1]; pointer.type=ASTER_POINTER_CANCEL; append(&replay,pointer);
    append(&replay,(AsterInput){.type=ASTER_KEY_DOWN,.key="A",.code="KeyA",.modifiers=ASTER_MOD_SHIFT});
    append(&replay,(AsterInput){.type=ASTER_COMPOSITION_START});
    append(&replay,(AsterInput){.type=ASTER_COMPOSITION_UPDATE,.text="拼音",.text_length=6,.selection_start=3,.selection_length=3});
    append(&replay,(AsterInput){.type=ASTER_COMPOSITION_END,.text="拼音",.text_length=6});
    append(&replay,(AsterInput){.type=ASTER_TEXT_INPUT,.text="拼音",.text_length=6});
    append(&replay,(AsterInput){.type=ASTER_VIEWPORT_RESIZE,.width=800,.height=480});
    OK(aster_input_handler(a,event,&replay));
    uint8_t scratch[4096]; memcpy(scratch,replay.record,replay.length);
    size_t offset=0;
    while (offset<replay.length) {
        AsterInput decoded; size_t consumed;
        OK(aster_input_decode(scratch+offset,replay.length-offset,&decoded,&consumed));
        OK(aster_input_post(a,&decoded)); offset+=consumed;
    }
    memset(scratch,0,sizeof(scratch)); /* Posted events must own their text. */
    uint64_t id,delay; OK(aster_timer_start(a,0,0,timer,&replay,&id));
    OK(aster_pump(a,2,&delay)); CHECK(replay.timers==1 && replay.count==1 && delay==0);
    OK(aster_pump(a,100,&delay)); CHECK(replay.count==12 && replay.offset==replay.length && !replay.touches);
    CHECK(delay==UINT64_MAX && aster_memory_stats(a).live_bytes==base);
    uint64_t stamp=0,before=aster_now_ns(a);OK(aster_input_handler(a,timestamp,&stamp));
    OK(aster_input_post(a,&(AsterInput){.type=ASTER_FOCUS_IN}));uint64_t after=aster_now_ns(a);
    OK(aster_pump(a,1,NULL));CHECK(stamp>=before&&stamp<=after);OK(aster_input_handler(a,event,&replay));
    AsterInput input={.type=ASTER_TEXT_INPUT,.text="hello",.text_length=5}, decoded; size_t size,used;
    CHECK(aster_input_encode(&input,NULL,0,&size)==ASTER_LIMIT && size==161);
    OK(aster_input_encode(&input,scratch,sizeof(scratch),&size));
    for (size_t n=0;n<size;++n) CHECK(aster_input_decode(scratch,n,&decoded,&used)==ASTER_EOF && !used);
    scratch[0]='X'; CHECK(aster_input_decode(scratch,size,&decoded,&used)==ASTER_CORRUPT);
    input.text="\xc0\x80"; input.text_length=2; CHECK(aster_input_post(a,&input)==ASTER_INVALID);
    input=(AsterInput){.type=ASTER_COMPOSITION_UPDATE,.text="拼音",.text_length=6,.selection_start=1};
    CHECK(aster_input_post(a,&input)==ASTER_INVALID);
    input=(AsterInput){.type=ASTER_POINTER_MOVE,.x=NAN}; CHECK(aster_input_post(a,&input)==ASTER_INVALID);
    input=(AsterInput){.type=ASTER_FOCUS_OUT};
    m.fail_at=m.calls+1; CHECK(aster_input_post(a,&input)==ASTER_NOMEM); m.fail_at=0;
    CHECK(aster_memory_stats(a).live_bytes==base);
    for (int i=0;i<512;++i) OK(aster_input_post(a,&input));
    CHECK(aster_input_post(a,&input)==ASTER_LIMIT);
    replay.close_on_event=true;
    CHECK(aster_pump(a,1,&delay)==ASTER_CLOSED);
    CHECK(aster_memory_stats(a).live_bytes==base);
    CHECK(aster_input_post(a,&input)==ASTER_CLOSED);
    OK(aster_destroy(a)); CHECK(!m.bytes && !m.blocks);
    puts("Aster input recording/replay, multitouch, composition, queue budget: PASS"); return 0;
}
