/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_OUTLINE_H
#define ASTER_TEXT_OUTLINE_H
#include "aster/text.h"
typedef struct {double left,top,right,bottom;bool empty;} TextInk;
typedef AsterStatus (*TextOutlineVisitor)(void *,AsterPathOp,const double[6]);
/* Unhinted outlines in layout coordinates, closed per contour. Borrowed
 * layout and text owner must survive the call; visitor cannot reenter text.
 * Passing no visitor measures exact glyph-curve bounds without path storage. */
AsterStatus text_layout_outline(AsterTextLayout *,TextOutlineVisitor,void *,TextInk *);
/* Font-coordinate baselines in CSS pixels, positive above alphabetic zero.
 * BASE is used when present. Canvas fallback uses normalized OS/2 typo em
 * proportions, 80% ascent for hanging, and negative descent for ideographic. */
typedef struct {double ascent,descent,em_over,em_under,hanging,ideographic,alphabetic;} TextBaselines;
AsterStatus text_font_baselines(AsterText *,uint32_t,float,const char *language,TextBaselines *);
#endif
