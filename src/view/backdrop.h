/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_BACKDROP_H
#define ASTER_VIEW_BACKDROP_H
#include "filter_layer.h"
#if BACKDROP_FILTER_ENABLE
AsterStatus view_backdrop(AsterView *,uint32_t,AsterDrawNode *scope,AsterDrawNode *coordinates,AsterDrawNode *destination,bool from_parent_group);
#endif
#endif
