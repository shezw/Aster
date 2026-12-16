/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include <math.h>
#include <string.h>
bool aster_clip_simple(const AsterClip *clip,AsterPath **path,AsterFillRule *rule,AsterTransform *matrix)
{
    *matrix=ASTER_TRANSFORM_IDENTITY;
    while(clip->kind!=ASTER_CLIP_PATH_NODE){
        if(clip->count!=1)return false;
        if(clip->kind==ASTER_CLIP_TRANSFORM_NODE){AsterTransform a=*matrix,b=clip->transform;
            *matrix=(AsterTransform){a.a*b.a+a.c*b.b,a.b*b.a+a.d*b.b,a.a*b.c+a.c*b.d,a.b*b.c+a.d*b.d,a.a*b.e+a.c*b.f+a.e,a.b*b.e+a.d*b.f+a.f};}
        clip=clip->children[0];
    }
    *path=clip->path;*rule=clip->rule;return true;
}
static AsterStatus create(AsterGraphics *g,AsterClipKind kind,AsterClip *const *children,size_t count,AsterClip **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;if(!g || (count && !children))return ASTER_INVALID;
    if(count>65535 || count>SIZE_MAX/sizeof(*children))return ASTER_LIMIT;
    size_t work=1;unsigned depth=1;
    for(size_t i=0;i<count;++i){AsterClip *c=children[i];if(!c || c->graphics!=g)return ASTER_INVALID;
        if(c->depth>=64 || c->work>65536-work)return ASTER_LIMIT;work+=c->work;if(c->depth+1>depth)depth=c->depth+1;}
    AsterClip *clip=aster_allocate(g->owner,sizeof(*clip));if(!clip)return ASTER_NOMEM;
    AsterClip **copy=count?aster_allocate(g->owner,count*sizeof(*copy)):NULL;
    if(count && !copy){aster_free(g->owner,clip);return ASTER_NOMEM;}
    if(count)memcpy(copy,children,count*sizeof(*copy));
    *clip=(AsterClip){.next=g->clips,.graphics=g,.kind=kind,.children=copy,.count=count,.work=work,.depth=depth,.transform=ASTER_TRANSFORM_IDENTITY};
    for(size_t i=0;i<count;++i)children[i]->users++;
    g->clips=clip;*out=clip;return ASTER_OK;
}
AsterStatus aster_clip_path(AsterGraphics *g,AsterPath *path,AsterFillRule rule,AsterClip **out)
{
    if(out)*out=NULL;if(!g || !path || path->graphics!=g || (unsigned)rule>ASTER_FILL_EVENODD)return ASTER_INVALID;
    AsterStatus status=create(g,ASTER_CLIP_PATH_NODE,NULL,0,out);
    if(status==ASTER_OK){(*out)->path=path;(*out)->rule=rule;path->users++;}return status;
}
AsterStatus aster_clip_combine(AsterGraphics *g,AsterClipOperation operation,AsterClip *const *children,size_t count,AsterClip **out)
{
    if(out)*out=NULL;if((unsigned)operation>ASTER_CLIP_INTERSECTION)return ASTER_INVALID;
    return create(g,operation==ASTER_CLIP_UNION?ASTER_CLIP_UNION_NODE:ASTER_CLIP_INTERSECTION_NODE,children,count,out);
}
AsterStatus aster_clip_transform(AsterClip *child,AsterTransform m,AsterClip **out)
{
    if(out)*out=NULL;if(!child || !isfinite(m.a)||!isfinite(m.b)||!isfinite(m.c)||!isfinite(m.d)||!isfinite(m.e)||!isfinite(m.f))return ASTER_INVALID;
    AsterStatus status=create(child->graphics,ASTER_CLIP_TRANSFORM_NODE,&child,1,out);if(status==ASTER_OK)(*out)->transform=m;return status;
}
AsterStatus aster_clip_destroy(AsterClip *clip)
{
    if(!clip)return ASTER_OK;if(clip->users)return ASTER_BUSY;AsterGraphics *g=clip->graphics;AsterClip **link=&g->clips;
    while(*link!=clip)link=&(*link)->next;*link=clip->next;
    if(clip->path)clip->path->users--;for(size_t i=0;i<clip->count;++i)clip->children[i]->users--;
    aster_free(g->owner,clip->children);aster_free(g->owner,clip);return ASTER_OK;
}
void aster_clip_release_tree(AsterClip *clip)
{
    if(!clip || clip->users)return;
    AsterGraphics *g=clip->graphics;
    AsterPath *path=clip->path;
    AsterClip **children=clip->children;
    size_t count=clip->count;
    AsterClip **link=&g->clips;
    while(*link!=clip)link=&(*link)->next;
    *link=clip->next;
    if(path)path->users--;
    aster_free(g->owner,clip);
    if(path && !path->users)(void)aster_path_destroy(path);
    for(size_t i=0;i<count;++i){
        if(!--children[i]->users)aster_clip_release_tree(children[i]);
    }
    aster_free(g->owner,children);
}
AsterStatus aster_draw_clip_region(AsterDrawNode *n,AsterClip *clip)
{
    if(!n || (clip && clip->graphics!=n->graphics))return ASTER_INVALID;
    if(n->clip)n->clip->users--;n->clip=NULL;
    if(n->clip_region)n->clip_region->users--;n->clip_region=clip;if(clip)clip->users++;
    n->revision++;aster_draw_invalidate_bounds(n);return ASTER_OK;
}
