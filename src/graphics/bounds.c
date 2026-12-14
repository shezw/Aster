/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include <math.h>
static void point(AsterBounds *b, double x, double y)
{
    if (!b->valid) { *b=(AsterBounds){x,y,x,y,true}; return; }
    b->x1=fmin(b->x1,x); b->y1=fmin(b->y1,y); b->x2=fmax(b->x2,x); b->y2=fmax(b->y2,y);
}
AsterBounds aster_path_bounds(const AsterPath *path)
{
    AsterBounds b={0};
    for (size_t i=0;i<path->count;++i) {
        const AsterPathCommand *c=&path->commands[i];
        unsigned pairs=c->op==ASTER_CLOSE ? 0 : c->op==ASTER_CUBIC ? 3 : 1;
        /* Cubic Beziers stay within the convex hull of their control points. */
        for (unsigned p=0;p<pairs;++p) point(&b,c->p[p*2],c->p[p*2+1]);
    }
    return b;
}
AsterBounds aster_clip_bounds(const AsterClip *clip)
{
    if(clip->kind==ASTER_CLIP_PATH_NODE)return aster_path_bounds(clip->path);
    AsterBounds out={0};
    for(size_t i=0;i<clip->count;++i){AsterBounds child=aster_clip_bounds(clip->children[i]);
        if(clip->kind==ASTER_CLIP_INTERSECTION_NODE){
            if(!child.valid)return (AsterBounds){0};
            if(!i)out=child;else {out.x1=fmax(out.x1,child.x1);out.y1=fmax(out.y1,child.y1);out.x2=fmin(out.x2,child.x2);out.y2=fmin(out.y2,child.y2);}
            if(out.x1>out.x2 || out.y1>out.y2)return (AsterBounds){0};
        }else if(child.valid){point(&out,child.x1,child.y1);point(&out,child.x2,child.y2);}
    }
    if(out.valid && clip->kind==ASTER_CLIP_TRANSFORM_NODE){
        AsterTransform m=clip->transform;if((double)m.a*m.d==(double)m.b*m.c)return (AsterBounds){0};
        double xs[]={out.x1,out.x2},ys[]={out.y1,out.y2};out=(AsterBounds){0};
        for(unsigned x=0;x<2;++x)for(unsigned y=0;y<2;++y)point(&out,m.a*xs[x]+m.c*ys[y]+m.e,m.b*xs[x]+m.d*ys[y]+m.f);
    }
    return out;
}
void aster_draw_invalidate_bounds(AsterDrawNode *n)
{
    for (AsterDrawNode *p = n; p; p = p->parent) {
        if (!p->bounds_valid) break;
        p->bounds_valid = false;
    }
}
AsterBounds aster_node_local_bounds(const AsterDrawNode *n)
{
    if (n->bounds_valid && n->cached_bounds_path_epoch == n->graphics->path_epoch)
        return n->cached_bounds;
    AsterBounds b={0};
    if (!n->opacity) {
        AsterDrawNode *mut=(AsterDrawNode *)n;
        mut->cached_bounds=b; mut->cached_bounds_path_epoch=n->graphics->path_epoch; mut->bounds_valid=true;
        return b;
    }
    if (n->kind==ASTER_NODE_IMAGE) b=(AsterBounds){0,0,n->image->width,n->image->height,true};
    else if (n->kind==ASTER_NODE_RASTER) b=aster_path_bounds(n->path);
    else if (n->kind==ASTER_NODE_BACKDROP && n->backdrop) {
        AsterRect r=n->backdrop->bounds;
        if (r.width>0 && r.height>0) b=(AsterBounds){r.x,r.y,r.x+r.width,r.y+r.height,true};
    } else if (n->kind==ASTER_NODE_SHADOW && n->shadow) {
        double pad=ceil(n->shadow->sigma*3.0)+1.0;
        b=(AsterBounds){n->shadow->x-pad,n->shadow->y-pad,n->shadow->x+n->shadow->w+pad,n->shadow->y+n->shadow->h+pad,true};
    } else if (n->kind==ASTER_NODE_GLYPHS && n->glyphs) {
        AsterRect r=n->glyphs->bounds;
        if (r.width>0 && r.height>0) b=(AsterBounds){r.x,r.y,r.x+r.width,r.y+r.height,true};
    } else if (n->kind==ASTER_NODE_VIDEO && n->video) {
        AsterRect r=n->video->dst_rect;
        if (r.width>0 && r.height>0) b=(AsterBounds){r.x,r.y,r.x+r.width,r.y+r.height,true};
    } else if (n->kind==ASTER_NODE_PATH) {
        if (n->style.fill.kind==ASTER_BRUSH_NONE && n->style.stroke.kind==ASTER_BRUSH_NONE) {
            AsterDrawNode *mut=(AsterDrawNode *)n;
            mut->cached_bounds=b; mut->cached_bounds_path_epoch=n->graphics->path_epoch; mut->bounds_valid=true;
            return b;
        }
        b=aster_path_bounds(n->path);
        if (n->style.stroke.kind!=ASTER_BRUSH_NONE) {
            double miter=n->style.join==ASTER_JOIN_MITER ? (n->style.miter_limit>0 ? n->style.miter_limit : 4) : 1;
            double pad=.5*n->style.stroke_width*fmax(miter,n->style.cap==ASTER_CAP_SQUARE ? 1.415 : 1);
            b.x1-=pad; b.y1-=pad; b.x2+=pad; b.y2+=pad;
        }
    } else for (const AsterDrawNode *c=n->first;c;c=c->next) {
        if(c->mask_source)continue;
        AsterBounds child=aster_node_local_bounds(c); if (!child.valid) continue;
        AsterTransform m=c->transform;
        double xs[]={child.x1,child.x2},ys[]={child.y1,child.y2};
        for (unsigned x=0;x<2;++x) for (unsigned y=0;y<2;++y)
            point(&b,m.a*xs[x]+m.c*ys[y]+m.e,m.b*xs[x]+m.d*ys[y]+m.f);
    }
    if(b.valid && n->first && n->first->mask_source){
        /* The mask branch root is an identity group. */
        AsterBounds mask=aster_node_local_bounds(n->first);
        if(!mask.valid) b=(AsterBounds){0};
        else {
            b.x1=fmax(b.x1,mask.x1);b.y1=fmax(b.y1,mask.y1);
            b.x2=fmin(b.x2,mask.x2);b.y2=fmin(b.y2,mask.y2);
            if(b.x1>=b.x2 || b.y1>=b.y2)b.valid=false;
        }
    }
    if (n->persp && n->persp->bounds.width > 0.0 && n->persp->bounds.height > 0.0) {
        const AsterPerspPayload *pp = n->persp;
        AsterBounds pb = {0};
        double lx[2] = { pp->bounds.x, pp->bounds.x + pp->bounds.width };
        double ly[2] = { pp->bounds.y, pp->bounds.y + pp->bounds.height };
        bool ok = true;
        for (int a = 0; a < 2 && ok; ++a) for (int c = 0; c < 2 && ok; ++c) {
            double pw = pp->h[6]*lx[a] + pp->h[7]*ly[c] + pp->h[8];
            if (pw <= 1e-4) { ok = false; break; }
            double px = (pp->h[0]*lx[a] + pp->h[1]*ly[c] + pp->h[2]) / pw;
            double py = (pp->h[3]*lx[a] + pp->h[4]*ly[c] + pp->h[5]) / pw;
            point(&pb, px, py);
        }
        if (ok && pb.valid) {
            pb.x1 -= 2.0; pb.y1 -= 2.0; pb.x2 += 2.0; pb.y2 += 2.0;
            b = pb;
        }
    }
    if (b.valid && n->clip) {
        AsterBounds clip=aster_path_bounds(n->clip);
        if (!clip.valid) b=(AsterBounds){0};
        else {
            b.x1=fmax(b.x1,clip.x1); b.y1=fmax(b.y1,clip.y1);
            b.x2=fmin(b.x2,clip.x2); b.y2=fmin(b.y2,clip.y2);
            if (b.x1>b.x2 || b.y1>b.y2) b.valid=false;
        }
    }
    if(b.valid && n->clip_region){
        AsterBounds clip=aster_clip_bounds(n->clip_region);
        if(!clip.valid) b=(AsterBounds){0};
        else {
            b.x1=fmax(b.x1,clip.x1);b.y1=fmax(b.y1,clip.y1);b.x2=fmin(b.x2,clip.x2);b.y2=fmin(b.y2,clip.y2);
            if(b.x1>b.x2 || b.y1>b.y2)b.valid=false;
        }
    }
    AsterDrawNode *mut=(AsterDrawNode *)n;
    mut->cached_bounds=b; mut->cached_bounds_path_epoch=n->graphics->path_epoch; mut->bounds_valid=true;
    return b;
}
