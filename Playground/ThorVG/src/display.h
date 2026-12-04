/*
 * Aster | A S T E R
 * Optional display host; software-only benchmarks compile without SDL.
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_DISPLAY_H
#define ASTER_DISPLAY_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { unsigned major, minor, patch; } DisplayVersion;
#if ASTER_HEADLESS_ONLY
typedef struct { int unused; } Display;
static Display display_open(unsigned w, unsigned h, int headless)
{
    (void)w; (void)h;
    if (!headless) { fputs("This binary requires --headless\n",stderr); exit(2); }
    return (Display){0};
}
static int present(Display *d, uint32_t *p, unsigned w) { (void)d; (void)p; (void)w; return 0; }
static void display_close(Display *d) { (void)d; }
static void display_title(Display *d, const char *title) { (void)d; (void)title; }
static void display_delay(void) {}
static DisplayVersion display_version(void) { return (DisplayVersion){0}; }
#else
#include <SDL.h>
typedef struct { SDL_Window *window; SDL_Renderer *renderer; SDL_Texture *texture; } Display;
static void sdl_check(int ok)
{
    if (!ok) { fprintf(stderr,"SDL: %s\n",SDL_GetError()); exit(2); }
}
static Display display_open(unsigned w, unsigned h, int headless)
{
    Display d={0};
    sdl_check(SDL_Init(headless ? SDL_INIT_TIMER : SDL_INIT_VIDEO | SDL_INIT_TIMER)==0);
    if (!headless) {
        d.window=SDL_CreateWindow("Aster / CPU Playground",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,(int)w,(int)h,0);
        sdl_check(d.window!=NULL);
        d.renderer=SDL_CreateRenderer(d.window,-1,SDL_RENDERER_SOFTWARE);
        sdl_check(d.renderer!=NULL);
        d.texture=SDL_CreateTexture(d.renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,(int)w,(int)h);
        sdl_check(d.texture!=NULL);
        SDL_SetTextureBlendMode(d.texture,SDL_BLENDMODE_NONE);
        SDL_RenderClear(d.renderer); SDL_RenderPresent(d.renderer);
    }
    return d;
}
static int present(Display *d, uint32_t *pixels, unsigned w)
{
    SDL_Event e; int running=1;
    while (SDL_PollEvent(&e))
        if (e.type==SDL_QUIT || (e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_ESCAPE)) running=0;
    if (d->texture) {
        sdl_check(SDL_UpdateTexture(d->texture,NULL,pixels,(int)w*4)==0);
        SDL_RenderClear(d->renderer); SDL_RenderCopy(d->renderer,d->texture,NULL,NULL); SDL_RenderPresent(d->renderer);
    }
    return running;
}
static void display_close(Display *d)
{
    SDL_DestroyTexture(d->texture); SDL_DestroyRenderer(d->renderer); SDL_DestroyWindow(d->window); SDL_Quit();
}
static void display_title(Display *d, const char *title) { SDL_SetWindowTitle(d->window,title); }
static void display_delay(void) { SDL_Delay(16); }
static DisplayVersion display_version(void)
{
    SDL_version v; SDL_GetVersion(&v); return (DisplayVersion){v.major,v.minor,v.patch};
}
#endif
#endif
