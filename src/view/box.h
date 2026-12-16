/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_BOX_H
#define ASTER_VIEW_BOX_H
#include "computed.h"
enum { VIEW_TOP,VIEW_RIGHT,VIEW_BOTTOM,VIEW_LEFT };
typedef struct {
    double content_width,content_height;
    double border[4],padding[4],margin[4];
    float scrollbar[4]; /* Reserved classic scrollbar/gutter insets (TOP, RIGHT, BOTTOM, LEFT). */
    bool height_definite;
} ViewBox;
static inline double view_box_outer_content_width(const ViewBox *box)
{ return box->content_width+(double)box->scrollbar[VIEW_LEFT]+(double)box->scrollbar[VIEW_RIGHT]; }
static inline double view_box_outer_content_height(const ViewBox *box)
{ return box->content_height+(double)box->scrollbar[VIEW_TOP]+(double)box->scrollbar[VIEW_BOTTOM]; }
/* Normal-flow block width fills its containing block; inline-block auto width
 * shrinks between intrinsic min/max content. Containing height is NAN when
 * indefinite. Intrinsic dimensions are content-box sizes, without margins. */
AsterStatus view_box_width(const CssComputed *,double containing_width,double containing_height,
    double min_content,double max_content,bool inline_block,bool containing_rtl,ViewBox *);
/* With auto <ratio> the fallback and a natural ratio both use content-box. */
double view_preferred_ratio(const CssComputed *,double natural,bool *use_border_box);
double view_ratio_size(double source,double ratio,bool to_width,double dx,double dy,bool border_box);
/* Complete height after laying out in-flow content. Width/padding are unchanged.
 * Definite height is available after view_box_width, even before children. */
void view_box_height(const CssComputed *,double containing_height,double content_height,ViewBox *);
double view_box_border_width(const ViewBox *);
double view_box_border_height(const ViewBox *);
#endif
