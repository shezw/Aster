/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "scene.h"
#include "element.h"
#include "shape.h"
void svg_scene_reset(SvgScene *s)
{
    if(!s)return;
    for(size_t i=0;i<s->count;++i){svg_geometry_free(&s->nodes[i].geometry);aster_node_release(s->nodes[i].node);}
    s->count=0;
}
void svg_scene_free(SvgScene *s)
{if(s){svg_scene_reset(s);svg_path_cache_free(s->owner,s->path_cache);s->path_cache=NULL;aster_free(s->owner,s->nodes);s->nodes=NULL;s->capacity=0;}}
AsterStatus svg_scene_append(SvgScene *s,AsterNode *node,const AsterNode *host,uint32_t parent,uint32_t view_index,uint32_t *out)
{
    if(s->count==65536)return ASTER_LIMIT;
    if(s->count==s->capacity){size_t capacity=s->capacity?s->capacity*2:16;
        SvgSceneNode *nodes=aster_reallocate(s->owner,s->nodes,capacity*sizeof(*nodes));if(!nodes)return ASTER_NOMEM;
        s->nodes=nodes;s->capacity=capacity;}
    AsterStatus status=aster_node_retain(node);if(status!=ASTER_OK)return status;
    *out=(uint32_t)s->count++;s->nodes[*out]=(SvgSceneNode){.node=node,.instance_host=host,.parent=parent,.end=*out+1,.view_index=view_index,
        .group=SVG_IDENTITY,.viewport=SVG_IDENTITY,.physical=SVG_IDENTITY,.viewport_active=true};return ASTER_OK;
}
SvgMatrix svg_scene_local_matrix(const SvgSceneNode *n)
{
    SvgMatrix m=svg_matrix_multiply(n->group,n->viewport);
    if(svg_element(n->node,"use")){m.e-=m.a*n->use_x+m.c*n->use_y;m.f-=m.b*n->use_x+m.d*n->use_y;}
    return m;
}
void svg_scene_finish(SvgScene *s,uint32_t index,SvgGeometry *geometry)
{
    SvgSceneNode *n=&s->nodes[index];n->end=(uint32_t)s->count;
    if(geometry){n->geometry=*geometry;*geometry=(SvgGeometry){0};n->contributes=n->geometry.count!=0;}
    else{
        for(uint32_t child=index+1;child<n->end;child=s->nodes[child].end){
            const SvgSceneNode *c=&s->nodes[child];if(c->contributes)n->bounds=svg_bounds_union(n->bounds,svg_bounds_transform(c->bounds,svg_scene_local_matrix(c)));}
        if(svg_element(n->node,"use") && n->bounds.valid){n->bounds.x+=n->use_x;n->bounds.y+=n->use_y;}
        n->contributes=n->bounds.valid && n->viewport_active;
    }
}
void svg_scene_matrices(SvgScene *s,uint32_t first)
{
    for(size_t i=first;i<s->count;++i){SvgSceneNode *n=&s->nodes[i];
        n->physical=svg_matrix_multiply(n->group,n->viewport);
        if(n->parent!=UINT32_MAX)n->physical=svg_matrix_multiply(s->nodes[n->parent].physical,n->physical);}
}
SvgMatrix svg_scene_query_matrix(const SvgSceneNode *n)
{
    SvgMatrix m=n->physical;
    if(svg_element(n->node,"use")){m.e-=m.a*n->use_x+m.c*n->use_y;m.f-=m.b*n->use_x+m.d*n->use_y;}
    return m;
}
