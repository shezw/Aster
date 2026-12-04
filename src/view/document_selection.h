/* Aster | Text selection in shaped document paragraphs | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_DOCUMENT_SELECTION_H
#define ASTER_VIEW_DOCUMENT_SELECTION_H
#include "view_internal.h"
#include "live_range.h"
#include "../text/visibility.h"
typedef struct {
    uint32_t node, byte, end_byte, units, end_units;
} ViewTextOffset;
typedef struct ViewSelectionMap {
    ViewTextOffset *offsets;
    size_t count,capacity;
    AsterTextLayout *layout;
} ViewSelectionMap;
AsterStatus view_selection_record(AsterView *,ViewSelectionMap *,uint32_t node,uint32_t byte,uint32_t end,uint32_t from,uint32_t to);
AsterStatus view_selection_prepare(AsterView *,ViewParagraph *);
void view_selection_map_free(AsterView *,ViewSelectionMap *);
AsterStatus view_caret_point(void *,double,double,DomPoint *);
AsterStatus view_prepare_caret_map(AsterView *,ViewParagraph *);
bool view_text_byte_range(ViewParagraph *,uint32_t node,uint32_t start,uint32_t end,uint32_t *first,uint32_t *last);
AsterStatus view_range_rects(void *,DomPoint,DomPoint,AsterStatus (*)(void *,const double[4]),void *);
AsterStatus view_caret_geometry(void *,DomPoint,AsterRect *);
AsterStatus view_selection_pointer(AsterView *,AsterNode *,const AsterInput *,bool extend,bool *tracking);
typedef struct {
    AsterRect local[4],*rects;
    size_t count,capacity;
    AsterColor foreground;
} ViewSelectionInk;
AsterStatus view_selection_background(AsterView *,const ViewPaintItem *,AsterDrawNode *,ViewSelectionInk *);
void view_document_selection_changed(void *);
#endif
