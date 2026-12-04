/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_WEB_FONTS_H
#define ASTER_VIEW_WEB_FONTS_H
#include "aster/view.h"
#include "font_registry.h"
typedef struct ViewWebFonts ViewWebFonts;
AsterStatus view_web_fonts_create(AsterView *,size_t download_limit,ViewWebFonts **);
/* Call after clearing old layouts, before computing new styles. */
AsterStatus view_web_fonts_sync(ViewWebFonts *);
void view_web_fonts_begin_pass(ViewWebFonts *,bool allow_local_demand);
void view_web_fonts_end_style(ViewWebFonts *);
bool view_web_fonts_needs_rebuild(const ViewWebFonts *);
uint64_t view_web_fonts_revision(const ViewWebFonts *);
AsterStatus view_font_request(void *,CssFontObject *);
AsterStatus view_font_match(void *,AsterStringView,AsterStringView,CssFontVisitor,void *);
void view_web_fonts_destroy(ViewWebFonts *);
#endif
