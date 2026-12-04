/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "internal.h"
#include "test_memory.h"

typedef struct {
    AsterDeferred entry;
    char trace[64];
    size_t length, completions, checkpoints, frames;
    bool repeat;
} State;
static void mark(State *s,char value)
{ CHECK(s->length<sizeof(s->trace)); s->trace[s->length++]=value; }
static void complete(Aster *a,void *context)
{
    State *s=context; ++s->completions;
    CHECK(!s->entry.queued_in);
    if (s->repeat) OK(aster_defer(a,&s->entry,complete,s));
}
static void traced_completion(Aster *a,void *context)
{
    State *s=context; mark(s,'D');
    if (++s->completions<3) OK(aster_defer(a,&s->entry,traced_completion,s));
}
static void traced_timer(Aster *a,void *context)
{ (void)a; mark(context,'T'); }
static void traced_input(Aster *a,const AsterInput *input,void *context)
{ (void)a; (void)input; mark(context,'I'); }
static AsterStatus checkpoint(void *context)
{ ++((State *)context)->checkpoints; return ASTER_OK; }
static void allocation_free(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); State s={0};
    size_t calls=memory.calls,bytes=memory.bytes;
    memory.fail_at=calls+1;
    for (unsigned i=0;i<1000;++i) {
        OK(aster_defer(a,&s.entry,complete,&s));
        CHECK(aster_defer(a,&s.entry,complete,&s)==ASTER_BUSY);
        uint64_t delay=0; OK(aster_pump(a,1,&delay));
        CHECK(delay==UINT64_MAX && s.completions==i+1);
    }
    CHECK(memory.calls==calls && memory.bytes==bytes);
    memory.fail_at=0; OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("1000 completions: no allocation, duplicate posting rejected, idle restored");
}
static void fairness(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); State s={0};
    a->script=&s; a->script_checkpoint=checkpoint;
    OK(aster_input_handler(a,traced_input,&s));
    for (unsigned i=0;i<3;++i) {
        uint64_t id; OK(aster_timer_start(a,0,0,traced_timer,&s,&id));
        AsterInput input={.type=ASTER_KEY_DOWN,.key="A",.code="KeyA"};
        OK(aster_input_post(a,&input));
    }
    OK(aster_defer(a,&s.entry,traced_completion,&s));
    for (unsigned i=0;i<9;++i) {
        uint64_t delay; OK(aster_pump(a,1,&delay));
        CHECK(s.length==i+1);
        if (i<8) CHECK(delay==0);
    }
    CHECK(s.length==9 && !memcmp(s.trace,"TIDTIDTID",9));
    CHECK(s.checkpoints>=9);
    a->script=NULL; a->script_checkpoint=NULL;
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Quota=1: timer/input/completion round-robin and script checkpoints");
}
static uint64_t ready(void *context)
{ (void)context; return 0; }
static AsterStatus frame(void *context,unsigned phase,size_t *remaining,bool *done)
{
    State *s=context;
    if (phase==ASTER_FRAME_EVENTS) {
        if (!*remaining) { *done=false; return ASTER_OK; }
        --*remaining; ++s->frames;
    }
    *done=true; return ASTER_OK;
}
static void rendering(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); State s={.repeat=true};
    a->view=&s; a->view_pump=frame; a->view_delay=ready;
    OK(aster_defer(a,&s.entry,complete,&s));
    for (unsigned i=0;i<20;++i) OK(aster_pump(a,1,NULL));
    CHECK(s.frames>=5 && s.completions>=5);
    CHECK(aster_deferred_cancel(a,&s.entry));
    a->view=NULL; a->view_pump=NULL; a->view_delay=NULL;
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Self-requeuing completions and rendering both advance with quota=1");
}
typedef struct {
    TestMemory memory;
    uint64_t now;
    size_t started, checked;
} TimedTasks;

static uint64_t clock_read(void *context)
{
    return ((TimedTasks *)context)->now;
}
static void slow_task(Aster *a,void *context)
{
    (void)a;
    TimedTasks *tasks=context;
    CHECK(tasks->started==tasks->checked);
    ++tasks->started;
    tasks->now+=6;
}
static AsterStatus after_task(void *context)
{
    TimedTasks *tasks=context;
    if(tasks->checked<tasks->started){
        ++tasks->checked;
        tasks->now+=4;
    }
    return ASTER_OK;
}
static void timed_batch(void)
{
    TimedTasks tasks={0};
    Aster *a=test_instance(&tasks.memory);
    a->config.platform.now_ns=clock_read;
    a->script=&tasks;a->script_checkpoint=after_task;
    State view={0};a->view=&view;a->view_pump=frame;
    uint64_t id,delay;
    for(unsigned i=0;i<5;++i)OK(aster_timer_start(a,0,0,slow_task,&tasks,&id));
    OK(aster_pump_for(a,32,10,&delay));
    CHECK(tasks.checked==1 && !delay && view.frames==1);
    OK(aster_pump_for(a,32,0,&delay));
    CHECK(tasks.checked==2 && !delay && view.frames==2);
    OK(aster_pump_for(a,32,11,&delay));
    CHECK(tasks.checked==4 && !delay && view.frames==3);
    OK(aster_pump(a,32,&delay));
    CHECK(tasks.checked==5 && delay==UINT64_MAX && view.frames==4);
    a->script=NULL;a->script_checkpoint=NULL;a->view=NULL;a->view_pump=NULL;
    OK(aster_destroy(a));CHECK(!tasks.memory.bytes && !tasks.memory.blocks);
}
static void cancel_and_close(void)
{
    TestMemory memory={0},other_memory={0}; Aster *a=test_instance(&memory),*b=test_instance(&other_memory);
    State states[3]={0};
    for (unsigned i=0;i<3;++i) OK(aster_defer(a,&states[i].entry,complete,&states[i]));
    CHECK(!aster_deferred_cancel(b,&states[0].entry));
    CHECK(aster_defer(b,&states[0].entry,complete,&states[0])==ASTER_BUSY);
    CHECK(aster_deferred_cancel(a,&states[1].entry));
    CHECK(!aster_deferred_cancel(a,&states[1].entry));
    CHECK(aster_deferred_cancel(a,&states[2].entry));
    OK(aster_defer(a,&states[1].entry,complete,&states[1]));
    OK(aster_pump(a,1,NULL)); CHECK(states[0].completions==1);
    aster_close(a); CHECK(!states[1].entry.queued_in && !states[1].completions);
    CHECK(aster_defer(a,&states[1].entry,complete,&states[1])==ASTER_CLOSED);
    OK(aster_defer(b,&states[1].entry,complete,&states[1]));
    OK(aster_pump(b,1,NULL)); CHECK(states[1].completions==1);
    OK(aster_destroy(a)); OK(aster_destroy(b)); CHECK(!memory.bytes && !other_memory.bytes);
    puts("Middle/tail cancellation, cross-instance ownership and shutdown unlinking");
}
static void free_self(Aster *a,void *context)
{
    AsterDeferred *entry=context;
    CHECK(aster_pump(a,1,NULL)==ASTER_BUSY);
    CHECK(aster_destroy(a)==ASTER_BUSY);
    CHECK(!aster_deferred_cancel(a,entry));
    aster_free(a,entry);
}
static void close_self(Aster *a,void *context)
{ (void)context; aster_close(a); }
static void callback_lifetime(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    AsterDeferred *entry=aster_allocate(a,sizeof(*entry)); CHECK(entry);
    *entry=(AsterDeferred){0}; OK(aster_defer(a,entry,free_self,entry));
    OK(aster_pump(a,1,NULL)); CHECK(memory.blocks==1);
    AsterDeferred close={0}; State ignored={0};
    OK(aster_defer(a,&close,close_self,NULL));
    OK(aster_defer(a,&ignored.entry,complete,&ignored));
    CHECK(aster_pump(a,2,NULL)==ASTER_CLOSED);
    CHECK(!ignored.completions && !ignored.entry.queued_in);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Callbacks may release their request or close; nested pump/destroy rejected");
}
static void fail_completion(Aster *a,void *context)
{ (void)context; a->task_error=ASTER_NOMEM; }
static void errors(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); State s={0}; AsterDeferred failure={0};
    CHECK(aster_defer(NULL,&failure,fail_completion,NULL)==ASTER_INVALID);
    CHECK(aster_defer(a,NULL,fail_completion,NULL)==ASTER_INVALID);
    CHECK(aster_defer(a,&failure,NULL,NULL)==ASTER_INVALID);
    OK(aster_defer(a,&failure,fail_completion,NULL));
    OK(aster_defer(a,&s.entry,complete,&s));
    uint64_t delay; CHECK(aster_pump(a,10,&delay)==ASTER_NOMEM && delay==0);
    CHECK(!s.completions); OK(aster_pump(a,10,&delay)); CHECK(s.completions==1);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Native completion failures propagate once; remaining queue resumes");
}
int main(void)
{
    allocation_free(); fairness(); rendering(); timed_batch(); cancel_and_close(); callback_lifetime(); errors();
    printf("Deferred entry=%zu B; instance=%zu B; no request buffers allocated by scheduler\n",sizeof(AsterDeferred),sizeof(Aster));
    return 0;
}
