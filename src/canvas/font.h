/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_FONT_H
#define ASTER_CANVAS_FONT_H
#include "paint.h"
/* Immutable resolved font. The producer supplies the value destructor so the
 * paint state can own it without depending on CSS, DOM, JS or a text backend. */
struct CanvasFont {
    Aster *owner;
    size_t references,length;
    void *value;
    void (*destroy)(void *);
    char name[];
};
/* Adopts value only on success. */
AsterStatus canvas_font_create(Aster *,const char *,size_t,void *,void (*)(void *),CanvasFont **);
void canvas_font_retain(CanvasFont *);
void canvas_font_release(CanvasFont *);
#endif
