/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_FLOAT_LAYOUT_H
#define ASTER_VIEW_FLOAT_LAYOUT_H
#include "aster/aster.h"
typedef struct {double left,right,top,bottom;unsigned side;} ViewFloat;
typedef struct {ViewFloat *items;size_t count,capacity;} ViewFloatSpace;
typedef struct {double left,right,top;} ViewFloatBand;
double view_float_clear(const ViewFloatSpace *,size_t count,unsigned sides,double y);
ViewFloatBand view_float_band(const ViewFloatSpace *,double x,double width,double y,double height,double minimum);
AsterStatus view_float_add(Aster *,ViewFloatSpace *,ViewFloat);
#endif
