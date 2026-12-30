/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main aster_original_graphics_main
#include "graphics_test.c"
#undef main
static const AsterColor background={0,0,0,255};
static void target(AsterGraphics *g,uint32_t *pixels)
{OK(aster_graphics_target(g,(AsterDrawTarget){pixels,128,128,128}));}
static void primary_and_siblings(AsterBackend backend)
{
    Host h={0};Aster *a=instance(&h);size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *page,*one,*two,*other=NULL;OK(aster_graphics_create(a,backend,&page));
    uint32_t p[128*128],q[128*128],r[128*128],reference[128*128];
    target(page,p);scene(page);OK(aster_graphics_render(page,background));memcpy(reference,p,sizeof(p));
    size_t before=aster_memory_stats(a).live_bytes;
    OK(aster_graphics_create_offscreen(page,&one));
    printf("backend=%d empty_offscreen_bytes=%zu\n",backend,aster_memory_stats(a).live_bytes-before);
    OK(aster_graphics_create_offscreen(one,&two));target(one,q);target(two,r);
    scene(one);scene(two);OK(aster_graphics_render(one,background));OK(aster_graphics_render(two,background));
    CHECK(!memcmp(p,q,sizeof(p)) && !memcmp(q,r,sizeof(q)));
    CHECK(aster_graphics_create(a,backend,&other)==ASTER_BUSY && !other);
    AsterPath *path;OK(aster_path_create(one,&path));AsterDrawNode *draw=NULL;AsterPathStyle style=solid((AsterColor){255,0,0,255});
    CHECK(aster_draw_path(two,path,&style,&draw)==ASTER_INVALID);
    CHECK(aster_draw_append(aster_graphics_root(one),aster_graphics_root(two))==ASTER_INVALID);
    OK(aster_path_destroy(path));
    /* Destroying the source must not invalidate retained sibling resources. */
    aster_graphics_destroy(page);page=NULL;
    OK(aster_graphics_render(two,background));CHECK(!memcmp(reference,r,sizeof(r)));
    OK(aster_graphics_create(a,backend,&page));target(page,p);scene(page);
    aster_graphics_reset(one);OK(aster_graphics_render(one,(AsterColor){0}));
    for(size_t i=0;i<128*128;++i)CHECK(!q[i]);
    OK(aster_graphics_render(page,background));CHECK(!memcmp(reference,p,sizeof(p)));
    OK(aster_graphics_render(two,background));CHECK(!memcmp(reference,r,sizeof(r)));
    size_t stable=0;
    for(unsigned i=0;i<100;++i){
        aster_graphics_reset(page);scene(page);OK(aster_graphics_render(page,background));
        OK(aster_graphics_render(two,background));
        CHECK(!memcmp(reference,p,sizeof(p)) && !memcmp(reference,r,sizeof(r)));
        if(!i)stable=aster_memory_stats(a).live_bytes;else CHECK(aster_memory_stats(a).live_bytes==stable);
    }
    /* Legacy vendor backends serialize independent Aster owners with a process-wide lock;
     * pure-C11 Roman isolates all state per Aster instance with zero global lock. */
    Host h2={0};Aster *a2=instance(&h2);size_t base2=aster_memory_stats(a2).live_bytes;
    if(backend==ASTER_ROMAN){
        uint32_t p2[128*128];
        OK(aster_graphics_create(a2,backend,&other));
        target(other,p2);scene(other);OK(aster_graphics_render(other,background));
        CHECK(!memcmp(reference,p2,sizeof(p2)));
        aster_graphics_destroy(other);other=NULL;
    }else{
        CHECK(aster_graphics_create(a2,backend,&other)==ASTER_BUSY && !other);
    }
    CHECK(aster_memory_stats(a2).live_bytes==base2);OK(aster_destroy(a2));CHECK(!h2.live && !h2.blocks);
    aster_graphics_destroy(one);aster_graphics_destroy(page);
    OK(aster_graphics_render(two,background));CHECK(!memcmp(reference,r,sizeof(r)));
    aster_graphics_destroy(two);CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a));CHECK(!h.live && !h.blocks);
}
static void create_failures(AsterBackend backend,bool offscreen)
{
    size_t reached=0;
    for(size_t fail=1;fail<100;++fail){
        Host h={0};Aster *a=instance(&h);size_t base=aster_memory_stats(a).live_bytes;
        AsterGraphics *page=NULL,*created=NULL;uint32_t pixels[128*128];
        if(offscreen){OK(aster_graphics_create(a,backend,&page));scene(page);target(page,pixels);OK(aster_graphics_render(page,background));}
        size_t before=aster_memory_stats(a).live_bytes;h.fail=h.calls+fail;
        AsterStatus status=offscreen?aster_graphics_create_offscreen(page,&created):aster_graphics_create(a,backend,&created);
        bool injected=h.calls>=h.fail;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));h.fail=0;
        if(injected){CHECK(!created && aster_memory_stats(a).live_bytes==before);
            if(offscreen)OK(aster_graphics_create_offscreen(page,&created));else OK(aster_graphics_create(a,backend,&created));}
        if(page){OK(aster_graphics_render(page,background));CHECK(pixels[20*128+20]==0xffff0000u);}
        aster_graphics_destroy(created);aster_graphics_destroy(page);
        CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!h.live && !h.blocks);
        if(!injected){reached=fail-1;break;}
    }
    CHECK(reached);printf("backend=%d creation=%s fault_positions=%zu\n",backend,offscreen?"offscreen":"primary",reached);
}
static void sibling_render_failures(AsterBackend backend,bool warm,bool preserve)
{
    size_t reached=0;
    for(size_t fail=1;fail<2000;++fail){
        Host h={0};Aster *a=instance(&h);size_t base=aster_memory_stats(a).live_bytes;
        AsterGraphics *page,*child,*peer;OK(aster_graphics_create(a,backend,&page));
        OK(aster_graphics_create_offscreen(page,&child));OK(aster_graphics_create_offscreen(child,&peer));
        uint32_t p[128*128],q[128*128],r[128*128],expected[128*128];
        target(page,p);target(child,q);target(peer,r);scene(page);scene(peer);
        OK(aster_graphics_render(page,background));OK(aster_graphics_render(peer,background));memcpy(expected,p,sizeof(p));
        if(warm){scene(child);OK(aster_graphics_render(child,background));aster_graphics_reset(child);}
        scene(child);for(size_t i=0;i<128*128;++i)q[i]=0xff000000u;h.fail=h.calls+fail;
        AsterStatus status=preserve?aster_graphics_render_over(child):aster_graphics_render(child,background);bool injected=h.calls>=h.fail;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"backend=%d warm=%d fail=%zu status=%d injected=%d\n",backend,warm,fail,status,injected);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));h.fail=0;
        /* The other scenes may lose vendor caches after OOM. Their Aster
         * resources must reconstruct the identical picture independently. */
        OK(aster_graphics_render(peer,background));CHECK(!memcmp(expected,r,sizeof(r)));
        OK(aster_graphics_render(page,background));CHECK(!memcmp(expected,p,sizeof(p)));
        /* Restore a known destination before retrying a nontransactional draw. */
        for(size_t i=0;i<128*128;++i)q[i]=0xff000000u;
        if(preserve)OK(aster_graphics_render_over(child));else OK(aster_graphics_render(child,background));CHECK(!memcmp(expected,q,sizeof(q)));
        aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!h.live && !h.blocks);
        if(!injected){reached=fail-1;break;}
    }
    CHECK(reached);printf("backend=%d warm=%d preserve=%d sibling_recovery_fault_positions=%zu\n",backend,warm,preserve,reached);
}
static void persistent_pixels(AsterBackend backend)
{
    Host h={0};Aster *a=instance(&h);size_t base=aster_memory_stats(a).live_bytes;AsterGraphics *g,*offscreen;
    OK(aster_graphics_create(a,backend,&g));OK(aster_graphics_create_offscreen(g,&offscreen));
    uint32_t pixels[40*24],next[40*24];
    for(size_t i=0;i<40*24;++i)pixels[i]=next[i]=0xff0000ffu;
    OK(aster_graphics_target(offscreen,(AsterDrawTarget){pixels,32,24,40}));
    AsterPath *path;OK(aster_path_create(offscreen,&path));OK(aster_path_round_rect(path,5,5,12,12,0));
    AsterPathStyle style=solid((AsterColor){255,0,0,128});AsterDrawNode *draw;
    OK(aster_draw_path(offscreen,path,&style,&draw));OK(aster_draw_append(aster_graphics_root(offscreen),draw));
    unsigned red=0,blue=255;
    for(unsigned i=0;i<4;++i){
        OK(aster_graphics_render_over(offscreen));red=128+(red*127+127)/255;blue=(blue*127+127)/255;
        uint32_t pixel=pixels[10*40+10];CHECK(pixel>>24==255);
        CHECK(abs((int)((pixel>>16)&255)-(int)red)<=1 && abs((int)(pixel&255)-(int)blue)<=1);
        for(unsigned y=0;y<24;++y)for(unsigned x=0;x<40;++x)if(x<5 || x>=17 || y<5 || y>=17)CHECK(pixels[y*40+x]==0xff0000ffu);
    }
    /* CPU pixel transfer changes the same memory between renderer calls. */
    for(size_t i=0;i<40*24;++i)pixels[i]=0xff00ff00u;
    OK(aster_graphics_render_over(offscreen));CHECK(pixels[10*40+10]==0xff807f00u);
    OK(aster_graphics_target(offscreen,(AsterDrawTarget){next,32,24,40}));OK(aster_graphics_render_over(offscreen));
    CHECK(next[10*40+10]==0xff80007fu && next[0]==0xff0000ffu);
    aster_graphics_reset(offscreen);OK(aster_graphics_render_over(offscreen));CHECK(next[10*40+10]==0xff80007fu);
    OK(aster_graphics_render(offscreen,(AsterColor){0}));CHECK(next[0]==0 && next[10*40+10]==0 && next[39]==0xff0000ffu);
    aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!h.live && !h.blocks);
}
static void close_cycles(AsterBackend backend)
{
    for(unsigned i=0;i<100;++i){
        Host h={0};Aster *a=instance(&h);size_t base=aster_memory_stats(a).live_bytes;AsterGraphics *page,*child;
        OK(aster_graphics_create(a,backend,&page));OK(aster_graphics_create_offscreen(page,&child));
        uint32_t pixels[128*128];target(child,pixels);scene(child);OK(aster_graphics_render(child,background));
        if(i%2)aster_graphics_destroy(page);
        aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!h.live && !h.blocks);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==2);AsterBackend backend=(!strcmp(argv[1],"roman")?ASTER_ROMAN:(!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    primary_and_siblings(backend);create_failures(backend,false);create_failures(backend,true);
    persistent_pixels(backend);
    sibling_render_failures(backend,false,false);sibling_render_failures(backend,true,false);
    sibling_render_failures(backend,false,true);sibling_render_failures(backend,true,true);close_cycles(backend);
    puts("PASS independent offscreen scenes, source destruction, recreation, cache recovery, budget and100 closes");return 0;
}
