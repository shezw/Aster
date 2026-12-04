/* Aster | Retained paint content | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_LAYER_CONTENT_H
#define ASTER_LAYER_CONTENT_H
#include "view_internal.h"
#include "../graphics/gfx_internal.h"
typedef struct {
    uint64_t signature;
    AsterRect bounds;
} LayerMark;
typedef struct {
    LayerMark *marks;
    size_t count;
    uint64_t generation,revision;
} LayerContent;
typedef struct { AsterRect rects[8]; unsigned count; } LayerChanges;
bool view_layer_changes(AsterView *,AsterDrawNode *,LayerContent *,LayerChanges *);
#endif
