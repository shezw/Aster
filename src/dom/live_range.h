/* Aster | Live DOM boundary points | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_LIVE_RANGE_H
#define ASTER_DOM_LIVE_RANGE_H
#include "dom_internal.h"
typedef struct DomLiveRange {
    struct DomLiveRange *next, *prev;
    Aster *owner;
    AsterDocument *selection_document;
    unsigned references;
    DomPoint start, end;
} DomLiveRange;
uint32_t dom_point_length(const AsterNode *);
uint32_t dom_node_index(const AsterNode *);
AsterNode *dom_point_root(AsterNode *);
AsterNode *dom_common_container(AsterNode *,AsterNode *);
/* Both boundary points must belong to the same tree. */
int dom_point_order(DomPoint,DomPoint);
DomLiveRange *dom_range_new(AsterDocument *);
void dom_range_free(DomLiveRange *);
void dom_selection_use(AsterDocument *,DomLiveRange *,bool backward);
AsterStatus dom_selection_points(AsterDocument *,DomPoint anchor,DomPoint focus);
void dom_selection_changed(AsterDocument *);
void dom_range_assign(DomLiveRange *,DomPoint start,DomPoint end);
void dom_range_set(DomLiveRange *,bool end,DomPoint);
typedef enum { DOM_RANGE_DELETE, DOM_RANGE_EXTRACT, DOM_RANGE_COPY } DomRangeContents;
typedef void (*DomRangeCloneHook)(void *,AsterNode *);
AsterStatus dom_range_contents(DomLiveRange *,DomRangeContents,AsterNode *fragment,DomRangeCloneHook,void *);
AsterStatus dom_range_text(const DomLiveRange *,HtmlBuffer *);
void dom_ranges_remove(AsterNode *);
void dom_ranges_insert(AsterNode *parent,AsterNode *before);
void dom_ranges_text(AsterNode *,uint32_t offset,uint32_t removed,uint32_t added);
void dom_ranges_merge(AsterNode *previous,AsterNode *removed,uint32_t offset);
void dom_ranges_split(AsterNode *old,AsterNode *tail,uint32_t offset);
void dom_commit_data(AsterNode *,HtmlBuffer *,uint32_t offset,uint32_t removed,uint32_t added);
#endif
