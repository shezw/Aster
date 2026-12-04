/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_TEXT_SHADOW_H
#define ASTER_VIEW_TEXT_SHADOW_H
#include "view_internal.h"
bool view_text_shadow_visible(const AsterView *,const ViewPaintItem *,AsterRect visible);
AsterStatus view_text_shadow_paragraph(AsterView *,const ViewPaintItem *,AsterDrawNode *);
AsterStatus view_text_shadow_label(AsterView *,uint32_t,const CssComputed *,AsterDrawNode *,AsterTextLayout *,AsterRect clip,double x,double y);
AsterStatus view_text_shadow_colors(AsterView *);
void view_text_shadow_clear(AsterView *);
#endif
