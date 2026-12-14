/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SDL_HOST_H
#define ASTER_SDL_HOST_H
/* Private desktop host header: SDL never crosses the public Aster API. */
#include "aster/graphics.h"
#include "aster/input.h"
#include "aster/view.h"
#include <SDL.h>
#include <stdio.h>
typedef struct {
    SDL_Window *window;
    SDL_Surface *surface;
    void *metal_view;
    void *metal_layer;
    Aster *owner;
    uint32_t *pixels, width, height;
    uint32_t logical_width,logical_height;
    double device_pixel_ratio;
    AsterScreenInfo screen;
    uint64_t next_pointer;
    uint32_t mouse_buttons, modifiers;
    float mouse_x, mouse_y;
    struct { SDL_TouchID device; SDL_FingerID finger; uint64_t id; float x,y; bool active; } touches[32];
    FILE *record;
    bool composing, quit, resized, exposed, hidden, text_input_active;
} AsterSDL;
/* Query native backing metrics before constructing the runtime. */
AsterStatus aster_sdl_open(AsterSDL *,uint32_t width,uint32_t height);
AsterStatus aster_sdl_open_metal(AsterSDL *,uint32_t width,uint32_t height);
AsterStatus aster_sdl_open_secondary(AsterSDL *,const char *title,int x,int y,uint32_t width,uint32_t height);
AsterStatus aster_sdl_create(AsterSDL *host, Aster *owner, uint32_t width, uint32_t height);
void aster_sdl_destroy(AsterSDL *host);
void aster_sdl_close_secondary(AsterSDL *host);
AsterStatus aster_sdl_resize_window(AsterSDL *,uint32_t width,uint32_t height);
typedef bool (*AsterSDLPreEventFilter)(void *context, const SDL_Event *event);
AsterStatus aster_sdl_poll(AsterSDL *host, bool *activity);
AsterStatus aster_sdl_poll_multi(AsterSDL **hosts, size_t count, bool *activity,
                                 AsterSDLPreEventFilter filter, void *filter_ctx);
AsterStatus aster_sdl_present(AsterSDL *host);
AsterStatus aster_sdl_present_buffer(AsterSDL *host, const uint32_t *pixels);
AsterStatus aster_sdl_present_regions(AsterSDL *,const AsterPixelRect *,size_t);
AsterStatus aster_sdl_present_region(AsterSDL *,AsterPixelRect);
AsterDrawTarget aster_sdl_target(AsterSDL *host);
void aster_sdl_ime_rect(AsterSDL *host, int x, int y, int width, int height);
void aster_sdl_ime_update(AsterSDL *host, const AsterImeState *state);
/* The same translator is exercised by synthetic SDL event tests. */
AsterStatus aster_sdl_event(AsterSDL *host, const SDL_Event *event);
#endif
