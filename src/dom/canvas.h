/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_CANVAS_H
#define ASTER_DOM_CANVAS_H
#include "dom_internal.h"
#include "aster/gpu.h"
#include "../canvas/paint.h"
uint32_t dom_canvas_dimension(const AsterNode *,bool height);
AsterStatus dom_canvas_context(AsterNode *,CanvasPaint **);
AsterStatus dom_canvas_context_options(AsterNode *,CanvasContextOptions,CanvasPaint **);
void dom_canvas_attribute(AsterNode *,AsterNamespace,const char *);
void dom_canvas_changed(AsterNode *);

void dom_canvas_3d_mark_dirty(AsterNode *canvas_node);
void dom_canvas_3d_on_resize(AsterNode *canvas_node, uint32_t w, uint32_t h);
uint64_t dom_canvas_any_revision(const AsterNode *canvas_node);
bool dom_canvas_any_lost(const AsterNode *canvas_node);
bool dom_canvas_has_any_context(const AsterNode *canvas_node);
AsterStatus dom_canvas_any_snapshot(AsterNode *canvas_node, bool mark_composited, AsterBitmap **out_bitmap);
bool dom_canvas_3d_export_gpu_texture(AsterNode *canvas_node, bool mark_composited,
                                      AsterGpuExternalTextureDesc *out_ext);
#endif
