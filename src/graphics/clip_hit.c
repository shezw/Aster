/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "path_hit.h"
#include <math.h>
static AsterStatus contains(const AsterClip *clip,double x,double y,double tolerance,size_t *work,bool *out)
{
    *out=false;if(!*work)return ASTER_LIMIT;--*work;
    if(clip->kind==ASTER_CLIP_PATH_NODE){
        AsterPathStyle style={.rule=clip->rule};bool stroke;
        return aster_path_geometry_hit_bounded(clip->path->commands,clip->path->count,&style,x,y,tolerance,work,out,&stroke);
    }
    if(clip->kind==ASTER_CLIP_TRANSFORM_NODE){
        AsterTransform m=clip->transform;double det=(double)m.a*m.d-(double)m.b*m.c;
        if(!det)return ASTER_OK;
        double px=x-m.e,py=y-m.f,lx=(m.d*px-m.c*py)/det,ly=(m.a*py-m.b*px)/det;
        /* Frobenius norm bounds the maximum singular value. Thus the local
         * flattening error cannot grow past the caller's device tolerance. */
        double norm=hypot(hypot(m.a,m.b),hypot(m.c,m.d));
        double local=tolerance/norm;
        if(!isfinite(lx) || !isfinite(ly) || !isfinite(local) || local<=0)return ASTER_LIMIT;
        return contains(clip->children[0],lx,ly,local,work,out);
    }
    /* Both empty node types represent an empty region in the drawing API. */
    if(!clip->count)return ASTER_OK;
    bool intersection=clip->kind==ASTER_CLIP_INTERSECTION_NODE;
    for(size_t i=0;i<clip->count;++i){bool child;
        AsterStatus status=contains(clip->children[i],x,y,tolerance,work,&child);if(status!=ASTER_OK)return status;
        if(child!=intersection){*out=child;return ASTER_OK;}
    }
    *out=intersection;return ASTER_OK;
}
AsterStatus aster_clip_contains(const AsterClip *clip,double x,double y,double tolerance,bool *out)
{
    size_t remaining=1048576;
    return aster_clip_contains_bounded(clip,x,y,tolerance,&remaining,out);
}
AsterStatus aster_clip_contains_bounded(const AsterClip *clip,double x,double y,double tolerance,size_t *remaining,bool *out)
{
    if(out)*out=false;
    if(!clip || !out || !remaining || !isfinite(x) || !isfinite(y) || !isfinite(tolerance) || tolerance<=0)return ASTER_INVALID;
    bool result=false;AsterStatus status=contains(clip,x,y,tolerance,remaining,&result);
    if(status==ASTER_OK)*out=result;return status;
}
AsterStatus aster_draw_clips_contains(const AsterDrawNode *node,double x,double y,double tolerance,size_t *work,bool *out)
{
    if(out)*out=false;if(!node || !work || !out || !isfinite(x) || !isfinite(y) || !isfinite(tolerance) || tolerance<=0)return ASTER_INVALID;
    for(unsigned depth=0;node;node=node->parent){
        if(++depth>1024 || !*work)return ASTER_LIMIT;--*work;
        bool hit=true;AsterStatus status=ASTER_OK;
        if(node->clip_region)status=aster_clip_contains_bounded(node->clip_region,x,y,tolerance,work,&hit);
        else if(node->clip){AsterPathStyle style={.rule=node->clip_rule};bool stroke;
            status=aster_path_geometry_hit_bounded(node->clip->commands,node->clip->count,&style,x,y,tolerance,work,&hit,&stroke);}
        if(status!=ASTER_OK || !hit)return status;
        AsterTransform m=node->transform;
        double px=m.a*x+m.c*y+m.e,py=m.b*x+m.d*y+m.f;
        x=px;y=py;
        if(!isfinite(x) || !isfinite(y))return ASTER_LIMIT;
    }
    *out=true;return ASTER_OK;
}
