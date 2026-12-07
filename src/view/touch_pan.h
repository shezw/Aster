/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_TOUCH_PAN_H
#define ASTER_VIEW_TOUCH_PAN_H
#include "view_internal.h"

typedef struct ViewPanConstraint ViewPanConstraint;
typedef struct {
    double x,y;
    uint64_t time_ns;
} ViewPanSample;
enum { VIEW_PAN_SAMPLES = 8 };
typedef struct {
    ViewPanConstraint *constraints;
    AsterNode *container;
    ViewScrollEvent *end;
    float start_x,start_y,last_x,last_y;
    unsigned axis;
    bool armed,claimed,moved;
    ViewPanSample samples[VIEW_PAN_SAMPLES];
    unsigned sample_head,sample_count;
} ViewPan;

ViewPan *view_input_pan_owner(AsterView *,AsterNode *);
AsterStatus view_pan_prepare(AsterView *,ViewPan *,AsterNode *,const AsterInput *);
AsterNode *view_pan_choose(AsterView *,ViewPan *,AsterNode *,const AsterInput *);
AsterStatus view_pan_drag(AsterView *,ViewPan *,const AsterInput *);
void view_pan_finish(AsterView *,ViewPan *,bool notify);
#endif
