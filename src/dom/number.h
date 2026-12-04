/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_NUMBER_H
#define ASTER_DOM_NUMBER_H
#include "edit.h"
/* HTML syntax is checked separately from binary64 conversion. The input need
 * not be NUL terminated; long numeric strings use budgeted temporary storage. */
AsterStatus dom_number_parse(Aster *,AsterStringView,bool strict,double *,bool *valid);
typedef struct { double maximum, value, position; } DomProgress;
AsterStatus dom_progress_maximum(AsterNode *, double *);
AsterStatus dom_progress_values(AsterNode *, DomProgress *);
size_t dom_number_format(double,char out[32]);
typedef struct { double minimum,maximum,step,base;bool has_min,has_max,any; } DomNumberConstraints;
bool dom_temporal_type(DomInputType);
AsterStatus dom_temporal_get(AsterNode *,DomInputType,bool as_date,double *);
AsterStatus dom_temporal_set(AsterNode *,DomInputType,bool as_date,double);
AsterStatus dom_temporal_constraints(AsterNode *,DomInputType,bool stepping,DomNumberConstraints *);
AsterStatus dom_number_constraints(AsterNode *,DomNumberConstraints *);
AsterStatus dom_number_edit_value(AsterNode *,AsterStringView,HtmlBuffer *);
AsterStatus dom_number_sanitize(AsterNode *,const char *,size_t,HtmlBuffer *);
AsterStatus dom_number_get(AsterNode *,double *);
AsterStatus dom_number_set(AsterNode *,double);
bool dom_number_on_step(double,const DomNumberConstraints *,bool real_step);
AsterStatus dom_number_ui_step(AsterNode *,bool down,double *,bool *apply);
AsterStatus dom_number_step(AsterNode *,int32_t,bool down);
AsterStatus dom_number_step_value(AsterNode *,int32_t,bool down,double *,bool *apply);
#endif
