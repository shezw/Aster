/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_SCROLLBAR_H
#define ASTER_VIEW_SCROLLBAR_H
#include "view_internal.h"
typedef struct {
    AsterRect track;
    double thumb_length,travel,position,minimum,maximum,page;
} ViewScrollbar;

bool view_scrollbar_axis(const AsterView *,uint32_t,unsigned,double *,double *);
bool view_scrollbar_element_classic(const AsterView *,uint32_t);
double view_scrollbar_classic_intrinsic_width(const AsterView *,uint32_t);
unsigned view_scrollbar_width(const AsterView *,uint32_t);
void view_scrollbar_ranges(const AsterView *,uint32_t,float out[2]);
void view_scrollbar_layout_changed(AsterView *);
bool view_scrollbar_geometry(const AsterView *,uint32_t,unsigned,ViewScrollbar *);
bool view_scrollbar_hit(const AsterView *,uint32_t,double,double,unsigned *,double *);
AsterStatus view_scrollbar_paint(AsterView *,uint32_t,AsterDrawNode *);
AsterStatus view_scrollbar_transform(const AsterView *,uint32_t,unsigned,AsterDrawNode *);
AsterStatus view_scrollbar_bind(AsterView *,uint32_t,unsigned,AsterDrawNode *);
#endif
