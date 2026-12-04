/* Aster | Desktop display host selection | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HOST_DISPLAY_H
#define ASTER_HOST_DISPLAY_H
#include "aster/view.h"
#include <stdio.h>
#include <time.h>
#ifdef ASTER_MEDITATION_ONLY
typedef struct {Aster *owner;FILE *record;bool quit,exposed,hidden;} HostDisplay;
#else
#include "sdl_host.h"
typedef AsterSDL HostDisplay;
#endif
static inline void host_sleep_ns(uint64_t ns)
{
    struct timespec t={(time_t)(ns/1000000000),(long)(ns%1000000000)};
    nanosleep(&t,NULL);
}
#endif
