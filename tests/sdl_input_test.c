/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sdl_host.h"
#include "test_memory.h"
typedef struct { AsterInput events[32]; char text[32][64]; size_t count; } Log;
static void receive(Aster *a,const AsterInput *event,void *context)
{
    (void)a; Log *log=context; CHECK(log->count<32 && event->text_length<64);
    size_t i=log->count++; log->events[i]=*event;
    memcpy(log->text[i],event->text,event->text_length); log->text[i][event->text_length]=0;
    log->events[i].text=log->text[i];
}
int main(void)
{
    CHECK(SDL_Init(SDL_INIT_EVENTS)==0);
    TestMemory memory={0}; Aster *a=test_instance(&memory); size_t base=aster_memory_stats(a).live_bytes;
    Log log={0}; OK(aster_input_handler(a,receive,&log));
    AsterSDL host={.owner=a,.width=1400,.height=840,.logical_width=800,.logical_height=480,.device_pixel_ratio=1.75,.next_pointer=2};
    uint64_t first_time=aster_now_ns(a);
    SDL_Event e={.type=SDL_FINGERDOWN}; e.tfinger.touchId=10; e.tfinger.fingerId=42;
    e.tfinger.x=.25f; e.tfinger.y=.5f; e.tfinger.pressure=.75f;
    OK(aster_sdl_event(&host,&e)); e.tfinger.touchId=11; OK(aster_sdl_event(&host,&e));
    e.type=SDL_FINGERMOTION; e.tfinger.touchId=10; e.tfinger.x=.5f; OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_TEXTEDITING}; strcpy(e.edit.text,"拼音"); e.edit.start=1; e.edit.length=1;
    OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_TEXTINPUT}; strcpy(e.text.text,"拼音"); OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_MOUSEBUTTONDOWN}; e.button.button=SDL_BUTTON_RIGHT; e.button.x=200; e.button.y=100;
    OK(aster_sdl_event(&host,&e)); e.type=SDL_MOUSEBUTTONUP; OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_KEYDOWN}; e.key.keysym.scancode=SDL_SCANCODE_A; e.key.keysym.sym=SDLK_a;
    e.key.keysym.mod=KMOD_SHIFT; OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_WINDOWEVENT}; e.window.event=SDL_WINDOWEVENT_FOCUS_LOST; OK(aster_sdl_event(&host,&e));
    OK(aster_pump(a,32,NULL)); CHECK(log.count==12);
    CHECK(log.events[0].timestamp_ns>=first_time && log.events[11].timestamp_ns<=aster_now_ns(a));
    CHECK(log.events[0].type==ASTER_POINTER_DOWN && log.events[0].pointer_id==2);
    CHECK(log.events[1].type==ASTER_POINTER_DOWN && log.events[1].pointer_id==3);
    CHECK(log.events[2].type==ASTER_POINTER_MOVE && log.events[2].x==400 && log.events[2].y==240);
    CHECK(log.events[3].type==ASTER_COMPOSITION_START && log.events[4].type==ASTER_COMPOSITION_UPDATE);
    CHECK(log.events[4].selection_start==3 && log.events[4].selection_length==3);
    CHECK(!strcmp(log.events[4].text,"拼音"));
    CHECK(log.events[5].type==ASTER_COMPOSITION_END && !strcmp(log.events[5].text,"拼音"));
    CHECK(log.events[6].type==ASTER_POINTER_DOWN && log.events[6].button==2 && log.events[6].buttons==2);
    CHECK(log.events[7].type==ASTER_POINTER_UP && log.events[7].buttons==0);
    CHECK(!strcmp(log.events[8].key,"A") && !strcmp(log.events[8].code,"KeyA") && log.events[8].modifiers==ASTER_MOD_SHIFT);
    CHECK(log.events[9].type==ASTER_POINTER_CANCEL && log.events[9].pointer_id==2);
    CHECK(log.events[10].type==ASTER_POINTER_CANCEL && log.events[10].pointer_id==3);
    CHECK(log.events[11].type==ASTER_FOCUS_OUT);
    CHECK(aster_memory_stats(a).live_bytes==base);
    /* SDL may already hold the final keyboard/mouse state while earlier
     * events are still queued. Translate the state at each event's position. */
    log.count=0; SDL_SetModState(KMOD_CTRL);
    e=(SDL_Event){.type=SDL_MOUSEBUTTONDOWN}; e.button.button=SDL_BUTTON_LEFT; e.button.x=10; e.button.y=20;
    OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_KEYDOWN}; e.key.keysym.scancode=SDL_SCANCODE_LCTRL; e.key.keysym.sym=SDLK_LCTRL; e.key.keysym.mod=KMOD_LCTRL;
    OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_MOUSEBUTTONUP}; e.button.button=SDL_BUTTON_LEFT; e.button.x=10; e.button.y=20; OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_MOUSEWHEEL}; e.wheel.preciseY=1; OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_KEYUP}; e.key.keysym.scancode=SDL_SCANCODE_LCTRL; e.key.keysym.sym=SDLK_LCTRL; e.key.keysym.mod=KMOD_NONE;
    OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_MOUSEMOTION}; e.motion.x=50; e.motion.y=60; OK(aster_sdl_event(&host,&e));
    e=(SDL_Event){.type=SDL_MOUSEWHEEL}; e.wheel.preciseY=1; OK(aster_sdl_event(&host,&e));
    SDL_SetModState(KMOD_NONE); OK(aster_pump(a,32,NULL)); CHECK(log.count==7);
    CHECK(log.events[0].modifiers==0 && log.events[1].modifiers==ASTER_MOD_CONTROL);
    CHECK(log.events[2].modifiers==ASTER_MOD_CONTROL && log.events[3].modifiers==ASTER_MOD_CONTROL);
    CHECK(log.events[4].modifiers==0 && log.events[5].modifiers==0 && log.events[6].modifiers==0);
    CHECK(log.events[3].x==10 && log.events[3].y==20 && log.events[6].x==50 && log.events[6].y==60);
    CHECK(aster_memory_stats(a).live_bytes==base);
    /* A poll sentinel may precede queued events: a false PollEvent result
     * does not authorize replacing their earlier state with a global snapshot. */
    log.count=0; host.modifiers=0; SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
    SDL_SetModState(KMOD_CTRL); e=(SDL_Event){.type=SDL_POLLSENTINEL}; CHECK(SDL_PushEvent(&e)==1);
    e=(SDL_Event){.type=SDL_MOUSEBUTTONDOWN}; e.button.button=SDL_BUTTON_LEFT; e.button.x=30; e.button.y=40;
    CHECK(SDL_PushEvent(&e)==1);
    e=(SDL_Event){.type=SDL_KEYDOWN}; e.key.keysym.scancode=SDL_SCANCODE_LCTRL; e.key.keysym.sym=SDLK_LCTRL; e.key.keysym.mod=KMOD_LCTRL;
    CHECK(SDL_PushEvent(&e)==1); bool activity;
    OK(aster_sdl_poll(&host,&activity)); CHECK(!activity);
    OK(aster_sdl_poll(&host,&activity)); CHECK(activity);
    OK(aster_pump(a,32,NULL)); CHECK(log.count==2);
    CHECK(log.events[0].modifiers==0 && log.events[1].modifiers==ASTER_MOD_CONTROL);
    SDL_SetModState(KMOD_NONE); CHECK(aster_memory_stats(a).live_bytes==base);
    /* A burst larger than the core queue capacity is bounded at the host.
     * Buttons/keys split runs and keep their exact earlier modifier state. */
    log.count=0;SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
    for(unsigned i=0;i<1000;++i){e=(SDL_Event){.type=SDL_MOUSEMOTION};e.motion.x=(Sint32)i;e.motion.y=60;e.motion.xrel=1;CHECK(SDL_PushEvent(&e)==1);}
    e=(SDL_Event){.type=SDL_MOUSEBUTTONDOWN};e.button.button=SDL_BUTTON_LEFT;e.button.x=999;e.button.y=60;CHECK(SDL_PushEvent(&e)==1);
    for(unsigned i=0;i<1000;++i){e=(SDL_Event){.type=SDL_MOUSEMOTION};e.motion.state=SDL_BUTTON_LMASK;e.motion.x=(Sint32)(1000+i);e.motion.y=60;e.motion.xrel=1;CHECK(SDL_PushEvent(&e)==1);}
    e=(SDL_Event){.type=SDL_MOUSEBUTTONUP};e.button.button=SDL_BUTTON_LEFT;e.button.x=1999;e.button.y=60;CHECK(SDL_PushEvent(&e)==1);
    OK(aster_sdl_poll(&host,&activity));OK(aster_pump(a,32,NULL));CHECK(log.count==4);
    CHECK(log.events[0].type==ASTER_POINTER_MOVE && log.events[0].x==999 && log.events[0].delta_x==1000);
    CHECK(log.events[1].type==ASTER_POINTER_DOWN && log.events[2].type==ASTER_POINTER_MOVE && log.events[2].buttons==1 && log.events[2].x==1999 && log.events[2].delta_x==1000);
    CHECK(log.events[3].type==ASTER_POINTER_UP && !log.events[3].buttons);
    CHECK(aster_memory_stats(a).live_bytes==base);
    log.count=0;
    e=(SDL_Event){.type=SDL_WINDOWEVENT};e.window.event=SDL_WINDOWEVENT_MINIMIZED;
    OK(aster_sdl_event(&host,&e));OK(aster_sdl_event(&host,&e));
    e.window.event=SDL_WINDOWEVENT_RESTORED;OK(aster_sdl_event(&host,&e));
    OK(aster_pump(a,8,NULL));CHECK(log.count==2 && !host.hidden && host.exposed);
    CHECK(log.events[0].type==ASTER_VIEWPORT_HIDDEN && log.events[1].type==ASTER_VIEWPORT_SHOWN);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); SDL_Quit();
    puts("SDL input translation: multitouch, IME offsets, keyboard, mouse, focus cancellation, queued modifier/wheel order: PASS"); return 0;
}
