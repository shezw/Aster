/* Aster | Presentation resources for the desktop host's isolated documents | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_RELATED_H
#define ASTER_VIEW_RELATED_H
#include "aster/view.h"
/* Private host contract. Only call on a fresh instance, on the source owner
 * thread. Dispose all related instances before replacing/destroying source. */
void view_share_presentation(Aster *member, AsterView *source);
#endif
