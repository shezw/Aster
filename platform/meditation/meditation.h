/* Aster | Meditation memory display | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_MEDITATION_H
#define ASTER_MEDITATION_H
#include "aster/graphics.h"

/* Initialize target to zero. Resize preserves the old surface on failure. */
AsterStatus aster_meditation_resize(AsterDrawTarget *target,uint32_t width,uint32_t height);
void aster_meditation_close(AsterDrawTarget *target);
typedef bool (*AsterMeditationWrite)(void *context,const void *bytes,size_t count);
AsterStatus aster_meditation_png(AsterDrawTarget target,AsterMeditationWrite write,void *context);
#endif
