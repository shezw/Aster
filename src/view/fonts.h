/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_FONTS_H
#define ASTER_VIEW_FONTS_H
#include "computed.h"
#include "aster/text.h"
#include "../text/visibility.h"
typedef struct ViewFonts ViewFonts;
typedef enum { VIEW_FONT_NORMAL,VIEW_FONT_ITALIC,VIEW_FONT_OBLIQUE } ViewFontStyle;
typedef struct {AsterStringView text;bool resolved,blocked;} ViewFontCluster;
typedef struct {TextHiddenRange *ranges;size_t count,capacity;} ViewFontVisibility;
typedef struct {ViewFontCluster *clusters;size_t count;bool metrics,local_only;} ViewFontRequest;
typedef AsterStatus (*ViewFontsLookup)(void *,AsterStringView folded, double weight,ViewFontStyle,double angle,
    ViewFontRequest *,bool metrics,uint32_t *out,size_t capacity,size_t *count,bool *declared);
typedef bool (*ViewFontsPending)(void *,AsterStringView folded);
void view_fonts_set_lookup(ViewFonts *,ViewFontsLookup,void *);
void view_fonts_set_pending(ViewFonts *,ViewFontsPending);
void view_fonts_set_local_demand(ViewFonts *,bool enabled);
void view_fonts_invalidate_cache(ViewFonts *);
bool view_fonts_needs_demand(ViewFonts *,const CssComputed *);
AsterStatus view_font_fold(Aster *,AsterStringView,HtmlBuffer *);
double view_font_weight_distance(double wanted,double candidate);
double view_font_style_distance(ViewFontStyle wanted,double angle,ViewFontStyle candidate,double candidate_angle);
/* The text owner must outlive the catalog. Bind loaded host faces/aliases;
 * the application-font lookup supplies CSS resources separately. Generic aliases
 * are distinct from quoted family names with the same spelling. */
AsterStatus view_fonts_create(Aster *,AsterText *,ViewFonts **);
void view_fonts_destroy(ViewFonts *);
void view_fonts_trim_cache(ViewFonts *);
AsterStatus view_fonts_bind(ViewFonts *,uint32_t font,AsterStringView family,bool generic,
    double weight,ViewFontStyle style,double angle);
/* Output is ordered and deduplicated; capacity must cover loaded fonts. */
AsterStatus view_fonts_select(ViewFonts *,const CssComputed *,uint32_t *,size_t capacity,size_t *count);
bool view_fonts_has_resources(const ViewFonts *);
AsterStatus view_fonts_require_text(ViewFonts *,const CssComputed *,const char *,size_t);
AsterStatus view_fonts_text_visibility(ViewFonts *,const CssComputed *,const char *,size_t,ViewFontVisibility *,uint32_t offset);
void view_fonts_visibility_clear(ViewFonts *,ViewFontVisibility *);
AsterStatus view_fonts_layout(ViewFonts *,const CssComputed *,const char *,size_t,const AsterTextStyle *,AsterTextLayout **);
AsterStatus view_fonts_require_metrics(void *,const CssComputed *);
AsterStatus view_fonts_local_demand(void *,const CssComputed *,const char *,size_t);
AsterStatus view_fonts_resolve_clusters(ViewFonts *,uint32_t,ViewFontRequest *);
AsterStatus view_fonts_metrics(void *,const CssComputed *,CssFontMetrics *);
AsterStatus view_fonts_style(ViewFonts *,const CssComputed *,const char *language,
    uint32_t *fonts,size_t capacity,AsterTextStyle *);
#endif
