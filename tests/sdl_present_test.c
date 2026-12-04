/* Aster | Desktop dirty-region presentation | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sdl_host.h"
#include <string.h>

static int check_format(SDL_Window *window,Uint32 format)
{
    enum { W=32, H=24 };
    SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,W,H,SDL_BITSPERPIXEL(format),format);
    if(!surface)return 1;
    uint32_t source[W*H];
    for(size_t i=0;i<W*H;++i)source[i]=UINT32_C(0xff00ff00);
    AsterSDL host={.window=window,.surface=surface,.pixels=source,.width=W,.height=H};
    Uint32 red=SDL_MapRGB(surface->format,255,0,0),green=SDL_MapRGB(surface->format,0,255,0);
    const AsterPixelRect damage[]={{5,4,9,3},{28,9,1,6}};
    int failed=SDL_FillRect(surface,NULL,red)!=0 || aster_sdl_present_regions(&host,damage,2)!=ASTER_OK;
    for(int y=0;y<H && !failed;++y){
        const unsigned char *row=(const unsigned char *)surface->pixels+(size_t)y*surface->pitch;
        for(int x=0;x<W;++x){
            const unsigned char *p=row+x*surface->format->BytesPerPixel;
            Uint32 value;
            if(surface->format->BytesPerPixel==2){
                Uint16 pixel;memcpy(&pixel,p,sizeof(pixel));value=pixel;
            }else memcpy(&value,p,sizeof(value));
            bool inside=(x>=5 && x<14 && y>=4 && y<7) || (x==28 && y>=9 && y<15);
            if(value!=(inside?green:red)){
                fprintf(stderr,"unexpected pixel at %d,%d on %s\n",x,y,SDL_GetPixelFormatName(format));
                failed=1;
                break;
            }
        }
    }
    SDL_FreeSurface(surface);
    return failed;
}
int main(void)
{
    if(SDL_Init(SDL_INIT_VIDEO)!=0)return 1;
    SDL_Window *w=SDL_CreateWindow("Present",0,0,32,24,SDL_WINDOW_HIDDEN);
    int failed=!w || !SDL_GetWindowSurface(w);
    if(!failed)failed=check_format(w,SDL_PIXELFORMAT_ARGB8888) || check_format(w,SDL_PIXELFORMAT_RGB565);
    SDL_DestroyWindow(w);SDL_Quit();
    return failed;
}
