/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_SCENE_H
#define ASTER_SVG_SCENE_H
#include "geometry.h"
#include "../dom/dom_internal.h"
/* Order matches the pointer-events keyword registry. Only compact geometric
 * metrics are retained, never an instance's full computed style. */
typedef enum {SVG_POINTER_AUTO,SVG_POINTER_NONE,SVG_POINTER_BOX,SVG_POINTER_VISIBLE_PAINTED,
    SVG_POINTER_VISIBLE_FILL,SVG_POINTER_VISIBLE_STROKE,SVG_POINTER_VISIBLE,
    SVG_POINTER_PAINTED,SVG_POINTER_FILL,SVG_POINTER_STROKE,SVG_POINTER_ALL} SvgPointerPolicy;
typedef struct {float width,miter;uint8_t rule,cap,join,policy;bool visible,fill,stroke;} SvgHitStyle;
typedef struct {
    AsterNode *node;const AsterNode *instance_host;
    uint32_t parent,end,view_index;
    SvgMatrix group,viewport,physical;
    SvgBounds bounds;
    SvgGeometry geometry;
    SvgHitStyle hit;
    AsterDrawNode *draw; /* Borrowed until the view's next graphics reset. */
    double reference_width,reference_height,use_x,use_y;
    bool contributes,viewport_active,hit_seen;
} SvgSceneNode;
typedef struct SvgScene {Aster *owner;SvgSceneNode *nodes;size_t count,capacity;void *path_cache;} SvgScene;
void svg_path_cache_free(Aster *,void *);
/* Scene holds DOM references and owns parsed paths. Styles remain in the
 * document cache. The borrowed common draw handle provides geometric clips;
 * no backend objects or raster surfaces are owned by the scene. */
void svg_scene_reset(SvgScene *);
void svg_scene_free(SvgScene *);
AsterStatus svg_scene_append(SvgScene *,AsterNode *,const AsterNode *host,uint32_t parent,uint32_t view_index,uint32_t *);
void svg_scene_finish(SvgScene *,uint32_t,SvgGeometry *);
void svg_scene_matrices(SvgScene *,uint32_t first);
SvgMatrix svg_scene_local_matrix(const SvgSceneNode *);
SvgMatrix svg_scene_query_matrix(const SvgSceneNode *);
#endif
