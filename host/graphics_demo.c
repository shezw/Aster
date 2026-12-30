/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "posix.h"
#include "sdl_host.h"
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
typedef struct {
    AsterGraphics *graphics; AsterText *text; AsterSDL *host;
    AsterDrawNode *marker, *status_node; AsterImage *status_image;
    AsterStatus error; size_t events; bool status_dirty;
    char status[512];
} Demo;
static AsterStatus label(Demo *d, const char *text, float x, float y, float size,
                         AsterDrawNode **node, AsterImage **image)
{
    AsterTextStyle style={.size=size,.max_width=740,.line_height=size*1.65f};
    AsterTextLayout *l=NULL; AsterStatus s=aster_text_layout(d->text,text,strlen(text),&style,&l);
    float ox=0,oy=0;
    if (s==ASTER_OK) s=aster_text_image(l,d->graphics,(AsterColor){240,244,255,255},image,&ox,&oy);
    aster_text_layout_destroy(l);
    if (s==ASTER_OK) s=aster_draw_image(d->graphics,*image,node);
    if (s==ASTER_OK) s=aster_draw_transform(*node,(AsterTransform){1,0,0,1,x+ox,y+oy});
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(d->graphics),*node);
    return s;
}
static AsterStatus scene(Demo *d)
{
    AsterPath *path; AsterDrawNode *panel;
    AsterStatus s=aster_path_create(d->graphics,&path);
    if (s==ASTER_OK) s=aster_path_round_rect(path,16,14,768,450,18);
    AsterColorStop stops[]={{0,{38,47,70,255}},{1,{22,29,46,255}}};
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_LINEAR,.x1=0,.y1=0,.x2=800,.y2=480,.stops=stops,.stop_count=2}};
    if (s==ASTER_OK) s=aster_draw_path(d->graphics,path,&style,&panel);
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(d->graphics),panel);
    AsterDrawNode *text_node; AsterImage *text_image;
    if (s==ASTER_OK) s=label(d,"Aster · shared CPU graphics\n中文应用 · 你好世界\nمرحبا بالعالم 123 — العربية\nनमस्ते दुनिया\ne\xcc\x81 · naïve · fi ffi",35,25,24,&text_node,&text_image);
    if (s==ASTER_OK) s=label(d,"Move / click / type here · Esc closes the window",35,300,18,&text_node,&text_image);
    if (s==ASTER_OK) s=aster_path_create(d->graphics,&path);
    if (s==ASTER_OK) s=aster_path_round_rect(path,-8,-8,16,16,8);
    style=(AsterPathStyle){.fill={.kind=ASTER_BRUSH_SOLID,.color={255,180,60,255}}};
    if (s==ASTER_OK) s=aster_draw_path(d->graphics,path,&style,&d->marker);
    if (s==ASTER_OK) s=aster_draw_transform(d->marker,(AsterTransform){1,0,0,1,740,40});
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(d->graphics),d->marker);
    return s;
}
static void input(Aster *a, const AsterInput *e, void *context)
{
    (void)a; Demo *d=context; ++d->events;
    if (e->type<=ASTER_POINTER_CANCEL) d->error=aster_draw_transform(d->marker,(AsterTransform){1,0,0,1,e->x,e->y});
    if (e->type==ASTER_KEY_DOWN && !strcmp(e->key,"Escape")) d->host->quit=true;
    if (e->type==ASTER_TEXT_INPUT || e->type==ASTER_COMPOSITION_UPDATE || e->type==ASTER_COMPOSITION_END) {
        size_t length=e->text_length;
        if (length>sizeof(d->status)-1) {
            length=sizeof(d->status)-1;
            while (length && ((unsigned char)e->text[length]&0xc0)==0x80) --length;
        }
        memcpy(d->status,e->text,length); d->status[length]=0; d->status_dirty=true;
    }
}
static AsterStatus replay(Demo *d, const char *path)
{
    FILE *file=fopen(path,"rb"); if (!file) return ASTER_IO;
    uint8_t *data=malloc(156+65536); if (!data) { fclose(file); return ASTER_NOMEM; }
    AsterStatus s=ASTER_OK;
    for (;;) {
        size_t got=fread(data,1,156,file);
        if (!got && feof(file)) break;
        if (got!=156) { s=ASTER_CORRUPT; break; }
        uint32_t bytes=(uint32_t)data[4]|((uint32_t)data[5]<<8)|((uint32_t)data[6]<<16)|((uint32_t)data[7]<<24);
        if (bytes<156 || bytes>156+65536) { s=ASTER_CORRUPT; break; }
        if (fread(data+156,1,bytes-156,file)!=bytes-156) { s=ASTER_CORRUPT; break; }
        AsterInput e; size_t used; s=aster_input_decode(data,bytes,&e,&used);
        if (s==ASTER_OK) s=aster_input_post(d->host->owner,&e);
        if (s==ASTER_OK) s=aster_pump(d->host->owner,64,NULL);
        if (s!=ASTER_OK) break;
    }
    if (ferror(file)) s=ASTER_IO;
    free(data); fclose(file); return s;
}
int main(int argc, char **argv)
{
    const char *app=NULL,*record=NULL,*replay_path=NULL; unsigned frames=0;
    AsterBackend backend=aster_backend_compiled(ASTER_ROMAN)?ASTER_ROMAN:
        aster_backend_compiled(ASTER_CAIRO)?ASTER_CAIRO:
        aster_backend_compiled(ASTER_THORVG)?ASTER_THORVG:ASTER_GPU;
    for (int i=1;i<argc;++i) {
        if (!strcmp(argv[i],"--app") && i+1<argc) app=argv[++i];
        else if (!strcmp(argv[i],"--backend") && i+1<argc) {
            const char *name=argv[++i];
            if (!strcmp(name,"roman")) backend=ASTER_ROMAN;
            else if (!strcmp(name,"cairo")) backend=ASTER_CAIRO;
            else if (!strcmp(name,"thorvg")) backend=ASTER_THORVG;
            else if (!strcmp(name,"gpu")) backend=ASTER_GPU;
            else return 2;
        } else if (!strcmp(argv[i],"--frames") && i+1<argc) frames=(unsigned)strtoul(argv[++i],NULL,10);
        else if (!strcmp(argv[i],"--record") && i+1<argc) record=argv[++i];
        else if (!strcmp(argv[i],"--replay") && i+1<argc) replay_path=argv[++i];
        else { fprintf(stderr,"usage: aster_graphics_demo --app assets-directory|app.astp [--backend roman|cairo|thorvg|gpu] [--frames N] [--record events.ainp] [--replay events.ainp]\n"); return 2; }
    }
    if (!app) return 2;
    AsterConfig config; aster_config_init(&config); config.platform=aster_posix_platform();
    Aster *a=NULL; AsterSDL host={0}; Demo demo={.host=&host};
    AsterStatus s=aster_create(&config,&a);
    if (s==ASTER_OK) s=aster_mount(a,app);
    if (s==ASTER_OK) s=aster_graphics_create(a,backend,&demo.graphics);
    if (s==ASTER_OK) s=aster_text_create(a,64*1024,&demo.text);
    const char *fonts[]={"NotoSans-Regular.ttf","NotoNaskhArabic-Regular.ttf","NotoSansDevanagari-Regular.ttf","NotoSansCJKsc-Regular.otf"};
    for (size_t i=0;s==ASTER_OK && i<4;++i) s=aster_text_add_font(demo.text,fonts[i],NULL);
    if (s==ASTER_OK) s=aster_sdl_create(&host,a,800,480);
    if (s==ASTER_OK && record) { host.record=fopen(record,"wb"); if (!host.record) s=ASTER_IO; }
    if (s==ASTER_OK) s=scene(&demo);
    if (s==ASTER_OK) s=aster_input_handler(a,input,&demo);
    if (s==ASTER_OK && replay_path) s=replay(&demo,replay_path);
    unsigned shown=0; uint32_t *last_target=NULL;
    aster_sdl_ime_rect(&host,35,365,700,35);
    while (s==ASTER_OK && !host.quit && (!frames || shown<frames)) {
        bool activity; s=aster_sdl_poll(&host,&activity); if (s!=ASTER_OK) break;
        if (host.pixels!=last_target) {
            s=aster_graphics_target(demo.graphics,aster_sdl_target(&host)); last_target=host.pixels; activity=true;
            if (s!=ASTER_OK) break;
        }
        s=aster_pump(a,256,NULL); if (s!=ASTER_OK) break;
        if (demo.error!=ASTER_OK) { s=demo.error; break; }
        if (demo.status_dirty) {
            if (demo.status_node) aster_draw_destroy(demo.status_node);
            if (demo.status_image) aster_image_destroy(demo.status_image);
            demo.status_node=NULL; demo.status_image=NULL;
            s=label(&demo,demo.status,35,360,24,&demo.status_node,&demo.status_image);
            if (s!=ASTER_OK) break;
            demo.status_dirty=false; activity=true;
        }
        if (s==ASTER_OK && (activity || !shown || frames)) {
            s=aster_draw_transform(aster_graphics_root(demo.graphics),(AsterTransform){host.device_pixel_ratio,0,0,host.device_pixel_ratio,0,0});
            if(s==ASTER_OK)s=aster_graphics_render(demo.graphics,(AsterColor){12,17,28,255});
            if (s==ASTER_OK) s=aster_sdl_present(&host);
            ++shown;
        }
        SDL_Delay(10);
    }
    AsterMemoryStats stats=aster_memory_stats(a); struct rusage usage={0}; getrusage(RUSAGE_SELF,&usage);
    size_t rss=(size_t)usage.ru_maxrss;
#ifndef __APPLE__
    rss*=1024;
#endif
    printf("status=%s backend=%d video=%s frames=%u input_events=%zu heap_peak=%zu heap_live=%zu external_target=%zu rss_peak=%zu\n",
        aster_status_string(s),backend,SDL_GetCurrentVideoDriver()?SDL_GetCurrentVideoDriver():"unavailable",
        shown,demo.events,stats.peak_bytes,stats.live_bytes,(size_t)host.width*host.height*4,rss);
    if (s!=ASTER_OK) fprintf(stderr,"Aster: %s; SDL: %s\n",aster_status_string(s),SDL_GetError());
    aster_destroy(a); aster_sdl_destroy(&host);
    return s==ASTER_OK ? 0 : 1;
}
