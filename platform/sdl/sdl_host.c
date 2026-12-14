/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sdl_host.h"
#include <math.h>
#include "aster/view.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
static uint32_t modifiers(SDL_Keymod m)
{
    return ((m&KMOD_SHIFT)?ASTER_MOD_SHIFT:0)|((m&KMOD_CTRL)?ASTER_MOD_CONTROL:0)|
        ((m&KMOD_ALT)?ASTER_MOD_ALT:0)|((m&KMOD_GUI)?ASTER_MOD_META:0)|
        ((m&KMOD_CAPS)?ASTER_MOD_CAPS_LOCK:0)|((m&KMOD_NUM)?ASTER_MOD_NUM_LOCK:0);
}
static uint32_t buttons(uint32_t m)
{
    return ((m&SDL_BUTTON_LMASK)?1u:0u)|((m&SDL_BUTTON_RMASK)?2u:0u)|((m&SDL_BUTTON_MMASK)?4u:0u)|
        ((m&SDL_BUTTON_X1MASK)?8u:0u)|((m&SDL_BUTTON_X2MASK)?16u:0u);
}
static int button(unsigned b)
{ return b==SDL_BUTTON_LEFT?0:b==SDL_BUTTON_MIDDLE?1:b==SDL_BUTTON_RIGHT?2:b==SDL_BUTTON_X1?3:b==SDL_BUTTON_X2?4:-1; }
static AsterStatus post(AsterSDL *h, AsterInput *e)
{
    if (!e->timestamp_ns) e->timestamp_ns=aster_now_ns(h->owner);
    if (h->record) {
        size_t size=0; AsterStatus s=aster_input_encode(e,NULL,0,&size);
        if (s!=ASTER_LIMIT) return s;
        uint8_t *bytes=malloc(size); if (!bytes) return ASTER_NOMEM;
        s=aster_input_encode(e,bytes,size,&size);
        if (s==ASTER_OK && fwrite(bytes,size,1,h->record)!=1) s=ASTER_IO;
        free(bytes); if (s!=ASTER_OK) return s;
    }
    if (!h->record && (e->type == ASTER_POINTER_MOVE || e->type == ASTER_WHEEL)) {
        AsterStatus s = aster_input_post_coalesced(h->owner, e);
        return s == ASTER_LIMIT ? ASTER_OK : s;
    }
    return aster_input_post(h->owner,e);
}
static size_t utf8_offset(const char *text, int characters)
{
    size_t i=0;
    while (text[i] && characters>0) {
        ++i; while (((unsigned char)text[i]&0xc0)==0x80) ++i;
        --characters;
    }
    return i;
}
static void encode_character(uint32_t c, char out[32])
{
    if (c<128) { out[0]=(char)c; out[1]=0; }
    else if (c<2048) { out[0]=(char)(0xc0|(c>>6)); out[1]=(char)(0x80|(c&63)); out[2]=0; }
    else if (c<65536) { out[0]=(char)(0xe0|(c>>12)); out[1]=(char)(0x80|((c>>6)&63)); out[2]=(char)(0x80|(c&63)); out[3]=0; }
    else if (c<=0x10ffff) {
        out[0]=(char)(0xf0|(c>>18)); out[1]=(char)(0x80|((c>>12)&63));
        out[2]=(char)(0x80|((c>>6)&63)); out[3]=(char)(0x80|(c&63)); out[4]=0;
    } else strcpy(out,"Unidentified");
}
static void keyboard(const SDL_KeyboardEvent *event, AsterInput *out)
{
    SDL_Scancode scan=event->keysym.scancode; SDL_Keycode key=event->keysym.sym;
    out->modifiers=modifiers((SDL_Keymod)event->keysym.mod); out->repeat=event->repeat!=0;
    strcpy(out->code,"Unidentified"); strcpy(out->key,"Unidentified");
    if (scan>=SDL_SCANCODE_A && scan<=SDL_SCANCODE_Z) snprintf(out->code,32,"Key%c",'A'+scan-SDL_SCANCODE_A);
    else if (scan>=SDL_SCANCODE_1 && scan<=SDL_SCANCODE_9) snprintf(out->code,32,"Digit%d",1+scan-SDL_SCANCODE_1);
    else if (scan==SDL_SCANCODE_0) strcpy(out->code,"Digit0");
    else if (scan>=SDL_SCANCODE_F1 && scan<=SDL_SCANCODE_F12) snprintf(out->code,32,"F%d",1+scan-SDL_SCANCODE_F1);
    static const struct { SDL_Scancode scan; const char *code,*key; unsigned location; } names[]={
        {SDL_SCANCODE_RETURN,"Enter","Enter",0},{SDL_SCANCODE_ESCAPE,"Escape","Escape",0},
        {SDL_SCANCODE_BACKSPACE,"Backspace","Backspace",0},{SDL_SCANCODE_TAB,"Tab","Tab",0},
        {SDL_SCANCODE_SPACE,"Space"," ",0},{SDL_SCANCODE_DELETE,"Delete","Delete",0},
        {SDL_SCANCODE_AC_BACK,"BrowserBack","BrowserBack",0},{SDL_SCANCODE_AC_FORWARD,"BrowserForward","BrowserForward",0},
        {SDL_SCANCODE_INSERT,"Insert","Insert",0},{SDL_SCANCODE_HOME,"Home","Home",0},
        {SDL_SCANCODE_END,"End","End",0},{SDL_SCANCODE_PAGEUP,"PageUp","PageUp",0},
        {SDL_SCANCODE_PAGEDOWN,"PageDown","PageDown",0},{SDL_SCANCODE_LEFT,"ArrowLeft","ArrowLeft",0},
        {SDL_SCANCODE_RIGHT,"ArrowRight","ArrowRight",0},{SDL_SCANCODE_UP,"ArrowUp","ArrowUp",0},
        {SDL_SCANCODE_DOWN,"ArrowDown","ArrowDown",0},{SDL_SCANCODE_LSHIFT,"ShiftLeft","Shift",1},
        {SDL_SCANCODE_RSHIFT,"ShiftRight","Shift",2},{SDL_SCANCODE_LCTRL,"ControlLeft","Control",1},
        {SDL_SCANCODE_RCTRL,"ControlRight","Control",2},{SDL_SCANCODE_LALT,"AltLeft","Alt",1},
        {SDL_SCANCODE_RALT,"AltRight","Alt",2},{SDL_SCANCODE_LGUI,"MetaLeft","Meta",1},
        {SDL_SCANCODE_RGUI,"MetaRight","Meta",2},{SDL_SCANCODE_CAPSLOCK,"CapsLock","CapsLock",0},
        {SDL_SCANCODE_NUMLOCKCLEAR,"NumLock","NumLock",0},{SDL_SCANCODE_KP_ENTER,"NumpadEnter","Enter",3},
        {SDL_SCANCODE_MINUS,"Minus",NULL,0},{SDL_SCANCODE_EQUALS,"Equal",NULL,0},
        {SDL_SCANCODE_LEFTBRACKET,"BracketLeft",NULL,0},{SDL_SCANCODE_RIGHTBRACKET,"BracketRight",NULL,0},
        {SDL_SCANCODE_BACKSLASH,"Backslash",NULL,0},{SDL_SCANCODE_SEMICOLON,"Semicolon",NULL,0},
        {SDL_SCANCODE_APOSTROPHE,"Quote",NULL,0},{SDL_SCANCODE_GRAVE,"Backquote",NULL,0},
        {SDL_SCANCODE_COMMA,"Comma",NULL,0},{SDL_SCANCODE_PERIOD,"Period",NULL,0},{SDL_SCANCODE_SLASH,"Slash",NULL,0}};
    bool named=false;
    for (size_t i=0;i<sizeof(names)/sizeof(names[0]);++i) if (names[i].scan==scan) {
        strcpy(out->code,names[i].code); out->key_location=names[i].location;
        if (names[i].key) { strcpy(out->key,names[i].key); named=true; }
        break;
    }
    if (!named && scan>=SDL_SCANCODE_F1 && scan<=SDL_SCANCODE_F12) strcpy(out->key,out->code);
    else if (!named && key>=32 && !(key&SDLK_SCANCODE_MASK)) {
        if (key>='a' && key<='z' && (!!(event->keysym.mod&KMOD_SHIFT)!=!!(event->keysym.mod&KMOD_CAPS))) key-=32;
        encode_character((uint32_t)key,out->key);
    }
}
static AsterStatus composition(AsterSDL *h, const char *text, int start, int length)
{
    AsterInput e={.type=ASTER_COMPOSITION_UPDATE,.text=text,.text_length=strlen(text)};
    if (!h->composing && e.text_length) {
        AsterInput begin={.type=ASTER_COMPOSITION_START}; AsterStatus s=post(h,&begin);
        if (s!=ASTER_OK) return s;
        h->composing=true;
    }
    if (!h->composing) return ASTER_OK;
    e.selection_start=(uint32_t)utf8_offset(text,start);
    e.selection_length=(uint32_t)utf8_offset(text+e.selection_start,length);
    if (!e.text_length) { e.type=ASTER_COMPOSITION_END; h->composing=false; }
    return post(h,&e);
}
static AsterStatus cancel_inputs(AsterSDL *h)
{
    AsterInput e={.type=ASTER_POINTER_CANCEL,.button=-1};
    for (size_t i=0;i<32;++i) if (h->touches[i].active) {
        e.pointer_type=ASTER_POINTER_TOUCH; e.pointer_id=h->touches[i].id;
        e.x=h->touches[i].x; e.y=h->touches[i].y;
        AsterStatus s=post(h,&e); if (s!=ASTER_OK) return s;
        h->touches[i].active=false;
    }
    if (h->mouse_buttons) {
        e.pointer_type=ASTER_POINTER_MOUSE; e.pointer_id=1; e.x=h->mouse_x; e.y=h->mouse_y;
        AsterStatus s=post(h,&e); if (s!=ASTER_OK) return s;
        h->mouse_buttons=0;
    }
    return h->composing ? composition(h,"",0,0) : ASTER_OK;
}
AsterStatus aster_sdl_event(AsterSDL *h, const SDL_Event *event)
{
    /* SDL_GetModState is the end-of-pump snapshot, not this queued event. */
    AsterInput e={.modifiers=h->modifiers};
    switch (event->type) {
    case SDL_QUIT: h->quit=true; return ASTER_OK;
    case SDL_DISPLAYEVENT: h->resized=true;return ASTER_OK;
    case SDL_WINDOWEVENT:
        if(event->window.event==SDL_WINDOWEVENT_EXPOSED || event->window.event==SDL_WINDOWEVENT_RESTORED ||
            event->window.event==SDL_WINDOWEVENT_SHOWN)h->exposed=true;
        if(event->window.event==SDL_WINDOWEVENT_HIDDEN || event->window.event==SDL_WINDOWEVENT_MINIMIZED ||
           event->window.event==SDL_WINDOWEVENT_SHOWN || event->window.event==SDL_WINDOWEVENT_RESTORED){
            bool hidden=event->window.event==SDL_WINDOWEVENT_HIDDEN || event->window.event==SDL_WINDOWEVENT_MINIMIZED;
            if(h->hidden==hidden)return ASTER_OK;
            h->hidden=hidden;
            e.type=hidden?ASTER_VIEWPORT_HIDDEN:ASTER_VIEWPORT_SHOWN;
            break;
        }
        if (event->window.event==SDL_WINDOWEVENT_DISPLAY_CHANGED || event->window.event==SDL_WINDOWEVENT_MOVED) {
            h->resized=true;h->exposed=true;
        }
        if (event->window.event==SDL_WINDOWEVENT_CLOSE) { h->quit=true; return ASTER_OK; }
        if(event->window.event==SDL_WINDOWEVENT_ENTER || event->window.event==SDL_WINDOWEVENT_LEAVE){
            int x,y;SDL_GetMouseState(&x,&y);
            e.type=event->window.event==SDL_WINDOWEVENT_ENTER?ASTER_POINTER_ENTER_VIEW:ASTER_POINTER_LEAVE_VIEW;
            e.pointer_id=1;e.button=-1;e.buttons=h->mouse_buttons;e.x=(float)x;e.y=(float)y;
            break;
        }
        if (event->window.event==SDL_WINDOWEVENT_FOCUS_GAINED) e.type=ASTER_FOCUS_IN;
        else if (event->window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
            h->modifiers=0; e.modifiers=0;
            AsterStatus s=cancel_inputs(h); if (s!=ASTER_OK) return s; e.type=ASTER_FOCUS_OUT;
        }
        else if (event->window.event==SDL_WINDOWEVENT_SIZE_CHANGED && event->window.data1>0 && event->window.data2>0) {
            e.type=ASTER_VIEWPORT_RESIZE;
            e.width=h->logical_width=(uint32_t)event->window.data1;
            e.height=h->logical_height=(uint32_t)event->window.data2;
            h->resized=true;
        } else return ASTER_OK;
        break;
    case SDL_MOUSEMOTION:
        if (event->motion.which==SDL_TOUCH_MOUSEID) return ASTER_OK;
        e.type=ASTER_POINTER_MOVE; e.pointer_id=1; e.button=-1;
        e.x=(float)event->motion.x; e.y=(float)event->motion.y; e.buttons=buttons(event->motion.state);
        e.delta_x=(float)event->motion.xrel;e.delta_y=(float)event->motion.yrel;
        h->mouse_x=e.x; h->mouse_y=e.y; h->mouse_buttons=e.buttons;
        e.pressure=e.buttons ? .5f : 0; break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
        if (event->button.which==SDL_TOUCH_MOUSEID) return ASTER_OK;
        e.type=event->type==SDL_MOUSEBUTTONDOWN ? ASTER_POINTER_DOWN : ASTER_POINTER_UP; e.pointer_id=1;
        e.button=button(event->button.button); e.x=(float)event->button.x; e.y=(float)event->button.y;
        if (e.button<0) return ASTER_OK;
        uint32_t changed=buttons(SDL_BUTTON(event->button.button));
        if (event->type==SDL_MOUSEBUTTONDOWN) h->mouse_buttons|=changed; else h->mouse_buttons&=~changed;
        e.buttons=h->mouse_buttons; e.pressure=e.buttons ? .5f : 0; h->mouse_x=e.x; h->mouse_y=e.y;
        if (h->window) SDL_CaptureMouse(e.buttons ? SDL_TRUE : SDL_FALSE);
        break;
    case SDL_MOUSEWHEEL: {
        e.type=ASTER_WHEEL; e.pointer_id=1; e.x=h->mouse_x; e.y=h->mouse_y;
        float sign=event->wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? 1.0f : -1.0f;
        e.delta_x=event->wheel.preciseX*40.0f*sign; e.delta_y=event->wheel.preciseY*40.0f*sign; break;
    }
    case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
        size_t slot=32;
        for (size_t i=0;i<32;++i) if (h->touches[i].active && h->touches[i].device==event->tfinger.touchId &&
            h->touches[i].finger==event->tfinger.fingerId) { slot=i; break; }
        if (slot==32 && event->type==SDL_FINGERDOWN) for (size_t i=0;i<32;++i) if (!h->touches[i].active) { slot=i; break; }
        if (slot==32) return event->type==SDL_FINGERDOWN ? ASTER_LIMIT : ASTER_OK;
        if (!h->touches[slot].active) {
            if (!h->next_pointer) h->next_pointer=2;
            h->touches[slot].id=h->next_pointer++; h->touches[slot].active=true;
            h->touches[slot].device=event->tfinger.touchId; h->touches[slot].finger=event->tfinger.fingerId;
        }
        e.type=event->type==SDL_FINGERDOWN?ASTER_POINTER_DOWN:event->type==SDL_FINGERUP?ASTER_POINTER_UP:ASTER_POINTER_MOVE;
        e.pointer_id=h->touches[slot].id; e.pointer_type=ASTER_POINTER_TOUCH;
        e.x=event->tfinger.x*(h->logical_width?h->logical_width:h->width); e.y=event->tfinger.y*(h->logical_height?h->logical_height:h->height); e.pressure=event->tfinger.pressure;
        h->touches[slot].x=e.x; h->touches[slot].y=e.y;
        e.button=event->type==SDL_FINGERMOTION ? -1 : 0; e.buttons=event->type==SDL_FINGERUP ? 0 : 1;
        AsterStatus s=post(h,&e); if (s==ASTER_OK && event->type==SDL_FINGERUP) h->touches[slot].active=false;
        return s;
    }
    case SDL_KEYDOWN: case SDL_KEYUP:
        e.type=event->type==SDL_KEYDOWN ? ASTER_KEY_DOWN : ASTER_KEY_UP; keyboard(&event->key,&e);
        h->modifiers=e.modifiers; break;
    case SDL_TEXTEDITING: return composition(h,event->edit.text,event->edit.start,event->edit.length);
#if SDL_VERSION_ATLEAST(2,0,22)
    case SDL_TEXTEDITING_EXT: return composition(h,event->editExt.text,event->editExt.start,event->editExt.length);
#endif
    case SDL_TEXTINPUT:
        e.text=event->text.text; e.text_length=strlen(e.text);
        if (h->composing) {
            e.type=ASTER_COMPOSITION_END; AsterStatus s=post(h,&e); if (s==ASTER_OK) h->composing=false; return s;
        }
        e.type=ASTER_TEXT_INPUT; break;
    default: return ASTER_OK;
    }
    return post(h,&e);
}
static AsterScreenInfo display_info(SDL_Window *window)
{
    AsterScreenInfo screen={0};
    int display=SDL_GetWindowDisplayIndex(window);
    SDL_Rect bounds,work;
    if(display<0 || SDL_GetDisplayBounds(display,&bounds)<0)return screen;
    if(SDL_GetDisplayUsableBounds(display,&work)<0)work=bounds;
    screen.width=bounds.w;screen.height=bounds.h;
    screen.avail_width=work.w;screen.avail_height=work.h;
    SDL_DisplayMode mode;
    Uint32 red,green,blue,alpha;
    int bits;
    if(SDL_GetCurrentDisplayMode(display,&mode)==0 &&
       SDL_PixelFormatEnumToMasks(mode.format,&bits,&red,&green,&blue,&alpha)){
        Uint32 rgb=red|green|blue;
        while(rgb){++screen.color_depth;rgb&=rgb-1;}
    }
    return screen;
}
static AsterStatus resize(AsterSDL *h)
{
    int pw=0, ph=0;
    if (h->metal_layer) {
#if defined(__APPLE__) && SDL_VERSION_ATLEAST(2,0,12)
        SDL_Metal_GetDrawableSize(h->window,&pw,&ph);
#else
        SDL_GetWindowSize(h->window,&pw,&ph);
#endif
        if (pw<=0 || ph<=0) return ASTER_IO;
        h->width=(uint32_t)pw; h->height=(uint32_t)ph;
        h->surface=NULL;
    } else {
        SDL_Surface *surface=SDL_GetWindowSurface(h->window); if (!surface) return ASTER_IO;
        if (surface->w<=0 || surface->h<=0 || (uint64_t)surface->w*surface->h>SIZE_MAX/4) return ASTER_LIMIT;
        if (h->width!=(uint32_t)surface->w || h->height!=(uint32_t)surface->h || !h->pixels) {
            uint32_t *pixels=calloc((size_t)surface->w*surface->h,4); if (!pixels) return ASTER_NOMEM;
            free(h->pixels); h->pixels=pixels; h->width=(uint32_t)surface->w; h->height=(uint32_t)surface->h;
        }
        pw=surface->w; ph=surface->h;
        h->surface=surface;
    }
    int w,hgt;
    SDL_GetWindowSize(h->window,&w,&hgt);
    if(w<=0 || hgt<=0)return ASTER_IO;
    h->logical_width=(uint32_t)w;h->logical_height=(uint32_t)hgt;
    /* Pixel extents round independently. Choose a scale inside both rounding intervals. */
    double lo=fmax((pw-.5)/w,(ph-.5)/hgt);
    double hi=fmin((pw+.5)/w,(ph+.5)/hgt);
    if(lo>=hi)return ASTER_INVALID;
    double ratio=h->logical_width>=h->logical_height?(double)h->width/h->logical_width:(double)h->height/h->logical_height;
    if(round(h->logical_width*ratio)!=h->width || round(h->logical_height*ratio)!=h->height)ratio=(lo+hi)*.5;
    h->device_pixel_ratio=ratio;
    h->screen=display_info(h->window);
    return ASTER_OK;
}
AsterStatus aster_sdl_resize_window(AsterSDL *h,uint32_t width,uint32_t height)
{
    if(!h || !h->window || !width || !height || width>INT_MAX || height>INT_MAX)return ASTER_INVALID;
    SDL_SetWindowSize(h->window,(int)width,(int)height);
    h->exposed=true;
    return resize(h);
}
AsterStatus aster_sdl_create(AsterSDL *h, Aster *owner, uint32_t width, uint32_t height)
{
    if(!owner)return ASTER_INVALID;
    AsterStatus status=aster_sdl_open(h,width,height);
    if(status==ASTER_OK)h->owner=owner;
    return status;
}
AsterStatus aster_sdl_open_metal(AsterSDL *h,uint32_t width,uint32_t height)
{
#if defined(__APPLE__) && SDL_VERSION_ATLEAST(2,0,12)
    if (!h || !width || !height || width>INT_MAX || height>INT_MAX) return ASTER_INVALID;
    *h=(AsterSDL){.next_pointer=2};
    if (SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)!=0) return ASTER_IO;
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0"); SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
#ifdef SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH,"1");
#endif
    h->window=SDL_CreateWindow("Aster · Metal GPU",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
        (int)width,(int)height,SDL_WINDOW_METAL|SDL_WINDOW_RESIZABLE|SDL_WINDOW_SHOWN|SDL_WINDOW_ALLOW_HIGHDPI);
    if (!h->window) { SDL_Quit(); return ASTER_IO; }
    SDL_MetalView mv=SDL_Metal_CreateView(h->window);
    if (!mv) { aster_sdl_destroy(h); return ASTER_UNSUPPORTED; }
    void *layer=SDL_Metal_GetLayer(mv);
    if (!layer) { SDL_Metal_DestroyView(mv); aster_sdl_destroy(h); return ASTER_UNSUPPORTED; }
    h->metal_view=(void *)mv;
    h->metal_layer=layer;
    AsterStatus s=resize(h); if (s!=ASTER_OK) { aster_sdl_destroy(h); return s; }
    SDL_StopTextInput(); h->text_input_active=false; h->modifiers=modifiers(SDL_GetModState());
    int x,y; SDL_GetMouseState(&x,&y); h->mouse_x=(float)x; h->mouse_y=(float)y;
    return ASTER_OK;
#else
    return aster_sdl_open(h,width,height);
#endif
}
AsterStatus aster_sdl_open(AsterSDL *h,uint32_t width,uint32_t height)
{
    if (!h || !width || !height || width>INT_MAX || height>INT_MAX) return ASTER_INVALID;
    *h=(AsterSDL){.next_pointer=2};
#if defined(__linux__)
    /* This host presents a CPU surface. An explicit SDL setting still wins. */
    SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0", SDL_HINT_DEFAULT);
#endif
    if (SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)!=0) return ASTER_IO;
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0"); SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
#ifdef SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH,"1");
#endif
    h->window=SDL_CreateWindow("Aster · graphics and input",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
        (int)width,(int)height,SDL_WINDOW_RESIZABLE|SDL_WINDOW_SHOWN|SDL_WINDOW_ALLOW_HIGHDPI);
    if (!h->window) { SDL_Quit(); return ASTER_IO; }
    AsterStatus s=resize(h); if (s!=ASTER_OK) { aster_sdl_destroy(h); return s; }
    SDL_StopTextInput(); h->text_input_active=false; h->modifiers=modifiers(SDL_GetModState());
    int x,y; SDL_GetMouseState(&x,&y); h->mouse_x=(float)x; h->mouse_y=(float)y;
    return ASTER_OK;
}
AsterStatus aster_sdl_open_secondary(AsterSDL *h,const char *title,int x,int y,uint32_t width,uint32_t height)
{
    if (!h || !width || !height || width>INT_MAX || height>INT_MAX) return ASTER_INVALID;
    *h=(AsterSDL){.next_pointer=2};
    h->window=SDL_CreateWindow(title ? title : "Aster DevTools",x,y,
        (int)width,(int)height,SDL_WINDOW_RESIZABLE|SDL_WINDOW_SHOWN|SDL_WINDOW_ALLOW_HIGHDPI);
    if (!h->window) return ASTER_IO;
    AsterStatus s=resize(h);
    if (s!=ASTER_OK) { aster_sdl_close_secondary(h); return s; }
    h->modifiers=modifiers(SDL_GetModState());
    int mx,my; SDL_GetMouseState(&mx,&my); h->mouse_x=(float)mx; h->mouse_y=(float)my;
    return ASTER_OK;
}
void aster_sdl_close_secondary(AsterSDL *h)
{
    if (!h) return;
    if (h->record) fclose(h->record);
    if (h->window) SDL_DestroyWindow(h->window);
    free(h->pixels);
    *h=(AsterSDL){0};
}
void aster_sdl_destroy(AsterSDL *h)
{
    if (!h) return;
    if (h->record) fclose(h->record);
    SDL_StopTextInput();
#if defined(__APPLE__) && SDL_VERSION_ATLEAST(2,0,12)
    if (h->metal_view) SDL_Metal_DestroyView((SDL_MetalView)h->metal_view);
#endif
    if (h->window) SDL_DestroyWindow(h->window);
    free(h->pixels);
    *h=(AsterSDL){0}; SDL_Quit();
}
static Uint32 sdl_event_window_id(const SDL_Event *e)
{
    switch (e->type) {
    case SDL_WINDOWEVENT: return e->window.windowID;
    case SDL_MOUSEMOTION: return e->motion.windowID;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: return e->button.windowID;
    case SDL_MOUSEWHEEL: return e->wheel.windowID;
    case SDL_KEYDOWN: case SDL_KEYUP: return e->key.windowID;
    case SDL_TEXTINPUT: return e->text.windowID;
    case SDL_TEXTEDITING: return e->edit.windowID;
#if SDL_VERSION_ATLEAST(2,0,22)
    case SDL_TEXTEDITING_EXT: return e->editExt.windowID;
#endif
    case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: return e->tfinger.windowID;
    default: return 0;
    }
}
static AsterSDL *route_host(AsterSDL **hosts, size_t count, const SDL_Event *e)
{
    Uint32 wid=sdl_event_window_id(e);
    if (wid) {
        for (size_t i=0;i<count;++i) {
            if (hosts[i] && hosts[i]->window && SDL_GetWindowID(hosts[i]->window)==wid)
                return hosts[i];
        }
        return NULL;
    }
    return count ? hosts[0] : NULL;
}
AsterStatus aster_sdl_poll_multi(AsterSDL **hosts, size_t count, bool *activity,
                                 AsterSDLPreEventFilter filter, void *filter_ctx)
{
    SDL_Event e,pending,pending_wheel;bool has_motion=false,has_wheel=false;
    AsterSDL *motion_host=NULL,*wheel_host=NULL; *activity=false;
    while (SDL_PollEvent(&e)) {
        *activity=true;
        if (filter && filter(filter_ctx,&e)) {
#if SDL_VERSION_ATLEAST(2,0,22)
            if (e.type==SDL_TEXTEDITING_EXT) SDL_free(e.editExt.text);
#endif
            continue;
        }
        if (e.type==SDL_DISPLAYEVENT) {
            for (size_t i=0;i<count;++i) if (hosts[i] && hosts[i]->window) hosts[i]->resized=true;
            continue;
        }
        AsterSDL *target=route_host(hosts,count,&e);
        if (!target) {
#if SDL_VERSION_ATLEAST(2,0,22)
            if (e.type==SDL_TEXTEDITING_EXT) SDL_free(e.editExt.text);
#endif
            continue;
        }
        if (e.type==SDL_MOUSEMOTION && has_motion && motion_host==target &&
            e.motion.windowID==pending.motion.windowID &&
            e.motion.which==pending.motion.which && e.motion.state==pending.motion.state) {
            int64_t dx=(int64_t)pending.motion.xrel+e.motion.xrel,dy=(int64_t)pending.motion.yrel+e.motion.yrel;
            pending=e;pending.motion.xrel=(Sint32)(dx>INT_MAX?INT_MAX:dx<INT_MIN?INT_MIN:dx);
            pending.motion.yrel=(Sint32)(dy>INT_MAX?INT_MAX:dy<INT_MIN?INT_MIN:dy);continue;
        }
        if (e.type==SDL_MOUSEWHEEL && has_wheel && wheel_host==target && !target->record &&
            e.wheel.windowID==pending_wheel.wheel.windowID &&
            e.wheel.direction==pending_wheel.wheel.direction) {
            pending_wheel.wheel.preciseX+=e.wheel.preciseX;
            pending_wheel.wheel.preciseY+=e.wheel.preciseY;
            pending_wheel.wheel.x+=e.wheel.x;
            pending_wheel.wheel.y+=e.wheel.y;
            pending_wheel.wheel.timestamp=e.wheel.timestamp;
            continue;
        }
        AsterStatus s=has_motion?aster_sdl_event(motion_host,&pending):ASTER_OK;has_motion=false;motion_host=NULL;
        if (s==ASTER_OK && has_wheel) { s=aster_sdl_event(wheel_host,&pending_wheel); }
        has_wheel=false;wheel_host=NULL;
        if (s!=ASTER_OK) {
#if SDL_VERSION_ATLEAST(2,0,22)
            if (e.type==SDL_TEXTEDITING_EXT) SDL_free(e.editExt.text);
#endif
            return s;
        }
        if (e.type==SDL_MOUSEMOTION) { pending=e; has_motion=true; motion_host=target; continue; }
        if (e.type==SDL_MOUSEWHEEL && !target->record) { pending_wheel=e; has_wheel=true; wheel_host=target; continue; }
        s=aster_sdl_event(target,&e);
#if SDL_VERSION_ATLEAST(2,0,22)
        if (e.type==SDL_TEXTEDITING_EXT) SDL_free(e.editExt.text);
#endif
        if (s!=ASTER_OK) return s;
    }
    if (has_motion) { AsterStatus s=aster_sdl_event(motion_host,&pending); if (s!=ASTER_OK) return s; }
    if (has_wheel) { AsterStatus s=aster_sdl_event(wheel_host,&pending_wheel); if (s!=ASTER_OK) return s; }
    for (size_t i=0;i<count;++i) {
        if (hosts[i] && hosts[i]->window && hosts[i]->resized) {
            hosts[i]->resized=false;
            AsterStatus s=resize(hosts[i]);
            if (s!=ASTER_OK) return s;
        }
    }
    return ASTER_OK;
}
AsterStatus aster_sdl_poll(AsterSDL *h, bool *activity)
{
    return aster_sdl_poll_multi(&h, 1, activity, NULL, NULL);
}
AsterStatus aster_sdl_present_regions(AsterSDL *h,const AsterPixelRect *areas,size_t count)
{
    if(!count || (h && h->metal_layer))return ASTER_OK;
    if(!areas || count>ASTER_VIEW_MAX_PRESENT_REGIONS)return ASTER_INVALID;
    SDL_Surface *surface=h->surface;SDL_Rect rects[ASTER_VIEW_MAX_PRESENT_REGIONS];
    AsterPixelRect full={0,0,h->width,h->height};
    if(surface->format->BitsPerPixel<8){areas=&full;count=1;}
    if(SDL_MUSTLOCK(surface) && SDL_LockSurface(surface)!=0)return ASTER_IO;
    AsterStatus status=ASTER_OK;
    for(size_t i=0;i<count;++i){
        AsterPixelRect r=areas[i];
        if(!r.width || !r.height || r.x>=h->width || r.y>=h->height ||
           r.width>h->width-r.x || r.height>h->height-r.y){status=ASTER_INVALID;break;}
        rects[i]=(SDL_Rect){(int)r.x,(int)r.y,(int)r.width,(int)r.height};
        const uint32_t *src=h->pixels+(size_t)r.y*h->width+r.x;
        unsigned char *dst=(unsigned char *)surface->pixels+(size_t)r.y*surface->pitch+(size_t)r.x*surface->format->BytesPerPixel;
        if(surface->format->format==SDL_PIXELFORMAT_ARGB8888){
            /* A subrectangle can start in the middle of a scanline. Copy only
             * its visible bytes, even when both buffers have the same pitch. */
            size_t bytes=(size_t)r.width*sizeof(*src);
            if(r.width==h->width && bytes==(size_t)surface->pitch)
                memcpy(dst,src,bytes*r.height);
            else for(uint32_t y=0;y<r.height;++y)
                memcpy(dst+(size_t)y*surface->pitch,src+(size_t)y*h->width,bytes);
        }else if(SDL_ConvertPixels(rects[i].w,rects[i].h,SDL_PIXELFORMAT_ARGB8888,src,(int)h->width*4,
           surface->format->format,dst,surface->pitch)!=0){status=ASTER_IO;break;}
    }
    if(SDL_MUSTLOCK(surface))SDL_UnlockSurface(surface);
    if(status==ASTER_OK && SDL_UpdateWindowSurfaceRects(h->window,rects,(int)count)!=0)status=ASTER_IO;
    return status;
}
AsterStatus aster_sdl_present_region(AsterSDL *h,AsterPixelRect r)
{return r.width && r.height?aster_sdl_present_regions(h,&r,1):ASTER_OK;}
AsterStatus aster_sdl_present(AsterSDL *h)
{ return aster_sdl_present_region(h,(AsterPixelRect){0,0,h->width,h->height}); }
AsterStatus aster_sdl_present_buffer(AsterSDL *h, const uint32_t *pixels)
{
    if (!h || !pixels) return ASTER_INVALID;
    uint32_t *saved=h->pixels;
    h->pixels=(uint32_t *)pixels;
    AsterStatus st=aster_sdl_present(h);
    h->pixels=saved;
    return st;
}
AsterDrawTarget aster_sdl_target(AsterSDL *h)
{
    if (h && h->metal_layer) return (AsterDrawTarget){NULL,h->width,h->height,0};
    return (AsterDrawTarget){h->pixels,h->width,h->height,h->width};
}
void aster_sdl_ime_rect(AsterSDL *h, int x, int y, int width, int height)
{ (void)h; SDL_Rect rect={x,y,width,height}; SDL_SetTextInputRect(&rect); }
void aster_sdl_ime_update(AsterSDL *h, const AsterImeState *state)
{
    if (!h || !h->window || !state) return;
    bool want=state->active && state->purpose!=ASTER_IME_PURPOSE_NONE;
    if (want!=h->text_input_active) {
        if (want) SDL_StartTextInput();
        else { SDL_StopTextInput(); h->composing=false; }
        h->text_input_active=want;
    }
    if (want && state->caret.height>0) {
        aster_sdl_ime_rect(h,(int)state->caret.x,(int)state->caret.y,
                           state->caret.width>1?(int)state->caret.width:1,(int)state->caret.height);
    }
}
