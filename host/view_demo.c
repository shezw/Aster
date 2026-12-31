/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/gpu.h"
#include "pages.h"
#if ENABLE_CMD_CONSOLE
#include "console.h"
#endif
#if ASTER_INSPECTOR_ENABLE
#include "inspector_posix.h"
#ifndef ASTER_MEDITATION_ONLY
#include "devtools_window.h"
#endif
#endif
#include "posix.h"
#include "system_fonts.h"
#ifdef ASTER_DESKTOP_STORAGE
#include "storage.h"
#endif
#include "meditation.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <limits.h>
#ifndef ASTER_MEDITATION_ONLY
static AsterStatus write_clipboard(void *context,const char *text,size_t length)
{
    HostDisplay *host=context;
    if(!host->window || SDL_GetKeyboardFocus()!=host->window)return ASTER_DENIED;
    if(memchr(text,0,length))return ASTER_UNSUPPORTED;
    return SDL_SetClipboardText(text)==0?ASTER_OK:ASTER_IO;
}
static AsterStatus read_clipboard(void *context,char *buffer,size_t capacity,size_t *length)
{
    HostDisplay *host=context;
    if(!length)return ASTER_INVALID;
    *length=0;
    if(!host->window || SDL_GetKeyboardFocus()!=host->window)return ASTER_DENIED;
    if(!SDL_HasClipboardText())return ASTER_OK;
    char *text=SDL_GetClipboardText();
    if(!text)return ASTER_IO;
    size_t n=strlen(text);
    *length=n;
    AsterStatus st=ASTER_OK;
    if(n>capacity){
        if(buffer && capacity)memcpy(buffer,text,capacity);
        st=ASTER_LIMIT;
    }else if(n){
        memcpy(buffer,text,n);
    }
    SDL_free(text);
    return st;
}
static void host_ime_changed(void *context,AsterView *view,const AsterImeState *state)
{
    (void)view;
    aster_sdl_ime_update((HostDisplay *)context,state);
}
#endif
static bool viewport_size(const char *value,uint32_t *width,uint32_t *height)
{
    char *end;
    if (*value<'1' || *value>'9') return false;
    unsigned long w=strtoul(value,&end,10);
    if (*end!='x' || end[1]<'1' || end[1]>'9') return false;
    unsigned long h=strtoul(end+1,&end,10);
    if (*end || w>INT_MAX || h>INT_MAX || w>SIZE_MAX/4/h) return false;
    *width=(uint32_t)w;*height=(uint32_t)h;
    return true;
}
static bool trace_region_parse(const char *text,AsterPixelRect *out)
{
    uint32_t values[4];
    for(unsigned i=0;i<4;++i){
        if(*text<'0' || *text>'9')return false;
        char *end;
        unsigned long n=strtoul(text,&end,10);
        if(n>INT_MAX || (i>=2 && !n) || *end!=(i==3?'\0':','))return false;
        values[i]=(uint32_t)n;
        if(i<3)text=end+1;
    }
    *out=(AsterPixelRect){values[0],values[1],values[2],values[3]};
    return true;
}
#ifndef ASTER_MEDITATION_ONLY
static void wake_window(void *opaque)
{
    HostDisplay *host=opaque;
    if (host->window) {
        SDL_Event event={.type=SDL_USEREVENT};
        SDL_PushEvent(&event);
    }
}
static void wait_window(uint64_t delay,bool bounded)
{
    if (bounded && delay>10000000) delay=10000000;
    if (delay==UINT64_MAX) { SDL_WaitEvent(NULL); return; }
    uint64_t ms=delay/1000000+(delay%1000000!=0);
    if (ms) SDL_WaitEventTimeout(NULL,ms>INT_MAX?INT_MAX:(int)ms);
}
#endif
static void wait_briefly(bool headless,uint64_t delay)
{
#ifndef ASTER_MEDITATION_ONLY
    if(!headless){wait_window(delay,true);return;}
#else
    (void)headless;
#endif
    if(delay)host_sleep_ns(delay>10000000?10000000:delay);

}
typedef struct {
    size_t *errors;
#if ASTER_INSPECTOR_ENABLE
    AsterInspector *inspector;
#endif
} HostLogCtx;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{
    HostLogCtx *ctx=opaque;
    if (error) ++*ctx->errors;
    fprintf(stderr,"%s%.*s\n",error ? "JS: " : "",(int)length,message);
#if ASTER_INSPECTOR_ENABLE
    if (ctx->inspector)
        aster_inspector_on_console(ctx->inspector,error,message,length);
#endif
}
#if ASTER_INSPECTOR_ENABLE
typedef struct {
    HostDisplay *host;
    AsterDrawTarget *target;
    HostPage **page;
    bool headless;
    bool resized;
} HostInspectorResizeCtx;
static AsterStatus inspector_resize_target(void *opaque,uint32_t width,uint32_t height,double dpr)
{
    HostInspectorResizeCtx *rc=opaque;
    if (!rc || !rc->page || !*rc->page || !(*rc->page)->view || !width || !height || dpr<=0.0)
        return ASTER_INVALID;
    AsterStatus st=ASTER_OK;
    if (rc->headless) {
        uint32_t pw=(uint32_t)((double)width*dpr+0.5);
        uint32_t ph=(uint32_t)((double)height*dpr+0.5);
        if (!pw) pw=1;
        if (!ph) ph=1;
        if (rc->target) st=aster_meditation_resize(rc->target,pw,ph);
        if (st==ASTER_OK) st=aster_view_set_display((*rc->page)->view,width,height,dpr);
    } else {
#ifndef ASTER_MEDITATION_ONLY
        if (rc->host) {
            st=aster_sdl_resize_window(rc->host,width,height);
            if (st==ASTER_OK && rc->target) *rc->target=aster_sdl_target(rc->host);
            if (st==ASTER_OK) st=aster_view_set_display((*rc->page)->view,rc->host->logical_width,rc->host->logical_height,rc->host->device_pixel_ratio);
        }
#else
        st=ASTER_UNSUPPORTED;
#endif
    }
    if (st==ASTER_OK) { rc->host->exposed=true; rc->resized=true; }
    return st;
}
#ifndef ASTER_MEDITATION_ONLY
typedef struct {
    HostDisplay *app_sdl;
    AsterInspector *ins;
    bool toggle_devtools;
    bool reload_app;
} DesktopPreFilterCtx;
static bool desktop_pre_event_filter(void *opaque, const SDL_Event *e)
{
    DesktopPreFilterCtx *fc=opaque;
    if (!fc || !e) return false;
    if (e->type==SDL_KEYDOWN && !e->key.repeat) {
        SDL_Scancode sc=e->key.keysym.scancode;
        Uint16 mod=e->key.keysym.mod;
        bool is_f12=(sc==SDL_SCANCODE_F12);
        bool is_mac_dt=(sc==SDL_SCANCODE_I && (mod&KMOD_GUI) && (mod&KMOD_ALT));
        bool is_lin_dt=(sc==SDL_SCANCODE_I && (mod&KMOD_CTRL) && (mod&KMOD_SHIFT));
        if (is_f12 || is_mac_dt || is_lin_dt) {
            fc->toggle_devtools=true;
            return true;
        }
        bool is_f5=(sc==SDL_SCANCODE_F5);
        bool is_app_win=(fc->app_sdl && fc->app_sdl->window && e->key.windowID==SDL_GetWindowID(fc->app_sdl->window));
        bool is_cmd_r=(sc==SDL_SCANCODE_R && ((mod&KMOD_GUI) || (mod&KMOD_CTRL)));
        if (is_f5 || (is_app_win && is_cmd_r)) {
            fc->reload_app=true;
            return true;
        }
        if (sc==SDL_SCANCODE_ESCAPE && fc->ins && aster_inspector_pick_mode(fc->ins)) {
            aster_inspector_set_pick_mode(fc->ins,false);
            return true;
        }
    }
    if (fc->ins && aster_inspector_pick_mode(fc->ins) && fc->app_sdl && fc->app_sdl->window) {
        Uint32 app_wid=SDL_GetWindowID(fc->app_sdl->window);
        if (e->type==SDL_MOUSEMOTION && e->motion.windowID==app_wid) {
            (void)aster_inspector_pick_hover(fc->ins,(double)e->motion.x,(double)e->motion.y);
            return true;
        }
        if (e->type==SDL_MOUSEBUTTONDOWN && e->button.windowID==app_wid) {
            (void)aster_inspector_pick_click(fc->ins,(double)e->button.x,(double)e->button.y);
            return true;
        }
        if (e->type==SDL_MOUSEBUTTONUP && e->button.windowID==app_wid) {
            return true;
        }
    }
    return false;
}
#endif
#endif
#ifndef ASTER_MEDITATION_ONLY
typedef struct {
    bool visible;
    bool was_active;
    bool had_bar_pixels;
    double progress;
    double opacity;
    uint64_t last_ns;
    uint64_t start_ns;
} HostLoadBar;

static void host_load_bar_update(HostLoadBar *b, Aster *owner, bool navigating)
{
    if (!b || !owner) return;
    uint64_t now = aster_now_ns(owner);
    double dt = (b->last_ns && now > b->last_ns) ? (double)(now - b->last_ns) / 1e9 : 0.016;
    if (dt > 0.1) dt = 0.1;
    b->last_ns = now;
    AsterResourceLoadStats st = aster_resource_load_stats(owner);
    bool active = navigating || st.active > 0u;
    if (active) {
        if (!b->was_active) {
            b->visible = true;
            b->opacity = 1.0;
            if (b->progress < 0.08 || b->progress >= 0.98) b->progress = 0.08;
            b->start_ns = now;
        }
        double elapsed = (now >= b->start_ns) ? (double)(now - b->start_ns) / 1e9 : 0.0;
        double target = 0.12;
        if (navigating) {
            target = 0.12 + 0.28 * (1.0 - exp(-elapsed * 0.65));
        } else {
            double frac = st.started ? (double)st.completed / (double)st.started : 0.0;
            double trickle = 0.16 * (1.0 - exp(-elapsed * 0.35));
            target = 0.28 + 0.62 * frac + trickle * (1.0 - frac);
            if (target > 0.94) target = 0.94;
        }
        if (target > b->progress) {
            double alpha = 1.0 - exp(-dt * 9.0);
            b->progress += (target - b->progress) * alpha;
        }
        b->opacity = 1.0;
    } else if (b->visible) {
        double alpha = 1.0 - exp(-dt * 16.0);
        b->progress += (1.0 - b->progress) * alpha;
        if (b->progress >= 0.985) {
            b->progress = 1.0;
            b->opacity -= dt * 4.5;
            if (b->opacity <= 0.01) {
                b->visible = false;
                b->opacity = 0.0;
                b->progress = 0.0;
            }
        }
    }
    b->was_active = active;
}

typedef struct {
    HostDisplay *host;
    HostPage **page;
    AsterDrawTarget *target;
    HostLoadBar *bar;
    uint64_t last_present_ns;
    bool pending_first_paint;
    uint64_t nav_commit_ns;
#if ASTER_INSPECTOR_ENABLE
    AsterInspectorPosix *inspector;
    AsterInspector *active_ins;
    HostDevToolsWindow **devtools_win;
    bool *app_had_overlay;
    uint32_t **overlay_scratch;
    size_t *overlay_scratch_cap;
#endif
} DesktopWaitTickCtx;

static const uint64_t DESKTOP_FIRST_PAINT_TIMEOUT_NS = UINT64_C(2500000000);

static bool desktop_suppress_paint(DesktopWaitTickCtx *c, AsterView *view, bool parsing_entry)
{
    if (!c || !c->pending_first_paint || !view) return false;
    Aster *owner = (c->page && *c->page) ? (*c->page)->owner : NULL;
    uint64_t now = owner ? aster_now_ns(owner) : 0;
    bool timed_out = c->nav_commit_ns && now > c->nav_commit_ns &&
                     (now - c->nav_commit_ns) >= DESKTOP_FIRST_PAINT_TIMEOUT_NS;
    bool blocked = aster_view_render_blocked(view);
    if (!timed_out && (parsing_entry || blocked)) return true;
    c->pending_first_paint = false;
    if (c->host) c->host->exposed = true;
    return false;
}

static void desktop_on_page_rebound(void *opaque, HostPage *page)
{
    DesktopWaitTickCtx *c = opaque;
    if (!c || !page) return;
    c->pending_first_paint = true;
    c->nav_commit_ns = page->owner ? aster_now_ns(page->owner) : 0;
#if ASTER_INSPECTOR_ENABLE
    if (c->active_ins && page->view) {
        if (c->target && c->host) *c->target = aster_sdl_target(c->host);
        aster_inspector_rebind(c->active_ins, page->view, page->script, c->target);
    }
#endif
}

static void desktop_wait_sleep(void *opaque, uint64_t delay_ns)
{
    (void)opaque;
    wait_window(delay_ns, true);
}
static void desktop_wait_tick(void *opaque, bool navigating)
{
    DesktopWaitTickCtx *c = opaque;
    if (!c || !c->host || !c->page || !*c->page) return;
    bool activity = false;
#if ASTER_INSPECTOR_ENABLE
    HostDevToolsWindow *dw = c->devtools_win ? *c->devtools_win : NULL;
    AsterSDL *sdl_list[2] = { c->host, dw ? host_devtools_sdl(dw) : NULL };
    size_t sdl_cnt = dw ? 2u : 1u;
    (void)aster_sdl_poll_multi(sdl_list, sdl_cnt, &activity, NULL, NULL);
    if (c->inspector) {
        (void)aster_inspector_posix_poll(c->inspector, 0, &c->host->quit);
    }
    if (dw && c->active_ins) {
        uint64_t dummy_delay = UINT64_MAX;
        (void)host_devtools_tick(dw, c->active_ins, &dummy_delay);
        if (aster_inspector_quit_requested(c->active_ins)) c->host->quit = true;
    }
#else
    (void)aster_sdl_poll(c->host, &activity);
#endif
    if (c->host->quit) return;
    Aster *owner = (*c->page)->owner;
    uint64_t now = aster_now_ns(owner);
    if (c->last_present_ns && now > c->last_present_ns && (now - c->last_present_ns) < UINT64_C(16000000)) return;
    c->last_present_ns = now;
    host_load_bar_update(c->bar, owner, navigating);
    AsterView *view = (*c->page)->view;
    AsterDrawTarget cur_target = aster_sdl_target(c->host);
    if (c->target) *c->target = cur_target;
    const AsterPixelRect *areas = NULL;
    size_t count = 0u;
    bool suppress = desktop_suppress_paint(c, view, navigating && !(*c->page)->entry_done);
    if (view && !suppress) {
        if (c->host->metal_layer) {
            (void)aster_view_set_gpu_surface(view, c->host->metal_layer, c->host->width, c->host->height);
        }
        (void)aster_view_set_display(view, c->host->logical_width, c->host->logical_height, c->host->device_pixel_ratio);
        AsterPixelRect reg = {0};
        if (aster_view_render_changes(view, cur_target, c->host->exposed, &reg) == ASTER_OK) {
            c->host->exposed = false;
            count = aster_view_present_regions(view, &areas);
        }
    }
#if ASTER_INSPECTOR_ENABLE
    if (count || c->bar->visible || c->bar->had_bar_pixels) {
        (void)host_devtools_present_app(c->host, c->active_ins, areas, count,
                                        c->app_had_overlay, c->overlay_scratch, c->overlay_scratch_cap,
                                        c->bar->visible ? c->bar->progress : 0.0,
                                        c->bar->visible ? c->bar->opacity : 0.0,
                                        &c->bar->had_bar_pixels);
    }
#else
    if (count) (void)aster_sdl_present_regions(c->host, areas, count);
#endif
    if (view && !suppress) aster_view_presented(view);
}
#endif
#if ASTER_INSPECTOR_ENABLE
typedef struct {
    HostDisplay *host;
    AsterInspectorPosix *inspector;
    AsterInspector *active_ins;
    AsterDrawTarget *target;
} MeditationWaitTickCtx;
static void meditation_on_page_rebound(void *opaque, HostPage *page)
{
    MeditationWaitTickCtx *c = opaque;
    if (!c || !page || !c->active_ins || !page->view) return;
    aster_inspector_rebind(c->active_ins, page->view, page->script, c->target);
}
static void meditation_wait_tick(void *opaque, bool navigating)
{
    (void)navigating;
    MeditationWaitTickCtx *c = opaque;
    if (!c || !c->host || !c->inspector) return;
    (void)aster_inspector_posix_poll(c->inspector, 0, &c->host->quit);
    if (c->active_ins && aster_inspector_quit_requested(c->active_ins))
        c->host->quit = true;
}
static void meditation_wait_sleep(void *opaque, uint64_t delay_ns)
{
    MeditationWaitTickCtx *c = opaque;
    if (!c || !c->host || !c->inspector) { host_sleep_ns(delay_ns); return; }
    int ms = delay_ns ? (int)(delay_ns / 1000000u + (delay_ns % 1000000u != 0u)) : 0;
    (void)aster_inspector_posix_poll(c->inspector, ms, &c->host->quit);
    if (c->active_ins && aster_inspector_quit_requested(c->active_ins))
        c->host->quit = true;
}
#endif
static void input(Aster *a,const AsterInput *event,void *context)
{ (void)a; HostDisplay *host=context; if (event->type==ASTER_KEY_DOWN && !strcmp(event->key,"Escape")) host->quit=true; }
typedef struct {
    Aster *owner;
    HostDisplay *sdl;
    AsterDrawTarget *target;
    FILE *input;
    FILE *trace;
    AsterPixelRect trace_region;
    const char *expected_fragment;
    const char *checkpoint_dir,*box_selector;
    HostPage *page;
    char **click_targets;
    size_t click_count;
    int click_point[2];
    uint64_t click_pointer;
    bool click_down;
    size_t input_count;
    uint8_t *packet;
    AsterInput next;
    uint64_t start_ns,replay_start_ns,first_ns;
    bool headless,timed,started,ended;
} DialogHost;
static AsterStatus read_record(DialogHost *host,AsterInput *event)
{
    uint8_t *data=host->packet;
    size_t got=fread(data,1,156,host->input);
    if (!got && feof(host->input)) return ASTER_EOF;
    if (got!=156) return ferror(host->input)?ASTER_IO:ASTER_CORRUPT;
    uint32_t bytes=(uint32_t)data[4]|((uint32_t)data[5]<<8)|((uint32_t)data[6]<<16)|((uint32_t)data[7]<<24);
    if (bytes<156 || bytes>156+65536) return ASTER_CORRUPT;
    if (fread(data+156,1,bytes-156,host->input)!=bytes-156) return ferror(host->input)?ASTER_IO:ASTER_CORRUPT;
    size_t used;
    return aster_input_decode(data,bytes,event,&used);
}
static AsterStatus post_record(DialogHost *host,const AsterInput *event)
{
    if(event->type==ASTER_VIEWPORT_HIDDEN || event->type==ASTER_VIEWPORT_SHOWN)
        host->sdl->hidden=event->type==ASTER_VIEWPORT_HIDDEN;
    if(event->type==ASTER_VIEWPORT_RESIZE){
        AsterDrawTarget *target=host->target;
#ifndef ASTER_MEDITATION_ONLY
        if(!host->headless){
            AsterStatus status=aster_sdl_resize_window(host->sdl,event->width,event->height);
            if(status==ASTER_OK)*target=aster_sdl_target(host->sdl);
            /* SDL posts the actual window size through the normal input path. */
            return status;
        }
#endif
        AsterStatus st=aster_meditation_resize(target,event->width,event->height);
        if(st!=ASTER_OK)return st;

    }
    return aster_input_post(host->page->owner,event);
}
static AsterStatus replay_one(DialogHost *host)
{
    AsterInput event;
    AsterStatus status=read_record(host,&event);
    if(status!=ASTER_OK)return status;
    event.timestamp_ns=0;
    return post_record(host,&event);
}
static AsterStatus advance_record(DialogHost *host)
{
    uint64_t previous=host->next.timestamp_ns;
    AsterStatus status=read_record(host,&host->next);
    if(status==ASTER_EOF){host->ended=true;return ASTER_OK;}
    if(status!=ASTER_OK)return status;
    if(host->started && host->next.timestamp_ns<previous)return ASTER_CORRUPT;
    if(!host->started)host->first_ns=host->next.timestamp_ns;
    return ASTER_OK;
}
static AsterStatus start_replay(DialogHost *host)
{
    if(!host->timed || host->started)return ASTER_OK;
    host->replay_start_ns=aster_now_ns(host->owner);
    AsterStatus status=advance_record(host);
    host->started=true;
    return status;
}
static uint64_t replay_delay(DialogHost *host,uint64_t now)
{
    if(!host->started || host->ended)return UINT64_MAX;
    uint64_t due=host->next.timestamp_ns-host->first_ns,elapsed=now-host->replay_start_ns;
    return due>elapsed?due-elapsed:0;
}
static void trace_viewport(const DialogHost *host)
{
    if(!host->expected_fragment || !host->page->view)return;
    AsterScrollMetrics metrics;
    if(aster_view_scroll_metrics(host->page->view,NULL,&metrics)!=ASTER_OK)return;
    AsterStringView fragment=aster_document_fragment(host->page->document);
    bool match=fragment.length==strlen(host->expected_fragment) && !memcmp(fragment.data,host->expected_fragment,fragment.length);
    fprintf(stderr,"viewport inputs=%zu x=%.9g y=%.9g fragment=%s\n",host->input_count,
        metrics.x,metrics.y,match?"match":fragment.length?"other":"empty");
}
static AsterStatus write_pixels(FILE *,AsterDrawTarget);
static AsterStatus checkpoint(DialogHost *host)
{
    if(!host->checkpoint_dir)return ASTER_OK;
    char path[4096];
    int n=snprintf(path,sizeof(path),"%s/%zu.argb",host->checkpoint_dir,host->input_count);
    if(n<0 || (size_t)n>=sizeof(path))return ASTER_LIMIT;
    FILE *file=fopen(path,"wb");if(!file)return ASTER_IO;
    AsterStatus st=write_pixels(file,*host->target);
    if(fclose(file))st=ASTER_IO;
    fprintf(stderr,"checkpoint-begin inputs=%zu\n",host->input_count);
    if(st==ASTER_OK && host->box_selector)st=host_page_trace_boxes(host->page,host->box_selector,*host->target);
    trace_viewport(host);
    fprintf(stderr,"checkpoint-end inputs=%zu\n",host->input_count);
    return st;
}
static AsterStatus post_timed_record(DialogHost *host)
{
    uint64_t now=aster_now_ns(host->owner);
    if(replay_delay(host,now))return ASTER_OK;
    trace_viewport(host);
    AsterInput event=host->next;
    if(event.type==ASTER_POINTER_DOWN || event.type==ASTER_KEY_DOWN){
        AsterStatus st=checkpoint(host);if(st!=ASTER_OK)return st;
    }
    if(host->click_down){
        if(event.type!=ASTER_POINTER_UP || event.pointer_type!=ASTER_POINTER_MOUSE ||
           event.button!=0 || event.pointer_id!=host->click_pointer)return ASTER_INVALID;
        event.x=(float)host->click_point[0];event.y=(float)host->click_point[1];
        host->click_down=false;
    }else if(host->click_count && event.type==ASTER_POINTER_DOWN){
        if(event.pointer_type!=ASTER_POINTER_MOUSE || event.button!=0)return ASTER_INVALID;
        const char *selector=*host->click_targets;
        AsterStatus st=host_page_click_point(host->page,selector,*host->target,host->click_point);
        if(st!=ASTER_OK){fprintf(stderr,"replay target %s: %s\n",selector,aster_status_string(st));return st;}
        event.x=(float)host->click_point[0];event.y=(float)host->click_point[1];
        fprintf(stderr,"replay-click input=%zu point=%d,%d target=%s\n",host->input_count+1,
                host->click_point[0],host->click_point[1],selector);
        host->click_down=true;host->click_pointer=event.pointer_id;++host->click_targets;--host->click_count;
    }
    event.timestamp_ns=now;
    if(host->trace && fprintf(host->trace,"I %llu %u\n",(unsigned long long)(now-host->start_ns),(unsigned)event.type)<0)return ASTER_IO;
    AsterStatus status=post_record(host,&event);
    if(status==ASTER_OK)++host->input_count;
    return status==ASTER_OK?advance_record(host):status;
}
static AsterStatus write_pixels(FILE *out,AsterDrawTarget target)
{
    for(uint32_t y=0;y<target.height;++y)
        if(fwrite(target.pixels+(size_t)y*target.stride_pixels,4,target.width,out)!=target.width)return ASTER_IO;
    return ASTER_OK;
}
static AsterStatus trace_frame(DialogHost *host,AsterDrawTarget target)
{
    uint64_t elapsed=aster_now_ns(host->owner)-host->start_ns;
    AsterPixelRect r=host->trace_region;
    if(r.width){
        if(r.x>target.width || r.width>target.width-r.x ||
           r.y>target.height || r.height>target.height-r.y)return ASTER_INVALID;
        target.pixels+=(size_t)r.y*target.stride_pixels+r.x;
        target.width=r.width;target.height=r.height;
    }
    if(fprintf(host->trace,"F %llu %u %u\n",(unsigned long long)elapsed,target.width,target.height)<0)return ASTER_IO;
    return write_pixels(host->trace,target);
}
static AsterStatus wait_dialog(void *context,AsterView *view)
{
    DialogHost *h=context;bool pending=true;
    if(h->page->discarding || h->page->view!=view)return ASTER_OK;
    while (!h->sdl->quit) {
#ifndef ASTER_MEDITATION_ONLY
        if (!h->headless) {
            *h->target=aster_sdl_target(h->sdl);
            AsterStatus display=aster_view_set_display(view,h->sdl->logical_width,h->sdl->logical_height,h->sdl->device_pixel_ratio);
            if(display!=ASTER_OK && display!=ASTER_BUSY)return display;
        }
#endif
        AsterStatus s=aster_view_modal_frame(view,*h->target,&pending);
        if (s!=ASTER_OK || !pending) return s;
#ifndef ASTER_MEDITATION_ONLY
        if (!h->headless) {
            AsterImeState ime={0};
            if (aster_view_ime_state(view,&ime)==ASTER_OK) aster_sdl_ime_update(h->sdl,&ime);
            s=aster_sdl_present(h->sdl);if (s!=ASTER_OK) return s;
        }
#endif
        if(h->trace){s=trace_frame(h,*h->target);if(s!=ASTER_OK)return s;}
        if(h->timed){
            s=start_replay(h);if(s!=ASTER_OK)return s;
            if(h->ended)return ASTER_OK;
            uint64_t delay=replay_delay(h,aster_now_ns(h->owner));
            if(delay)wait_briefly(h->headless,delay);
            else s=post_timed_record(h);
        } else if (h->input) {
            s=replay_one(h);if (s==ASTER_EOF) return ASTER_OK;
        } else {
#ifndef ASTER_MEDITATION_ONLY
            bool activity=false;
            while (s==ASTER_OK && !activity && !h->sdl->quit) {
                s=aster_sdl_poll(h->sdl,&activity);if (!activity) SDL_Delay(10);
            }
#endif
        }
        if (s!=ASTER_OK) return s;
    }
    return ASTER_OK;
}
int main(int argc,char **argv)
{
#ifdef ASTER_DESKTOP_STORAGE
    const char *profile_path=NULL;bool private_storage=false;
    AsterStorageProvider storage={0};
#ifdef ASTER_INDEXED_DB
    AsterPosixIdbProfile idb={.web=&storage};
#endif
#endif
#if defined(ASTER_NETWORK_HOST)
    const char *connect_proxy=NULL,*ca_path=NULL,*network_cache=NULL;
    int dns_profile=0; /* 0=compile-time default, 1=system, 2=global, 3=apac */
#endif
    bool network=true,remote_local=true,trace_navigation=false,trace_images=false,timed=false;
    bool has_fps_arg=false,has_fixed_js_fps_arg=false,deny_script_fps=false;
    bool has_sb_mode_arg=false,has_sb_width_arg=false;
    AsterScrollbarMode sb_mode_arg=ASTER_SCROLLBAR_OVERLAY;
    uint8_t sb_width_arg=0;
    AsterFpsTier fps_arg=ASTER_FPS_60,fixed_js_fps_arg=ASTER_FPS_60;
    char **click_targets=NULL;size_t click_count=0;
    const char *frame_trace=NULL,*expected_fragment=NULL,*trace_boxes=NULL,*language=NULL,*checkpoint_dir=NULL;
    size_t reserved_bytes=0,memory_limit=ASTER_DEFAULT_MEMORY_LIMIT;
    uint32_t width=0,height=0;
    AsterPixelRect trace_region={0};
#if defined(ASTER_EMB_DEMO)
    bool mock_emb=false;
#endif
    const char *app=NULL,*entry=NULL,*dump=NULL,*record=NULL,*replay_path=NULL,*user_agent=NULL; unsigned frames=0; uint64_t run_ns=0; bool headless=false,meditation=false,escape_quit=false,spatial_nav=false,desktop_ua=false;
    size_t turn_budget_ms=0,turn_max_microtasks=0;
    bool turn_budget_set=false,no_turn_budget=false,latency_report=false;
    int system_fonts_opt=-1; /* -1=auto (desktop interactive), 0=off, 1=on */
    AsterFormFactor form_factor=ASTER_FORM_DESKTOP;
    AsterBackend backend=aster_backend_compiled(ASTER_ROMAN)?ASTER_ROMAN:
        aster_backend_compiled(ASTER_CAIRO)?ASTER_CAIRO:aster_backend_compiled(ASTER_THORVG)?ASTER_THORVG:ASTER_GPU;
#if ENABLE_CMD_CONSOLE
    bool console_requested=false;
#else
    const bool console_requested=false;
#endif
#if ASTER_INSPECTOR_ENABLE
    const char *inspector_endpoint=NULL;
    bool inspector_pause=false;
    bool devtools_requested=false;
    bool no_devtools=false;
#endif
    for (int i=1;i<argc;++i) {
        if (!strcmp(argv[i],"--app") && i+1<argc) app=argv[++i];
#ifdef ASTER_DESKTOP_STORAGE
        else if (!strcmp(argv[i],"--storage-profile") && i+1<argc)profile_path=argv[++i];
        else if (!strcmp(argv[i],"--private-storage"))private_storage=true;
#endif
        else if (!strcmp(argv[i],"--language") && i+1<argc)language=argv[++i];
        else if (!strcmp(argv[i],"--user-agent") && i+1<argc)user_agent=argv[++i];
        else if (!strcmp(argv[i],"--desktop-ua"))desktop_ua=true;
        else if (!strcmp(argv[i],"--entry") && i+1<argc) entry=argv[++i];
        else if (!strcmp(argv[i],"--trace-navigation")) trace_navigation=true;
        else if (!strcmp(argv[i],"--trace-images")) trace_images=true;
        else if (!strcmp(argv[i],"--trace-boxes") && i+1<argc) trace_boxes=argv[++i];
        else if (!strcmp(argv[i],"--replay-click-targets")){
            if(click_targets)return 2;
            click_targets=argv+i+1;
            while(i+1<argc && strncmp(argv[i+1],"--",2)){++i;++click_count;}
            if(!click_count)return 2;
        }
        else if (!strcmp(argv[i],"--replay-checkpoints") && i+1<argc) checkpoint_dir=argv[++i];
        else if (!strcmp(argv[i],"--trace-fragment") && i+1<argc) expected_fragment=argv[++i];
        else if (!strcmp(argv[i],"--viewport") && i+1<argc) {
            if (!viewport_size(argv[++i],&width,&height)) return 2;
        }
#if defined(ASTER_NETWORK_HOST)
        else if (!strcmp(argv[i],"--cache-dir") && i+1<argc)network_cache=argv[++i];
        else if (!strcmp(argv[i],"--connect-proxy") && i+1<argc)connect_proxy=argv[++i];
        else if (!strcmp(argv[i],"--ca") && i+1<argc)ca_path=argv[++i];
        else if (!strcmp(argv[i],"--dns-profile") && i+1<argc) {
            const char *dp=argv[++i];
            if (!strcmp(dp,"system")) dns_profile=1;
            else if (!strcmp(dp,"global")) dns_profile=2;
            else if (!strcmp(dp,"apac")) dns_profile=3;
            else return 2;
        }
#endif
#if defined(ASTER_EMB_DEMO)
        else if (!strcmp(argv[i],"--mock-emb"))mock_emb=true;
#endif
        else if (!strcmp(argv[i],"--deny-network"))network=false;
        else if (!strcmp(argv[i],"--deny-remote-local"))remote_local=false;
        else if (!strcmp(argv[i],"--fps") && i+1<argc){
            if(aster_fps_parse_tier(argv[++i],&fps_arg)!=ASTER_OK)return 2;
            has_fps_arg=true;
        }
        else if (!strcmp(argv[i],"--fixed-js-fps") && i+1<argc){
            if(aster_fps_parse_tier(argv[++i],&fixed_js_fps_arg)!=ASTER_OK)return 2;
            has_fixed_js_fps_arg=true;
        }
        else if (!strcmp(argv[i],"--deny-script-fps"))deny_script_fps=true;
        else if (!strcmp(argv[i],"--scrollbar-mode") && i+1<argc){
            const char *m=argv[++i];
            if (!strcmp(m,"overlay")) sb_mode_arg=ASTER_SCROLLBAR_OVERLAY;
            else if (!strcmp(m,"classic")) sb_mode_arg=ASTER_SCROLLBAR_CLASSIC;
            else return 2;
            has_sb_mode_arg=true;
        }
        else if (!strcmp(argv[i],"--classic-scrollbar-width") && i+1<argc){
            const char *w=argv[++i];
            if (!*w) return 2;
            unsigned parsed=0;
            for (const char *p=w;*p;++p) {
                if (*p<'0' || *p>'9') return 2;
                parsed=parsed*10u+(unsigned)(*p-'0');
                if (parsed>64u) return 2;
            }
            if (!parsed) return 2;
            sb_width_arg=(uint8_t)parsed;
            has_sb_width_arg=true;
        }
        else if ((!strcmp(argv[i],"--replay") || !strcmp(argv[i],"--timed-replay")) && i+1<argc && !replay_path) {
            timed=!strcmp(argv[i],"--timed-replay");replay_path=argv[++i];
        }
        else if (!strcmp(argv[i],"--frame-trace") && i+1<argc)frame_trace=argv[++i];
        else if (!strcmp(argv[i],"--frame-trace-region") && i+1<argc){
            if(!trace_region_parse(argv[++i],&trace_region))return 2;
        }
        else if (!strcmp(argv[i],"--record") && i+1<argc) record=argv[++i];
        else if (!strcmp(argv[i],"--dump") && i+1<argc) dump=argv[++i];
#if ENABLE_CMD_CONSOLE
        else if (!strcmp(argv[i],"--console")) {console_requested=true;meditation=true;}
#endif
#if ASTER_INSPECTOR_ENABLE
        else if (!strcmp(argv[i],"--inspector") && i+1<argc) {inspector_endpoint=argv[++i];}
        else if (!strcmp(argv[i],"--inspector-pause")) {inspector_pause=true;}
        else if (!strcmp(argv[i],"--devtools")) {devtools_requested=true;}
        else if (!strcmp(argv[i],"--no-devtools")) {no_devtools=true;}
#endif
        else if (!strcmp(argv[i],"--meditation")) meditation=true;
        else if (!strcmp(argv[i],"--headless")) headless=true;
        else if (!strcmp(argv[i],"--escape-quit")) escape_quit=true;
        else if (!strcmp(argv[i],"--spatial-nav")) spatial_nav=true;
        else if (!strcmp(argv[i],"--system-fonts")) system_fonts_opt=1;
        else if (!strcmp(argv[i],"--no-system-fonts")) system_fonts_opt=0;
        else if (!strcmp(argv[i],"--frames") && i+1<argc) frames=(unsigned)strtoul(argv[++i],NULL,10);
        else if (!strcmp(argv[i],"--turn-budget-ms") && i+1<argc) {
            const char *value=argv[++i];char *end;
            unsigned long ms=strtoul(value,&end,10);
            if (*value<'0'||*value>'9'||*end||ms>600000) return 2;
            turn_budget_ms=(size_t)ms; turn_budget_set=true;
        }
        else if (!strcmp(argv[i],"--turn-max-microtasks") && i+1<argc) {
            const char *value=argv[++i];char *end;
            unsigned long n=strtoul(value,&end,10);
            if (*value<'0'||*value>'9'||*end) return 2;
            turn_max_microtasks=(size_t)n;
        }
        else if (!strcmp(argv[i],"--no-turn-budget")) no_turn_budget=true;
        else if (!strcmp(argv[i],"--latency-report")) latency_report=true;
        else if (!strcmp(argv[i],"--run-ms") && i+1<argc) {
            const char *value=argv[++i];char *end;
            unsigned long ms=strtoul(value,&end,10);
            if (*value<'0'||*value>'9'||*end||!ms||ms>UINT32_MAX) return 2;
            run_ns=(uint64_t)ms*1000000;
        }
        else if (!strcmp(argv[i],"--budget-mib") && i+1<argc) {
            const char *value=argv[++i];
            if (!strcmp(value,"unlimited")) memory_limit=SIZE_MAX;
            else if (!strcmp(value,"8")||!strcmp(value,"16")) memory_limit=(size_t)strtoul(value,NULL,10)*1024*1024;
            else return 2;
        }
        else if (!strcmp(argv[i],"--reserved") && i+1<argc) {
            const char *value=argv[++i];
            char *end;
            unsigned long bytes=strtoul(value,&end,10);
            if (*value<'0' || *value>'9' || *end || bytes>16UL*1024*1024) return 2;
            reserved_bytes=(size_t)bytes;
        }
        else if (!strcmp(argv[i],"--form-factor") && i+1<argc) {
            const char *ff=argv[++i];
            if (!strcmp(ff,"desktop")) form_factor=ASTER_FORM_DESKTOP;
            else if (!strcmp(ff,"mobile")) form_factor=ASTER_FORM_MOBILE;
            else if (!strcmp(ff,"embedded")) form_factor=ASTER_FORM_EMBEDDED;
            else return 2;
        }
        else if (!strcmp(argv[i],"--backend") && i+1<argc) {
            const char *name=argv[++i];
            if (!strcmp(name,"roman")) backend=ASTER_ROMAN; else if (!strcmp(name,"cairo")) backend=ASTER_CAIRO; else if (!strcmp(name,"thorvg")) backend=ASTER_THORVG; else if (!strcmp(name,"gpu")) backend=ASTER_GPU; else return 2;
        } else return 2;
    }
    if(trace_region.width && !frame_trace)return 2;
#ifdef ASTER_MEDITATION_ONLY
    meditation=true;
#endif
    headless=headless || meditation;
#if ASTER_INSPECTOR_ENABLE
    bool inspector_requested=inspector_endpoint!=NULL;
    if(inspector_pause && !inspector_requested)return 2;
#else
    const bool inspector_requested=false;
#endif
    if ((!app && !console_requested) || ((checkpoint_dir || click_targets) && !timed) || (headless && !frames && !run_ns && !console_requested && !inspector_requested) || (frames && run_ns)) { fputs("usage: aster "
#if ENABLE_CMD_CONSOLE
        "[--console] [--app directory|app.astp] "
#else
        "--app directory|app.astp "
#endif
#if ASTER_INSPECTOR_ENABLE
        "[--devtools] [--no-devtools] [--inspector tcp://host:port|unix://path|stdio] [--inspector-pause] "
#endif
        "[--meditation] [--entry path|URL] --backend cairo|thorvg|roman|gpu [--viewport WxH] [--frames N | --run-ms N] [--replay-checkpoints directory] [--replay-click-targets selector ...] "
#ifdef ASTER_DESKTOP_STORAGE
        "[--storage-profile file | --private-storage] "
#endif
#if defined(ASTER_NETWORK_HOST)
        "[--cache-dir directory] [--connect-proxy http://host:port] [--dns-profile system|global|apac] "
#endif
        "[--budget-mib 8|16|unlimited] [--reserved bytes] [--headless] [--mock-emb] [--escape-quit] [--trace-navigation] [--trace-boxes selector] [--trace-fragment decoded-name] [--ca roots.pem] [--language BCP47-tag] [--user-agent string | --desktop-ua] [--deny-remote-local] [--dump output.argb] [--record events.ainp] [--replay events.ainp | --timed-replay events.ainp] [--frame-trace output.trace [--frame-trace-region X,Y,W,H]]\n",stderr); return 2; }
    bool url_entry=entry && strstr(entry,"://");
    AsterConfig config; aster_config_init(&config); config.platform=aster_posix_platform();config.memory_limit=memory_limit;
    config.platform.identity.form_factor=form_factor;
    if (user_agent && *user_agent) {
        config.user_agent_override=user_agent;
    } else if (desktop_ua) {
        config.user_agent_override="Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36 Aster/0.1.0";
    }
    if(aster_posix_apply_environment(&config)!=ASTER_OK){
        fputs("Invalid Aster environment configuration (ASTER_DISABLE_PAGE_TEXT_SELECTION / ASTER_FPS / ASTER_FIXED_JS_FRAMES / ASTER_ALLOW_SCRIPT_FPS / ASTER_SCROLLBAR_MODE / ASTER_CLASSIC_SCROLLBAR_WIDTH)\n",stderr);return 2;
    }
    if(has_fps_arg){config.fps_tier=fps_arg;config.frame_interval_ns=0;}
    if(has_fixed_js_fps_arg){config.fixed_js_frames=true;config.fixed_js_fps=fixed_js_fps_arg;}
    if(deny_script_fps)config.allow_script_fps_control=false;
    if(has_sb_mode_arg)config.scrollbar_mode=sb_mode_arg;
    if(has_sb_width_arg)config.classic_scrollbar_width=sb_width_arg;
#if defined(ASTER_NETWORK_HOST)
    if(network_cache)config.network_cache_directory=network_cache;
#ifdef ASTER_DESKTOP_STORAGE
    if(private_storage)config.network_cache_directory=NULL;
#endif
#endif
    config.preferred_language=language;
    if(memory_limit==SIZE_MAX)config.resource_limit_bytes=16u*1024*1024;
    config.reserved_bytes=reserved_bytes;
    config.policy.network=network;config.policy.remote_to_local=remote_local && !url_entry;
    Aster *a=NULL; HostDisplay host={0}; size_t errors=0;
    AsterViewConfig vc;aster_view_config_init(&vc);
    const char *cache_tier=getenv("ASTER_COMPOSITOR_CACHE_TIER");
    if(cache_tier && aster_view_config_cache_tier(&vc,cache_tier)!=ASTER_OK){
        fputs("Invalid ASTER_COMPOSITOR_CACHE_TIER\n",stderr);return 2;
    }
    if(width){vc.width=width;vc.height=height;}
    AsterStatus status=ASTER_OK;
#ifndef ASTER_MEDITATION_ONLY
    if (!headless) {
        bool use_direct_metal = (backend == ASTER_GPU && !dump && !frame_trace &&
                                 aster_gpu_backend_compiled(ASTER_GPU_METAL));
#if ASTER_INSPECTOR_ENABLE
        if (inspector_endpoint) use_direct_metal = false;
#endif
        status = use_direct_metal
            ? aster_sdl_open_metal(&host,vc.width,vc.height)
            : aster_sdl_open(&host,vc.width,vc.height);
        if(status==ASTER_OK){
            config.platform.context=&host;config.platform.wake=wake_window;
            config.platform.clipboard_write_text=write_clipboard;
            config.platform.clipboard_read_text=read_clipboard;
            config.platform.device_pixel_ratio=host.device_pixel_ratio;
            config.platform.screen=&host.screen;
            vc.width=host.logical_width;vc.height=host.logical_height;
            vc.ime_changed=host_ime_changed;vc.ime_context=&host;
        }
    }
#endif
    if(status==ASTER_OK)status=aster_create(&config,&a);
    host.owner=a;
    size_t instance_bytes=aster_memory_stats(a).live_bytes;
#if ENABLE_CMD_CONSOLE
    char *blank_app=NULL;
    if(status==ASTER_OK && !app){
        blank_app=host_console_default_app();
        if(blank_app)app=blank_app;else status=ASTER_IO;
    }
#endif
    bool use_turn_budget=!no_turn_budget && (turn_budget_set || turn_max_microtasks>0 || (!headless && !frames) || timed);
    uint64_t effective_turn_budget_ns=turn_budget_set ? (uint64_t)turn_budget_ms*UINT64_C(1000000) : HOST_TURN_BUDGET_NS;
    HostPageSetup setup={.budget_owner=a,.display=&host,.config=config,.app=app,.network=network,
        .turn_budget_ns=effective_turn_budget_ns,.turn_max_microtasks=turn_max_microtasks,.use_turn_budget=use_turn_budget};
#if defined(ASTER_NETWORK_HOST)
    if (!connect_proxy && !headless && !frames && !run_ns && !replay_path) {
        const char *np = getenv("NO_PROXY");
        if (!np || !np[0]) np = getenv("no_proxy");
        if (!np || strcmp(np, "*") != 0) {
            static const char *const pvars[] = { "HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy" };
            for (size_t pi = 0; pi < sizeof(pvars) / sizeof(pvars[0]); ++pi) {
                const char *pv = getenv(pvars[pi]);
                if (pv && strncmp(pv, "http://", 7) == 0 && pv[7] != '\0') {
                    connect_proxy = pv;
                    setup.proxy_bypass_loopback = true;
                    fprintf(stderr, "proxy=%s (from %s, loopback direct)\n", connect_proxy, pvars[pi]);
                    break;
                }
            }
        }
    }
    setup.ca=ca_path;setup.connect_proxy=connect_proxy;setup.dns_profile=dns_profile;
#endif
#if defined(ASTER_EMB_DEMO)
    setup.mock_emb=mock_emb;
#endif
    if (status==ASTER_OK) status=host_page_install(&setup,a);
    HostLogCtx log_ctx={.errors=&errors};
    AsterScriptConfig js={.context=&log_ctx,.log=log_message};
    if(memory_limit==SIZE_MAX){
        /* Finite desktop turns can include a complete framework hydration checkpoint. */
#if !(defined(ASTER_DESKTOP_ENABLE) && ASTER_DESKTOP_ENABLE && !(defined(MCU_OPTIMIZE) && MCU_OPTIMIZE))
        js.stack_limit=1024*1024;
#endif
        js.execution_limit_ns=UINT64_C(10000000000);
    }
#ifdef ASTER_DESKTOP_STORAGE
    if(private_storage && profile_path)status=ASTER_INVALID;
    if(status==ASTER_OK && !private_storage && (profile_path || (!headless && !frames && !run_ns && !record && !replay_path))){
        status=profile_path?aster_posix_storage_open(profile_path,&storage):aster_posix_storage_default(&storage);
        if(status==ASTER_OK)js.local_storage=&storage;
    }
#ifdef ASTER_INDEXED_DB
    js.open_indexed_db=aster_posix_idb_acquire;js.indexed_db_context=&idb;
#endif
#endif
#if defined(ASTER_SANITIZED_HOST)
    js.stack_limit=4*1024*1024; /* Instrumentation increases native stack use. */
#endif
    const AsterViewFont default_fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewFont active_fonts[3];
    size_t active_font_count=0;
    if (status==ASTER_OK) {
        for (size_t fi=0;fi<3;++fi) {
            AsterResource *probe=NULL;
            if (aster_resource_open(a,default_fonts[fi].path,&probe)==ASTER_OK) {
                aster_resource_close(probe);
                active_fonts[active_font_count++]=default_fonts[fi];
            }
        }
    }
    vc.backend=backend;vc.fonts=active_font_count?active_fonts:NULL;vc.font_count=active_font_count;
    if (spatial_nav) vc.navigation_mode=ASTER_NAV_SPATIAL;
    bool use_system_fonts=(system_fonts_opt==1) ||
        (system_fonts_opt<0 && !headless && !dump && !frame_trace && !replay_path);
    if (use_system_fonts) {
        vc.register_host_fonts=host_register_system_fonts;
        vc.host_fonts_context=NULL;
    }
    AsterDrawTarget target={.width=vc.width,.height=vc.height,.stride_pixels=vc.width};
    DialogHost dialogs={.owner=a,.sdl=&host,.target=&target,.headless=headless,.timed=timed,
        .click_targets=click_targets,.click_count=click_count,.checkpoint_dir=checkpoint_dir,.box_selector=trace_boxes};
    if (!headless || replay_path) { vc.wait_dialog=wait_dialog;vc.dialog_context=&dialogs; }
#ifndef ASTER_MEDITATION_ONLY
    if (status==ASTER_OK && !headless) target=aster_sdl_target(&host);
#endif
    HostPage page={.owner=a,.setup=&setup,.js=js,.graphics=vc,.trace=trace_navigation};
    dialogs.page=&page;dialogs.expected_fragment=expected_fragment;
    if (status==ASTER_OK) status=host_page_create(&page);
    if(status==ASTER_OK && headless)status=aster_meditation_resize(&target,vc.width,vc.height);
    if (status==ASTER_OK && record && headless) status=ASTER_INVALID;
    if (status==ASTER_OK && record) { host.record=fopen(record,"wb"); if (!host.record) status=ASTER_IO; }
    if (status==ASTER_OK && escape_quit) status=aster_input_handler(a,input,&host);
    if (status==ASTER_OK && replay_path) {
        dialogs.input=fopen(replay_path,"rb");if (!dialogs.input) status=ASTER_IO;
        else if (!(dialogs.packet=malloc(156+65536))) status=ASTER_NOMEM;
    }
    if(status==ASTER_OK && frame_trace){
        dialogs.trace_region=trace_region;
        dialogs.trace=fopen(frame_trace,"wb");
        if(!dialogs.trace)status=ASTER_IO;
        else dialogs.start_ns=aster_now_ns(a);
    }
#if ASTER_INSPECTOR_ENABLE
    AsterInspectorPosix *inspector=NULL;
    AsterInspector *local_ins=NULL;
    AsterInspector *active_ins=NULL;
    HostInspectorResizeCtx inspector_resize_ctx={.host=&host,.target=&target,.page=&dialogs.page,.headless=headless};
    bool inspector_stdio=false;
#ifndef ASTER_MEDITATION_ONLY
    HostDevToolsWindow *devtools_win=NULL;
    bool app_had_overlay=false;
    bool prev_pick_mode=false;
    SDL_Cursor *pick_cursor=NULL;
    uint32_t *overlay_scratch=NULL;
    size_t overlay_scratch_cap=0;
    bool open_devtools_at_start=!headless && !no_devtools && (devtools_requested || inspector_endpoint!=NULL);
#else
    (void)no_devtools;
#endif
#endif
#ifndef ASTER_MEDITATION_ONLY
    HostLoadBar load_bar={0};
    DesktopWaitTickCtx wait_tick_ctx={0};
#endif
#if ASTER_INSPECTOR_ENABLE
    if(status==ASTER_OK && (inspector_endpoint || devtools_requested)){
        const char *vdrv=meditation?"meditation":"headless";
#ifndef ASTER_MEDITATION_ONLY
        if(!headless)vdrv=SDL_GetCurrentVideoDriver()?SDL_GetCurrentVideoDriver():"sdl";
#endif
        AsterInspectorConfig icfg={
            .view=dialogs.page->view,
            .script=dialogs.page->script,
            .target=&target,
            .video_driver=vdrv,
            .transport={
                .context=&inspector_resize_ctx,
                .resize_target=inspector_resize_target,
                .list_files=aster_inspector_posix_list_files,
                .write_file=aster_inspector_posix_write_file,
                .delete_file=aster_inspector_posix_delete_file
            },
            .start_paused=inspector_pause
        };
        if(inspector_endpoint){
            status=aster_inspector_posix_open(inspector_endpoint,&icfg,&inspector);
            if(status==ASTER_OK){
                active_ins=aster_inspector_posix_core(inspector);
                log_ctx.inspector=active_ins;
                inspector_stdio=aster_inspector_posix_is_stdio(inspector);
                const char *iaddr=aster_inspector_posix_address(inspector);
                fprintf(stderr,"inspector=%s\n",iaddr);
                if(!strncmp(iaddr,"tcp://",6))fprintf(stderr,"devtools=http://%s/\n",iaddr+6);
                fflush(stderr);
            }
        } else if(!headless) {
            status=aster_inspector_create(&icfg,&local_ins);
            if(status==ASTER_OK){
                active_ins=local_ins;
                log_ctx.inspector=active_ins;
            }
        }
    }
#endif
#if ASTER_INSPECTOR_ENABLE && !defined(ASTER_MEDITATION_ONLY)
    if (status==ASTER_OK && open_devtools_at_start && active_ins) {
        AsterStatus dts=host_devtools_open(&devtools_win,&host,dialogs.page->view,active_ins,backend,app);
        if (dts!=ASTER_OK) fprintf(stderr,"warning: local DevTools window unavailable (%s)\n",aster_status_string(dts));
    }
#endif
#ifndef ASTER_MEDITATION_ONLY
    if (!headless && !frames && !replay_path) {
        wait_tick_ctx.host=&host;
        wait_tick_ctx.page=&dialogs.page;
        wait_tick_ctx.target=&target;
        wait_tick_ctx.bar=&load_bar;
        if (url_entry) {
            wait_tick_ctx.pending_first_paint=true;
            wait_tick_ctx.nav_commit_ns=aster_now_ns(a);
        }
#if ASTER_INSPECTOR_ENABLE
        wait_tick_ctx.inspector=inspector;
        wait_tick_ctx.active_ins=active_ins;
        wait_tick_ctx.devtools_win=&devtools_win;
        wait_tick_ctx.app_had_overlay=&app_had_overlay;
        wait_tick_ctx.overlay_scratch=&overlay_scratch;
        wait_tick_ctx.overlay_scratch_cap=&overlay_scratch_cap;
#endif
        setup.wait_tick=desktop_wait_tick;
        setup.wait_sleep=desktop_wait_sleep;
        setup.on_page_rebound=desktop_on_page_rebound;
        setup.wait_tick_ctx=&wait_tick_ctx;
    }
#endif
#if ASTER_INSPECTOR_ENABLE
    MeditationWaitTickCtx meditation_wait_ctx={0};
    if (headless && inspector) {
        meditation_wait_ctx.host=&host;
        meditation_wait_ctx.inspector=inspector;
        meditation_wait_ctx.active_ins=active_ins;
        meditation_wait_ctx.target=&target;
        setup.wait_tick=meditation_wait_tick;
        setup.wait_sleep=meditation_wait_sleep;
        setup.on_page_rebound=meditation_on_page_rebound;
        setup.wait_tick_ctx=&meditation_wait_ctx;
    }
#endif
    if (status==ASTER_OK)status=url_entry?host_page_load(&page,&host,headless,&(AsterResourceLoadOptions){.url=entry}):aster_document_load(page.document,entry,NULL);
#if ASTER_INSPECTOR_ENABLE
    if ((status==ASTER_NOMEM || status==ASTER_LIMIT) && !headless && !frames && !run_ns && !replay_path && active_ins) {
        char init_msg[256];
        snprintf(init_msg,sizeof(init_msg),
            "[%s] Initial load exceeded resource/memory limit (%s). Kept alive for inspection; pass --budget-mib unlimited for large sites.",
            status==ASTER_NOMEM?"OOM":"LIMIT",aster_status_string(status));
        aster_inspector_on_console(active_ins,true,init_msg,strlen(init_msg));
        fprintf(stderr,"%s\n",init_msg);
        status=ASTER_OK;
    }
#endif
    while (status==ASTER_OK && !host.quit && dialogs.input && !timed) {
        AsterStatus read=replay_one(&dialogs);
        if (read==ASTER_EOF) break;
        status=read==ASTER_OK?aster_pump(dialogs.page->owner,64,NULL):read;
        if(status==ASTER_OK && host_page_has_work(dialogs.page))status=host_page_dispatch(&dialogs.page,&host,headless,target,true);
    }
#if ENABLE_CMD_CONSOLE
    HostConsole *console=NULL;
    if(status==ASTER_OK && console_requested){
        console=host_console_open();
        if(!console)status=ASTER_NOMEM;
    }
#endif
    unsigned shown=0;
    uint64_t started=status==ASTER_OK?aster_now_ns(a):0;
    uint64_t last_render_ns=0,first_frame_ns=0,max_turn_ns=0,max_input_lat_ns=0;
    size_t turn_calls=0,turn_yields=0,total_microtasks=0,total_inputs=0;
#if ASTER_INSPECTOR_ENABLE
    uint64_t last_oom_warn_ns=0;
#endif
    while (status==ASTER_OK && !host.quit && (!frames || shown<frames)) {
#ifndef ASTER_MEDITATION_ONLY
        if (!headless) {
            bool activity=false;
#if ASTER_INSPECTOR_ENABLE
            DesktopPreFilterCtx pfc={.app_sdl=&host,.ins=active_ins,.toggle_devtools=false,.reload_app=false};
            AsterSDL *sdl_list[2]={&host, devtools_win ? host_devtools_sdl(devtools_win) : NULL};
            size_t sdl_cnt=devtools_win ? 2u : 1u;
            status=aster_sdl_poll_multi(sdl_list,sdl_cnt,&activity,desktop_pre_event_filter,&pfc);
            if (status==ASTER_OK && pfc.reload_app && dialogs.page && dialogs.page->document) {
                (void)aster_document_history_go(dialogs.page->document,0);
            }
            if (status==ASTER_OK && pfc.toggle_devtools) {
                if (devtools_win) {
                    host_devtools_close(devtools_win,active_ins);
                    devtools_win=NULL;
                } else {
                    if (!active_ins) {
                        const char *vdrv=SDL_GetCurrentVideoDriver()?SDL_GetCurrentVideoDriver():"sdl";
                        AsterInspectorConfig icfg={
                            .view=dialogs.page->view,
                            .script=dialogs.page->script,
                            .target=&target,
                            .video_driver=vdrv,
                            .transport={
                                .context=&inspector_resize_ctx,
                                .resize_target=inspector_resize_target,
                                .list_files=aster_inspector_posix_list_files,
                                .write_file=aster_inspector_posix_write_file,
                                .delete_file=aster_inspector_posix_delete_file
                            }
                        };
                        if (aster_inspector_create(&icfg,&local_ins)==ASTER_OK) {
                            active_ins=local_ins;
                            log_ctx.inspector=active_ins;
                        }
                    }
                    if (active_ins) {
                        (void)host_devtools_open(&devtools_win,&host,dialogs.page->view,active_ins,backend,app);
                    }
                }
            }
            if (devtools_win && host_devtools_wants_close(devtools_win)) {
                host_devtools_close(devtools_win,active_ins);
                devtools_win=NULL;
            }
            /* Poll global mouse during Pick Mode so macOS unfocused app window still tracks hover live! */
            bool now_pick = active_ins && aster_inspector_pick_mode(active_ins);
            if (now_pick != prev_pick_mode) {
                prev_pick_mode = now_pick;
                if (now_pick) {
                    if (!pick_cursor) pick_cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_CROSSHAIR);
                    if (pick_cursor) SDL_SetCursor(pick_cursor);
                } else {
                    SDL_SetCursor(SDL_GetDefaultCursor());
                }
            }
            if (now_pick && host.window) {
                int gx=0, gy=0, wx=0, wy=0;
                SDL_GetGlobalMouseState(&gx,&gy);
                SDL_GetWindowPosition(host.window,&wx,&wy);
                int mx=gx-wx, my=gy-wy;
                if (mx>=0 && my>=0 && mx<(int)host.logical_width && my<(int)host.logical_height) {
                    (void)aster_inspector_pick_hover(active_ins,(double)mx,(double)my);
                }
            }
#else
            status=aster_sdl_poll(&host,&activity);
#endif
            target=aster_sdl_target(&host);
        }
        if(status==ASTER_OK && !headless)status=aster_view_set_display(dialogs.page->view,host.logical_width,host.logical_height,host.device_pixel_ratio);
#endif
        uint64_t delay=UINT64_MAX;
        if(status==ASTER_OK && timed && shown)status=post_timed_record(&dialogs);
#if ASTER_INSPECTOR_ENABLE
        if(status==ASTER_OK && inspector){
            status=aster_inspector_posix_poll(inspector,0,&host.quit);
            if(status==ASTER_OK && !host.quit && aster_inspector_paused(aster_inspector_posix_core(inspector))){
                status=aster_inspector_posix_poll(inspector,10,&host.quit);
                continue;
            }
        }
#endif
#if ENABLE_CMD_CONSOLE
        /* Piped commands inspect the committed page in submission order. */
        if(status==ASTER_OK && console && shown && !host.quit &&
           (!dialogs.page->incoming_url || host_console_interactive(console)))
            status=host_console_poll(console,dialogs.page->script,&host.quit);
#endif
        if(host.quit)break;
        AsterTurnState last_turn_state=ASTER_TURN_COMPLETE;
        uint32_t last_turn_pending=ASTER_TURN_PENDING_NONE;
        size_t turn_inputs_run=0;
        if (status==ASTER_OK) {
            if (use_turn_budget) {
                AsterTurnBudget tb;
                aster_turn_budget_init(&tb);
                tb.max_tasks=256;
                tb.max_microtasks=turn_max_microtasks;
                uint64_t budget=effective_turn_budget_ns;
                if (budget!=0 && budget!=UINT64_MAX) {
                    uint64_t interval=aster_get_frame_interval_ns(dialogs.page->owner);
                    if (interval!=UINT64_MAX && interval/2<budget) budget=interval/2;
                }
                tb.time_budget_ns=budget;
                AsterTurnReport tr={0};
                last_turn_state=aster_pump_turn(dialogs.page->owner,&tb,&tr);
                last_turn_pending=tr.pending;
                turn_inputs_run=tr.inputs_run;
                ++turn_calls;
                if (last_turn_state==ASTER_TURN_YIELDED) ++turn_yields;
                total_microtasks+=tr.microtasks_run;
                total_inputs+=tr.inputs_run;
                if (tr.elapsed_ns>max_turn_ns) max_turn_ns=tr.elapsed_ns;
                if (tr.max_input_latency_ns>max_input_lat_ns) max_input_lat_ns=tr.max_input_latency_ns;
                status=tr.status;
                delay=tr.next_delay_ns;
            } else {
                uint64_t batch=headless && !timed?UINT64_MAX:HOST_TASK_BATCH_NS;
                if (batch!=UINT64_MAX) {
                    uint64_t interval=aster_get_frame_interval_ns(dialogs.page->owner);
                    if (interval!=UINT64_MAX && interval/2<batch) batch=interval/2;
                }
                uint64_t pt0=aster_now_ns(a);
                status=aster_pump_for(dialogs.page->owner,256,batch,&delay);
                uint64_t pt1=aster_now_ns(a);
                ++turn_calls;
                if (pt1>=pt0 && pt1-pt0>max_turn_ns) max_turn_ns=pt1-pt0;
            }
        }
        if(status==ASTER_OK && host_page_has_work(dialogs.page)){
            status=host_page_dispatch(&dialogs.page,&host,headless,target,false);
            delay=0;
#if ASTER_INSPECTOR_ENABLE
            if(status==ASTER_OK && active_ins)
                aster_inspector_rebind(active_ins,dialogs.page->view,dialogs.page->script,&target);
#endif
        }
        AsterView *view=dialogs.page->view;
#ifndef ASTER_MEDITATION_ONLY
        if (status==ASTER_OK && !headless && host.metal_layer) {
            (void)aster_view_set_gpu_surface(view, host.metal_layer, host.width, host.height);
        }
#endif
        uint64_t after_pump=aster_now_ns(a);
        bool skip_present_for_yield=false;
        if (status==ASTER_OK && use_turn_budget && last_turn_state==ASTER_TURN_YIELDED &&
            shown>0 && !host.exposed && !frames) {
            uint64_t interval=aster_get_frame_interval_ns(dialogs.page->owner);
            if (interval==UINT64_MAX) interval=UINT64_C(16666666);
            uint64_t since_render=last_render_ns && after_pump>=last_render_ns
                ? after_pump-last_render_ns : UINT64_MAX;
            if ((last_turn_pending & ASTER_TURN_PENDING_MICROTASKS)!=0) {
                skip_present_for_yield=true;
            } else if (since_render<interval && turn_inputs_run==0) {
                skip_present_for_yield=true;
            }
        }
#if ASTER_INSPECTOR_ENABLE
        if (status==ASTER_OK && !skip_present_for_yield && headless && !inspector_resize_ctx.resized) status=aster_view_resize(view,target.width,target.height);
#else
        if (status==ASTER_OK && !skip_present_for_yield && headless) status=aster_view_resize(view,target.width,target.height);
#endif
        AsterPixelRect region={0};
        bool suppress_paint=skip_present_for_yield;
#ifndef ASTER_MEDITATION_ONLY
        if (status==ASTER_OK && !suppress_paint && !headless && !frames && !replay_path) {
            suppress_paint=desktop_suppress_paint(&wait_tick_ctx,view,false);
        }
#endif
        if (status==ASTER_OK && !suppress_paint) status=aster_view_render_changes(view,target,host.exposed,&region);
#if ASTER_INSPECTOR_ENABLE
        if ((status==ASTER_NOMEM || status==ASTER_LIMIT) && !headless && !frames && !run_ns && !replay_path && active_ins) {
            bool is_oom = (status==ASTER_NOMEM);
            if (dialogs.page->script) aster_script_collect(dialogs.page->script);
            if (dialogs.page->document) aster_document_collect(dialogs.page->document);
            uint64_t now_oom=aster_now_ns(a);
            if (!last_oom_warn_ns || now_oom-last_oom_warn_ns>=UINT64_C(1500000000)) {
                last_oom_warn_ns=now_oom;
                AsterMemoryStats ms=aster_memory_stats(dialogs.page->owner);
                char oom_msg[280];
                if (is_oom) {
                    snprintf(oom_msg,sizeof(oom_msg),
                        "[OOM] Heap limit reached (live=%.2f MiB / limit=%.2f MiB, peak=%.2f MiB). Kept alive for inspection; pass --budget-mib 16 or --budget-mib unlimited for large sites.",
                        (double)ms.live_bytes/1048576.0,(double)ms.limit_bytes/1048576.0,(double)ms.peak_bytes/1048576.0);
                } else {
                    snprintf(oom_msg,sizeof(oom_msg),
                        "[LIMIT] Resource or engine limit reached (live=%.2f MiB, peak=%.2f MiB). Kept alive for inspection; pass --budget-mib unlimited for large sites.",
                        (double)ms.live_bytes/1048576.0,(double)ms.peak_bytes/1048576.0);
                }
                aster_inspector_on_console(active_ins,true,oom_msg,strlen(oom_msg));
                fprintf(stderr,"%s\n",oom_msg);
            }
            status=ASTER_OK;
        }
#endif
        if (!suppress_paint) host.exposed=false;
#ifndef ASTER_MEDITATION_ONLY
        if(status==ASTER_OK&&!headless){
            if (!frames && !replay_path) {
                host_load_bar_update(&load_bar,dialogs.page->owner,dialogs.page->incoming_url!=NULL || suppress_paint);
            }
            const AsterPixelRect *areas=NULL;
            size_t count=0u;
            if (!suppress_paint) {
                AsterImeState ime={0};
                if(aster_view_ime_state(view,&ime)==ASTER_OK)aster_sdl_ime_update(&host,&ime);
                count=aster_view_present_regions(view,&areas);
            }
#if ASTER_INSPECTOR_ENABLE
            if(status==ASTER_OK && (!suppress_paint || load_bar.visible || load_bar.had_bar_pixels)){
                uint64_t present_start=aster_now_ns(a);
                status=host_devtools_present_app(&host,active_ins,areas,count,&app_had_overlay,&overlay_scratch,&overlay_scratch_cap,
                                                 load_bar.visible?load_bar.progress:0.0,
                                                 load_bar.visible?load_bar.opacity:0.0,
                                                 &load_bar.had_bar_pixels);
                uint64_t present_end=aster_now_ns(a);
                aster_frame_report_present(a,present_end>=present_start?present_end-present_start:0);
            }
#else
            if(status==ASTER_OK && count){
                uint64_t present_start=aster_now_ns(a);
                status=aster_sdl_present_regions(&host,areas,count);
                uint64_t present_end=aster_now_ns(a);
                aster_frame_report_present(a,present_end>=present_start?present_end-present_start:0);
            }
#endif
        }
#endif
        if(status==ASTER_OK && !suppress_paint && dialogs.trace && (region.width || !shown))status=trace_frame(&dialogs,target);
        if(status==ASTER_OK && !suppress_paint){
            aster_view_presented(view);
            uint64_t presented_now=aster_now_ns(a);
            last_render_ns=presented_now;
            if(!first_frame_ns)first_frame_ns=presented_now>=started?presented_now-started:0;
        }
#if ASTER_INSPECTOR_ENABLE
        if(status==ASTER_OK && active_ins && !skip_present_for_yield)aster_inspector_on_frame(active_ins);
#ifndef ASTER_MEDITATION_ONLY
        if(status==ASTER_OK && devtools_win && active_ins) {
            (void)host_devtools_tick(devtools_win,active_ins,&delay);
            if (aster_inspector_quit_requested(active_ins)) host.quit=true;
        }
#endif
#endif
#if ENABLE_CMD_CONSOLE
        if(status==ASTER_OK && console && !skip_present_for_yield)host_console_capture_frame(console,target);
#endif
        if(status==ASTER_OK && timed && !shown)status=start_replay(&dialogs);
        if(!skip_present_for_yield)++shown;
        if (status==ASTER_OK && !host.quit && (!frames || shown<frames)) {
            uint64_t now=aster_now_ns(a),spent=now-after_pump;
            if (delay!=UINT64_MAX) delay=delay>spent?delay-spent:0;
            if(timed){uint64_t input_delay=replay_delay(&dialogs,now);if(input_delay<delay)delay=input_delay;}
#if ENABLE_CMD_CONSOLE
            if(console && delay>16000000)delay=16000000;
#endif
#ifndef ASTER_MEDITATION_ONLY
            if(suppress_paint && delay>2000000)delay=2000000;
            if((load_bar.visible || load_bar.had_bar_pixels) && delay>16000000)delay=16000000;
#endif
#if ASTER_INSPECTOR_ENABLE
            if((inspector || active_ins) && delay>16000000)delay=16000000;
#endif
            if (run_ns) {
                uint64_t elapsed=now-started;
                if (elapsed>=run_ns) break;
                if (delay>run_ns-elapsed) delay=run_ns-elapsed;
#if ASTER_INSPECTOR_ENABLE
                if(headless && inspector) status=aster_inspector_posix_poll(inspector,(int)(delay/1000000),&host.quit);
                else
#endif
                wait_briefly(headless,delay);
            }
#ifndef ASTER_MEDITATION_ONLY
#if ASTER_INSPECTOR_ENABLE
            else if (!headless) wait_window(delay,frames!=0 || inspector!=NULL || devtools_win!=NULL);
#else
            else if (!headless) wait_window(delay,frames!=0);
#endif
#endif
#if ASTER_INSPECTOR_ENABLE
            else if(inspector) status=aster_inspector_posix_poll(inspector,delay? (int)(delay/1000000+(delay%1000000!=0)) : 0,&host.quit);
#endif
#if ENABLE_CMD_CONSOLE
            else if(console)wait_briefly(true,delay);
#endif
        }
    }
#if ASTER_INSPECTOR_ENABLE
    log_ctx.inspector=NULL;
#ifndef ASTER_MEDITATION_ONLY
    if (devtools_win) { host_devtools_close(devtools_win,active_ins); devtools_win=NULL; }
    if (pick_cursor) { SDL_FreeCursor(pick_cursor); pick_cursor=NULL; }
    free(overlay_scratch); overlay_scratch=NULL;
#endif
    aster_inspector_posix_close(inspector);
    aster_inspector_destroy(local_ins);
#endif
#if ENABLE_CMD_CONSOLE
    host_console_close(console);
#endif
    if(status==ASTER_OK && (dialogs.click_count || dialogs.click_down))status=ASTER_INVALID;
    if(status==ASTER_OK && checkpoint_dir && dialogs.started)status=checkpoint(&dialogs);
    if (status==ASTER_OK && dump) {
        FILE *file=fopen(dump,"wb"); if (!file) status=ASTER_IO;
        else { status=write_pixels(file,target);if(fclose(file))status=ASTER_IO; }
    }
    if(dialogs.trace && fclose(dialogs.trace))status=ASTER_IO;
    if(trace_navigation)host_page_trace(dialogs.page);
    if(trace_images)host_page_trace_images(dialogs.page);
    if(trace_boxes && status==ASTER_OK)status=host_page_trace_boxes(dialogs.page,trace_boxes,target);
    trace_viewport(&dialogs);
    AsterScriptLimits script_limits=(dialogs.page && dialogs.page->script) ? aster_script_limits(dialogs.page->script) : (AsterScriptLimits){0};
    host_page_close_children(&dialogs.page);
    if(setup.cleanup_failed && status==ASTER_OK)status=ASTER_IO;
    if(page.url)aster_free(a,page.url);
    AsterMemoryStats stats=aster_memory_stats(a); struct rusage usage={0}; getrusage(RUSAGE_SELF,&usage); size_t rss=(size_t)usage.ru_maxrss;
#ifndef __APPLE__
    rss*=1024;
#endif
    if (a) aster_close(a);
    AsterMemoryStats closed=aster_memory_stats(a);
    if(a && (closed.live_bytes!=instance_bytes || closed.live_blocks!=1) && status==ASTER_OK)status=ASTER_IO;
    const char *driver=meditation?"meditation":"headless";
#ifndef ASTER_MEDITATION_ONLY
    if(!headless)driver=SDL_GetCurrentVideoDriver()?SDL_GetCurrentVideoDriver():"unavailable";
#endif
    FILE *summary_out=stdout;
#if ASTER_INSPECTOR_ENABLE
    if(inspector_stdio)summary_out=stderr;
#endif
    if (latency_report) {
        fprintf(summary_out,"latency turn_budget=%d first_frame_ms=%.2f turns=%zu yields=%zu max_turn_ms=%.2f microtasks=%zu inputs=%zu max_input_dispatch_ms=%.2f\n",
            use_turn_budget?1:0,(double)first_frame_ns/1e6,turn_calls,turn_yields,(double)max_turn_ns/1e6,
            total_microtasks,total_inputs,(double)max_input_lat_ns/1e6);
    }
    fprintf(summary_out,"status=%s exceptions=%zu backend=%d video=%s frames=%u heap_peak=%zu heap_live=%zu closed_live=%zu external_target=%zu rss_peak=%zu instance_bytes=%zu closed_blocks=%zu reserved=%zu js_stack_limit=%zu js_gc_threshold=%zu\n",
        aster_status_string(status),errors,backend,driver,shown,
        stats.peak_bytes,stats.live_bytes,closed.live_bytes,(size_t)target.width*target.height*4,rss,instance_bytes,closed.live_blocks,stats.reserved_bytes,
        script_limits.stack_limit,script_limits.gc_threshold);
    if (dialogs.input) fclose(dialogs.input);free(dialogs.packet);
    aster_destroy(a); if(headless)aster_meditation_close(&target);
#ifndef ASTER_MEDITATION_ONLY
    else aster_sdl_destroy(&host);
#endif
#ifdef ASTER_DESKTOP_STORAGE
#ifdef ASTER_INDEXED_DB
    aster_posix_idb_close(&idb.database);
#endif
    aster_posix_storage_close(&storage);
#endif
#if ENABLE_CMD_CONSOLE
    free(blank_app);
#endif
    return status==ASTER_OK && !errors ? 0 : 1;
}
