/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main canvas_path_original_main
#include "canvas_path_test.c"
#undef main
static void objects(Aster *a,TestMemory *memory)
{
    CanvasPath p={.owner=a},q={.owner=a};double rect[]={4,4,8,8};OK(canvas_path_build(&p,identity,CANVAS_PATH_RECT,rect));
    OK(canvas_path_add(&q,&p,identity,false));CHECK(q.commands!=p.commands && !memcmp(q.commands,p.commands,p.count*sizeof(*p.commands)));
    OK(canvas_path_add(&p,&p,(CanvasMatrix){1,0,0,1,24,0},true));CHECK(p.count==13 && q.count==6);near(p.x,28);near(p.y,4);
    CanvasPath old=p;CanvasPathCommand before[13];memcpy(before,p.commands,sizeof(before));
    memory->fail_at=memory->calls+1;CHECK(canvas_path_add(&p,&p,identity,true)==ASTER_NOMEM);memory->fail_at=0;
    CHECK(!memcmp(&p,&old,sizeof(p)) && !memcmp(p.commands,before,sizeof(before)));
    const char *data="M4 4h24v20H4z incomplete";OK(canvas_path_parse(&q,data,strlen(data)));CHECK(q.count==6 && !q.has_segment);near(q.x,4);near(q.y,4);
    old=q;CanvasPathCommand old_data[6];memcpy(old_data,q.commands,sizeof(old_data));
    for(unsigned offset=1;offset<=2;++offset){memory->fail_at=memory->calls+offset;CHECK(canvas_path_parse(&q,data,strlen(data))==ASTER_NOMEM);memory->fail_at=0;
        CHECK(!memcmp(&q,&old,sizeof(q)) && !memcmp(q.commands,old_data,sizeof(old_data)));}
    for(unsigned i=0;i<1000;++i){OK(canvas_path_parse(&q,data,strlen(data)));CHECK(q.count==6);}
    canvas_path_dispose(&p);canvas_path_dispose(&q);
}
static void rounded(Aster *a,TestMemory *memory)
{
    CanvasPath p={.owner=a};double v[]={48,40,-40,-32,2,4,12,6,6,8,0,0};
    OK(canvas_path_build(&p,identity,CANVAS_PATH_ROUND_RECT,v));CHECK(p.count==15 && !p.has_segment);near(p.x,48);near(p.y,40);
    /* First tangent and opposite corner are reflected along both box axes. */
    near(p.commands[0].p[0],46);near(p.commands[0].p[1],40);
    for(size_t i=0;i<p.count;++i)for(unsigned j=0;j<(p.commands[i].op==ASTER_CUBIC?6:p.commands[i].op==ASTER_CLOSE?0:2);j+=2){
        CHECK(p.commands[i].p[j]>=8-1e-10 && p.commands[i].p[j]<=48+1e-10);
        CHECK(p.commands[i].p[j+1]>=8-1e-10 && p.commands[i].p[j+1]<=40+1e-10);}
    CanvasPath old=p;CanvasPathCommand before[15];memcpy(before,p.commands,sizeof(before));memory->fail_at=memory->calls+1;
    CHECK(canvas_path_build(&p,identity,CANVAS_PATH_ROUND_RECT,v)==ASTER_NOMEM);memory->fail_at=0;
    CHECK(!memcmp(&p,&old,sizeof(p)) && !memcmp(p.commands,before,sizeof(before)));
    v[4]=-1;CHECK(canvas_path_build(&p,identity,CANVAS_PATH_ROUND_RECT,v)==ASTER_INVALID && p.count==15);
    v[4]=INFINITY;OK(canvas_path_build(&p,identity,CANVAS_PATH_ROUND_RECT,v));CHECK(p.count==15);
    canvas_path_clear(&p);double huge[]={0,0,20,10,1e308,1e308,1e308,1e308,1e308,1e308,1e308,1e308};
    OK(canvas_path_build(&p,identity,CANVAS_PATH_ROUND_RECT,huge));near(p.commands[0].p[0],5);near(p.commands[0].p[1],0);
    canvas_path_dispose(&p);
}
int main(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;
    objects(a,&memory);rounded(a,&memory);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    printf("native path descriptor=%zu B command=%zu B minimum command capacity=16; allocator headers/JS wrappers additional\n",sizeof(CanvasPath),sizeof(CanvasPathCommand));
    puts("PASS path clone/self-add, partial data grammar, atomic failure, 1000 parse reuse, reflected roundRect and huge radius normalization");return 0;
}
